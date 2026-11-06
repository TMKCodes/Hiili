#include "application.hpp"
#include "Audio/audio.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

// Market stalls on the client (Game/market.hpp): the panel of a stall, putting lots up and taking them back, and buying one with
// our own wallet. Buying goes the way of a parcel from there on (handleParcelEvent): the server's invoice, the claim, then the
// payment goes out of the wallet straight to the seller. What is shown and sent here is checked again by the server.
namespace Tomulo {
namespace {

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

std::string lotName(const Tomulo::Market::Lot& lot) { return std::to_string(lot.count) + " " + upper(Tomulo::Crafting::kindName(lot.kind)); }

std::string priceText(uint64_t sompi, uint64_t usdPicoPerHtn) {
    const std::string usd = Tomulo::Parcels::usdText(sompi, usdPicoPerHtn);
    return Tomulo::Parcels::formatHtn(sompi) + " HTN" + (usd.empty() ? std::string() : " (" + usd + ")");
}

void denied() { Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.3f); }

} // namespace

void Application::openStall(uint32_t id) {
    if (net == nullptr) {
        return;
    }
    stallOpen = true;
    noticeOpen = true;
    noticeBoardId = id;
    noticeSelected = 0;
    stallComposing = false;
    stallConfirming = false;
    stallLots.clear();
    stallOwner.clear();
    stallPayTo.clear();
    inventoryOpen = craftOpen = false;
    Net::MarketRequestMessage request;
    request.action = Net::MarketRequestMessage::Open;
    request.stall = id;
    net->sendMarket(request);
    // A purchase needs to know the wallet's coins.
    if (htnWallet.unlocked() && !htnWallet.busy()) {
        htnWallet.startRefresh();
    }
    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
}

void Application::buyLot(const Tomulo::Market::Lot& lot) {
    if (parcelOffer.walletAge != Net::WalletAllowed) {
        noteParcel(parcelOffer.reason, true, true);
        return;
    }
    if (!parcelOfferKnown || !parcelOffer.market) {
        noteParcel("lots can't be bought on this server", true, true);
        return;
    }
    if (!htnWallet.unlocked()) {
        noteParcel("unlock the wallet first (Esc, WALLET)", true, true);
        return;
    }
    if (parcelLinked.empty() || parcelLinked != htnWallet.address()) {
        noteParcel("the wallet is not linked yet, try again in a moment", true, true);
        return;
    }
    // Not even while the last payment is on its way: the wallet might spend its change, the output that proves this purchase
    // if the seller spends theirs (Server/parcelledger.hpp).
    if (parcelStep != ParcelStep::Idle) {
        noteParcel("a purchase is under way", true, true);
        return;
    }
    if (htnWallet.busy()) {
        noteParcel("the wallet is still working", true, true);
        return;
    }
    if (htnWallet.balanceKnown() && htnWallet.balanceSompi() < lot.price + parcelOffer.bindingChange) {
        noteParcel("not enough HTN: " + Tomulo::Parcels::formatHtn(lot.price) + " HTN and a little for the fee", true, true);
        return;
    }
    parcelChoice = static_cast<int>(Net::MarketTier);
    parcelAgreedPrice = lot.price;
    stallAgreedAddress = stallPayTo;
    parcelStep = ParcelStep::Invoice;
    parcelStepSince = glfwGetTime();
    Net::MarketRequestMessage request;
    request.action = Net::MarketRequestMessage::Buy;
    request.stall = noticeBoardId;
    request.lot = lot.id;
    request.price = lot.price;
    net->sendMarket(request);
    noteParcel("asking the server", false, false);
}

void Application::handleStallTyping() {
    const bool enter = cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER);
    const bool escape = cameraController->keyPressed(GLFW_KEY_ESCAPE);
    if (cameraController->keyPressed(GLFW_KEY_BACKSPACE) && !noticeText.empty()) {
        noticeText.pop_back();
    }
    for (char c : cameraController->takeTypedText()) {
        if (((c >= '0' && c <= '9') || c == '.') && noticeText.size() < 20) {
            noticeText += c;
        }
    }
    // Everything else pressed while typing must do nothing in the game afterwards.
    for (int key = GLFW_KEY_SPACE; key <= GLFW_KEY_LAST; key++) {
        cameraController->keyPressed(key);
    }
    if (enter) {
        uint64_t sompi = 0;
        if (Tomulo::Market::parsePrice(noticeText, sompi)) {
            stallPrice = sompi;
        } else {
            showMessage("A price is 1 to 10,000,000,000 HTN, like 1500 or 12.5");
            denied();
        }
    }
    if (enter || escape) {
        noticeTyping = false;
        noticeText.clear();
    }
}

