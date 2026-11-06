// hiili_friendprobe: friends, blocks and private messages (Server/serverfriends.cpp) on a real cluster of two servers, as real
// network clients. A and C play on the first server, B on the second. The probe checks: /friend add needs no accepting and
// tells the other; the friends list says who is online, on either server; /msg reaches a player on the other server and on this
// one, /r answers, and both go through the chat filter; blocking hides the blocked one's messages, chat and friend requests, and
// shows the one who blocked them as offline to them; /unblock undoes it; leaving shows a friend offline; and the lists are kept
// on the account, so they are there when A logs in again on the other server.
//
//   HiiliServer --world w0.txt --accounts a0.txt --fixed-spawn --port 7777 --cluster 127.0.0.1:7777,127.0.0.1:7778 --node 0 --cluster-key KEY
//   HiiliServer --world w1.txt --accounts a1.txt --fixed-spawn --port 7778 --cluster 127.0.0.1:7777,127.0.0.1:7778 --node 1 --cluster-key KEY
//   hiili_friendprobe 127.0.0.1 7777 7778
//
// New accounts (fpNNNNa, fpNNNNb, fpNNNNc) are registered on every run.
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
        std::printf("  %-76s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        std::fflush(stdout);
        if (!ok) failures++;
    }

    struct Seen {
        NetClient net;
        std::string name;
        // Chat lines heard ("name: text"), private messages ("from NAME: text" / "to NAME: text") since the last clear, and
        // the friends list as last sent.
        std::vector<std::string> heard;
        std::vector<std::string> whispers;
        Net::FriendsMessage friends;
        int friendLists = 0;
        void pump(double frame) {
            if (!net.isConnected()) return;
            net.advanceClock(frame);
            net.service();
            for (const NetClient::WorldEvent& event : net.takeWorldEvents()) {
                if (event.type == NetClient::WorldEvent::Type::Chat) {
                    heard.push_back(event.chat.name + ": " + event.chat.text);
                } else if (event.type == NetClient::WorldEvent::Type::Whisper) {
                    whispers.push_back(std::string(event.whisper.outgoing ? "to " : "from ") + event.whisper.name + ": " + event.whisper.text);
                } else if (event.type == NetClient::WorldEvent::Type::Friends) {
                    friends = event.friends;
                    friendLists++;
                }
            }
        }
        static bool has(const std::vector<std::string>& lines, const std::string& part) {
            for (const std::string& line : lines) {
                if (line.find(part) != std::string::npos) return true;
            }
            return false;
        }
        // -1: not a friend, 0: offline, 1: online.
        int friendState(const std::string& other) const {
            for (const Net::FriendsMessage::Friend& entry : friends.friends) {
                if (entry.name == other) return entry.online ? 1 : 0;
            }
            return -1;
        }
        bool blockedOne(const std::string& other) const {
            for (const std::string& name : friends.blocked) {
                if (name == other) return true;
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
        return until(seconds, [&] { return Seen::has(seen.heard, part); });
    }
    bool whispered(Seen& seen, const std::string& part, double seconds = 3.0) {
        return until(seconds, [&] { return Seen::has(seen.whispers, part); });
    }
    bool friendIs(Seen& seen, const std::string& other, int state, double seconds = 4.0) {
        return until(seconds, [&] { return seen.friendState(other) == state; });
    }
    void clearAll() {
        for (Seen* seen : everyone) {
            seen->heard.clear();
            seen->whispers.clear();
        }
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
    void drop(Seen& seen) {
        seen.net.disconnect();
        for (auto it = everyone.begin(); it != everyone.end(); ++it) {
            if (*it == &seen) {
                everyone.erase(it);
                break;
            }
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 4) {
        std::printf("usage: hiili_friendprobe HOST PORT0 PORT1\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port0 = std::atoi(argv[2]);
    const int port1 = std::atoi(argv[3]);
    std::mt19937 random(std::random_device{}());
    const std::string stem = "fp" + std::to_string(1000 + random() % 9000);
    const std::string a = stem + "a", b = stem + "b", c = stem + "c";
    const std::string password = "probe-password";

    Seen alice, bob, carol;
    std::string error = connect(alice, host, port0, a, password);
    if (error.empty()) error = connect(bob, host, port1, b, password);
    if (error.empty()) error = connect(carol, host, port0, c, password);
    if (!error.empty()) {
        std::printf("could not connect: %s\n", error.c_str());
        return 1;
    }
    // (The new accounts go round the cluster.)
    wait(3.0);

    std::printf("friends\n");
    check("a new player is sent an empty friends list", alice.friendLists > 0 && alice.friends.friends.empty() && alice.friends.blocked.empty());
    clearAll();
    say(alice, "/friend add " + b);
    check("/friend add needs no accepting: the friend is on the list", friendIs(alice, b, 1));
    check("a friend on the other server shows online", alice.friendState(b) == 1);
    check("the one made a friend is told, on the other server", hears(bob, a + " made you a friend"));
    say(alice, "/friend add " + c.substr(0, 2) + c.substr(2));
    check("a friend on the same server shows online", friendIs(alice, c, 1));
    check("and is told", hears(carol, a + " made you a friend"));
    clearAll();
    say(alice, "/friend add " + b);
    check("adding again says so", hears(alice, "already your friend"));
    say(alice, "/friend add nobody_" + stem);
    check("adding a name with no account says so", hears(alice, "There is no player called"));
    say(alice, "/friend add " + a);
    check("nobody is their own friend", hears(alice, "cannot be your own friend"));
    clearAll();
    say(alice, "/friends");
    check("/friends lists them and who is online", hears(alice, "Friends (2):") && Seen::has(alice.heard, b + " (online)"));

    std::printf("private messages\n");
    clearAll();
    say(alice, "/msg " + b + " hello across the servers");
    check("/msg reaches a player on the other server", whispered(bob, "from " + a + ": hello across the servers"));
    check("the sender sees what they sent", Seen::has(alice.whispers, "to " + b + ": hello across the servers"));
    check("nobody else hears it", !Seen::has(carol.heard, "hello across") && !Seen::has(carol.whispers, "hello across"));
    clearAll();
    say(bob, "/r and back again");
    check("/r answers the last one who messaged", whispered(alice, "from " + b + ": and back again"));
    clearAll();
    say(alice, "/msg " + c + " what the fuuuck");
    check("a private message goes through the chat filter", whispered(carol, "from " + a + ": what ") && Seen::has(carol.whispers, "***") && !Seen::has(carol.whispers, "fuuuck"));    clearAll();
    say(carol, "/r yes?");
    check("/r on the same server", whispered(alice, "from " + c + ": yes?"));
    clearAll();
    say(carol, "/msg nobody_" + stem + " hi");
    check("a message to no such player says so", hears(carol, "There is no player called"));
    say(carol, "/r");
    check("/r without a message tells how", hears(carol, "Usage: /r"));

    std::printf("blocking\n");
    clearAll();
    say(bob, "/block " + a);
    check("the blocked one is on the list", until(3.0, [&] { return bob.blockedOne(a); }));
    check("the one who blocked is offline to the blocked one (across the cluster)", friendIs(alice, b, 0));
    clearAll();
    say(alice, "/msg " + b + " are you there");
    check("a message to one who blocked you: not online", hears(alice, b + " is not online"));
    check("and it does not reach them", !whispered(bob, "are you there", 1.0));
    clearAll();
    say(alice, "can anyone hear this");
    check("the blocked one's chat is not heard by the one who blocked them", !hears(bob, "can anyone hear this", 1.5));
    check("others still hear it", Seen::has(carol.heard, a + ": can anyone hear this"));
    clearAll();
    say(alice, "/friend remove " + b);
    check("/friend remove takes them off", friendIs(alice, b, -1));
    say(alice, "/friend add " + b);
    check("a blocked one can list them again (their own list)", friendIs(alice, b, 0));
    check("but the friend request does not reach the one who blocked them", !hears(bob, "made you a friend", 1.5));
    clearAll();
    say(bob, "/msg " + a + " hi");
    check("messaging one you blocked says to unblock first", hears(bob, "/unblock " + a + " first"));
    clearAll();
    say(bob, "/unblock " + a);
    check("/unblock takes them off the list", until(3.0, [&] { return !bob.blockedOne(a); }));
    check("and the one who blocked is online to them again", friendIs(alice, b, 1));

    std::printf("online and saved on the account\n");
    say(bob, "/friend add " + a);
    check("both ways now", friendIs(bob, a, 1));
    drop(alice);
    check("a friend who leaves shows offline (on the other server)", friendIs(bob, a, 0, 6.0));
    wait(1.0);
    Seen again;
    error = connect(again, host, port1, a, password);
    check("logs in again on the other server", error.empty());
    check("the friends are kept on the account, across the cluster", friendIs(again, b, 1) && friendIs(again, c, 1));
    check("a friend who comes back shows online", friendIs(bob, a, 1));
    clearAll();
    say(carol, "/msg " + a + " found you");
    check("/msg follows them to the other server", whispered(again, "from " + c + ": found you"));

    std::printf("%s (%d failed)\n", failures == 0 ? "all good" : "FAILURES", failures);
    for (Seen* seen : everyone) seen->net.disconnect();
    wait(0.5);
    return failures == 0 ? 0 : 1;
}
