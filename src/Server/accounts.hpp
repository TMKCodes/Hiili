#pragma once

#include <climits>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace Tomulo {
    // The accounts of a server: a player name and a password. Passwords are never stored, only a random
    // salt and a hash made from them (Argon2id, slow and memory-hard so guessing is slow; hashes from before, SHA-256
    // repeated 20000 times, still log in and are remade as Argon2id when they do). Names are not
    // case sensitive ("Alice" and "alice" are one account) and keep the capitals they were registered
    // with. Passwords reach the server sealed to its key (Net/sealed.hpp).
    // An account can be flagged admin (runs the server with commands in the chat) or banned (cannot log in): by
    // writing the flag at the end of its line in the file while the server is stopped, or in the game (/op, /ban).
    // Safe to use from more than one thread: a login (Server's login thread) hashes the password without holding the
    // lock, so asking about an account meanwhile does not wait for it.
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
                Locked,
                // A new account needs a sane date of birth (validBirth).
                BadBirth,
                // Under MinAge: a new account is not made and nothing of it kept, an existing one can't log in.
                TooYoung
            };
            // Dates of birth are YYYYMMDD numbers (0: not given). The age is worked out from it and today's date (UTC), so a
            // player turns 18 by himself. The KAS wallet (parcels, coins) is for 18 and older (Server::walletAge).
            static constexpr int WalletAge = 18;
            // Nobody younger plays (the Terms of Service).
            static constexpr int MinAge = 13;
            // A real day, not in the future, at most 120 years ago.
            static bool validBirth(uint32_t date, int64_t now);
            // Whole years old on the day of now (-1: no or a broken date).
            static int ageOn(uint32_t date, int64_t now);
            static constexpr size_t MinPasswordLength = 4;
            static constexpr size_t MaxPasswordLength = 64;

            // path empty = keep the accounts in memory only.
            explicit Accounts(const std::string& path = std::string());
            // Writes what has changed and not been written yet.
            ~Accounts();
            Accounts(const Accounts&) = delete;
            Accounts& operator=(const Accounts&) = delete;
            // The file is written on a thread of its own, soon after a change (several made meanwhile go in one write): a
            // change does not wait for the disk. flush waits until every change made so far is in the file.
            void flush();
            // Where the file is (before load).
            void setPath(const std::string& newPath);
            // Reads the file (a missing file is fine). False and an error text if it is broken.
            bool load(std::string& error);
            // Checks a login. createIfMissing: a name without an account gets one (Registered). canonical
            // is the name as registered (capitals), set on Ok and Registered.
            // birth: the date of birth a new account is made with (needed for one: BadBirth).
            Result login(const std::string& name, const std::string& password, bool createIfMissing, uint32_t birth, std::string& canonical, std::string& error);
            size_t count() const;
            // Is there an account of this name? canonical: the name as registered.
            bool find(const std::string& name, std::string& canonical) const;
            bool isAdmin(const std::string& name) const;
            bool isBanned(const std::string& name) const;
            // Sets the flag of an existing account and saves the file. False: no such account, or it already was so;
            // error is set if saving failed (the flag holds for this run anyway).
            bool setAdmin(const std::string& name, bool admin, std::string& error);
            bool setBanned(const std::string& name, bool banned, std::string& error);
            // Muted (Server's /mute): may play but not chat, until a time (seconds since 1970, MuteForever: until /unmute), with
            // the reason the admin gave (empty: none). Saved as muted=SECONDS (or muted=forever) and mutewhy=TEXT. mutedUntil is 0
            // when the account is not muted now (never, or the time has passed). setMuted with until 0 unmutes; false: no such
            // account, or unmuting one that is not muted; error is set if saving failed.
            static constexpr int64_t MuteForever = INT64_MAX;
            int64_t mutedUntil(const std::string& name, int64_t now, std::string* why = nullptr) const;
            bool setMuted(const std::string& name, int64_t until, const std::string& why, int64_t now, std::string& error);
            // The accounts muted now, as registered, and until when.
            std::vector<std::pair<std::string, int64_t>> muted(int64_t now) const;
            // The account's date of birth (0: none, an account from before it was asked). setBirth sets it and saves: once
            // by the player (only while there is none), any time with overwrite (an admin, /birth). False: no such account,
            // a date that is not sane, or one is set already.
            uint32_t birthDate(const std::string& name) const;
            bool setBirth(const std::string& name, uint32_t date, bool overwrite, std::string& error);
            // Which Terms of Service the account accepted (0: none yet). setTerms records one with its time and saves. False: no
            // such account, or it accepted this one already; error is set if saving failed.
            uint16_t acceptedTerms(const std::string& name) const;
            bool setTerms(const std::string& name, uint16_t version, int64_t when, std::string& error);
            // Gives an existing account a new password (a lost one: an admin's /passwd), saves, and ends any wait after wrong
            // passwords. False: no such account or a password that is not allowed; error is set if saving failed.
            bool setPassword(const std::string& name, const std::string& password, std::string& error);
            // A random password of 12 easy-to-read characters, to hand to a player who lost his.
            static std::string randomPassword();
            // Deletes an account for good (Server::deleteAccount: the player's own /deleteaccount, or an admin's): its line,
            // and its name on every other account's friends and blocked lists (else whoever registers the name next would be
            // on them). Saves. False: no such account; error is set if saving failed (it is gone for this run anyway).
            bool remove(const std::string& name, std::string& error);
            // The e-mail address a lost password's code is sent to (empty: none). setEmail keeps one and saves (empty clears it).
            // False: no such account, or an address that is not allowed (validEmail); error is set if saving failed.
            std::string email(const std::string& name) const;
            bool setEmail(const std::string& name, const std::string& address, std::string& error);
            // Plain letters, digits and . _ + - % around one @, a dot in the domain, at most 100 characters.
            static bool validEmail(const std::string& address);
            // The accounts with the flag, as registered.
            std::vector<std::string> admins() const;
            std::vector<std::string> banned() const;
            // A player's friends and the players they blocked (Server/serverfriends.cpp), as the other accounts are registered,
            // in the order they were put on. Saved as friend=NAME and blocked=NAME, a flag for each, so they go to the other
            // servers of a cluster with the account's line. A list holds at most MaxListed names.
            enum class List { Friends, Blocked };
            enum class ListChange { Changed, NoAccount, Already, Full };
            static constexpr size_t MaxListed = 200;
            std::vector<std::string> listed(const std::string& name, List list) const;
            bool isListed(const std::string& name, List list, const std::string& other) const;
            // Puts other on name's list (on) or takes it off, and saves. NoAccount: either of the two has none; Already: it was so;
            // Full: MaxListed already. error is set if saving failed (the change holds for this run).
            ListChange setListed(const std::string& name, List list, const std::string& other, bool on, std::string& error);
            // The servers of a cluster share the accounts (Server/servercluster.cpp): one account's line of the file (empty if
            // there is none), a line from another server put in (replacing the account of that name) and saved, and every
            // account's name.
            std::string line(const std::string& name) const;
            bool applyLine(const std::string& line, std::string& error);
            std::vector<std::string> names() const;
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
                // YYYYMMDD, 0: not given (saved as born=YYYYMMDD).
                uint32_t birth = 0;
                // The Terms of Service accepted, and when (saved as terms=VERSION:SECONDS).
                uint16_t terms = 0;
                int64_t termsAt = 0;
                bool admin = false;
                bool banned = false;
                // Muted until then (0: not muted, MuteForever: until /unmute), and why.
                int64_t mutedUntil = 0;
                std::string muteWhy;
                // Where a password reset code is sent (saved as email=ADDRESS), empty: none.
                std::string email;
                // Wrong passwords in a row, and when the next try is allowed (seconds, steady clock).
                int failures = 0;
                double lockedUntil = 0.0;
                // Friends and blocked players, as registered (listed).
                std::vector<std::string> friends;
                std::vector<std::string> blocked;
                // The account's line of the file as last written (format), good while the time is under lineUntil (-1: changed
                // since; a mute in it, its end), so a write formats only the accounts that changed.
                mutable std::string line;
                mutable int64_t lineUntil = -1;
            };
            std::string path;
            std::map<std::string, Account> accounts;
            mutable std::mutex mutex;
            // Asks the writer to write the file, changed being the account that changed (called with mutex held). False, with the error, if the last write failed.
            // (Every change wrote the whole file there and then, flushed to the disk: one per new account on the server's
            // tick, and one on a login thread under the lock the tick asks; with thousands of accounts, a crowd joining
            // stalled the tick for seconds.)
            bool save(const Account& changed, std::string& error) const;
            // The same for a change that is not one account's (one removed).
            bool requestWrite(std::string& error) const;
            // The writer: the changes asked for and those in the file, the error of the last write (empty: it went well).
            void writeLoop() const;
            static bool writeFile(const std::string& path, const std::string& text, std::string& error);
            mutable std::thread writer;
            mutable std::condition_variable wake;
            mutable std::condition_variable written;
            mutable uint64_t changes = 0;
            mutable uint64_t savedChanges = 0;
            mutable bool stopping = false;
            mutable std::string writeError;
            // An account's line of the file.
            static std::string format(const Account& account, int64_t now);
            // One line of the file (false: it is not an account; error says why).
            static bool parse(const std::string& line, Account& account, std::string& error);
            static std::string key(const std::string& name);
            // The hash of a new password (Argon2id at today's cost), empty if there was no memory for it.
            static std::string stretch(const std::string& salt, const std::string& password);
    };
}
