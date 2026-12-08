// Update probe: the update check's version order and manifest reading (Net/updatecheck.hpp), no network. With --live it also
// fetches the published manifest (Net::UpdateManifestUrl) and says what a client and a server of this build would be told.
#include "Net/http.hpp"
#include "Net/protocol.hpp"
#include "Net/updatecheck.hpp"

#include <cstring>
#include <iostream>
#include <string>

using namespace Tomulo::Net;

static int failures = 0;

static void check(bool ok, const std::string& what) {
    std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
    if (!ok) {
        failures++;
    }
}

int main(int argc, char* argv[]) {
    bool valid = false;
    check(compareVersions("1.7.2", "1.7.1") == 1, "1.7.2 is newer than 1.7.1");
    check(compareVersions("1.10.0", "1.9.3") == 1, "1.10.0 is newer than 1.9.3 (numbers, not text)");
    check(compareVersions("1.7", "1.7.0") == 0, "1.7 is 1.7.0");
    check(compareVersions("1.7.1-cd402e6-modified", "1.7.1") == 0, "the commit after the numbers is ignored");
    check(compareVersions("2.0.0", "10.0.0") == -1, "2.0.0 is older than 10.0.0");
    compareVersions("v1.7.2", "1.7.1", &valid);
    check(!valid, "\"v1.7.2\" is not a version");
    compareVersions("1.7.2", "?", &valid);
    check(!valid, "an unknown build version (\"?\") compares as not valid");
    compareVersions("99999999999.0", "1.0", &valid);
    check(!valid, "a part of ten digits or more is not a version");

    UpdateInfo info;
    const std::string manifest = R"({"client": {"version": "1.7.2", "security": true, "notes": "Fixes a crash\u0007 on bad packets"},
                                     "server": {"version": "1.8.0"}})";
    check(parseUpdateManifest(manifest, "client", info) && info.version == "1.7.2" && info.security && info.notes == "Fixes a crash on bad packets",
          "client entry: version, security, notes (control characters dropped)");
    check(parseUpdateManifest(manifest, "server", info) && info.version == "1.8.0" && !info.security && info.notes.empty(),
          "server entry: security and notes optional");
    check(!parseUpdateManifest(manifest, "launcher", info), "no entry for another product");
    check(!parseUpdateManifest("<html>404</html>", "client", info), "not JSON");
    check(!parseUpdateManifest(R"({"client": {"version": 172}})", "client", info), "version that is not a string");
    check(!parseUpdateManifest(R"({"client": {"version": "latest"}})", "client", info), "version that is not a number");
    check(!parseUpdateManifest(R"({"client": {"version": "1.7.2", "security": "yes"}})", "client", info) || !info.security,
          "security that is not true stays false");
    const std::string longNotes(1000, 'x');
    check(parseUpdateManifest(R"({"client": {"version": "1.7.2", "notes": ")" + longNotes + "\"}}", "client", info) &&
              info.notes.size() == MaxUpdateNotes,
          "notes cut to MaxUpdateNotes");

    if (argc > 1 && std::strcmp(argv[1], "--live") == 0) {
        int status = 0;
        std::string response, error;
        std::cout << "\nGET " << UpdateManifestUrl << std::endl;
        if (!httpRequest("GET", UpdateManifestUrl, nullptr, 10, status, response, error)) {
            std::cout << "no answer: " << error << std::endl;
        } else {
            std::cout << "HTTP " << status << std::endl;
            for (const char* product : {"client", "server"}) {
                if (status == 200 && parseUpdateManifest(response, product, info)) {
                    std::cout << product << ": " << info.version << (info.security ? " (security fix)" : "")
                              << (compareVersions(info.version, gameVersion()) > 0 ? ", newer than this build " : ", not newer than this build ")
                              << gameVersion() << std::endl;
                } else {
                    std::cout << product << ": no valid entry" << std::endl;
                }
            }
        }
    }
    std::cout << (failures == 0 ? "\nall passed" : "\nFAILED: " + std::to_string(failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
