#pragma once

#include <cstdint>
#include <string>

#include "Net/parcelprotocol.hpp"

namespace Tomulo {

// The player's own Hoosat wallet. Keys stay in this process, in terraforge-wallet.json.
// The game never holds the coins and never sends the phrase or the password anywhere.
class HtnWallet {
    public:
        static constexpr const char* fileName = "terraforge-wallet.json";

        HtnWallet();
        ~HtnWallet();
        HtnWallet(const HtnWallet&) = delete;
        HtnWallet& operator=(const HtnWallet&) = delete;

        bool fileExists() const;
        bool unlocked() const;
        bool busy() const;
        bool balanceKnown() const;
        uint64_t balanceSompi() const;
        std::string balanceText() const;
        const std::string& address() const;
        // The new phrase, until it is saved or discarded. Empty after that.
        const std::string& mnemonic() const;
        const std::string& status() const;
        const std::string& txid() const;

        // A new 24-word phrase. Shown once, then saved with a password.
        std::string makeMnemonic();
        void discardMnemonic();
        // Empty when the work has started. Otherwise a short reason.
        std::string startSave(const std::string& words, const std::string& password);
        std::string startUnlock(const std::string& password);
        void lock();
        std::string startRefresh();
        // amountText is an HTN amount ("1.5") or "all".
        std::string send(const std::string& toAddress, const std::string& amountText);

        // Land parcels (Server/parcelledger.hpp). Each returns empty when done, otherwise a short reason.
        // Signs a server's link challenge with our receive and change keys (it proves those addresses are ours).
        std::string signLink(const uint8_t challenge[32], const std::string& playerName, std::string& receive, std::string& change,
                             uint8_t receiveSignature[64], uint8_t changeSignature[64]);
        // Builds and signs a parcel payment (exactly sompi to address, at least minChange back to our change address) without
        // sending it: the server checks the claim first. parts is what the transaction id covers.
        // uniqueSompi is added to the payment (still accepted: the server wants at least sompi) so two invoices never share a
        // transaction id when the inputs are the same.
        std::string prepareParcelPayment(const std::string& address, uint64_t sompi, uint64_t minChange, uint64_t uniqueSompi,
                                         std::string& txid, Net::ParcelTx& parts);
        // Sends the prepared payment (a Sent or Failed event follows, as for send()), or forgets it.
        std::string submitPrepared();
        void discardPrepared();
        bool hasPrepared() const;

        enum Event { None, Saved, Unlocked, Refreshed, Sent, Failed };
        // Call every frame, including while the menu is closed.
        Event tick();

    private:
        struct Core;
        Core* core;
};

} // namespace Tomulo