void Application::handleStallKeys() {
    // Walked off: the stall closes.
    const Tomulo::Building::PlacedObject* stall = placed.find(noticeBoardId);
    const Tomulo::GameObject* self = ownPlayerObject();
    if (stall == nullptr || self == nullptr || glm::distance(self->transform.position, stall->position) > Tomulo::Market::Reach + 1.5f) {
        closeBoard();
        return;
    }
    if (noticeTyping) {
        handleStallTyping();
        return;
    }
    const bool shift = cameraController->keyDown(GLFW_KEY_LEFT_SHIFT) || cameraController->keyDown(GLFW_KEY_RIGHT_SHIFT);
    const bool enter = cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER);
    const bool escape = cameraController->keyPressed(GLFW_KEY_ESCAPE);
    const bool back = cameraController->keyPressed(GLFW_KEY_BACKSPACE) || escape;
    const bool mine = stallOwner == config.playerName;
    Net::MarketRequestMessage request;
    request.stall = noticeBoardId;
    if (stallComposing) {
        const Tomulo::Terrain::ItemKind kind = noticePayKind();
        const uint32_t have = kind != 0 ? carried().items(kind) : 0;
        const int by = shift ? 10 : 1;
        if (cameraController->keyPressed(GLFW_KEY_UP)) stallCount = static_cast<uint32_t>(std::clamp<int64_t>(static_cast<int64_t>(stallCount) + by, 1, Tomulo::Market::MaxCount));
        if (cameraController->keyPressed(GLFW_KEY_DOWN)) stallCount = static_cast<uint32_t>(std::clamp<int64_t>(static_cast<int64_t>(stallCount) - by, 1, Tomulo::Market::MaxCount));
        if (cameraController->pressed(Keys::SetPrice)) {
            noticeTyping = true;
            noticeText.clear();
            cameraController->takeTypedText();
            return;
        }
        if (back) {
            stallComposing = false;
            return;
        }
        if (enter) {
            std::string why;
            if (kind == 0) {
                why = "Pick the stack to sell on the hotbar (" + hotbarKeys(false) + ", or the mouse wheel)";
            } else if (have < stallCount) {
                why = "You have only " + std::to_string(have) + " " + Tomulo::Crafting::kindName(kind);
            } else if (stallPrice < Tomulo::Market::MinPrice) {
                why = "Set a price first: P";
            }
            if (!why.empty()) {
                showMessage(why);
                denied();
                return;
            }
            request.action = Net::MarketRequestMessage::List;
            request.kind = kind;
            request.count = stallCount;
            request.price = stallPrice;
            net->sendMarket(request);
            stallComposing = false;
            Tomulo::Audio::playUi(Tomulo::Sfx::Place, 0.5f, 1.2f);
        }
        return;
    }
    if (stallConfirming) {
        const auto lot = stallLots.begin() + std::clamp<std::ptrdiff_t>(noticeSelected, 0, static_cast<std::ptrdiff_t>(stallLots.size()) - 1);
        if (back || stallLots.empty() || lot->held != 0) {
            stallConfirming = false;
            return;
        }
        if (enter) {
            stallConfirming = false;
            buyLot(*lot);
            Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.5f);
        }
        return;
    }
    if (escape) {
        closeBoard();
        return;
    }
    const int count = static_cast<int>(stallLots.size());
    if (count > 0) {
        if (cameraController->keyPressed(GLFW_KEY_DOWN)) noticeSelected = (noticeSelected + 1) % count;
        if (cameraController->keyPressed(GLFW_KEY_UP)) noticeSelected = (noticeSelected + count - 1) % count;
    }
    if (mine && cameraController->pressed(Keys::NewNotice)) {
        if (stallLots.size() >= Tomulo::Market::Slots) {
            showMessage("The stall has no room for another lot");
            denied();
        } else {
            stallComposing = true;
            stallCount = 1;
        }
        return;
    }
    if (enter && count > 0) {
        const Tomulo::Market::Lot& lot = stallLots[static_cast<size_t>(std::clamp(noticeSelected, 0, count - 1))];
        if (lot.held != 0) {
            showMessage("Someone is paying for that lot right now");
            denied();
        } else if (mine) {
            request.action = Net::MarketRequestMessage::TakeBack;
            request.lot = lot.id;
            net->sendMarket(request);
            Tomulo::Audio::playUi(Tomulo::Sfx::Remove, 0.4f);
        } else if (stallPayTo.empty()) {
            showMessage(stallOwner + " has no wallet linked: nothing can be paid to them");
            denied();
        } else {
            stallConfirming = true;
        }
    }
}

