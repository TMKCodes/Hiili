#include "application.hpp"
#include "Audio/audio.hpp"
#include "Game/appearance.hpp"
#include "Wallet/hash.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

// Land parcels on the client: what the server sells (ParcelOffer), buying one with our own wallet, the walls around the
// parcels, and saying no to what the server would refuse inside someone else's parcel (Game/parcels.hpp,
// Server/parcelledger.hpp).
namespace Tomulo {
namespace {

std::string clipLine(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r') c = ' ';
    }
    if (text.size() > 70) text.resize(70);
    return text;
}

// Walls are built for the parcels this close to us (they fade out in the fog well before).
constexpr float WallRange = 260.0f;
// How long the server may take to answer an invoice or a claim.
constexpr double AnswerSeconds = 20.0;

} // namespace

void Application::noteParcel(const std::string& text, bool error, bool toast) {
    parcelStatus = clipLine(text);
    parcelStatusError = error;
    if (toast && !text.empty()) showMessage(text, error ? 4.0 : 3.5);
}

bool Application::parcelRefuses(const glm::dvec3& point, float reach) {
    if (parcelMap.empty() || net == nullptr) {
        return false;
    }
    auto self = net->getEntities().find(net->getPlayerId());
    const std::string me = self != net->getEntities().end() ? self->second.name : config.playerName;
    const Tomulo::Parcels::Parcel* parcel = reach > 0.0f ? parcelMap.foreignTouching(me, point.x, point.z, reach) : parcelMap.foreignAt(me, point.x, point.z);
    if (parcel == nullptr) {
        return false;
    }
    showMessage("This is " + parcel->owner + "'s parcel");
    Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.3f);
    return true;
}

bool Application::parcelPeace(uint32_t target) {
    if (parcelMap.empty() || net == nullptr) {
        return false;
    }
    if (const Tomulo::GameObject* self = ownPlayerObject()) {
        if (parcelMap.safe(self->transform.position.x, self->transform.position.z)) return true;
    }
    Tomulo::Transform other;
    return net->sample(target, other) && parcelMap.safe(other.position.x, other.position.z);
}

