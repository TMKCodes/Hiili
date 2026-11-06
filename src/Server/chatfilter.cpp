#include "chatfilter.hpp"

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
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace Tomulo {
    namespace {
        // What a server starts with: the words most often aimed at someone, in English and Finnish. The admins make it theirs.
        const char* StarterFile =
            "# Hiili chat filter. Every chat line, and the name of every new account, is checked against these words.\n"
            "#\n"
            "# mode mask: a word found shows as ***.  mode block: the line is not sent at all (the player is told why).\n"
            "mode mask\n"
            "#\n"
            "# One word a line. Capitals and the usual tricks don't count: 4 or @ for a, 3 for e, 1 ! | or l for i, 0 for o,\n"
            "# 5 or $ for s, 7 or + for t, 8 for b, 9 for g, letters said again (fuuuck), letters spaced out or split by dots\n"
            "# (f u c k, f.u.c.k, fu ck). The letters a and o stand for ä, å and ö too.\n"
            "#   word    the word on its own\n"
            "#   word*   words that begin with it (word, words, wordy)\n"
            "#   *word   words that end with it\n"
            "#   *word*  anywhere, inside other words and across spaces too: only for words that are never part of an innocent one\n"
            "#\n"
            "# The server reads this file again a few seconds after it is saved. In the game, admins have /filter.\n"
            "*fuck*\n"
            "shit\n"
            "shits\n"
            "shitty\n"
            "shithead*\n"
            "bullshit*\n"
            "cunt*\n"
            "bitch*\n"
            "asshole*\n"
            "ass\n"
            "arsehole*\n"
            "bastard*\n"
            "dick\n"
            "dickhead*\n"
            "wanker*\n"
            "twat*\n"
            "whore*\n"
            "slut*\n"
            "fag\n"
            "fags\n"
            "faggot*\n"
            "*nigger*\n"
            "nigga*\n"
            "retard\n"
            "retards\n"
            "retarded\n"
            "kys\n"
            "kike*\n"
            "tranny\n"
            "vittu*\n"
            "*vittu\n"
            "huora*\n"
            "kyrpä*\n"
            "mulkku*\n"
            "paska*\n"
            "neekeri*\n"
            "ryssä*\n";

        bool soft(unsigned char c) {
            return c == '$' || c == '@' || c == '!' || c == '|' || c == '+' || (c >= '0' && c <= '9');
        }
        bool lowerLetter(unsigned char c) {
            return (c >= 'a' && c <= 'z') || c == 0xE4 || c == 0xE5 || c == 0xF6;
        }
        bool upperLetter(unsigned char c) {
            return (c >= 'A' && c <= 'Z') || c == 0xC4 || c == 0xC5 || c == 0xD6;
        }
        std::string trim(const std::string& text) {
            const size_t start = text.find_first_not_of(" \t\r\n");
            if (start == std::string::npos) {
                return std::string();
            }
            return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
        }
        // UTF-8 ä ö å Ä Ö Å (the file is most likely saved so) as the one byte of Latin-1 a chat line has them in.
        std::string latin1(const std::string& text) {
            std::string out;
            for (size_t i = 0; i < text.size(); i++) {
                const unsigned char c = static_cast<unsigned char>(text[i]);
                if (c == 0xC3 && i + 1 < text.size()) {
                    out += static_cast<char>(static_cast<unsigned char>(text[i + 1]) + 0x40);
                    i++;
                } else {
                    out += static_cast<char>(c);
                }
            }
            return out;
        }
        std::string lowerAscii(std::string text) {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }
        double steadySeconds() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
    }

    char ChatFilter::fold(unsigned char c) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<unsigned char>(c - 'A' + 'a');
        }
        if (c >= 'a' && c <= 'z') {
            return c == 'l' ? 'i' : static_cast<char>(c);
        }
        switch (c) {
            case 0xC4: case 0xE4: case 0xC5: case 0xE5: case '4': case '@': return 'a';
            case 0xD6: case 0xF6: case '0': return 'o';
            case '1': case '!': case '|': return 'i';
            case '3': return 'e';
            case '5': case '$': return 's';
            case '7': case '+': return 't';
            case '8': return 'b';
            case '9': return 'g';
            case '2': case '6': return static_cast<char>(c);
            default: return 0;
        }
    }

    ChatFilter::ChatFilter(const std::string& path) : path{path} {
    }
    void ChatFilter::setPath(const std::string& newPath) {
        path = newPath;
    }

    std::string ChatFilter::entryKey(const std::string& word) {
        return lowerAscii(trim(word));
    }

    bool ChatFilter::parseEntry(const std::string& raw, Entry& entry) {
        std::string line = trim(raw);
        if (line.empty() || line[0] == '#' || line == "mode" || line.compare(0, 5, "mode ") == 0) {
            return false;
        }
        entry = Entry();
        entry.text = entryKey(line);
        const bool front = line.front() == '*';
        const bool back = line.size() > 1 && line.back() == '*';
        if (front) line.erase(0, 1);
        if (back) line.pop_back();
        entry.kind = front && back ? Kind::Anywhere : front ? Kind::Suffix : back ? Kind::Prefix : Kind::Whole;
        const std::string letters = latin1(line);
        size_t position = 0;
        for (unsigned char c : letters) {
            const char folded = fold(c);
            if (folded == 0) {
                // (Words with a space in them are found across the space, as *word* is.)
                entry.kind = Kind::Anywhere;
                continue;
            }
            if (!entry.runs.empty() && entry.runs.back().letter == folded) {
                entry.runs.back().count++;
            } else {
                Run run;
                run.letter = folded;
                run.count = 1;
                run.first = run.last = position;
                entry.runs.push_back(run);
            }
            position++;
        }
        return !entry.runs.empty();
    }

    bool ChatFilter::readLines(std::vector<std::string>& lines) const {
        lines.clear();
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            return false;
        }
        for (std::string line; std::getline(file, line);) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            lines.push_back(line);
        }
        return true;
    }

    void ChatFilter::stamp() {
        std::error_code code;
        const auto when = std::filesystem::last_write_time(path, code);
        readTime = code ? 0 : static_cast<int64_t>(when.time_since_epoch().count());
        const auto bytes = std::filesystem::file_size(path, code);
        readSize = code ? 0 : static_cast<uint64_t>(bytes);
    }

    bool ChatFilter::load(std::string& error) {
        std::vector<std::string> lines;
        if (path.empty()) {
            std::istringstream in(StarterFile);
            for (std::string line; std::getline(in, line);) {
                lines.push_back(line);
            }
        } else {
            std::error_code code;
            if (!std::filesystem::exists(path, code)) {
                std::ofstream file(path, std::ios::binary | std::ios::trunc);
                file << StarterFile;
                if (!file) {
                    error = "cannot write " + path;
                    return false;
                }
            }
            if (!readLines(lines)) {
                error = "cannot read " + path;
                return false;
            }
        }
        std::vector<Entry> read;
        Mode mode = Mode::Mask;
        for (const std::string& line : lines) {
            const std::string text = lowerAscii(trim(line));
            if (text.compare(0, 5, "mode ") == 0) {
                mode = trim(text.substr(5)) == "block" ? Mode::Block : Mode::Mask;
                continue;
            }
            Entry entry;
            if (parseEntry(line, entry)) {
                read.push_back(std::move(entry));
            }
        }
        entries = std::move(read);
        currentMode = mode;
        if (!path.empty()) {
            stamp();
        }
        nextLook = steadySeconds() + 3.0;
        return true;
    }

    bool ChatFilter::reloadIfChanged(std::string& error) {
        const double now = steadySeconds();
        if (path.empty() || now < nextLook) {
            return false;
        }
        nextLook = now + 3.0;
        std::error_code code;
        const auto when = std::filesystem::last_write_time(path, code);
        if (code) {
            return false;
        }
        const auto bytes = std::filesystem::file_size(path, code);
        if (code || (static_cast<int64_t>(when.time_since_epoch().count()) == readTime && static_cast<uint64_t>(bytes) == readSize)) {
            return false;
        }
        load(error);
        return true;
    }

    bool ChatFilter::rewrite(const std::vector<std::string>& lines, std::string& error) {
        std::vector<Entry> read;
        for (const std::string& line : lines) {
            Entry entry;
            if (parseEntry(line, entry)) {
                read.push_back(std::move(entry));
            }
        }
        entries = std::move(read);
        if (path.empty()) {
            return true;
        }
        const std::string temporary = path + ".tmp";
        {
            std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
            for (const std::string& line : lines) {
                file << line << "\n";
            }
            file.flush();
            if (!file) {
                error = "cannot write " + temporary;
                return false;
            }
        }
#ifdef _WIN32
        if (!MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            error = "cannot replace " + path;
            return false;
        }
#else
        if (std::rename(temporary.c_str(), path.c_str()) != 0) {
            error = "cannot replace " + path;
            return false;
        }
#endif
        stamp();
        return true;
    }

    bool ChatFilter::setMode(Mode mode, std::string& error) {
        if (mode == currentMode) {
            return false;
        }
        currentMode = mode;
        std::vector<std::string> lines;
        readLines(lines);
        const std::string wanted = std::string("mode ") + modeName(mode);
        bool replaced = false;
        for (std::string& line : lines) {
            const std::string text = lowerAscii(trim(line));
            if (text == "mode" || text.compare(0, 5, "mode ") == 0) {
                line = wanted;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            // After the comments at the top.
            size_t at = 0;
            while (at < lines.size() && (trim(lines[at]).empty() || trim(lines[at])[0] == '#')) {
                at++;
            }
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at), wanted);
        }
        rewrite(lines, error);
        return true;
    }

    bool ChatFilter::add(const std::string& word, std::string& error) {
        Entry entry;
        if (!parseEntry(word, entry)) {
            return false;
        }
        for (const Entry& known : entries) {
            if (known.text == entry.text) {
                return false;
            }
        }
        std::vector<std::string> lines;
        readLines(lines);
        lines.push_back(entry.text);
        rewrite(lines, error);
        return true;
    }

    bool ChatFilter::remove(const std::string& word, std::string& error) {
        const std::string key = entryKey(word);
        std::vector<std::string> lines;
        if (!readLines(lines) && path.empty()) {
            std::istringstream in(StarterFile);
            for (std::string line; std::getline(in, line);) {
                lines.push_back(line);
            }
        }
        const size_t before = lines.size();
        lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const std::string& line) {
                        Entry entry;
                        return parseEntry(line, entry) && entry.text == key;
                    }),
                    lines.end());
        if (lines.size() == before) {
            return false;
        }
        rewrite(lines, error);
        return true;
    }

    namespace {
        struct Letter {
            char folded;
            size_t position;
        };
        template <typename Run>
        std::vector<Run> runsOf(const std::vector<Letter>& letters, size_t from, size_t to) {
            std::vector<Run> runs;
            for (size_t i = from; i < to; i++) {
                if (!runs.empty() && runs.back().letter == letters[i].folded) {
                    runs.back().count++;
                    runs.back().last = letters[i].position;
                } else {
                    Run run;
                    run.letter = letters[i].folded;
                    run.count = 1;
                    run.first = run.last = letters[i].position;
                    runs.push_back(run);
                }
            }
            return runs;
        }
        // The word's runs over the line's from at: the same letters in order, each said at least as many times.
        template <typename Run>
        bool runsAt(const std::vector<Run>& line, size_t at, const std::vector<Run>& word) {
            if (at + word.size() > line.size()) {
                return false;
            }
            for (size_t k = 0; k < word.size(); k++) {
                if (line[at + k].letter != word[k].letter || line[at + k].count < word[k].count) {
                    return false;
                }
            }
            return true;
        }
    }

    bool ChatFilter::scan(const std::string& text, bool nameMode, std::vector<std::pair<size_t, size_t>>* spans, std::string* found) const {
        if (entries.empty()) {
            return false;
        }
        // The words of the line: what is between the characters that split words (and, in a name, before a capital after a small
        // letter), each letter folded, with where it was.
        std::vector<Letter> letters;
        struct Word {
            size_t from = 0, to = 0;
        };
        std::vector<Word> words;
        for (size_t i = 0; i < text.size(); i++) {
            const unsigned char c = static_cast<unsigned char>(text[i]);
            const char folded = fold(c);
            const bool split = folded == 0 || (nameMode && i > 0 && upperLetter(c) && lowerLetter(static_cast<unsigned char>(text[i - 1])));
            if (split && !words.empty() && words.back().to == letters.size() && words.back().to > words.back().from) {
                // (Closed: the next letter starts a new word.)
                words.push_back(Word{letters.size(), letters.size()});
            }
            if (folded == 0) {
                continue;
            }
            if (words.empty()) {
                words.push_back(Word{0, 0});
            }
            letters.push_back(Letter{folded, i});
            words.back().to = letters.size();
        }
        while (!words.empty() && words.back().to == words.back().from) {
            words.pop_back();
        }
        bool any = false;
        auto hit = [&](const Entry& entry, size_t first, size_t last) {
            if (!any && found != nullptr) {
                *found = entry.text;
            }
            any = true;
            if (spans != nullptr) {
                spans->push_back({first, last});
            }
        };
        // A stretch of letters checked as one word (whole, start, end).
        auto checkWord = [&](size_t from, size_t to, bool wholeOnly) {
            if (to <= from) {
                return;
            }
            // As written, and without stand-ins or digits at its ends ("$hit" is a word, so is "shit!" and "shit123").
            size_t trimFrom = from, trimTo = to;
            while (trimFrom < trimTo && soft(static_cast<unsigned char>(text[letters[trimFrom].position]))) trimFrom++;
            while (trimTo > trimFrom && soft(static_cast<unsigned char>(text[letters[trimTo - 1].position]))) trimTo--;
            const size_t first = letters[from].position, last = letters[to - 1].position;
            // (Each end trimmed or not: "$hit!" is "$hit".)
            for (int pass = 0; pass < 4; pass++) {
                const size_t a = (pass & 1) != 0 ? trimFrom : from, b = (pass & 2) != 0 ? trimTo : to;
                if (b <= a || (pass != 0 && a == from && b == to) || (pass == 3 && (a == from || b == to))) {
                    continue;
                }
                const std::vector<Run> runs = runsOf<Run>(letters, a, b);
                for (const Entry& entry : entries) {
                    const size_t n = entry.runs.size();
                    bool match = false;
                    switch (entry.kind) {
                        case Kind::Whole: match = runs.size() == n && runsAt(runs, 0, entry.runs); break;
                        case Kind::Prefix: match = !wholeOnly && runsAt(runs, 0, entry.runs); break;
                        case Kind::Suffix: match = !wholeOnly && runs.size() >= n && runsAt(runs, runs.size() - n, entry.runs); break;
                        case Kind::Anywhere: break;
                    }
                    if (match) {
                        hit(entry, first, last);
                        return;
                    }
                }
            }
        };
        // Any word of the list (or only those meant to be found anywhere) inside a stretch of letters.
        auto checkInside = [&](size_t from, size_t to, bool anywhereOnly) {
            if (to <= from) {
                return;
            }
            const std::vector<Run> runs = runsOf<Run>(letters, from, to);
            for (const Entry& entry : entries) {
                if (anywhereOnly && entry.kind != Kind::Anywhere) {
                    continue;
                }
                for (size_t at = 0; at + entry.runs.size() <= runs.size(); at++) {
                    if (runsAt(runs, at, entry.runs)) {
                        hit(entry, runs[at].first, runs[at + entry.runs.size() - 1].last);
                        if (spans == nullptr) {
                            return;
                        }
                        at += entry.runs.size() - 1;
                    }
                }
            }
        };
        for (size_t w = 0; w < words.size(); w++) {
            checkWord(words[w].from, words[w].to, false);
            // A word split in two (fu ck, sh-it): the two together, as a whole word only.
            if (w + 1 < words.size()) {
                checkWord(words[w].from, words[w + 1].to, true);
            }
            if (any && spans == nullptr) {
                return true;
            }
        }
        // Letters one by one (f u c k, f.u.c.k): three or more single letters in a row are read as one, and any word of the list in
        // them counts.
        for (size_t w = 0; w < words.size();) {
            size_t end = w;
            while (end < words.size() && words[end].to - words[end].from == 1) end++;
            if (end - w >= 3) {
                checkInside(words[w].from, words[end - 1].to, false);
            }
            w = end > w ? end : w + 1;
        }
        // The words meant to be found anywhere, in all of the line's letters together (across spaces and inside other words).
        checkInside(0, letters.size(), true);
        // A name is one word, whatever splits it (Big_Bad.Word).
        if (nameMode && words.size() > 1) {
            checkWord(0, letters.size(), false);
        }
        return any;
    }

    bool ChatFilter::check(const std::string& text, std::string& masked, std::string& found) const {
        std::vector<std::pair<size_t, size_t>> spans;
        found.clear();
        if (!scan(text, false, &spans, &found)) {
            masked = text;
            return true;
        }
        masked = text;
        for (const auto& span : spans) {
            for (size_t i = span.first; i <= span.second && i < masked.size(); i++) {
                if (masked[i] != ' ') {
                    masked[i] = '*';
                }
            }
        }
        return false;
    }

    bool ChatFilter::nameAllowed(const std::string& name, std::string& found) const {
        found.clear();
        return !scan(name, true, nullptr, &found);
    }
}
