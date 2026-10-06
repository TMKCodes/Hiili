#pragma once

#include <cstdint>
#include <string>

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

        enum Event { None, Saved, Unlocked, Refreshed, Sent, Failed };
        // Call every frame, including while the menu is closed.
        Event tick();

    private:
        struct Core;
        Core* core;
};

} // namespace Tomulo