void Application::handleParcelEvent(const Tomulo::NetClient::WorldEvent& event) {
    using Status = Net::ParcelStatusMessage;
    switch (event.type) {
        case Tomulo::NetClient::WorldEvent::Type::ParcelOffer: {
            // The same challenge again: only the prices changed (a link on its way stays good).
            const bool samePrices = parcelOfferKnown && event.parcelOffer.challenge == parcelOffer.challenge;
            parcelOffer = event.parcelOffer;
            parcelOfferKnown = true;
            parcelLinked = parcelOffer.linked;
            if (!samePrices) parcelLinkWaiting = false;
            break;
        }
        case Tomulo::NetClient::WorldEvent::Type::ParcelOwned:
            ownedParcels = event.parcelOwned.parcels;
            break;
        case Tomulo::NetClient::WorldEvent::Type::Parcels: {
            if (event.parcels.full) {
                parcelMap.set(event.parcels.parcels);
            } else {
                for (const Tomulo::Parcels::Parcel& parcel : event.parcels.parcels) parcelMap.put(parcel);
            }
            auto self = net->getEntities().find(net->getPlayerId());
            terrain.setEditableParcels(parcelMap.idsOf(self != net->getEntities().end() ? self->second.name : config.playerName));
            parcelWallsDirty = true;
            break;
        }
        case Tomulo::NetClient::WorldEvent::Type::ParcelInvoice: {
            const Net::ParcelInvoiceMessage& invoice = event.parcelInvoice;
            if (parcelStep != ParcelStep::Invoice) {
                break;
            }
            if (invoice.invoice == 0) {
                // Why follows in a ParcelStatus.
                parcelStep = ParcelStep::Idle;
                break;
            }
            // Only what was agreed on page 8: this size, at most this price, to the address shown there. On a market stall: that
            // lot's price, to the seller's address it showed.
            const std::string& agreedAddress = parcelChoice == static_cast<int>(Net::MarketTier) ? stallAgreedAddress : parcelOffer.address;
            if (static_cast<int>(invoice.tier) == parcelChoice && invoice.address == agreedAddress && invoice.price > parcelAgreedPrice) {
                parcelStep = ParcelStep::Idle;
                noteParcel("the KAS price moved: it costs " + Tomulo::Parcels::formatKas(invoice.price) + " KAS now. Nothing was paid, look again", true, true);
                break;
            }
            if (static_cast<int>(invoice.tier) != parcelChoice || invoice.price > parcelAgreedPrice || invoice.address != agreedAddress) {
                parcelStep = ParcelStep::Idle;
                noteParcel("the server asked for something else. Nothing was paid", true, true);
                break;
            }
            std::string txid;
            Net::ParcelClaimMessage claim;
            // invoice id as unique sompi: same coins + same price would otherwise rebuild the same transaction id, and a
            // failed broadcast would stick the server on "claimed already" for every retry.
            const uint64_t unique = invoice.invoice == 0 ? 1ull : static_cast<uint64_t>(invoice.invoice);
            const std::string error = kasWallet.prepareParcelPayment(invoice.address, invoice.price, std::max<uint64_t>(parcelOffer.bindingChange, 1),
                                                                    unique, txid, claim.tx);
            if (!error.empty()) {
                parcelStep = ParcelStep::Idle;
                noteParcel("can't pay: " + error, true, true);
                break;
            }
            std::vector<uint8_t> id;
            if (!Tomulo::Kas::hexDecode(txid, id) || id.size() != 32) {
                kasWallet.discardPrepared();
                parcelStep = ParcelStep::Idle;
                noteParcel("could not build the payment", true, true);
                break;
            }
            std::memcpy(claim.txid.data(), id.data(), 32);
            claim.invoice = invoice.invoice;
            parcelInvoiceId = invoice.invoice;
            net->sendParcelClaim(claim);
            parcelStep = ParcelStep::Claim;
            parcelStepSince = glfwGetTime();
            noteParcel("the server checks the payment (nothing is paid yet)", false, false);
            break;
        }
        case Tomulo::NetClient::WorldEvent::Type::ParcelStatus: {
            const Status& status = event.parcelStatus;
            const bool ours = status.invoice != 0 && status.invoice == parcelInvoiceId;
            switch (status.state) {
                case Status::Linked:
                    parcelLinked = status.text;
                    parcelLinkWaiting = false;
                    if (menuPage >= 7) noteParcel("wallet linked", false, false);
                    break;
                case Status::LinkFailed:
                    parcelLinkWaiting = false;
                    noteParcel("could not link the wallet: " + status.text, true, menuPage >= 7);
                    break;
                case Status::BuyRefused:
                    if (parcelStep == ParcelStep::Invoice) parcelStep = ParcelStep::Idle;
                    noteParcel(status.text, true, true);
                    break;
                case Status::ClaimRefused:
                    if (ours && parcelStep == ParcelStep::Claim) {
                        kasWallet.discardPrepared();
                        parcelStep = ParcelStep::Idle;
                    }
                    noteParcel("refused, nothing was paid: " + status.text, true, true);
                    break;
                case Status::Waiting:
                    if (ours && parcelStep == ParcelStep::Claim && status.text == "accepted") {
                        // The server knows this payment is ours: only now does it go out.
                        const std::string error = kasWallet.submitPrepared();
                        if (!error.empty()) {
                            kasWallet.discardPrepared();
                            parcelStep = ParcelStep::Idle;
                            noteParcel("the payment was not sent: " + error, true, true);
                        } else {
                            parcelStep = ParcelStep::Sending;
                            parcelStepSince = glfwGetTime();
                            noteParcel("sending the payment", false, false);
                        }
                    } else {
                        noteParcel("waiting for the payment to reach the chain", false, false);
                    }
                    break;
                case Status::Seen:
                    noteParcel("the payment is in the mempool", false, false);
                    break;
                case Status::Confirming:
                    noteParcel("confirming: " + std::to_string(std::min(status.confirmations, status.needed)) + " / " + std::to_string(status.needed) + " DAA", false, false);
                    break;
                case Status::Granted:
                    if (ours) parcelStep = ParcelStep::Idle;
                    // A coin pack ("<n> coins are yours") or a lot ("... from <seller>'s stall"): the server puts them in the bag (it
                    // says so when they are in).
                    noteParcel("Bought: " + status.text + (status.text.find(" coins are yours") != std::string::npos || status.text.find("'s stall") != std::string::npos
                                                               ? std::string(". They go into your bag")
                                                               : std::string(". Activate it where you stand")),
                               false, true);
                    Tomulo::Audio::playUi(Tomulo::Sfx::Place, 0.9f);
                    break;
                case Status::Failed:
                    if (ours) parcelStep = ParcelStep::Idle;
                    noteParcel("the purchase failed: " + status.text, true, true);
                    break;
                case Status::Activated:
                    noteParcel("Parcel activated: only you dig and build here, no fighting", false, true);
                    Tomulo::Audio::playUi(Tomulo::Sfx::Place, 0.9f);
                    break;
                case Status::ActivateRefused:
                    noteParcel("can't put the parcel here: " + status.text, true, true);
                    break;
                case Status::Extended:
                    noteParcel("Parcel extended: " + status.text, false, true);
                    Tomulo::Audio::playUi(Tomulo::Sfx::Place, 0.9f);
                    break;
                case Status::ExtendRefused:
                    noteParcel(status.text, true, true);
                    // The whole reason (with what to do instead) also goes to the log.
                    std::cout << "Parcel: " << status.text << std::endl;
                    break;
                default:
                    break;
            }
            break;
        }
        default:
            break;
    }
}

