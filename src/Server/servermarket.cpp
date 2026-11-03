#include "server.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <iostream>
#include <vector>

#include "Game/crafting.hpp"
#include "Game/market.hpp"
#include "Game/parcels.hpp"
#include "Game/storage.hpp"

// Market stalls (Game/market.hpp): lots of goods sold for HTN. The goods wait on the stall in the world file; the payment goes
// straight from the buyer's wallet to the seller's and the ledger follows it on the chain (Server/parcelledger.hpp). A lot is
// held while its invoice or claim stands; when it is paid its goods go from the stall to the buyer's mail, and from there into
// the bag whenever there is room. The ledger is saved first, and the world keeps which payments were handed over, in the same
// save as the mail (as with bought coins): after a crash a sale is handed over later, never twice and never not at all.
namespace Tomulo {
    namespace {
        double steadySeconds() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
    }

    Net::MarketMessage Server::stallMessage(const Building::PlacedObject& stall) const {
        Net::MarketMessage message;
        message.stall = stall.id;
        message.owner = stall.owner;
        message.payTo = ledger ? ledger->linked(stall.owner) : std::string();
        message.lots = world.getStall(stall.uid);
        return message;
    }

    void Server::sendStall(uint32_t stallId) {
        const Building::PlacedObject* stall = world.find(stallId);
        Net::MarketMessage message;
        if (stall != nullptr) {
            message = stallMessage(*stall);
        }
        const std::vector<uint8_t> bytes = Net::encode(message);
        for (auto& entry : players) {
            Player& viewer = entry.second;
            if (viewer.openStall != stallId) {
                continue;
            }
            if (stall == nullptr) {
                viewer.openStall = 0;
            }
            if (viewer.peer != nullptr) {
                send(viewer.peer, bytes, Net::ReliableChannel, true);
            }
        }
    }

    void Server::marketSay(const Player& player, const std::string& text) {
        if (player.peer == nullptr) {
            return;
        }
        Net::ChatMessage chat;
        chat.name = "Market stall";
        chat.text = text;
        send(player.peer, Net::encode(chat, Net::MessageType::Chat), Net::ReliableChannel, true);
    }

