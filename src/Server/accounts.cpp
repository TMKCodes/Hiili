#include "accounts.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>

#include "argon2.h"

namespace Tomulo {
    namespace {
        const uint32_t K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t rotr(uint32_t value, int bits) {
            return (value >> bits) | (value << (32 - bits));
        }
        double steadySeconds() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        bool validName(const std::string& name) {
            if (name.empty() || name.size() > 16) {
                return false;
            }
            for (char c : name) {
                if (c < 0x21 || c > 0x7E) {
                    return false;
                }
            }
            return true;
        }
        bool validPassword(const std::string& password) {
            if (password.size() < Accounts::MinPasswordLength || password.size() > Accounts::MaxPasswordLength) {
                return false;
            }
            for (char c : password) {
                if (c < 0x20 || c > 0x7E) {
                    return false;
                }
            }
            return true;
        }
        // A mute's reason in the file: no spaces (the flags are split at them), so those and anything not plain are %XX.
        std::string escapeWhy(const std::string& text) {
            static const char digits[] = "0123456789ABCDEF";
            std::string out;
            for (unsigned char c : text) {
                if (c <= 0x20 || c >= 0x7F || c == '%') {
                    out += '%';
                    out += digits[c >> 4];
                    out += digits[c & 15];
                } else {
                    out += static_cast<char>(c);
                }
            }
            return out;
        }
        std::string unescapeWhy(const std::string& text) {
            std::string out;
            for (size_t i = 0; i < text.size(); i++) {
                if (text[i] == '%' && i + 2 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1])) && std::isxdigit(static_cast<unsigned char>(text[i + 2]))) {
                    out += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
                    i += 2;
                } else {
                    out += text[i];
                }
            }
            return out;
        }
        // Compares without stopping at the first difference.
        bool sameText(const std::string& a, const std::string& b) {
            if (a.size() != b.size()) {
                return false;
            }
            unsigned char difference = 0;
            for (size_t i = 0; i < a.size(); i++) {
                difference |= static_cast<unsigned char>(a[i] ^ b[i]);
            }
            return difference == 0;
        }
    }

    std::string Accounts::sha256(const std::string& data) {
        uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
        std::string message = data;
        const uint64_t bits = static_cast<uint64_t>(data.size()) * 8;
        message += static_cast<char>(0x80);
        while (message.size() % 64 != 56) {
            message += static_cast<char>(0);
        }
        for (int i = 7; i >= 0; i--) {
            message += static_cast<char>((bits >> (8 * i)) & 0xFF);
        }
        for (size_t offset = 0; offset < message.size(); offset += 64) {
            uint32_t w[64];
            for (int i = 0; i < 16; i++) {
                const unsigned char* p = reinterpret_cast<const unsigned char*>(message.data()) + offset + i * 4;
                w[i] = (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) | (static_cast<uint32_t>(p[2]) << 8) | p[3];
            }
            for (int i = 16; i < 64; i++) {
                uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
                uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }
            uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; i++) {
                uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
                uint32_t ch = (e & f) ^ (~e & g);
                uint32_t t1 = hh + s1 + ch + K[i] + w[i];
                uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
                uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
                uint32_t t2 = s0 + maj;
                hh = g;
                g = f;
                f = e;
                e = d + t1;
                d = c;
                c = b;
                b = a;
                a = t1 + t2;
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
        }
        std::string out;
        for (uint32_t value : h) {
            for (int i = 3; i >= 0; i--) {
                out += static_cast<char>((value >> (8 * i)) & 0xFF);
            }
        }
        return out;
    }

    std::string Accounts::toHex(const std::string& bytes) {
        static const char digits[] = "0123456789abcdef";
        std::string out;
        for (unsigned char c : bytes) {
            out += digits[c >> 4];
            out += digits[c & 15];
        }
        return out;
    }

    // A password's hash is in one of two forms (a file can hold both):
    //   argon2id$m=KIB$t=PASSES$<64 hex>  Argon2id (one lane) with that much memory and that many passes, the account's salt (its
    //                                     32 hex characters) as the salt. Every new password, and an old one at its next login.
    //   <64 hex>                          SHA-256 run 20000 times, from before. Still checked, so old accounts log in, and remade
    //                                     as Argon2id when they do (login).
    namespace {
        // The cost of a new hash: 19 MiB and 2 passes (OWASP's choice for Argon2id). It can be raised: a hash names the cost it
        // was made with, and one made with another is remade at its account's next login.
        constexpr uint32_t Argon2MemoryKiB = 19 * 1024;
        constexpr uint32_t Argon2Passes = 2;
        const char Argon2Prefix[] = "argon2id$";
        std::string argon2Hash(const std::string& salt, const std::string& password, uint32_t memoryKiB, uint32_t passes) {
            uint8_t digest[32];
            if (argon2id_hash_raw(passes, memoryKiB, 1, password.data(), password.size(), salt.data(), salt.size(), digest, sizeof(digest)) != ARGON2_OK) {
                return std::string();
            }
            return Argon2Prefix + std::string("m=") + std::to_string(memoryKiB) + "$t=" + std::to_string(passes) + "$"
                   + Accounts::toHex(std::string(reinterpret_cast<const char*>(digest), sizeof(digest)));
        }
        // The cost an Argon2id hash names. False: not that form, or a cost out of range (at most 1 GiB, so a line from the
        // file or another server cannot make a login ask for more).
        bool readArgon2(const std::string& hash, uint32_t& memoryKiB, uint32_t& passes) {
            const size_t start = sizeof(Argon2Prefix) - 1;
            if (hash.compare(0, start, Argon2Prefix) != 0 || hash.compare(start, 2, "m=") != 0) {
                return false;
            }
            const size_t passesAt = hash.find("$t=", start);
            const size_t digestAt = passesAt == std::string::npos ? std::string::npos : hash.find('$', passesAt + 3);
            if (digestAt == std::string::npos) {
                return false;
            }
            const std::string memory = hash.substr(start + 2, passesAt - start - 2);
            const std::string rounds = hash.substr(passesAt + 3, digestAt - passesAt - 3);
            const std::string digest = hash.substr(digestAt + 1);
            if (memory.empty() || memory.size() > 7 || memory.find_first_not_of("0123456789") != std::string::npos || rounds.empty() || rounds.size() > 2
                || rounds.find_first_not_of("0123456789") != std::string::npos || digest.size() != 64 || digest.find_first_not_of("0123456789abcdef") != std::string::npos) {
                return false;
            }
            memoryKiB = static_cast<uint32_t>(std::stoul(memory));
            passes = static_cast<uint32_t>(std::stoul(rounds));
            return memoryKiB >= 8 && memoryKiB <= 1024 * 1024 && passes >= 1;
        }
        bool validHash(const std::string& hash) {
            uint32_t memoryKiB = 0, passes = 0;
            return hash.size() == 64 || readArgon2(hash, memoryKiB, passes);
        }
        std::string sha256Stretch(const std::string& salt, const std::string& password) {
            std::string h = Accounts::sha256(salt + password);
            for (int i = 0; i < 20000; i++) {
                h = Accounts::sha256(h + salt + password);
            }
            return Accounts::toHex(h);
        }
        // Was hash made from this password? upgrade: it was, but not as Argon2id at today's cost, so it should be remade.
        bool checkPassword(const std::string& salt, const std::string& hash, const std::string& password, bool& upgrade) {
            uint32_t memoryKiB = 0, passes = 0;
            if (readArgon2(hash, memoryKiB, passes)) {
                upgrade = memoryKiB != Argon2MemoryKiB || passes != Argon2Passes;
                return sameText(argon2Hash(salt, password, memoryKiB, passes), hash);
            }
            upgrade = true;
            return sameText(sha256Stretch(salt, password), hash);
        }
    }

    std::string Accounts::stretch(const std::string& salt, const std::string& password) {
        return argon2Hash(salt, password, Argon2MemoryKiB, Argon2Passes);
    }

    std::string Accounts::key(const std::string& name) {
        std::string lower = name;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return lower;
    }

    Accounts::Accounts(const std::string& path) : path{path} {
    }

    void Accounts::setPath(const std::string& newPath) {
        std::lock_guard<std::mutex> lock(mutex);
        path = newPath;
    }
    size_t Accounts::count() const {
        std::lock_guard<std::mutex> lock(mutex);
        return accounts.size();
    }

    bool Accounts::find(const std::string& name, std::string& canonical) const {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end()) {
            return false;
        }
        canonical = found->second.name;
        return true;
    }

    bool Accounts::isAdmin(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        return found != accounts.end() && found->second.admin;
    }
    bool Accounts::isBanned(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        return found != accounts.end() && found->second.banned;
    }
    bool Accounts::setAdmin(const std::string& name, bool admin, std::string& error) {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end() || found->second.admin == admin) {
            return false;
        }
        found->second.admin = admin;
        save(found->second, error);
        return true;
    }
    bool Accounts::setBanned(const std::string& name, bool banned, std::string& error) {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end() || found->second.banned == banned) {
            return false;
        }
        found->second.banned = banned;
        save(found->second, error);
        return true;
    }
    int64_t Accounts::mutedUntil(const std::string& name, int64_t now, std::string* why) const {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end() || found->second.mutedUntil <= now) {
            return 0;
        }
        if (why != nullptr) {
            *why = found->second.muteWhy;
        }
        return found->second.mutedUntil;
    }
    bool Accounts::setMuted(const std::string& name, int64_t until, const std::string& why, int64_t now, std::string& error) {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end()) {
            return false;
        }
        Account& account = found->second;
        if (until == 0 && account.mutedUntil <= now) {
            return false;
        }
        account.mutedUntil = until;
        account.muteWhy = until == 0 ? std::string() : why;
        save(account, error);
        return true;
    }
    std::vector<std::pair<std::string, int64_t>> Accounts::muted(int64_t now) const {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<std::pair<std::string, int64_t>> list;
        for (const auto& entry : accounts) {
            if (entry.second.mutedUntil > now) {
                list.push_back({entry.second.name, entry.second.mutedUntil});
            }
        }
        return list;
    }
    bool Accounts::validEmail(const std::string& address) {
        if (address.size() < 5 || address.size() > 100) {
            return false;
        }
        const size_t at = address.find('@');
        if (at == std::string::npos || at == 0 || address.find('@', at + 1) != std::string::npos) {
            return false;
        }
        const size_t dot = address.find('.', at);
        if (dot == std::string::npos || dot == at + 1 || dot + 1 >= address.size() || address.back() == '.') {
            return false;
        }
        for (unsigned char c : address) {
            if (!(std::isalnum(c) || c == '.' || c == '_' || c == '+' || c == '-' || c == '%' || c == '@')) {
                return false;
            }
        }
        return true;
    }
    std::string Accounts::email(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        return found == accounts.end() ? std::string() : found->second.email;
    }
    bool Accounts::setEmail(const std::string& name, const std::string& address, std::string& error) {
        if (!address.empty() && !validEmail(address)) {
            return false;
        }
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end()) {
            return false;
        }
        found->second.email = address;
        save(found->second, error);
        return true;
    }
    std::string Accounts::randomPassword() {
        // No 0/O/1/l/I: it is read out and typed by hand.
        static const char letters[] = "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        std::random_device random;
        std::string out;
        for (int i = 0; i < 12; i++) {
            out += letters[random() % (sizeof(letters) - 1)];
        }
        return out;
    }
    bool Accounts::setPassword(const std::string& name, const std::string& password, std::string& error) {
        if (!validPassword(password)) {
            return false;
        }
        std::random_device random;
        std::string bytes;
        for (int i = 0; i < 16; i++) {
            bytes += static_cast<char>(random() & 0xFF);
        }
        const std::string salt = toHex(bytes);
        // (Hashed before taking the lock, as a login does.)
        const std::string hash = stretch(salt, password);
        if (hash.empty()) {
            error = "no memory to hash the password";
            return false;
        }
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end()) {
            return false;
        }
        found->second.salt = salt;
        found->second.hash = hash;
        found->second.failures = 0;
        found->second.lockedUntil = 0.0;
        save(found->second, error);
        return true;
    }
    bool Accounts::remove(const std::string& name, std::string& error) {
        std::lock_guard<std::mutex> lock(mutex);
        const std::string gone = key(name);
        auto found = accounts.find(gone);
        if (found == accounts.end()) {
            return false;
        }
        accounts.erase(found);
        for (auto& entry : accounts) {
            Account& other = entry.second;
            bool changed = false;
            for (std::vector<std::string>* names : {&other.friends, &other.blocked}) {
                const size_t before = names->size();
                names->erase(std::remove_if(names->begin(), names->end(), [&](const std::string& listed) { return key(listed) == gone; }), names->end());
                changed = changed || names->size() != before;
            }
            if (changed) {
                other.lineUntil = -1;
            }
        }
        return requestWrite(error);
    }
    std::vector<std::string> Accounts::admins() const {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<std::string> names;
        for (const auto& entry : accounts) {
            if (entry.second.admin) {
                names.push_back(entry.second.name);
            }
        }
        return names;
    }
    std::vector<std::string> Accounts::banned() const {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<std::string> names;
        for (const auto& entry : accounts) {
            if (entry.second.banned) {
                names.push_back(entry.second.name);
            }
        }
        return names;
    }
    std::vector<std::string> Accounts::listed(const std::string& name, List list) const {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end()) {
            return {};
        }
        return list == List::Friends ? found->second.friends : found->second.blocked;
    }
    bool Accounts::isListed(const std::string& name, List list, const std::string& other) const {
        const std::string wanted = key(other);
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end()) {
            return false;
        }
        const std::vector<std::string>& names = list == List::Friends ? found->second.friends : found->second.blocked;
        return std::any_of(names.begin(), names.end(), [&](const std::string& entry) { return key(entry) == wanted; });
    }
    Accounts::ListChange Accounts::setListed(const std::string& name, List list, const std::string& other, bool on, std::string& error) {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        auto them = accounts.find(key(other));
        if (found == accounts.end() || them == accounts.end()) {
            return ListChange::NoAccount;
        }
        std::vector<std::string>& names = list == List::Friends ? found->second.friends : found->second.blocked;
        const std::string wanted = them->first;
        auto at = std::find_if(names.begin(), names.end(), [&](const std::string& entry) { return key(entry) == wanted; });
        if ((at != names.end()) == on) {
            return ListChange::Already;
        }
        if (on && names.size() >= MaxListed) {
            return ListChange::Full;
        }
        if (on) {
            // (As the other account is registered.)
            names.push_back(them->second.name);
        } else {
            names.erase(at);
        }
        save(found->second, error);
        return ListChange::Changed;
    }

    namespace {
        // Today's date (UTC) as YYYYMMDD.
        uint32_t dateOf(int64_t now) {
            const std::time_t t = static_cast<std::time_t>(now);
            std::tm day{};
#ifdef _WIN32
            gmtime_s(&day, &t);
#else
            gmtime_r(&t, &day);
#endif
            return static_cast<uint32_t>((day.tm_year + 1900) * 10000 + (day.tm_mon + 1) * 100 + day.tm_mday);
        }
        bool realDay(uint32_t date) {
            const int year = static_cast<int>(date / 10000), month = static_cast<int>(date / 100 % 100), day = static_cast<int>(date % 100);
            if (year < 1800 || month < 1 || month > 12 || day < 1) return false;
            static const int lengths[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
            const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
            return day <= lengths[month - 1] + (month == 2 && leap ? 1 : 0);
        }
    }
    bool Accounts::validBirth(uint32_t date, int64_t now) {
        const uint32_t today = dateOf(now);
        return realDay(date) && date <= today && date >= today - 1200000;
    }
    int Accounts::ageOn(uint32_t date, int64_t now) {
        if (!realDay(date)) return -1;
        const uint32_t today = dateOf(now);
        if (date > today) return -1;
        // Whole years: the year difference, one less before the birthday (a 29 February birthday counts on 1 March).
        return static_cast<int>((today - date) / 10000);
    }
    uint32_t Accounts::birthDate(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        return found != accounts.end() ? found->second.birth : 0u;
    }
    uint16_t Accounts::acceptedTerms(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        return found == accounts.end() ? 0 : found->second.terms;
    }
    bool Accounts::setTerms(const std::string& name, uint16_t version, int64_t when, std::string& error) {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end() || found->second.terms == version) {
            return false;
        }
        found->second.terms = version;
        found->second.termsAt = when;
        save(found->second, error);
        return true;
    }
    bool Accounts::setBirth(const std::string& name, uint32_t date, bool overwrite, std::string& error) {
        if (!validBirth(date, static_cast<int64_t>(std::time(nullptr)))) {
            return false;
        }
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end() || (found->second.birth != 0 && !overwrite)) {
            return false;
        }
        found->second.birth = date;
        save(found->second, error);
        return true;
    }

    const char* Accounts::resultText(Result result) {
        switch (result) {
            case Result::Ok: return "ok";
            case Result::Registered: return "registered";
            case Result::UnknownAccount: return "no such account (register it with --register)";
            case Result::BadPassword: return "wrong password";
            case Result::BadFormat: return "name or password not allowed (4-64 characters of password)";
            case Result::Locked: return "too many wrong passwords, wait a little";
            case Result::BadBirth: return "a new account needs your date of birth";
            case Result::TooYoung: return "under the minimum age";
        }
        return "unknown";
    }

    // File format (text): '#' starts a comment line, then one account per line:
    //   account <name> <salt, 32 hex digits> <hash: argon2id$m=KIB$t=PASSES$64 hex digits, or 64 hex digits from before> <created, seconds since 1970> [admin] [banned] [born=YYYYMMDD]
    bool Accounts::load(std::string& error) {
        std::lock_guard<std::mutex> lock(mutex);
        accounts.clear();
        if (path.empty()) {
            return true;
        }
        std::ifstream file(path);
        if (!file) {
            return true;
        }
        std::string line;
        int lineNumber = 0;
        while (std::getline(file, line)) {
            lineNumber++;
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty() || line[0] == '#') {
                continue;
            }
            Account account;
            std::string why;
            if (!parse(line, account, why)) {
                error = path + " line " + std::to_string(lineNumber) + why;
                return false;
            }
            accounts[key(account.name)] = account;
        }
        // (The lines made now, at the start, so even the first write after it only puts them together.)
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        for (const auto& entry : accounts) {
            entry.second.line = format(entry.second, now);
            entry.second.lineUntil = entry.second.mutedUntil > now ? entry.second.mutedUntil : INT64_MAX;
        }
        return true;
    }
    bool Accounts::parse(const std::string& line, Account& account, std::string& error) {
        std::istringstream in(line);
        std::string keyword;
        std::string salt, hash;
        in >> keyword >> account.name >> salt >> hash >> account.created;
        if (in.fail() || keyword != "account" || !validName(account.name) || salt.size() != 32 || !validHash(hash)) {
            error = " is not an account";
            return false;
        }
        for (std::string flag; in >> flag;) {
            if (flag == "admin") {
                account.admin = true;
            } else if (flag == "banned") {
                account.banned = true;
            } else if (flag.compare(0, 5, "born=") == 0 && flag.size() == 13 && flag.find_first_not_of("0123456789", 5) == std::string::npos) {
                account.birth = static_cast<uint32_t>(std::stoul(flag.substr(5)));
            } else if (flag == "muted=forever") {
                account.mutedUntil = MuteForever;
            } else if (flag.compare(0, 6, "muted=") == 0 && flag.size() > 6 && flag.size() < 25 && flag.find_first_not_of("0123456789", 6) == std::string::npos) {
                account.mutedUntil = static_cast<int64_t>(std::stoll(flag.substr(6)));
            } else if (flag.compare(0, 8, "mutewhy=") == 0) {
                account.muteWhy = unescapeWhy(flag.substr(8));
            } else if (flag.compare(0, 6, "email=") == 0 && validEmail(flag.substr(6))) {
                account.email = flag.substr(6);
            } else if (flag.compare(0, 6, "terms=") == 0 && flag.find_first_not_of("0123456789:", 6) == std::string::npos && flag.find(':') != std::string::npos
                       && flag.find(':') > 6 && flag.find(':') < 12 && flag.size() > flag.find(':') + 1 && flag.size() < flag.find(':') + 21) {
                const size_t colon = flag.find(':');
                account.terms = static_cast<uint16_t>(std::stoul(flag.substr(6, colon - 6)));
                account.termsAt = static_cast<int64_t>(std::stoll(flag.substr(colon + 1)));
            } else if (flag.compare(0, 7, "friend=") == 0 && validName(flag.substr(7))) {
                if (account.friends.size() < MaxListed) account.friends.push_back(flag.substr(7));
            } else if (flag.compare(0, 8, "blocked=") == 0 && validName(flag.substr(8))) {
                if (account.blocked.size() < MaxListed) account.blocked.push_back(flag.substr(8));
            } else {
                error = ": unknown flag " + flag + " (admin, banned, born=YYYYMMDD, email=ADDRESS, terms=VERSION:SECONDS, muted=SECONDS|forever, mutewhy=TEXT, friend=NAME or blocked=NAME)";
                return false;
            }
        }
        account.salt = salt;
        account.hash = hash;
        return true;
    }
    std::string Accounts::line(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end()) {
            return std::string();
        }
        return format(found->second, static_cast<int64_t>(std::time(nullptr)));
    }
    std::string Accounts::format(const Account& account, int64_t now) {
        // (A mute that is over is left out.)
        const bool muted = account.mutedUntil > now;
        std::string lists;
        for (const std::string& other : account.friends) {
            lists += " friend=" + other;
        }
        for (const std::string& other : account.blocked) {
            lists += " blocked=" + other;
        }
        return "account " + account.name + " " + account.salt + " " + account.hash + " " + std::to_string(account.created)
               + (account.admin ? " admin" : "") + (account.banned ? " banned" : "") + (account.birth != 0 ? " born=" + std::to_string(account.birth) : "")
               + (account.email.empty() ? "" : " email=" + account.email)
               + (account.terms != 0 ? " terms=" + std::to_string(account.terms) + ":" + std::to_string(account.termsAt) : "")
               + (!muted ? "" : account.mutedUntil == MuteForever ? " muted=forever" : " muted=" + std::to_string(account.mutedUntil))
               + (muted && !account.muteWhy.empty() ? " mutewhy=" + escapeWhy(account.muteWhy) : "") + lists;
    }
    bool Accounts::applyLine(const std::string& text, std::string& error) {
        std::lock_guard<std::mutex> lock(mutex);
        Account account;
        if (!parse(text, account, error)) {
            error = "an account from another server" + error;
            return false;
        }
        // (Wrong passwords counted here stay counted.)
        auto known = accounts.find(key(account.name));
        if (known != accounts.end()) {
            account.failures = known->second.failures;
            account.lockedUntil = known->second.lockedUntil;
        }
        Account& kept = accounts[key(account.name)];
        kept = account;
        return save(kept, error);
    }
    std::vector<std::string> Accounts::names() const {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<std::string> list;
        for (const auto& entry : accounts) {
            list.push_back(entry.second.name);
        }
        return list;
    }

    bool Accounts::save(const Account& changed, std::string& error) const {
        changed.lineUntil = -1;
        return requestWrite(error);
    }
    bool Accounts::requestWrite(std::string& error) const {
        if (path.empty()) {
            return true;
        }
        changes++;
        if (!writer.joinable()) {
            writer = std::thread(&Accounts::writeLoop, this);
        }
        wake.notify_one();
        if (!writeError.empty()) {
            error = writeError;
            return false;
        }
        return true;
    }
    void Accounts::writeLoop() const {
        std::unique_lock<std::mutex> lock(mutex);
        // (One buffer kept from write to write: a new one, hundreds of kB, was most of the time under the lock.)
        std::string text;
        while (true) {
            wake.wait(lock, [&] { return stopping || changes != savedChanges; });
            if (changes == savedChanges) {
                return;
            }
            // The file's text made under the lock (the accounts' lines kept: a fraction of a ms for thousands), written without it.
            const uint64_t upTo = changes;
            const std::string target = path;
            text.assign(
                "# Hiili accounts. One per line: account <name> <salt> <password hash> <created> [admin] [banned] [born=YYYYMMDD]\n"
                "# Passwords are not stored. /deleteaccount in the game deletes an account and everything kept of it; deleting a line here\n"
                "# frees the name but leaves the player's things in the world.\n"
                "# admin: runs the server (/help in the game's chat). banned: cannot log in. muted=SECONDS (or forever): cannot chat until then,\n"
                "# mutewhy=TEXT says why (%20 for a space). Edit only while the server is stopped.\n"
                "# friend=NAME and blocked=NAME (one flag for each name): the player's friends and the players they blocked.\n");
            text.reserve(text.size() + accounts.size() * 160);
            const int64_t now = static_cast<int64_t>(std::time(nullptr));
            for (const auto& entry : accounts) {
                // (Each account's line kept from the last write while it has not changed and no mute in it has ended.)
                const Account& account = entry.second;
                if (now >= account.lineUntil) {
                    account.line = format(account, now);
                    account.lineUntil = account.mutedUntil > now ? account.mutedUntil : INT64_MAX;
                }
                text += account.line;
                text += '\n';
            }
            lock.unlock();
            std::string error;
            const bool ok = target.empty() || writeFile(target, text, error);
            lock.lock();
            if (!ok && writeError != error) {
                std::cerr << "[accounts] saving failed: " << error << " (kept in memory; tried again with the next change)" << std::endl;
            }
            writeError = ok ? std::string() : error;
            savedChanges = upTo;
            written.notify_all();
        }
    }
    bool Accounts::writeFile(const std::string& path, const std::string& text, std::string& error) {
        const std::string temporary = path + ".tmp";
        {
            std::ofstream file(temporary, std::ios::trunc);
            if (!file) {
                error = "cannot write " + temporary;
                return false;
            }
            file.write(text.data(), static_cast<std::streamsize>(text.size()));
            file.flush();
            if (!file) {
                error = "failed writing " + temporary;
                return false;
            }
        }
#ifdef _WIN32
        if (!MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            error = "cannot replace " + path + " (error " + std::to_string(GetLastError()) + ")";
            return false;
        }
#else
        if (std::rename(temporary.c_str(), path.c_str()) != 0) {
            error = "cannot replace " + path;
            return false;
        }
#endif
        return true;
    }
    void Accounts::flush() {
        std::unique_lock<std::mutex> lock(mutex);
        const uint64_t upTo = changes;
        written.wait(lock, [&] { return savedChanges >= upTo || !writer.joinable(); });
    }
    Accounts::~Accounts() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        if (writer.joinable()) {
            writer.join();
        }
    }

    Accounts::Result Accounts::login(const std::string& name, const std::string& password, bool createIfMissing, uint32_t birth, std::string& canonical,
                                     std::string& error) {
        if (!validName(name)) {
            return Result::BadFormat;
        }
        // What the hash is checked against, under the lock; the hashing (slow on purpose) without it.
        bool known = false;
        std::string salt, hash;
        {
            std::lock_guard<std::mutex> lock(mutex);
            auto found = accounts.find(key(name));
            if (found != accounts.end()) {
                if (found->second.lockedUntil > steadySeconds()) {
                    return Result::Locked;
                }
                known = true;
                salt = found->second.salt;
                hash = found->second.hash;
            }
        }
        if (!known) {
            if (!createIfMissing) {
                return Result::UnknownAccount;
            }
            if (!validPassword(password)) {
                return Result::BadFormat;
            }
            if (!validBirth(birth, static_cast<int64_t>(std::time(nullptr)))) {
                return Result::BadBirth;
            }
            if (ageOn(birth, static_cast<int64_t>(std::time(nullptr))) < MinAge) {
                return Result::TooYoung;
            }
            Account account;
            account.name = name;
            account.birth = birth;
            std::random_device random;
            std::string bytes;
            for (int i = 0; i < 16; i++) {
                bytes += static_cast<char>(random() & 0xFF);
            }
            account.salt = toHex(bytes);
            account.hash = stretch(account.salt, password);
            if (account.hash.empty()) {
                error = "no memory to hash the password";
                return Result::BadFormat;
            }
            account.created = static_cast<int64_t>(std::time(nullptr));
            std::lock_guard<std::mutex> lock(mutex);
            if (accounts.count(key(name)) != 0) {
                // Someone else's server registered the name meanwhile (a cluster): not this one's to take.
                return Result::BadPassword;
            }
            Account& kept = accounts[key(name)];
            kept = account;
            // (Kept for this run even if saving fails; the caller prints the error.)
            save(kept, error);
            canonical = name;
            return Result::Registered;
        }
        // A right password whose hash is old (SHA-256, or Argon2id at another cost) gets a new one at today's cost, also made
        // before taking the lock.
        bool upgrade = false;
        const bool right = checkPassword(salt, hash, password, upgrade);
        const std::string remade = right && upgrade ? stretch(salt, password) : std::string();
        std::lock_guard<std::mutex> lock(mutex);
        auto found = accounts.find(key(name));
        if (found == accounts.end()) {
            return Result::UnknownAccount;
        }
        Account& account = found->second;
        // (A hash changed meanwhile, by /passwd or another server, is not the one checked.)
        if (!right || account.hash != hash) {
            // Three wrong passwords in a row start a wait that doubles, up to a minute.
            account.failures++;
            if (account.failures >= 3) {
                account.lockedUntil = steadySeconds() + std::min(60.0, static_cast<double>(1 << std::min(account.failures - 2, 6)));
            }
            return Result::BadPassword;
        }
        account.failures = 0;
        account.lockedUntil = 0.0;
        canonical = account.name;
        if (!remade.empty()) {
            account.hash = remade;
            save(account, error);
        }
        // (No date yet, an account from before it was asked: ageOn says -1, and the date is asked for at the wallet.)
        if (account.birth != 0 && ageOn(account.birth, static_cast<int64_t>(std::time(nullptr))) < MinAge) {
            return Result::TooYoung;
        }
        return Result::Ok;
    }
}
