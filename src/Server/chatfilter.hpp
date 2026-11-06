#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Tomulo {
    // The words a server does not allow in the chat or in a new account's name (Server::handleChat, the Hello of a new account).
    // They live in a text file the admins edit (chatfilter.txt next to the accounts by default, --chat-filter), one a line, with a
    // "mode" line: mask shows a word found as ***, block does not send the line at all. The server reads the file again when it
    // changes, and /filter changes it from the game.
    //
    // A word is found however it is written: capitals and the Finnish letters (ä is a, ö is o) don't count, nor the usual
    // stand-ins (4 or @ for a, 3 for e, 1 ! | or l for i, 0 for o, 5 or $ for s, 7 or + for t, 8 for b, 9 for g), letters said
    // again (fuuuck), or letters spaced out or split by dots and dashes (f u c k, f.u.c.k, fu ck). How a line of the file
    // matches:
    //   word    the word on its own
    //   word*   words that begin with it
    //   *word   words that end with it
    //   *word*  anywhere, inside other words and across spaces too (only for words never part of an innocent one)
    // Used on the server's main thread only.
    class ChatFilter {
        public:
            enum class Mode { Mask, Block };
            enum class Kind : uint8_t { Whole, Prefix, Suffix, Anywhere };

            explicit ChatFilter(const std::string& path = std::string());
            void setPath(const std::string& newPath);
            const std::string& getPath() const { return path; }
            // Reads the file; a missing one is written with a starter list first. False and an error text if it cannot be read
            // (the words stay as they were).
            bool load(std::string& error);
            // Reads the file again if it changed since it was read (true then; error set if that failed).
            bool reloadIfChanged(std::string& error);

            // A chat line: true if no word of the list is in it. Otherwise masked is the line with each word found as stars, and
            // found the first word found (as the list writes it).
            bool check(const std::string& text, std::string& masked, std::string& found) const;
            // A name for a new account: true if allowed. Split at capitals too (BigBadWord), as names have no spaces.
            bool nameAllowed(const std::string& name, std::string& found) const;

            Mode mode() const { return currentMode; }
            static const char* modeName(Mode mode) { return mode == Mode::Mask ? "mask" : "block"; }
            size_t size() const { return entries.size(); }
            // Change the file (keeping its other lines and comments) and the words in use. False: nothing to change (the
            // mode it is, a word already there or not there, one that is not a word), or the file could not be written
            // (error set; the change holds for this run then).
            bool setMode(Mode mode, std::string& error);
            bool add(const std::string& word, std::string& error);
            bool remove(const std::string& word, std::string& error);

            // A letter as it is compared (0: it splits words; a stand-in for a letter becomes that letter). Exposed for tests.
            static char fold(unsigned char c);
        private:
            struct Run {
                char letter = 0;
                int count = 0;
                // The run's first and last character in the line checked.
                size_t first = 0;
                size_t last = 0;
            };
            struct Entry {
                std::string text;
                Kind kind = Kind::Whole;
                std::vector<Run> runs;
            };
            std::string path;
            std::vector<Entry> entries;
            Mode currentMode = Mode::Mask;
            int64_t readTime = 0;
            uint64_t readSize = 0;
            double nextLook = 0.0;
            // A line of the file as an entry (false: not a word).
            static bool parseEntry(const std::string& line, Entry& entry);
            // What the list holds, as the file would write it (lower case; Finnish letters as UTF-8).
            static std::string entryKey(const std::string& word);
            bool scan(const std::string& text, bool splitCapitals, std::vector<std::pair<size_t, size_t>>* spans, std::string* found) const;
            bool rewrite(const std::vector<std::string>& lines, std::string& error);
            bool readLines(std::vector<std::string>& lines) const;
            void stamp();
    };
}
