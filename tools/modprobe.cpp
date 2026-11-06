// hiili_modprobe: moderation (Server/servermoderation.cpp, Server/chatfilter.hpp) on a real server, as real network clients. An admin
// and a player meet; the probe checks: the chat filter masks a word, and blocks the line in block mode; /mute stops the player's
// chat, tells them for how long, and lasts through logging out and in; /unmute ends it; a player's /report reaches the admin, is
// limited, and /reports shows it with what the reported player said; a new account with a filtered name is refused.
//
//   hiili_modprobe HOST PORT NAME PASSWORD
//
// NAME must be an admin of that server (register it by running this once, stop the server, add " admin" after the created time on
// its line in the accounts file, start the server again). NAME_m is the player (registered on the first run). The probe leaves the
// filter in mask mode, NAME_m unmuted, and its reports in that server's reports.txt.
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {
    using namespace Tomulo;
    int failures = 0;
    void check(const std::string& what, bool ok) {
        std::printf("  %-68s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        std::fflush(stdout);
        if (!ok) failures++;
    }

    struct Seen {
        NetClient net;
        std::string name;
        // Every chat line heard since the last clear, as "name: text".
        std::vector<std::string> heard;
        void pump(double frame) {
            if (!net.isConnected()) return;
            net.advanceClock(frame);
            net.service();
            for (const NetClient::WorldEvent& event : net.takeWorldEvents()) {
                if (event.type == NetClient::WorldEvent::Type::Chat) {
                    heard.push_back(event.chat.name + ": " + event.chat.text);
                }
            }
        }
        bool heardWith(const std::string& part) const {
            for (const std::string& line : heard) {
                if (line.find(part) != std::string::npos) return true;
            }
            return false;
        }
    };

    std::vector<Seen*> everyone;
    bool until(double seconds, const std::function<bool()>& done) {
        const auto start = std::chrono::steady_clock::now();
        auto last = start;
        double sendDue = 0.0;
        while (true) {
            const auto now = std::chrono::steady_clock::now();
            const double frame = std::chrono::duration<double>(now - last).count();
            last = now;
            sendDue += frame;
            for (Seen* seen : everyone) {
                seen->pump(frame);
                if (sendDue >= 0.05 && seen->net.isConnected()) {
                    Tomulo::PlayerInput input;
                    seen->net.sendInput(input);
                }
            }
            if (sendDue >= 0.05) sendDue = 0.0;
            if (done()) return true;
            if (std::chrono::duration<double>(now - start).count() >= seconds) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    void wait(double seconds) {
        until(seconds, [] { return false; });
    }
    // A line, and the wait the server asks between them (Server::handleChat).
    void say(Seen& seen, const std::string& text) {
        seen.net.sendChat(text);
        wait(0.45);
    }
    bool hears(Seen& seen, const std::string& part, double seconds = 3.0) {
        return until(seconds, [&] { return seen.heardWith(part); });
    }
    void clearAll() {
        for (Seen* seen : everyone) seen->heard.clear();
    }
    std::string connect(Seen& seen, const std::string& host, int port, const std::string& name, const std::string& password) {
        seen.name = name;
        try {
            seen.net.connect(host, static_cast<uint16_t>(port), name, password, true, 20000101, 15.0);
        } catch (const std::exception& error) {
            return error.what();
        }
        everyone.push_back(&seen);
        return std::string();
    }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::printf("usage: hiili_modprobe HOST PORT NAME PASSWORD\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port = std::atoi(argv[2]);
    const std::string name = argv[3];
    const std::string password = argv[4];
    const std::string playerName = name + "_m";

    Seen admin;
    Seen player;
    std::string error = connect(admin, host, port, name, password);
    if (!error.empty()) {
        std::printf("could not connect %s: %s\n", name.c_str(), error.c_str());
        return 1;
    }
    error = connect(player, host, port, playerName, password);
    if (!error.empty()) {
        std::printf("could not connect %s: %s\n", playerName.c_str(), error.c_str());
        return 1;
    }
    wait(2.0);
    say(admin, "/filter");
    if (!hears(admin, "Chat filter:")) {
        std::printf("%s is not an admin of this server (or it has no /filter): see the top of tools/modprobe.cpp\n", name.c_str());
        return 1;
    }
    // Leftovers of an earlier run.
    say(admin, "/unmute " + playerName);
    say(admin, "/filter mask");
    // Within earshot.
    say(admin, "/tp " + playerName);
    wait(2.0);

    std::printf("chat filter\n");
    clearAll();
    say(player, "hello there");
    check("a clean line is heard as it was", hears(admin, playerName + ": hello there"));
    clearAll();
    say(player, "what the fuuuck man");
    check("a filtered word is masked for the others", hears(admin, playerName + ": what the ****** man"));
    check("and for the one who said it", hears(player, playerName + ": what the ****** man"));
    clearAll();
    say(player, "you are a $h1t");
    check("stand-ins for letters are seen through", hears(admin, playerName + ": you are a ****"));
    clearAll();
    say(player, "the class went to Scunthorpe");
    check("innocent words are left alone", hears(admin, playerName + ": the class went to Scunthorpe"));
    clearAll();
    say(admin, "/filter test f.u.c.k");
    check("/filter test shows what it does", hears(admin, "Masked") && admin.heardWith("*******"));
    clearAll();
    say(admin, "/filter block");
    wait(0.3);
    say(player, "oh shit");
    check("block mode: the player is told the line was not sent", hears(player, "Not sent"));
    check("block mode: nobody hears it", !admin.heardWith("oh "));
    say(admin, "/filter mask");

    std::printf("mute\n");
    clearAll();
    say(admin, "/mute " + playerName + " 5 spamming the chat");
    check("the player is told for how long and why", hears(player, "muted you for 5 minutes: spamming the chat"));
    check("the admin is told", admin.heardWith("Muted " + playerName + " for 5 minutes"));
    clearAll();
    say(player, "can you hear me");
    check("a muted player is told how long is left", hears(player, "You are muted for 5 minutes more: spamming the chat"));
    check("nobody hears a muted player", !admin.heardWith("can you hear me"));
    clearAll();
    say(admin, "/mutes");
    check("/mutes lists them", hears(admin, playerName + " (5 minutes)"));
    // Out and back in: the mute is on the account.
    player.net.disconnect();
    wait(1.5);
    for (auto it = everyone.begin(); it != everyone.end(); ++it) {
        if (*it == &player) {
            everyone.erase(it);
            break;
        }
    }
    Seen again;
    error = connect(again, host, port, playerName, password);
    check("the player logs in again", error.empty());
    wait(2.0);
    say(admin, "/tp " + playerName);
    wait(1.5);
    clearAll();
    say(again, "back again");
    check("still muted after logging in again", hears(again, "You are muted for"));
    check("still not heard", !admin.heardWith("back again"));
    clearAll();
    say(admin, "/unmute " + playerName);
    check("/unmute tells the player", hears(again, "You can chat again"));
    say(again, "free at last");
    check("and they are heard again", hears(admin, playerName + ": free at last"));

    std::printf("reports\n");
    clearAll();
    say(again, "/report " + name + " chat said rude things");
    hears(again, "report");
    const bool repeated = again.heardWith("a moment ago");
    if (repeated) {
        // Run again within Server::ReportSameSeconds: the same pair can't report each other yet, which is the limit working.
        check("a run soon after the last: the same player can't be reported again yet", true);
    } else {
        check("the reporter is thanked with the report's number", again.heardWith("Thank you: your report #"));
        check("the admin online is told", hears(admin, "reported " + name + " for chat (said rude things)"));
        clearAll();
        say(again, "/report " + name + " griefing");
        check("a second report at once must wait", hears(again, "Wait "));
    }
    clearAll();
    say(again, "/report " + name + " nonsense");
    check("an unknown reason gets the usage", hears(again, "Usage: /report"));
    clearAll();
    say(admin, "/report " + playerName + " chat testing the log");
    check("the admin can report too", hears(admin, repeated ? "a moment ago" : "Thank you: your report #"));
    clearAll();
    say(admin, "/reports");
    check("/reports lists the last ones", hears(admin, "reported " + playerName + " for chat") && admin.heardWith("The last reports"));
    std::string number;
    for (const std::string& line : admin.heard) {
        const size_t at = line.find("#");
        if (line.find("reported " + playerName) != std::string::npos && at != std::string::npos) {
            number = line.substr(at, line.find(' ', at) - at);
        }
    }
    clearAll();
    say(admin, "/reports " + number);
    check("/reports " + number + " has the reported player's last lines", hears(admin, "free at last") && admin.heardWith("(muted) back again"));
    check("and where they were", admin.heardWith(playerName + ": playing here, at x "));

    std::printf("names\n");
    {
        Seen bad;
        std::mt19937 random(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
        const std::string badName = "Fuck" + std::to_string(random() % 100000);
        const std::string refused = connect(bad, host, port, badName, password);
        check("a new account with a filtered name is refused (" + badName + ")", refused.find("not allowed") != std::string::npos);
        if (!refused.empty()) std::printf("    (%s)\n", refused.c_str());
    }

    again.net.disconnect();
    admin.net.disconnect();
    wait(0.5);
    std::printf("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
