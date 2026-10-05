#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace Tomulo {
    // The accounts of a server: a player name and a password. Passwords are never stored, only a random
    // salt and a hash made from them (SHA-256, repeated 20000 times so guessing is slow). Names are not
    // case sensitive ("Alice" and "alice" are one account) and keep the capitals they were registered
    // with. The passwords travel unencrypted over the network for now (see docs/TERRAFORGE_DESIGN.md).
    class Accounts {
        public:
            enum class Result {
                // The password is right.
                Ok,
                // The account did not exist and was created with this password.
                Registered,
                // No such account (and the client did not ask to create one).
                UnknownAccount,
                BadPassword,
                // The name or password is not allowed (length, characters).
                BadFormat,
                // Too many wrong passwords for this name lately: wait.
                Locked
            };
            static constexpr size_t MinPasswordLength = 4;
            static constexpr size_t MaxPasswordLength = 64;

            // path empty = keep the accounts in memory only.
            explicit Accounts(const std::string& path = std::string());
            // Reads the file (a missing file is fine). False and an error text if it is broken.
            bool load(std::string& error);
            // Checks a login. createIfMissing: a name without an account gets one (Registered). canonical
            // is the name as registered (capitals), set on Ok and Registered.
            Result login(const std::string& name, const std::string& password, bool createIfMissing, std::string& canonical, std::string& error);
            size_t count() const;
            static const char* resultText(Result result);

            // SHA-256 of a text, 32 raw bytes (exposed for tests).
            static std::string sha256(const std::string& data);
            static std::string toHex(const std::string& bytes);
        private:
            struct Account {
                std::string name;
                std::string salt;
                std::string hash;
                int64_t created = 0;
                // Wrong passwords in a row, and when the next try is allowed (seconds, steady clock).
                int failures = 0;
                double lockedUntil = 0.0;
            };
            std::string path;
            std::map<std::string, Account> accounts;
            bool save(std::string& error) const;
            static std::string key(const std::string& name);
            static std::string stretch(const std::string& salt, const std::string& password);
    };
}