void Application::parcelWalletEvent(KasWallet::Event event) {
    if (parcelStep != ParcelStep::Sending) {
        return;
    }
    if (event == KasWallet::Sent) {
        parcelStep = ParcelStep::Watching;
        noteParcel("payment sent. Waiting for the chain (" + std::to_string(parcelOffer.confirmations) + " DAA)", false, true);
    } else if (event == KasWallet::Failed) {
        parcelStep = ParcelStep::Idle;
        // Claim stays on the server until claim-pending-minutes; a new buy drops that unsighted claim. Show the raw reason.
        const std::string why = kasWallet.status();
        std::cout << "Parcel: payment submit failed: " << why << std::endl;
        noteParcel("the payment may not have gone out: " + why + " (try again; nothing was paid)", true, true);
    }
}

void Application::buyParcel(int tier) {
    // Tiers from Net::CoinTierBase are the offer's coin packs (sold even when parcels are not).
    const bool coinPack = tier >= static_cast<int>(Net::CoinTierBase);
    if (!parcelOfferKnown || (!coinPack && !parcelOffer.enabled)) {
        noteParcel(parcelOffer.reason.empty() ? "parcels are not sold here" : parcelOffer.reason, true, true);
        return;
    }
    const size_t pack = coinPack ? static_cast<size_t>(tier - static_cast<int>(Net::CoinTierBase)) : 0;
    if (coinPack ? pack >= parcelOffer.coinPacks.size() : (tier < 0 || tier >= static_cast<int>(parcelOffer.tiers.size()))) {
        return;
    }
    if (!kasWallet.unlocked()) {
        noteParcel("unlock the wallet first", true, true);
        return;
    }
    if (parcelLinked.empty() || parcelLinked != kasWallet.address()) {
        noteParcel("the wallet is not linked yet, try again in a moment", true, true);
        return;
    }
    if (parcelStep != ParcelStep::Idle && parcelStep != ParcelStep::Watching) {
        noteParcel("a purchase is under way", true, true);
        return;
    }
    if (kasWallet.busy()) {
        noteParcel("the wallet is still working", true, true);
        return;
    }
    const uint64_t price = coinPack ? parcelOffer.coinPacks[pack].price : parcelOffer.tiers[static_cast<size_t>(tier)].price;
    if (kasWallet.balanceKnown() && kasWallet.balanceSompi() < price + parcelOffer.bindingChange) {
        noteParcel("not enough KAS: " + Tomulo::Parcels::formatKas(price) + " KAS and a little for the fee", true, true);
        return;
    }
    parcelChoice = tier;
    parcelAgreedPrice = price;
    parcelStep = ParcelStep::Invoice;
    parcelStepSince = glfwGetTime();
    net->sendParcelBuy(static_cast<uint8_t>(tier));
    noteParcel("asking the server", false, false);
}