void Application::stallPanel(std::vector<std::string>& lines, size_t rows) const {
    const bool mine = stallOwner == config.playerName;
    const uint64_t usd = parcelOffer.usdPicoPerHtn;
    std::string title = "MARKET STALL";
    if (const Tomulo::Building::PlacedObject* stall = placed.find(noticeBoardId)) {
        title = (mine ? std::string("YOUR ") : stall->owner + "'S ") + title;
    }
    lines.push_back(title + "   " + std::to_string(stallLots.size()) + " OF " + std::to_string(Tomulo::Market::Slots) + " LOTS");
    lines.push_back("");
    if (stallComposing) {
        const Tomulo::Terrain::ItemKind kind = noticePayKind();
        lines.push_back("A NEW LOT");
        lines.push_back("");
        lines.push_back("SELLING:  " + std::to_string(stallCount) + " " + (kind != 0 ? upper(Tomulo::Crafting::kindName(kind)) : std::string("(PICK A STACK ON THE HOTBAR)")));
        lines.push_back("FOR ALL:  " + (noticeTyping ? noticeText + "_ HTN" : stallPrice > 0 ? priceText(stallPrice, usd) : std::string("(SET A PRICE)")));
        lines.push_back("");
        lines.push_back(hotbarKeys(true) + ": THE STACK TO SELL   UP DOWN: HOW MANY (SHIFT: 10 AT A TIME)");
        lines.push_back("THE GOODS STAY ON THE STALL UNTIL SOLD OR TAKEN BACK");
        lines.push_back("BUYERS PAY STRAIGHT INTO YOUR WALLET:");
        lines.push_back(stallPayTo.empty() ? std::string("(UNLOCK IT FIRST: ESC, WALLET)") : stallPayTo);
        lines.push_back("");
        lines.push_back(noticeTyping ? "TYPE THE PRICE IN HTN, ENTER: SET IT   ESC: CANCEL" : keyUp(Keys::SetPrice) + ": SET THE PRICE   ENTER: PUT IT UP   BACKSPACE: BACK");
        return;
    }
    if (stallConfirming && !stallLots.empty()) {
        const Tomulo::Market::Lot& lot = stallLots[static_cast<size_t>(std::clamp(noticeSelected, 0, static_cast<int>(stallLots.size()) - 1))];
        lines.push_back("BUY " + lotName(lot));
        lines.push_back("");
        lines.push_back("YOU PAY:  " + priceText(lot.price, usd) + " AND THE NETWORK FEE");
        lines.push_back("TO:       " + stallOwner + "'S WALLET");
        lines.push_back(stallPayTo);
        lines.push_back("");
        lines.push_back("THE PAYMENT GOES ON THE CHAIN AND CAN'T BE TAKEN BACK.");
        lines.push_back("THE GOODS COME INTO YOUR BAG WHEN IT IS " + std::to_string(parcelOffer.confirmations) + " DAA DEEP (ABOUT A MINUTE).");
        lines.push_back("");
        lines.push_back("ENTER: PAY   BACKSPACE: BACK");
        return;
    }
    if (stallLots.empty()) {
        lines.push_back(mine ? "  NOTHING FOR SALE YET. " + keyUp(Keys::NewNotice) + " PUTS A LOT UP." : std::string("  NOTHING FOR SALE RIGHT NOW."));
    }
    for (size_t i = 0; i < stallLots.size(); i++) {
        const Tomulo::Market::Lot& lot = stallLots[i];
        std::string text = (static_cast<int>(i) == noticeSelected ? "> " : "  ") + lotName(lot);
        text.resize(std::max<size_t>(text.size() + 1, 36), ' ');
        text += priceText(lot.price, usd);
        if (lot.held != 0) {
            text += mine ? " - SELLING" : " - TAKEN";
        }
        lines.push_back(text);
    }
    while (lines.size() + 4 < rows) {
        lines.push_back("");
    }
    lines.push_back(parcelStatus.empty() ? std::string() : upper(parcelStatus));
    lines.push_back(parcelOffer.walletAge != Net::WalletAllowed ? upper(parcelOffer.reason)
                    : !htnWallet.unlocked()                     ? std::string("YOUR WALLET IS LOCKED: ESC, WALLET")
                    : htnWallet.balanceKnown()                  ? "YOUR WALLET: " + Tomulo::Parcels::formatHtn(htnWallet.balanceSompi()) + " HTN"
                                                                : std::string("YOUR WALLET: ..."));
    lines.push_back("");
    std::string help = "UP DOWN: CHOOSE   " + keyUp(Keys::Interact) + ": CLOSE";
    if (mine) {
        help = std::string(stallLots.empty() ? "" : "ENTER: TAKE BACK   ") + keyUp(Keys::NewNotice) + ": NEW LOT   " + help;
    } else if (!stallLots.empty()) {
        help = "ENTER: BUY   " + help;
    }
    lines.push_back(help);
}

} // namespace Tomulo
