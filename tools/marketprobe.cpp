// hiili_marketprobe: market stalls (Game/market.hpp) on a real server, as real network clients, with a pretend Hoosat node of its
// own: no KAS moves anywhere. A seller puts lots on a stall, a buyer pays for them, and the "chain" says what a real node would.
// It checks: who may sell and buy (not under 18, not your own stall, a wallet linked); 12 lots at most; what can't be sold or
// taken down; a lot is held while someone pays and comes free when they don't; payments that come up short or to the wrong
// address are refused before they are sent; goods are handed over only when the payment is deep enough; a seller who spends the
// payment at once can't keep the goods, and a payment that vanishes gives nothing; a chain that does not answer loses nothing;
// goods that don't fit wait for room; and sales under way survive a restart of the server.
//
//   hiili_marketprobe HOST PORT SELLER BUYER CHAINPORT STATEFILE [--register | --resume]
//
// Point the server's parcels.cfg at the pretend node (api http://127.0.0.1:CHAINPORT, follow-price 0, claim-pending-minutes 1),
// and start it with --fixed-spawn so the players start together. SELLER must be an admin: run with --register once, stop the
// server, add " admin" after the creation date on its line in the accounts file, start it again. Then run it without a mode,
// restart the server, and run it with --resume. Its world gets a stall: never point this at one you care about.
#include "Game/building.hpp"
#include "Game/crafting.hpp"
#include "Game/market.hpp"
#include "Game/parcels.hpp"
#include "Net/netclient.hpp"
#include "Terrain/terrain.hpp"
#include "Wallet/parcelpay.hpp"
#include "Wallet/wallet_internal.hpp"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {
    using namespace Tomulo;
    int failures = 0;
    void check(bool ok, const std::string& what) {
        std::printf("  %-74s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        std::fflush(stdout);
        if (!ok) failures++;
    }

    // ---- a pretend Hoosat node: the three calls of Server/kaschain.cpp ----
    struct PretendChain {
        struct Output {
            std::string address;
            std::string txid;
            uint32_t index = 0;
            uint64_t amount = 0;
            uint64_t daa = 0;
        };
        std::mutex lock;
        uint64_t daa = 100000;
        std::vector<Output> outputs;
        std::set<std::string> mempool;
        std::atomic<bool> down{false};
        std::atomic<int> asked{0};

        std::string answer(const std::string& method, const std::string& path, const std::string& body, int& status) {
            status = 200;
            asked++;
            if (down.load()) {
                status = 503;
                return "{\"success\":false,\"error\":\"busy\"}";
            }
            std::lock_guard<std::mutex> guard(lock);
            if (method == "GET" && path.find("/info/network") != std::string::npos) {
                return "{\"virtualDaaScore\":\"" + std::to_string(daa) + "\"}";
            }
            if (method == "GET" && path.find("/transactions/") != std::string::npos) {
                const size_t from = path.find("/transactions/") + 14;
                const std::string txid = path.substr(from, path.find('?', from) - from);
                if (mempool.count(txid) != 0) {
                    return "{\"transaction\":{}}";
                }
                status = 404;
                return "{\"success\":false,\"error\":\"not found\"}";
            }
            if (method == "GET" && path.find("/addresses/") != std::string::npos && path.find("/utxos") != std::string::npos) {
                const size_t start = path.find("/addresses/") + 11;
                const std::string address = path.substr(start, path.find("/utxos", start) - start);
                std::ostringstream out;
                out << "{\"utxos\":[";
                bool first = true;
                for (const Output& output : outputs) {
                    if (output.address != address) continue;
                    std::vector<uint8_t> script;
                    uint16_t version = 0;
                    std::string error;
                    Kas::addressScript(address, script, version, error);
                    out << (first ? "" : ",") << "{\"address\":\"" << address << "\",\"outpoint\":{\"transactionId\":\"" << output.txid << "\",\"index\":\"" << output.index
                        << "\"},\"utxoEntry\":{\"amount\":\"" << output.amount << "\",\"blockDaaScore\":\"" << output.daa << "\",\"isCoinbase\":false,\"scriptPublicKey\":{\"version\":\""
                        << version << "\",\"scriptPublicKey\":\"" << Kas::hexEncode(script.data(), script.size()) << "\"}}}";
                    first = false;
                }
                out << "]}";
                return out.str();
            }
            status = 404;
            return "{\"success\":false,\"error\":\"no such call\"}";
        }
        void serve(uint16_t port) {
            const auto listener = ::socket(AF_INET, SOCK_STREAM, 0);
            int yes = 1;
            setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
            sockaddr_in where{};
            where.sin_family = AF_INET;
            where.sin_port = htons(port);
            where.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (bind(listener, reinterpret_cast<sockaddr*>(&where), sizeof(where)) != 0 || listen(listener, 16) != 0) {
                std::printf("the pretend node can't listen on %d\n", port);
                std::exit(2);
            }
            std::thread([this, listener] {
                while (true) {
                    const auto client = accept(listener, nullptr, nullptr);
                    std::string request;
                    char buffer[4096];
                    size_t headerEnd = std::string::npos;
                    size_t length = 0;
                    while (true) {
                        const int got = recv(client, buffer, sizeof(buffer), 0);
                        if (got <= 0) break;
                        request.append(buffer, static_cast<size_t>(got));
                        if (headerEnd == std::string::npos && (headerEnd = request.find("\r\n\r\n")) != std::string::npos) {
                            std::string head = request.substr(0, headerEnd);
                            std::transform(head.begin(), head.end(), head.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                            const size_t field = head.find("content-length:");
                            length = field == std::string::npos ? 0 : static_cast<size_t>(std::atoi(head.c_str() + field + 15));
                        }
                        if (headerEnd != std::string::npos && request.size() >= headerEnd + 4 + length) break;
                    }
                    std::istringstream first(request);
                    std::string method, path;
                    first >> method >> path;
                    int status = 200;
                    const std::string body = answer(method, path, headerEnd == std::string::npos ? std::string() : request.substr(headerEnd + 4), status);
                    const std::string reply = "HTTP/1.1 " + std::to_string(status) + " X\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size())
                                              + "\r\n\r\n" + body;
                    send(client, reply.data(), static_cast<int>(reply.size()), 0);
#ifdef _WIN32
                    closesocket(client);
#else
                    close(client);
#endif
                }
            }).detach();
        }
        void setDaa(uint64_t value) {
            std::lock_guard<std::mutex> guard(lock);
            daa = value;
        }
        uint64_t getDaa() {
            std::lock_guard<std::mutex> guard(lock);
            return daa;
        }
        void pending(const std::string& txid) {
            std::lock_guard<std::mutex> guard(lock);
            mempool.insert(txid);
        }
        // In a block now: the outputs of the transaction (seller's and buyer's) are unspent at their addresses.
        void mined(const std::string& txid, const std::vector<Output>& made) {
            std::lock_guard<std::mutex> guard(lock);
            mempool.erase(txid);
            for (Output output : made) {
                output.txid = txid;
                output.daa = daa;
                outputs.push_back(output);
            }
        }
        // Spent: gone from the unspent outputs of that address.
        void spend(const std::string& txid, const std::string& address) {
            std::lock_guard<std::mutex> guard(lock);
            outputs.erase(std::remove_if(outputs.begin(), outputs.end(), [&](const Output& output) { return output.txid == txid && output.address == address; }), outputs.end());
        }
        void forget(const std::string& txid) {
            std::lock_guard<std::mutex> guard(lock);
            mempool.erase(txid);
            outputs.erase(std::remove_if(outputs.begin(), outputs.end(), [&](const Output& output) { return output.txid == txid; }), outputs.end());
        }
    };
    PretendChain chain;

    // ---- a player ----
    struct Player {
        std::string name;
        NetClient net;
        Kas::Account account;
        Terrain::Inventory bag;
        bool offered = false;
        Net::ParcelOfferMessage offer;
        std::vector<Net::ParcelStatusMessage> statuses;
        bool invoiced = false;
        Net::ParcelInvoiceMessage invoice;
        Net::MarketMessage market;
        int marketUpdates = 0;
        std::vector<std::string> chats;
        std::vector<uint32_t> added;
        // A stall in the world we were sent (network ids are given out anew when a server starts).
        uint32_t stallSeen = 0;
        std::set<uint32_t> gone;
        int rejected = -1;
        bool alive = false;
        double sendDue = 0.0;

        void apply(const NetClient::WorldEvent& event) {
            using Type = NetClient::WorldEvent::Type;
            switch (event.type) {
                case Type::Inventory: bag = event.inventory; break;
                case Type::ParcelOffer:
                    offer = event.parcelOffer;
                    offered = true;
                    break;
                case Type::ParcelStatus: statuses.push_back(event.parcelStatus); break;
                case Type::ParcelInvoice:
                    invoice = event.parcelInvoice;
                    invoiced = true;
                    break;
                case Type::Market:
                    market = event.market;
                    marketUpdates++;
                    break;
                case Type::Chat: chats.push_back(event.chat.name + ": " + event.chat.text); break;
                case Type::ObjectAdded: added.push_back(event.object.id); break;
                case Type::AreaSync:
                    for (const Net::AreaObject& object : event.area.objects) {
                        if (Tomulo::Market::isStall(object.asset)) stallSeen = object.id;
                    }
                    break;
                case Type::ObjectRemoved: gone.insert(event.objectId); break;
                case Type::Rejected: rejected = event.result; break;
                default: break;
            }
        }
        void step(double frame) {
            net.advanceClock(frame);
            net.service();
            for (const NetClient::WorldEvent& event : net.takeWorldEvents()) {
                apply(event);
            }
            sendDue += frame;
            if (sendDue >= 0.05) {
                sendDue = 0.0;
                PlayerInput input;
                net.sendInput(input);
            }
        }
        bool saidLast(uint8_t state) const { return !statuses.empty() && statuses.back().state == state; }
        bool said(uint8_t state, uint32_t invoiceId = 0) const {
            for (const Net::ParcelStatusMessage& status : statuses) {
                if (status.state == state && (invoiceId == 0 || status.invoice == invoiceId)) return true;
            }
            return false;
        }
        bool heard(const std::string& text) const {
            for (const std::string& line : chats) {
                if (line.find(text) != std::string::npos) return true;
            }
            return false;
        }
    };
    std::vector<Player*> everyone;

    template <typename Until>
    bool until(double seconds, Until done) {
        const auto start = std::chrono::steady_clock::now();
        auto last = start;
        while (true) {
            const auto now = std::chrono::steady_clock::now();
            const double frame = std::chrono::duration<double>(now - last).count();
            last = now;
            for (Player* player : everyone) {
                if (player->alive) player->step(frame);
            }
            if (done()) return true;
            if (std::chrono::duration<double>(now - start).count() >= seconds) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    void wait(double seconds) {
        until(seconds, [] { return false; });
    }

    std::string host;
    uint16_t port = 0;
    const char* const Password = "probepass";

    bool join(Player& player, uint32_t birth = 20000101) {
        try {
            player.net.connect(host, port, player.name, Password, true, birth, 30.0);
        } catch (const std::exception& error) {
            std::printf("%s could not connect: %s\n", player.name.c_str(), error.what());
            return false;
        }
        player.alive = true;
        everyone.push_back(&player);
        return until(10.0, [&] { return player.offered; });
    }
    void leave(Player& player) {
        player.net.disconnect();
        player.alive = false;
        everyone.erase(std::remove(everyone.begin(), everyone.end(), &player), everyone.end());
    }
    void command(Player& player, const std::string& text) {
        player.net.sendChat(text);
        wait(0.5);
    }
    bool makeWallet(Player& player) {
        std::string words, error;
        if (!Kas::makeMnemonic(words, error) || !Kas::deriveAccount(words, player.account, error)) {
            std::printf("no wallet: %s\n", error.c_str());
            return false;
        }
        return true;
    }
    bool link(Player& player) {
        Net::WalletLinkMessage message;
        std::string error;
        player.statuses.clear();
        if (!Kas::signParcelLink(player.account.key, player.offer.challenge.data(), player.name, message.receive, message.change, message.receiveSignature.data(),
                                 message.changeSignature.data(), error)) {
            std::printf("can't sign: %s\n", error.c_str());
            return false;
        }
        player.net.sendWalletLink(message);
        return until(5.0, [&] { return player.said(Net::ParcelStatusMessage::Linked) || player.said(Net::ParcelStatusMessage::LinkFailed); })
               && player.said(Net::ParcelStatusMessage::Linked);
    }

    void marketRequest(Player& player, uint8_t action, uint32_t stall, uint32_t lot = 0, Terrain::ItemKind kind = 0, uint32_t count = 0, uint64_t price = 0) {
        Net::MarketRequestMessage request;
        request.action = action;
        request.stall = stall;
        request.lot = lot;
        request.kind = kind;
        request.count = count;
        request.price = price;
        player.net.sendMarket(request);
    }
    constexpr uint64_t Kas1 = Parcels::SompiPerKas;
    using Request = Net::MarketRequestMessage;
    using Status = Net::ParcelStatusMessage;

    // A transaction as the wallet would sign it: pays the seller, the change back to the buyer.
    Net::ParcelClaimMessage makeClaim(uint32_t invoice, const std::string& payTo, uint64_t paid, const std::string& changeTo, uint64_t change) {
        static std::mt19937_64 random(std::random_device{}());
        Net::ParcelClaimMessage claim;
        claim.invoice = invoice;
        Net::ParcelTx::Input input;
        for (auto& byte : input.txid) byte = static_cast<uint8_t>(random());
        claim.tx.inputs.push_back(input);
        for (const auto& pair : {std::make_pair(payTo, paid), std::make_pair(changeTo, change)}) {
            if (pair.first.empty()) continue;
            Net::ParcelTx::Output output;
            output.amount = pair.second;
            std::string error;
            Kas::addressScript(pair.first, output.script, output.version, error);
            claim.tx.outputs.push_back(output);
        }
        Kas::parcelTransactionId(claim.tx, claim.txid.data());
        return claim;
    }
    std::string idOf(const Net::ParcelClaimMessage& claim) { return Kas::hexEncode(claim.txid.data(), 32); }
    // The server asks every few seconds: this is how long it may take to notice.
    constexpr double Noticed = 25.0;

    const Tomulo::Market::Lot* lotOf(const Player& player, uint32_t id) {
        for (const Tomulo::Market::Lot& lot : player.market.lots) {
            if (lot.id == id) return &lot;
        }
        return nullptr;
    }
    bool held(const Player& player, uint32_t id) {
        const Tomulo::Market::Lot* lot = lotOf(player, id);
        return lot != nullptr && lot->held != 0;
    }
    // Asks to buy, answers with the invoice (false: refused).
    bool ask(Player& buyer, uint32_t stall, uint32_t id) {
        wait(1.1);
        const Tomulo::Market::Lot* lot = lotOf(buyer, id);
        const uint64_t price = lot != nullptr ? lot->price : 1;
        buyer.invoiced = false;
        marketRequest(buyer, Request::Buy, stall, id, 0, 0, price);
        return until(5.0, [&] { return buyer.invoiced; }) && buyer.invoice.invoice != 0;
    }
    // A good claim, accepted: the wallet would send it now. False if it was refused.
    bool pay(Player& buyer, Net::ParcelClaimMessage& claim, const std::string& payTo, uint64_t price) {
        claim = makeClaim(buyer.invoice.invoice, payTo, price + buyer.invoice.invoice, buyer.account.change, Kas1 * 3);
        buyer.statuses.clear();
        buyer.net.sendParcelClaim(claim);
        until(5.0, [&] { return buyer.said(Status::Waiting, buyer.invoice.invoice) || buyer.said(Status::ClaimRefused, buyer.invoice.invoice); });
        return buyer.said(Status::Waiting, buyer.invoice.invoice);
    }
    std::vector<PretendChain::Output> outputsOf(const Net::ParcelClaimMessage& claim, const std::string& payTo, const std::string& changeTo) {
        std::vector<PretendChain::Output> made(2);
        made[0].address = payTo;
        made[0].index = 0;
        made[0].amount = claim.tx.outputs[0].amount;
        made[1].address = changeTo;
        made[1].index = 1;
        made[1].amount = claim.tx.outputs[1].amount;
        return made;
    }
}

int main(int argc, char** argv) {
    if (argc < 7) {
        std::printf("hiili_marketprobe HOST PORT SELLER BUYER CHAINPORT STATEFILE [--register | --resume]\n");
        return 2;
    }
    host = argv[1];
    port = static_cast<uint16_t>(std::atoi(argv[2]));
    const std::string mode = argc > 7 ? argv[7] : "";
    const std::string stateFile = argv[6];
    Kas::initSecp();
    Player seller, buyer, kid;
    seller.name = argv[3];
    buyer.name = argv[4];
    kid.name = "underage";
    chain.serve(static_cast<uint16_t>(std::atoi(argv[5])));
    if (!join(seller)) return 2;
    if (mode == "--register") {
        check(true, "registered " + seller.name + ": make it an admin, restart the server");
        leave(seller);
        return 0;
    }
    const Terrain::ItemKind ingot = Terrain::lootItem(6);
    const Terrain::ItemKind feather = Terrain::lootItem(1);
    const Terrain::ItemKind stall = Terrain::woodPieceItem(Terrain::PieceStall, 0);

    if (mode == "--resume") {
        // The server was restarted with a payment 50 DAA deep: it goes on from there, for a buyer who is away.
        std::ifstream in(stateFile);
        uint32_t stallId = 0, sold = 0, kept = 0, invoice = 0, count = 0;
        std::string txid, payTo, changeTo;
        uint64_t paid = 0, change = 0, daa = 0;
        in >> stallId >> sold >> kept >> invoice >> count >> txid >> payTo >> paid >> changeTo >> change >> daa;
        if (!in) {
            std::printf("no state in %s\n", stateFile.c_str());
            return 2;
        }
        chain.setDaa(daa);
        std::vector<PretendChain::Output> made(2);
        made[0].address = payTo;
        made[0].index = 0;
        made[0].amount = paid;
        made[1].address = changeTo;
        made[1].index = 1;
        made[1].amount = change;
        chain.mined(txid, made);
        check(until(15.0, [&] { return seller.stallSeen != 0; }), "the stall is still in the world after the restart");
        stallId = seller.stallSeen;
        marketRequest(seller, Request::Open, stallId);
        check(until(5.0, [&] { return seller.market.stall == stallId; }), "and it opens");
        check(lotOf(seller, kept) != nullptr && !held(seller, kept), "a free lot is still on it");
        check(held(seller, sold), "the lot being paid for is still held");
        chain.setDaa(daa + 250);
        check(until(Noticed + 25.0, [&] { return lotOf(seller, sold) == nullptr; }), "the payment gets deep enough: the lot leaves the stall");
        check(until(5.0, [&] { return seller.heard("Sold "); }), "the seller is told");
        join(buyer);
        const uint32_t had = buyer.bag.items(ingot);
        check(until(5.0, [&] { return buyer.bag.items(ingot) >= count; }), "the buyer, away meanwhile, gets the goods on coming back (" + std::to_string(had) + " at first)");
        leave(buyer);
        leave(seller);
        std::printf("%s\n", failures == 0 ? "all good" : "FAILURES");
        return failures == 0 ? 0 : 1;
    }

    // ---- the rules of the things themselves, no server needed ----
    uint64_t parsed = 0;
    check(Market::parsePrice("1500", parsed) && parsed == 1500 * Kas1, "1500 is a price");
    check(Market::parsePrice("12.5", parsed) && parsed == 12 * Kas1 + Kas1 / 2, "12.5 is a price");
    check(!Market::parsePrice("0.5", parsed) && !Market::parsePrice("", parsed) && !Market::parsePrice("1.2.3", parsed) && !Market::parsePrice("99999999999", parsed)
              && !Market::parsePrice("1.123456789", parsed) && !Market::parsePrice("99999999999999999999999", parsed),
          "under 1 KAS, nothing, nonsense, too much and too many decimals are not");
    check(Terrain::isWoodPiece(stall) && Terrain::woodPieceOf(stall) == Terrain::PieceStall && Terrain::woodOfPiece(stall) == 0 && stall < Terrain::ItemKindEnd, "a stall is a wood piece");
    check(Terrain::pieceSlot(Terrain::woodPieceItem(Terrain::PieceStall, Terrain::WoodKinds - 1)) == Terrain::WoodPieceKinds - 1, "the last wood of it is the last count in a bag");
    check(!Terrain::isLoot(stall) && !Terrain::isTool(stall) && !Terrain::isMaterialItem(stall), "and nothing else");
    {
        Crafting::Grid grid{};
        const Terrain::ItemKind wood = Terrain::woodItem(0), leather = Terrain::lootItem(3);
        const Terrain::ItemKind shape[9] = {leather, leather, leather, wood, 0, wood, wood, wood, wood};
        for (size_t i = 0; i < 9; i++) grid[i] = shape[i];
        const int recipe = Crafting::match(grid);
        check(recipe >= 0 && Crafting::product(Crafting::recipes()[static_cast<size_t>(recipe)], grid).kind == stall, "leather over wood makes an oak stall at the crafting table");
    }

    // ---- setting up ----
    check(makeWallet(seller) && makeWallet(buyer), "wallets for both");
    command(seller, "/give " + Crafting::kindName(stall) + " 2");
    command(seller, "/give " + Crafting::kindName(ingot) + " 11000");
    check(until(3.0, [&] { return seller.bag.items(stall) == 2; }), "the seller has a stall");
    Transform at;
    check(until(5.0, [&] { return seller.net.sample(seller.net.getPlayerId(), at); }), "the seller knows where they stand");
    Terrain::Field field(seller.net.getTerrainSeed());
    const double x = at.position.x + 3.0, z = at.position.z + 1.0;
    const double ground = field.groundHeight(x, z, static_cast<float>(at.position.y) + 5.0f);
    seller.added.clear();
    seller.net.sendPlace(std::string(Terrain::woodPieceName(Terrain::PieceStall)) + "_" + Terrain::woodId(0), glm::dvec3(x, ground + 1.15, z), glm::vec3(0.0f));
    check(until(5.0, [&] { return !seller.added.empty() || seller.rejected >= 0; }) && !seller.added.empty(), "the seller puts the stall up (" + std::to_string(seller.rejected) + ")");
    if (seller.added.empty()) return 1;
    const uint32_t stallId = seller.added.back();
    marketRequest(seller, Request::Open, stallId);
    check(until(5.0, [&] { return seller.market.stall == stallId; }) && seller.market.owner == seller.name && seller.market.lots.empty(), "it opens, empty, the seller's");
    check(seller.market.payTo.empty(), "no wallet linked: no address to pay yet");

    // ---- selling ----
    const uint32_t before = seller.bag.items(ingot);
    seller.chats.clear();
    marketRequest(seller, Request::List, stallId, 0, ingot, 10, 100 * Kas1);
    check(until(3.0, [&] { return seller.heard("Unlock your wallet"); }), "no lots without a wallet linked");
    check(seller.bag.items(ingot) == before && seller.market.lots.empty(), "and nothing left the bag");
    check(link(seller), "the seller links a wallet");
    wait(0.3);
    marketRequest(seller, Request::Close, stallId);
    marketRequest(seller, Request::Open, stallId);
    check(until(3.0, [&] { return seller.market.payTo == seller.account.receive; }), "the stall shows the seller's address");
    seller.chats.clear();
    marketRequest(seller, Request::List, stallId, 0, Terrain::Water, 1, 100 * Kas1);
    check(until(3.0, [&] { return seller.heard("can't be sold"); }), "water can't be sold");
    seller.chats.clear();
    marketRequest(seller, Request::List, stallId, 0, ingot, 10, Kas1 / 2);
    check(until(3.0, [&] { return seller.heard("can't be sold"); }), "under 1 KAS is no price");
    seller.chats.clear();
    marketRequest(seller, Request::List, stallId, 0, ingot, Market::MaxCount + 1, 100 * Kas1);
    check(until(3.0, [&] { return seller.heard("can't be sold"); }), "too many for one lot");
    seller.chats.clear();
    marketRequest(seller, Request::List, stallId, 0, Terrain::woodItem(1), 5, 100 * Kas1);
    check(until(3.0, [&] { return seller.heard("don't have that many"); }), "only what the seller has");
    // Lots: ten small ones, and two that together are more than a bag holds.
    for (uint32_t i = 1; i <= 10; i++) {
        marketRequest(seller, Request::List, stallId, 0, ingot, i, (100 + i) * Kas1);
        check(until(3.0, [&] { return seller.market.lots.size() == i; }), "lot " + std::to_string(i) + " goes up");
        wait(0.25);
    }
    marketRequest(seller, Request::List, stallId, 0, ingot, Market::MaxCount, 50 * Kas1);
    until(3.0, [&] { return seller.market.lots.size() == 11; });
    wait(0.25);
    marketRequest(seller, Request::List, stallId, 0, feather, 1, 50 * Kas1);
    wait(0.5);
    seller.chats.clear();
    check(seller.market.lots.size() == 11, "(feathers: the seller has none)");
    command(seller, "/give " + Crafting::kindName(feather) + " 9999");
    until(3.0, [&] { return seller.bag.items(feather) >= 9999; });
    marketRequest(seller, Request::List, stallId, 0, feather, Market::MaxCount, 60 * Kas1);
    check(until(3.0, [&] { return seller.market.lots.size() == 12; }), "lots 11 and 12 go up, big ones");
    const uint32_t bigLot = seller.market.lots[10].id, biggerLot = seller.market.lots[11].id;
    const uint32_t bagNow = seller.bag.items(ingot);
    check(bagNow == before - 55 - Market::MaxCount, "the goods left the bag: " + std::to_string(bagNow));
    wait(0.25);
    seller.chats.clear();
    marketRequest(seller, Request::List, stallId, 0, ingot, 1, 100 * Kas1);
    check(until(3.0, [&] { return seller.heard("no room"); }) && seller.market.lots.size() == 12, "a 13th lot does not fit");

    // ---- who can't ----
    check(join(kid, 20200101), "someone under 18 comes along");
    wait(1.0);
    check(kid.offer.walletAge == Net::WalletUnder18 && !kid.offer.market, "no wallet and no market for them");
    marketRequest(kid, Request::Open, stallId);
    check(until(3.0, [&] { return kid.market.stall == stallId; }), "they can look");
    kid.invoiced = false;
    marketRequest(kid, Request::Buy, stallId, seller.market.lots[0].id, 0, 0, seller.market.lots[0].price);
    check(until(3.0, [&] { return kid.invoiced; }) && kid.invoice.invoice == 0 && kid.said(Status::BuyRefused), "they can't buy");
    leave(kid);
    check(join(buyer), "the buyer comes");
    wait(1.0);
    check(buyer.offer.market, "this server has stall sales");
    marketRequest(buyer, Request::Open, stallId);
    check(until(3.0, [&] { return buyer.market.stall == stallId; }) && buyer.market.lots.size() == 12 && buyer.market.payTo == seller.account.receive, "the buyer sees the 12 lots and whom it pays");
    const std::string payTo = seller.account.receive;
    const uint32_t first = buyer.market.lots[0].id;
    const uint64_t firstPrice = buyer.market.lots[0].price;
    check(!ask(buyer, stallId, first) && buyer.saidLast(Status::BuyRefused), "no wallet linked: can't buy");
    wait(1.1);
    check(link(buyer), "the buyer links a wallet");
    wait(1.1);
    seller.invoiced = false;
    seller.statuses.clear();
    marketRequest(seller, Request::Buy, stallId, first, 0, 0, firstPrice);
    check(until(3.0, [&] { return seller.invoiced; }) && seller.invoice.invoice == 0 && seller.saidLast(Status::BuyRefused), "nobody buys from their own stall");
    wait(1.1);
    buyer.invoiced = false;
    buyer.statuses.clear();
    marketRequest(buyer, Request::Buy, stallId, first, 0, 0, firstPrice - 1);
    check(until(3.0, [&] { return buyer.invoiced; }) && buyer.invoice.invoice == 0, "the price must be the lot's");
    buyer.chats.clear();
    marketRequest(buyer, Request::TakeBack, stallId, first);
    check(until(3.0, [&] { return buyer.heard("Only "); }) && lotOf(buyer, first) != nullptr, "only the owner takes a lot back");
    const size_t lotsNow = buyer.market.lots.size();
    buyer.rejected = -1;
    seller.rejected = -1;
    seller.net.sendRemove(stallId);
    check(until(3.0, [&] { return seller.rejected >= 0; }) && seller.rejected == static_cast<int>(Building::Result::NotEmpty) && lotsNow == 12, "a stall with lots on it does not come down");

    // ---- a purchase: first refused payments, then the real one ----
    check(ask(buyer, stallId, first), "the buyer asks: an invoice");
    const uint32_t invoice1 = buyer.invoice.invoice;
    check(buyer.invoice.tier == Net::MarketTier && buyer.invoice.address == payTo && buyer.invoice.price == firstPrice, "for the lot's price, to the seller's address");
    check(until(3.0, [&] { return held(buyer, first) && held(seller, first); }), "the lot is held for them");
    seller.chats.clear();
    marketRequest(seller, Request::TakeBack, stallId, first);
    check(until(3.0, [&] { return seller.heard("is paying for that lot"); }) && lotOf(seller, first) != nullptr, "the seller can't take it back now");
    Net::ParcelClaimMessage claim;
    auto refused = [&](Net::ParcelClaimMessage bad, const std::string& what) {
        buyer.statuses.clear();
        buyer.net.sendParcelClaim(bad);
        check(until(3.0, [&] { return buyer.said(Status::ClaimRefused, invoice1); }), what);
    };
    refused(makeClaim(invoice1, payTo, firstPrice - 1, buyer.account.change, 3 * Kas1), "paying too little is refused");
    refused(makeClaim(invoice1, buyer.account.receive, firstPrice, buyer.account.change, 3 * Kas1), "paying someone else is refused");
    refused(makeClaim(invoice1, payTo, firstPrice, std::string(), 0), "no change back to the buyer: refused (nothing ties it to them)");
    refused(makeClaim(invoice1, payTo, firstPrice, seller.account.change, 3 * Kas1), "change to the seller's wallet: refused");
    Net::ParcelClaimMessage wrongId = makeClaim(invoice1, payTo, firstPrice, buyer.account.change, 3 * Kas1);
    wrongId.tx.outputs[0].amount += 1;
    refused(wrongId, "an id that does not match its outputs: refused");
    Net::ParcelClaimMessage someoneElses = makeClaim(invoice1, payTo, firstPrice, buyer.account.change, 3 * Kas1);
    someoneElses.invoice = invoice1 + 1000;
    buyer.statuses.clear();
    buyer.net.sendParcelClaim(someoneElses);
    check(until(3.0, [&] { return !buyer.statuses.empty() && buyer.statuses.back().state == Status::ClaimRefused; }), "an invoice that isn't there: refused");
    check(pay(buyer, claim, payTo, firstPrice), "the right payment is accepted");
    const uint32_t bagOfBuyer = buyer.bag.items(ingot);
    chain.pending(idOf(claim));
    check(until(Noticed, [&] { return buyer.said(Status::Seen, invoice1); }), "the server sees it in the mempool");
    check(buyer.bag.items(ingot) == bagOfBuyer && lotOf(buyer, first) != nullptr, "no goods yet");
    chain.mined(idOf(claim), outputsOf(claim, payTo, buyer.account.change));
    check(until(Noticed, [&] { return buyer.said(Status::Confirming, invoice1); }), "then in a block: confirming");
    check(buyer.bag.items(ingot) == bagOfBuyer && lotOf(buyer, first) != nullptr && held(buyer, first), "not deep enough: still no goods");
    chain.setDaa(chain.getDaa() + 150);
    wait(8.0);
    check(buyer.bag.items(ingot) == bagOfBuyer && !buyer.said(Status::Granted, invoice1), "150 of 200 DAA: still no goods");
    chain.setDaa(chain.getDaa() + 60);
    check(until(Noticed, [&] { return buyer.said(Status::Granted, invoice1); }), "200 deep: paid");
    check(until(6.0, [&] { return buyer.bag.items(ingot) == bagOfBuyer + 1; }), "and the goods are in the buyer's bag");
    check(until(3.0, [&] { return lotOf(buyer, first) == nullptr && lotOf(seller, first) == nullptr; }), "the lot is off the stall, for everyone");
    check(until(3.0, [&] { return seller.heard("Sold 1 "); }), "the seller is told");

    // ---- a seller who spends the payment at once ----
    const uint32_t second = buyer.market.lots[0].id;
    const uint64_t secondPrice = buyer.market.lots[0].price;
    const uint32_t secondCount = buyer.market.lots[0].count;
    check(ask(buyer, stallId, second), "another purchase");
    const uint32_t invoice2 = buyer.invoice.invoice;
    check(pay(buyer, claim, payTo, secondPrice), "accepted");
    chain.mined(idOf(claim), outputsOf(claim, payTo, buyer.account.change));
    check(until(Noticed, [&] { return buyer.said(Status::Confirming, invoice2); }), "in a block");
    chain.spend(idOf(claim), payTo);
    chain.setDaa(chain.getDaa() + 250);
    const uint32_t bagBefore2 = buyer.bag.items(ingot);
    check(until(Noticed + 15.0, [&] { return buyer.said(Status::Granted, invoice2); }), "the seller spends it before it is deep: the buyer's own output proves it, paid");
    check(until(6.0, [&] { return buyer.bag.items(ingot) == bagBefore2 + secondCount; }), "and the buyer has the goods all the same");

    // ---- the same payment again ----
    const uint32_t third = buyer.market.lots[0].id;
    const uint64_t thirdPrice = buyer.market.lots[0].price;
    check(ask(buyer, stallId, third), "the same transaction for another lot");
    const uint32_t invoice3 = buyer.invoice.invoice;
    Net::ParcelClaimMessage again = claim;
    again.invoice = invoice3;
    buyer.statuses.clear();
    buyer.net.sendParcelClaim(again);
    check(until(3.0, [&] { return buyer.said(Status::ClaimRefused, invoice3); }), "a payment counts once");
    (void)thirdPrice;

    // ---- nobody pays: an invoice, then a claim never sent ----
    check(until(Market::HoldSeconds + 15.0, [&] { return !held(buyer, third); }), "an invoice nobody answers lets the lot go after a minute");
    const uint32_t fourth = buyer.market.lots[0].id;
    const uint64_t fourthPrice = buyer.market.lots[0].price;
    check(ask(buyer, stallId, fourth) && pay(buyer, claim, payTo, fourthPrice), "accepted, and then not sent");
    const uint32_t invoice4 = buyer.invoice.invoice;
    wait(6.0);
    check(held(buyer, fourth), "held meanwhile");
    {
        // The node stops answering while the claim is young: what it might have paid is not given up on.
        chain.down.store(true);
        wait(75.0);
        check(held(buyer, fourth) && !buyer.said(Status::Failed, invoice4), "the chain does not answer for over a minute: nothing is given up");
        chain.down.store(false);
    }
    check(until(Noticed + 15.0, [&] { return buyer.said(Status::Failed, invoice4); }), "it answers again and has never seen it: that purchase failed");
    check(until(6.0, [&] { return !held(buyer, fourth); }), "the lot is free again");

    // ---- a payment that comes and goes ----
    const uint32_t fifth = fourth;
    check(ask(buyer, stallId, fifth) && pay(buyer, claim, payTo, fourthPrice), "another purchase");
    const uint32_t invoice5 = buyer.invoice.invoice;
    chain.mined(idOf(claim), outputsOf(claim, payTo, buyer.account.change));
    check(until(Noticed, [&] { return buyer.said(Status::Confirming, invoice5); }), "in a block");
    chain.forget(idOf(claim));
    chain.setDaa(chain.getDaa() + 250);
    const uint32_t bagBefore5 = buyer.bag.items(ingot);
    wait(25.0);
    check(!buyer.said(Status::Granted, invoice5) && buyer.bag.items(ingot) == bagBefore5, "it leaves the chain (both outputs gone): no goods");
    check(held(buyer, fifth), "the lot stays held in case it comes back");
    chain.mined(idOf(claim), outputsOf(claim, payTo, buyer.account.change));
    chain.setDaa(chain.getDaa() + 250);
    check(until(Noticed + 15.0, [&] { return buyer.said(Status::Granted, invoice5); }), "it comes back and gets deep: paid");

    // ---- more than the bag holds ----
    check(ask(buyer, stallId, bigLot), "a big lot, 9999");
    const uint32_t invoice6 = buyer.invoice.invoice;
    check(pay(buyer, claim, payTo, 50 * Kas1), "paid");
    chain.mined(idOf(claim), outputsOf(claim, payTo, buyer.account.change));
    chain.setDaa(chain.getDaa() + 250);
    check(until(Noticed + 15.0, [&] { return buyer.said(Status::Granted, invoice6); }), "deep enough");
    const uint32_t bigBefore = buyer.bag.items(ingot);
    check(until(6.0, [&] { return buyer.bag.items(ingot) >= 9999; }), "it fits: in the bag (" + std::to_string(bigBefore) + ")");
    check(ask(buyer, stallId, biggerLot), "another big lot, more than is left of the bag");
    const uint32_t invoice7 = buyer.invoice.invoice;
    check(pay(buyer, claim, payTo, 60 * Kas1), "paid");
    chain.mined(idOf(claim), outputsOf(claim, payTo, buyer.account.change));
    chain.setDaa(chain.getDaa() + 250);
    check(until(Noticed + 15.0, [&] { return buyer.said(Status::Granted, invoice7); }), "deep enough");
    const Terrain::ItemKind clay = feather;
    buyer.chats.clear();
    check(until(6.0, [&] { return buyer.heard("Make room"); }) && buyer.bag.items(clay) > 0 && buyer.bag.items(clay) < 9999, "what fits comes in (" + std::to_string(buyer.bag.items(clay)) + "), told to make room");
    buyer.net.sendDestroy(ingot, 9000);
    check(until(10.0, [&] { return buyer.bag.items(clay) == 9999; }), "room made: the rest comes in by itself, none lost");

    // ---- taking back ----
    const uint32_t backLot = seller.market.lots.back().id;
    const uint32_t backCount = seller.market.lots.back().count;
    const uint32_t sellerHad = seller.bag.items(ingot);
    wait(0.3);
    marketRequest(seller, Request::TakeBack, stallId, backLot);
    check(until(3.0, [&] { return lotOf(seller, backLot) == nullptr && seller.bag.items(ingot) == sellerHad + backCount; }), "the owner takes a lot back, into the bag");

    // ---- across a restart: a free lot, and a payment 50 DAA deep ----
    const uint32_t keptLot = seller.market.lots[0].id;
    const uint32_t soldLot = seller.market.lots[1].id;
    const uint64_t soldPrice = seller.market.lots[1].price;
    const uint32_t soldCount = seller.market.lots[1].count;
    check(ask(buyer, stallId, soldLot), "a last purchase, the server will restart in the middle of it");
    const uint32_t invoice8 = buyer.invoice.invoice;
    check(pay(buyer, claim, payTo, soldPrice), "accepted");
    chain.mined(idOf(claim), outputsOf(claim, payTo, buyer.account.change));
    check(until(Noticed, [&] { return buyer.said(Status::Confirming, invoice8); }), "in a block");
    {
        std::ofstream out(stateFile);
        out << stallId << " " << soldLot << " " << keptLot << " " << invoice8 << " " << soldCount << " " << idOf(claim) << " " << payTo << " " << claim.tx.outputs[0].amount << " "
            << buyer.account.change << " " << claim.tx.outputs[1].amount << " " << chain.getDaa() << "\n";
    }
    check(until(35.0, [&] { return false; }) == false, "(a world save goes by)");
    leave(buyer);
    leave(seller);
    std::printf("%s (now restart the server and run with --resume)\n", failures == 0 ? "all good" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