void Application::activateParcel(uint32_t id) {
    const Tomulo::GameObject* self = ownPlayerObject();
    if (self == nullptr || net == nullptr) {
        return;
    }
    const auto owned = std::find_if(ownedParcels.begin(), ownedParcels.end(), [&](const Net::OwnedParcel& parcel) { return parcel.id == id; });
    if (owned == ownedParcels.end() || owned->active) {
        return;
    }
    // The server decides; this only says at once why not (the spawn area is the server's setting, so it is not checked here).
    auto me = net->getEntities().find(net->getPlayerId());
    const std::string name = me != net->getEntities().end() ? me->second.name : config.playerName;
    const Tomulo::Parcels::Parcel* neighbour = nullptr;
    const Tomulo::Parcels::Placement placement =
        Tomulo::Parcels::checkPlacement(parcelMap, self->transform.position.x, self->transform.position.z, owned->radius, 0.0f, name, &neighbour);
    if (placement != Tomulo::Parcels::Placement::Ok) {
        noteParcel(neighbour != nullptr ? "can't put the parcel here: too close to " + neighbour->owner + "'s parcel"
                                        : std::string("can't put the parcel here: ") + Tomulo::Parcels::placementText(placement),
                   true, true);
        return;
    }
    net->sendParcelActivate(id);
    noteParcel("asking the server", false, false);
}

const Tomulo::Parcels::Parcel* Application::parcelToExtend() {
    const Tomulo::GameObject* self = ownPlayerObject();
    if (self == nullptr || net == nullptr) {
        return nullptr;
    }
    auto me = net->getEntities().find(net->getPlayerId());
    const std::string name = me != net->getEntities().end() ? me->second.name : config.playerName;
    return Tomulo::Parcels::extendTarget(parcelMap, name, self->transform.position.x, self->transform.position.z);
}

void Application::extendParcel(uint32_t id) {
    const auto owned = std::find_if(ownedParcels.begin(), ownedParcels.end(), [&](const Net::OwnedParcel& parcel) { return parcel.id == id; });
    if (owned == ownedParcels.end() || owned->active || net == nullptr) {
        return;
    }
    const Tomulo::Parcels::Parcel* target = parcelToExtend();
    if (target == nullptr) {
        noteParcel("stand in your parcel (or next to it) to extend it", true, true);
        return;
    }
    // The server decides; this says at once why not (others' buildings and the spawn area are the server's to check).
    const float radius = Tomulo::Parcels::grownRadius(target->radius, owned->radius);
    const Tomulo::Parcels::Parcel* neighbour = nullptr;
    if (radius > Tomulo::Parcels::MaxGrownRadius ||
        Tomulo::Parcels::checkGrowth(parcelMap, *target, radius, 0.0f, &neighbour) != Tomulo::Parcels::Placement::Ok) {
        noteParcel(neighbour != nullptr ? "can't grow: " + neighbour->owner + "'s parcel is in the way. Activate it beside yours"
                                        : "can't grow there. Activate it beside yours instead",
                   true, true);
        return;
    }
    net->sendParcelActivate(id, target->id);
    noteParcel("asking the server", false, false);
}