    void Server::handleMarket(Player& player, const Net::MarketRequestMessage& request) {
        using Request = Net::MarketRequestMessage;
        if (request.action == Request::Close) {
            player.openStall = 0;
            return;
        }
        const Building::PlacedObject* stall = world.find(request.stall);
        const Tomulo::GameObject* self = scene.findById(player.id);
        // A little more reach than the client allows: the player may have moved on. Inside someone's parcel too: a stall on
        // your own land is where it is safe from others, and it is there for them to buy from.
        if (stall == nullptr || !Market::isStall(stall->asset) || self == nullptr
            || glm::distance(self->transform.position, stall->position) > Market::Reach + 2.5f) {
            if (player.openStall == request.stall) {
                player.openStall = 0;
                send(player.peer, Net::encode(Net::MarketMessage()), Net::ReliableChannel, true);
            }
            reject(player, 0, Building::Result::OutOfReach);
            return;
        }
        if (request.action == Request::Open) {
            player.openStall = stall->id;
            send(player.peer, Net::encode(stallMessage(*stall)), Net::ReliableChannel, true);
            return;
        }
        const uint64_t uid = stall->uid;
        const uint32_t stallId = stall->id;
        const std::string owner = stall->owner;
        std::vector<Market::Lot> lots = world.getStall(uid);
        auto found = std::find_if(lots.begin(), lots.end(), [&](const Market::Lot& lot) { return lot.id == request.lot; });
        if (request.action == Request::Buy) {
            auto refuse = [&](const std::string& why) {
                Net::ParcelInvoiceMessage none;
                send(player.peer, Net::encode(none), Net::ReliableChannel, true);
                sendParcelStatus(player, Net::ParcelStatusMessage::BuyRefused, why);
            };
            if (walletAge(player) != Net::WalletAllowed) {
                refuse("The wallet is available from age 18");
            } else if (!ledger || !marketOff.empty()) {
                refuse(marketOff.empty() ? "not sold here" : marketOff);
            } else if (owner == player.name) {
                refuse("that is your own stall");
            } else if (!parcelRequestAllowed(player)) {
                refuse("too fast, try again");
            } else if (found == lots.end()) {
                refuse("that lot is gone");
            } else if (found->held != 0) {
                refuse("someone is paying for that lot right now");
            } else if (found->price != request.price) {
                refuse("the price of that lot changed. Look again");
            } else {
                ParcelLedger::Sale sale;
                sale.seller = owner;
                sale.stall = uid;
                sale.lot = found->id;
                sale.kind = found->kind;
                sale.count = found->count;
                Net::ParcelInvoiceMessage invoice;
                std::string error;
                if (!ledger->saleInvoice(player.name, sale, found->price, chainDaa, steadySeconds() - chainDaaAt, static_cast<int64_t>(std::time(nullptr)), invoice, error)) {
                    std::cout << "[server] " << player.name << " can't buy from " << owner << "'s stall: " << error << std::endl;
                    refuse(error);
                    return;
                }
                found->held = invoice.invoice;
                found->buyer = player.name;
                std::cout << "[server] " << player.name << " started buying " << Market::describe(*found) << " from " << owner << " (invoice " << invoice.invoice << ")"
                          << std::endl;
                world.setStall(uid, lots);
                send(player.peer, Net::encode(invoice), Net::ReliableChannel, true);
                sendStall(stallId);
            }
            return;
        }
        if (player.digTokens < 1.0) {
            reject(player, 0, Building::Result::RateLimited);
            return;
        }
        player.digTokens -= 1.0;
        if (owner != player.name) {
            marketSay(player, "Only " + owner + " sells here");
            return;
        }
        if (request.action == Request::List) {
            if (walletAge(player) != Net::WalletAllowed) {
                marketSay(player, "The wallet is available from age 18");
                return;
            }
            // (A cluster's other servers have no ledger: it is told again when someone buys.)
            if (ledger ? !marketOff.empty() || ledger->linked(player.name).empty() : !clustered()) {
                marketSay(player, marketOff.empty() ? "Unlock your wallet first: buyers pay straight to it" : marketOff);
                return;
            }
            if (lots.size() >= Market::Slots) {
                marketSay(player, "The stall has no room for another lot");
                return;
            }
            if (!Market::sellable(request.kind) || request.count < 1 || request.count > Market::MaxCount || request.price < Market::MinPrice
                || request.price > Market::MaxPrice) {
                marketSay(player, "That can't be sold like that");
                return;
            }
            if (!Notices::take(player.inventory, request.kind, request.count)) {
                marketSay(player, "You don't have that many");
                return;
            }
            Market::Lot lot;
            for (const Market::Lot& other : lots) {
                lot.id = std::max(lot.id, other.id);
            }
            lot.id++;
            lot.kind = request.kind;
            lot.count = request.count;
            lot.price = request.price;
            lots.push_back(lot);
            std::cout << "[server] " << player.name << " put up " << Market::describe(lot) << " on stall " << stallId << std::endl;
        } else {
            if (found == lots.end()) {
                sendStall(stallId);
                return;
            }
            if (found->held != 0) {
                marketSay(player, found->buyer + " is paying for that lot right now");
                return;
            }
            // What fits comes back: the rest stays up, a smaller lot at the same price, until the owner decides again.
            const uint32_t moved = Storage::conjure(player.inventory, Terrain::CarrySlots, found->kind, found->count);
            if (moved == 0) {
                reject(player, 0, Building::Result::NoRoom);
                return;
            }
            std::cout << "[server] " << player.name << " took " << moved << " of " << Market::describe(*found) << " back from stall " << stallId << std::endl;
            found->count -= moved;
            if (found->count == 0) {
                lots.erase(found);
            } else {
                marketSay(player, "Your bag is full: " + std::to_string(found->count) + " stay on the stall");
            }
        }
        world.setInventory(player.name, player.inventory);
        sendInventory(player);
        world.setStall(uid, lots);
        sendStall(stallId);
    }

