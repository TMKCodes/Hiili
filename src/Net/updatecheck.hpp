#pragma once

#include <functional>
#include <memory>
#include <string>

namespace Tomulo {
    namespace Net {
        // Telling players and server owners that a newer Hiili is out (the Cyber Resilience Act's update notification, see
        // docs/cra/). The client checks once when it starts, the server when it starts and then once a day; both read a small
        // JSON file over HTTPS and send nothing about the player (a plain GET, no cookies, no identifiers):
        //   {"client": {"version": "1.7.2", "security": true, "notes": "Fixes ..."},
        //    "server": {"version": "1.7.2", "security": false, "notes": "..."}}
        // Published with every release (docs/cra/update-manifest.md). The download is always Net::DownloadUrl, never an
        // address from the file. Turned off on the client's Esc, CREDITS page (CHECK FOR UPDATES, kept in hiili-options.txt),
        // and by --no-update-check on the client and the server.
        constexpr const char* UpdateManifestUrl = "https://hiili.hoosat.fi/latest.json";
        // Kept from the file's notes at most (printable ASCII only, the rest dropped).
        constexpr size_t MaxUpdateNotes = 160;

        struct UpdateInfo {
            std::string version;
            // The release fixes a vulnerability: say so, and say it louder.
            bool security = false;
            std::string notes;
        };

        // -1, 0 or 1 as a is older than, the same as or newer than b, by dotted numbers ("1.10.0" > "1.9.3"; a missing part
        // is 0). Anything after the numbers ("1.7.1-cd402e6") is ignored. False in valid when either has no leading number.
        int compareVersions(const std::string& a, const std::string& b, bool* valid = nullptr);
        // The entry for product ("client" or "server") in a manifest. False when it is not JSON, has no such entry, or the
        // version is not a dotted number.
        bool parseUpdateManifest(const std::string& json, const std::string& product, UpdateInfo& out);

        // One check in a thread of its own (the request can take seconds): the game goes on meanwhile. The thread is detached
        // and owns its state together with this object, so destroying the check, or quitting, never waits for the network.
        class UpdateCheck {
        public:
            // product: "client" or "server"; current: this build's version (Net::gameVersion()). repeatHours > 0 checks again
            // that often (the server). onNewer, if given, is called from the check's thread once per newer version found.
            void start(const std::string& product, const std::string& current, int repeatHours = 0,
                       std::function<void(const UpdateInfo&)> onNewer = nullptr);
            // Lets a running thread finish without reporting anything more (the player turned the check off).
            void stop();
            // A newer version has been found: true and its info.
            bool newer(UpdateInfo& out) const;
            bool running() const;

        private:
            struct State;
            std::shared_ptr<State> state;
        };
    }
}