void Application::parcelTick() {
    if (net == nullptr) {
        return;
    }
    const double now = glfwGetTime();
    auto self = net->getEntities().find(net->getPlayerId());
    const std::string me = self != net->getEntities().end() ? self->second.name : config.playerName;
    // Link the wallet when the parcels or a stall are looked at (not before: the server learns our addresses).
    const bool wanted = (menuOpen && (menuPage == 7 || menuPage == 8 || menuPage == 12)) || parcelStep != ParcelStep::Idle || stallOpen;
    if (kasWallet.unlocked() && kasWallet.address() != parcelLinkAddress) {
        // Another wallet (or the first unlock): three more tries.
        parcelLinkAddress = kasWallet.address();
        parcelLinkTries = 0;
    }
    if (wanted && parcelOfferKnown && (parcelOffer.enabled || !parcelOffer.coinPacks.empty() || parcelOffer.market) && kasWallet.unlocked() && !parcelLinkWaiting && parcelLinkTries < 3
        && parcelLinked != kasWallet.address()) {
        Net::WalletLinkMessage link;
        const std::string error = kasWallet.signLink(parcelOffer.challenge.data(), me, link.receive, link.change, link.receiveSignature.data(),
                                                     link.changeSignature.data());
        parcelLinkTries++;
        if (error.empty()) {
            net->sendWalletLink(link);
            parcelLinkWaiting = true;
        } else {
            noteParcel("could not link the wallet: " + error, true, false);
        }
    }
    // No answer to an invoice or a claim: nothing was paid, start again.
    if ((parcelStep == ParcelStep::Invoice || parcelStep == ParcelStep::Claim) && now - parcelStepSince > AnswerSeconds) {
        kasWallet.discardPrepared();
        parcelStep = ParcelStep::Idle;
        noteParcel("the server did not answer. Nothing was paid", true, true);
    }
    if (const Tomulo::GameObject* body = ownPlayerObject()) {
        // By area: walking from one of an owner's joined parcels into the next is not entering anything.
        const Tomulo::Parcels::Parcel* inside = parcelMap.at(body->transform.position.x, body->transform.position.z);
        const uint32_t id = inside != nullptr ? parcelMap.group(inside->id) : 0;
        if (id != parcelInside) {
            if (inside != nullptr) {
                showMessage(inside->owner == me ? "Entering your parcel" : "Entering " + inside->owner + "'s parcel", 2.5);
            } else if (const Tomulo::Parcels::Parcel* left = parcelMap.find(parcelInside)) {
                showMessage(left->owner == me ? "Leaving your parcel" : "Leaving " + left->owner + "'s parcel", 2.0);
            }
            parcelInside = id;
        }
    }
    static double nextWallCheck = 0.0;
    if (parcelMap.revision() != parcelWallRevision || (parcelWallsDirty && now >= nextWallCheck)) {
        nextWallCheck = now + 2.0;
        rebuildParcelWalls();
    } else if (!parcelGroundChanged.empty() && now >= nextWallCheck) {
        nextWallCheck = now + 2.0;
        refreshParcelWalls();
    } else if (now >= nextWallCheck) {
        // Walls come and go as we travel.
        nextWallCheck = now + 2.0;
        const glm::dvec3 at = camera->getPosition();
        size_t near = 0;
        for (const Tomulo::Parcels::Parcel& parcel : parcelMap.all()) {
            if (std::hypot(parcel.x - at.x, parcel.z - at.z) < WallRange + parcel.radius) near++;
        }
        if (near != parcelWallsNear) rebuildParcelWalls();
    }
}

void Application::noteParcelGround(double lowX, double lowZ, double highX, double highZ) {
    // (Many edits in one place are one box: an edit is often next to the last.)
    if (!parcelGroundChanged.empty()) {
        glm::dvec4& last = parcelGroundChanged.back();
        if (lowX >= last.x - 2.0 && lowZ >= last.y - 2.0 && highX <= last.z + 2.0 && highZ <= last.w + 2.0) {
            last = glm::dvec4(std::min(last.x, lowX), std::min(last.y, lowZ), std::max(last.z, highX), std::max(last.w, highZ));
            return;
        }
    }
    // (So many that looking through them costs more than the walls: all of them again.)
    if (parcelGroundChanged.size() >= 256) {
        parcelWallsDirty = true;
        parcelGroundChanged.clear();
        return;
    }
    parcelGroundChanged.push_back(glm::dvec4(lowX, lowZ, highX, highZ));
}