    void Server::deliverMail(Player& player) {
        if (player.bot || player.remote() || player.peer == nullptr) {
            return;
        }
        std::vector<Market::Mail> parcels = world.getMail(player.name);
        if (parcels.empty()) {
            return;
        }
        uint32_t moved = 0;
        std::vector<Market::Mail> left;
        for (Market::Mail parcel : parcels) {
            const uint32_t some = Storage::conjure(player.inventory, Terrain::CarrySlots, parcel.kind, parcel.count);
            moved += some;
            if (some > 0) {
                tellPlayer(player, std::to_string(some) + " " + Crafting::kindName(parcel.kind) + " you bought were put in your bag");
            }
            parcel.count -= some;
            if (parcel.count > 0) {
                left.push_back(parcel);
            }
        }
        if (moved > 0) {
            // The bag and the mail go into the same world save (and the same player record): given once.
            world.setInventory(player.name, player.inventory);
            world.setMail(player.name, left);
            sendInventory(player);
        }
        const double now = steadySeconds();
        if (!left.empty() && now - player.mailToldAt > 60.0) {
            player.mailToldAt = now;
            tellPlayer(player, "Make room in your bag: more of what you bought waits for it");
        }
    }

    void Server::updateMarket() {
        const double clock = steadySeconds();
        if (clock < nextMarketPass) {
            return;
        }
        nextMarketPass = clock + 2.0;
        if (ledger && !ledger->dirty()) {
            const std::vector<ParcelLedger::SaleGrant>& grants = ledger->saleGrants();
            for (; salesApplied < grants.size(); salesApplied++) {
                const ParcelLedger::SaleGrant& grant = grants[salesApplied];
                if (world.coinsDelivered(grant.buyer, grant.txid)) {
                    continue;
                }
                std::vector<Market::Lot> lots = world.getStall(grant.sale.stall);
                lots.erase(std::remove_if(lots.begin(), lots.end(), [&](const Market::Lot& lot) { return lot.id == grant.sale.lot; }), lots.end());
                world.setStall(grant.sale.stall, lots);
                std::vector<Market::Mail> parcels = world.getMail(grant.buyer);
                Market::Mail parcel;
                parcel.kind = grant.sale.kind;
                parcel.count = grant.sale.count;
                parcels.push_back(parcel);
                world.setMail(grant.buyer, parcels);
                world.markCoinsDelivered(grant.buyer, grant.txid);
                std::cout << "[server] market: " << grant.sale.seller << " sold " << grant.sale.count << " " << Crafting::kindName(grant.sale.kind) << " to " << grant.buyer << " for "
                          << Parcels::formatHtn(grant.price) << " HTN (payment " << grant.txid << ")" << std::endl;
                if (Player* seller = findPlayerByName(grant.sale.seller)) {
                    Net::MarketSoldMessage sold;
                    sold.kind = grant.sale.kind;
                    sold.count = grant.sale.count;
                    sold.buyer = grant.buyer;
                    sold.price = grant.price;
                    if (seller->peer != nullptr) send(seller->peer, Net::encode(sold), Net::ReliableChannel, true);
                    marketSay(*seller, "Sold " + std::to_string(grant.sale.count) + " " + Crafting::kindName(grant.sale.kind) + " to " + grant.buyer + ": "
                                           + Parcels::formatHtn(grant.price) + " HTN came to your wallet");
                }
                if (const Building::PlacedObject* stall = world.findByUid(grant.sale.stall)) {
                    sendStall(stall->id);
                }
            }
        }
        // Holds whose invoice or claim has ended (ran out of time, the payment failed, or the server restarted without them).
        if (ledger) {
            std::vector<uint64_t> freed;
            for (const auto& entry : world.allStalls()) {
                for (const Market::Lot& lot : entry.second) {
                    if (lot.held != 0 && !ledger->saleAlive(lot.held)) {
                        freed.push_back(entry.first);
                        break;
                    }
                }
            }
            for (uint64_t uid : freed) {
                std::vector<Market::Lot> lots = world.getStall(uid);
                for (Market::Lot& lot : lots) {
                    if (lot.held != 0 && !ledger->saleAlive(lot.held)) {
                        lot.held = 0;
                        lot.buyer.clear();
                    }
                }
                world.setStall(uid, lots);
                if (const Building::PlacedObject* stall = world.findByUid(uid)) {
                    sendStall(stall->id);
                }
            }
        }
        // (What each server's own players have in the mail: a cluster's bags are their own server's.)
        std::vector<std::string> waiting;
        for (const auto& entry : world.allMail()) {
            waiting.push_back(entry.first);
        }
        for (const std::string& name : waiting) {
            if (Player* buyer = findPlayerByName(name)) {
                deliverMail(*buyer);
            }
        }
    }
}