void Application::refreshParcelWalls() {
    // A post's ground is the drawn ground, which takes in the columns a meter around it.
    constexpr double Margin = 1.5;
    for (size_t i = 0; i < parcelWalls.size();) {
        const Tomulo::Parcels::Parcel* parcel = parcelMap.find(parcelWalls[i].parcel);
        bool touched = false;
        if (parcel != nullptr) {
            for (const glm::dvec4& box : parcelGroundChanged) {
                // The ring passes through the box when the box's nearest point is inside it and its farthest outside.
                const double nearX = std::clamp<double>(parcel->x, box.x, box.z) - parcel->x;
                const double nearZ = std::clamp<double>(parcel->z, box.y, box.w) - parcel->z;
                const double farX = std::max(std::fabs(box.x - parcel->x), std::fabs(box.z - parcel->x));
                const double farZ = std::max(std::fabs(box.y - parcel->z), std::fabs(box.w - parcel->z));
                if (std::hypot(nearX, nearZ) <= parcel->radius + Margin && std::hypot(farX, farZ) >= parcel->radius - Margin) {
                    touched = true;
                    break;
                }
            }
        }
        if (!touched) {
            i++;
            continue;
        }
        dropParcelWall(parcelWalls[i]);
        ParcelWall wall;
        if (makeParcelWall(*parcel, wall)) {
            parcelWalls[i] = wall;
            i++;
        } else {
            parcelWalls.erase(parcelWalls.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    parcelGroundChanged.clear();
}

void Application::dropParcelWall(const ParcelWall& wall) {
    scene->removeObject(wall.objectId);
    if (wall.model != nullptr) renderer->getAssets()->retireModel(wall.model);
}

void Application::rebuildParcelWalls() {
    parcelWallRevision = parcelMap.revision();
    parcelWallsDirty = false;
    parcelGroundChanged.clear();
    for (const ParcelWall& wall : parcelWalls) {
        dropParcelWall(wall);
    }
    parcelWalls.clear();
    parcelWallsNear = 0;
    const glm::dvec3 at = camera->getPosition();
    for (const Tomulo::Parcels::Parcel& parcel : parcelMap.all()) {
        if (std::hypot(parcel.x - at.x, parcel.z - at.z) >= WallRange + parcel.radius) {
            continue;
        }
        parcelWallsNear++;
        ParcelWall wall;
        if (makeParcelWall(parcel, wall)) {
            parcelWalls.push_back(wall);
        }
    }
}

bool Application::makeParcelWall(const Tomulo::Parcels::Parcel& parcel, ParcelWall& wall) {
    // Only the outside of the owner's land: the parts of this circle that his other (overlapping) parcels cover get no wall.
    const std::vector<std::pair<float, float>> arcs = parcelMap.outerArcs(parcel);
    if (arcs.empty()) {
        return false;
    }
    // Strips of quads about a meter wide along each arc, from a meter under the ground (or the water) to WallHeight over
    // it. The u coordinate marks it for the shader, v is how far up (0 at the ground, so under it the wall is as strong as
    // there).
    const glm::vec3 color = Tomulo::Appearance::shirtColor(parcel.shirt);
    std::vector<Tomulo::Vertex> vertices;
    std::vector<uint32_t> indices;
    const float under = 1.0f;
    const float lake = terrain.lakeLevel();
    int counter = 0;
    for (const std::pair<float, float>& arc : arcs) {
    const int segments = std::clamp(static_cast<int>(std::ceil((arc.second - arc.first) * parcel.radius / 1.0f)), 1, 4000);
    const uint32_t first = static_cast<uint32_t>(vertices.size());
    for (int i = 0; i <= segments; i++) {
        const float angle = arc.first + (arc.second - arc.first) * static_cast<float>(i) / static_cast<float>(segments);
        const float x = parcel.radius * std::cos(angle);
        const float z = parcel.radius * std::sin(angle);
        const float wx = parcel.x + x;
        const float wz = parcel.z + z;
        float ground = terrain.drawnGround(wx, wz);
        const int column = static_cast<int>(std::floor((wx - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
        const int row = static_cast<int>(std::floor((wz - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
        if (terrain.isLakeColumn(column, row)) ground = std::max(ground, lake);
        ground = std::max(ground, terrain.columnSurface(column, row));
        const float u = 9000.0f + static_cast<float>(counter++ % 4096);
        const float bottomV = -under / Tomulo::Parcels::WallHeight;
        vertices.push_back({{x, ground - under, z}, color, {u, bottomV}, glm::vec3(0.0f)});
        vertices.push_back({{x, ground + Tomulo::Parcels::WallHeight, z}, color, {u, 1.0f}, glm::vec3(0.0f)});
    }
    for (int i = 0; i < segments; i++) {
        const uint32_t a = first + static_cast<uint32_t>(i * 2);
        for (uint32_t index : {a, a + 2, a + 1, a + 1, a + 2, a + 3}) indices.push_back(index);
    }
    }
    wall.parcel = parcel.id;
    wall.model = renderer->getAssets()->createDynamicModel(vertices, indices);
    Tomulo::Material* material = renderer->getAssets()->loadMaterial("textures/player_base.png");
    Tomulo::GameObject& object = scene->addObject("parcelwall:" + std::to_string(parcel.id), wall.model, material,
                                                  Tomulo::Transform(glm::vec3(parcel.x, 0.0f, parcel.z), glm::vec3(0.0f), glm::vec3(1.0f)));
    object.materialName = "textures/player_base.png";
    object.solid = false;
    object.transparent = true;
    object.veil = true;
    object.snap();
    wall.objectId = object.id;
    return true;
}

} // namespace Tomulo
