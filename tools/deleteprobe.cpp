// hiili_deleteprobe: deleting an account (Server::deleteAccount, /deleteaccount) on a real cluster of two servers, as real network
// clients. A and C play on the first server, B on the second. The probe checks: /deleteaccount alone only tells what it does and
// how; another name (not an admin) does nothing; /deleteaccount <own name> sends the player away; the account is gone on both
// servers (logging in without registering fails there); its name is off the friends and blocked lists of the others (A's list,
// sent again at once, and C's after C logs in again), so whoever registers the name next is on none; and the name can be
// registered again, as a new account with nothing of the old one.
//
//   HiiliServer --world w0.txt --accounts a0.txt --fixed-spawn --port 7777 --cluster 127.0.0.1:7777,127.0.0.1:7778 --node 0 --cluster-key KEY
//   HiiliServer --world w1.txt --accounts a1.txt --fixed-spawn --port 7778 --cluster 127.0.0.1:7777,127.0.0.1:7778 --node 1 --cluster-key KEY
//   hiili_deleteprobe 127.0.0.1 7777 7778 [a0.txt a1.txt]
//
// With the accounts files given, it also checks that B's name is in neither of them afterwards, and that the report B made
// (reports.txt next to the second accounts file) is kept with B's name taken out. New accounts (dpNNNNa, dpNNNNb,
// dpNNNNc) are registered on every run; B's is deleted again at the end.
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <random>
#include <sstream>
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
        std::vector<std::string> heard;
        Net::FriendsMessage friends;
        int friendLists = 0;
        void pump(double frame) {
            if (!net.isConnected()) return;
            net.advanceClock(frame);
            net.service();
            for (const NetClient::WorldEvent& event : net.takeWorldEvents()) {
                if (event.type == NetClient::WorldEvent::Type::Chat) {
                    heard.push_back(event.chat.name + ": " + event.chat.text);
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
        bool listed(const std::string& other) const {
            for (const Net::FriendsMessage::Friend& entry : friends.friends) {
                if (entry.name == other) return true;
            }
            return false;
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
    void say(Seen& seen, const std::string& text) {
        seen.net.sendChat(text);
        wait(0.45);
    }
    bool hears(Seen& seen, const std::string& part, double seconds = 3.0) {
        return until(seconds, [&] { return Seen::has(seen.heard, part); });
    }
    void clearAll() {
        for (Seen* seen : everyone) seen->heard.clear();
    }
    std::string connect(Seen& seen, const std::string& host, int port, const std::string& name, const std::string& password, bool registerAccount = true) {
        seen.name = name;
        try {
            seen.net.connect(host, static_cast<uint16_t>(port), name, password, registerAccount, 20000101, 15.0);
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
    // A login that is turned away: the error, empty if it got in (then it leaves again).
    std::string refused(const std::string& host, int port, const std::string& name, const std::string& password) {
        Seen probe;
        const std::string error = connect(probe, host, port, name, password, false);
        if (error.empty()) drop(probe);
        return error;
    }
    // Whether an accounts file has a line for the name (and could be read).
    bool fileHas(const std::string& path, const std::string& name, bool& read) {
        std::ifstream in(path);
        read = static_cast<bool>(in);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream words(line);
            std::string word;
            while (words >> word) {
                if (word == name || word == "friend=" + name || word == "blocked=" + name) return true;
            }
        }
        return false;
    }
}

int main(int argc, char** argv) {
    if (argc < 4) {
        std::printf("usage: hiili_deleteprobe HOST PORT0 PORT1 [ACCOUNTS0 ACCOUNTS1]\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port0 = std::atoi(argv[2]);
    const int port1 = std::atoi(argv[3]);
    std::mt19937 random(std::random_device{}());
    const std::string stem = "dp" + std::to_string(1000 + random() % 9000);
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
    say(alice, "/friend add " + b);
    say(carol, "/block " + b);
    say(bob, "/friend add " + a);
    const bool set = until(4.0, [&] { return alice.listed(b) && carol.blockedOne(b) && bob.listed(a); });
    check("set up: A has B as a friend, C blocked B, B has A as a friend", set);
    clearAll();
    say(bob, "/report " + a + " other made by the delete probe");
    check("set up: B reported A", hears(bob, "your report #"));

    std::printf("asking\n");
    clearAll();
    say(bob, "/deleteaccount");
    check("/deleteaccount alone tells what it does and the line that does it", hears(bob, "/deleteaccount " + b + " deletes your account for good"));
    check("and does nothing", bob.net.isConnected());
    clearAll();
    say(bob, "/deleteaccount " + a);
    check("another player's name (not an admin): told to type their own", hears(bob, "type your own name after it"));
    check("and nothing is deleted", until(1.0, [&] { return false; }) || (bob.net.isConnected() && alice.net.isConnected()));
    clearAll();
    say(bob, "/deleteaccount one two");
    check("more words: the usage", hears(bob, "Usage: /deleteaccount " + b));

    std::printf("deleting\n");
    clearAll();
    bob.net.sendChat("/deleteaccount " + b);
    check("the player is told, and sent away", hears(bob, "Your account was deleted", 4.0) && until(5.0, [&] { return !bob.net.isConnected(); }));
    drop(bob);
    check("B is off A's friends list (on the other server), sent again at once", until(4.0, [&] { return !alice.listed(b); }));
    check("B is off C's blocked list", until(4.0, [&] { return !carol.blockedOne(b); }));
    wait(1.0);
    const std::string onFirst = refused(host, port0, b, password);
    const std::string onSecond = refused(host, port1, b, password);
    check("logging in as B fails on the server it was deleted on", !onSecond.empty());
    check("and on the other one", !onFirst.empty());
    clearAll();
    say(alice, "/friend add " + b);
    check("there is no player of that name to make a friend", hears(alice, "There is no player called"));
    drop(carol);
    wait(0.5);
    Seen carolAgain;
    error = connect(carolAgain, host, port0, c, password);
    check("C logs in again", error.empty());
    check("C's blocked list, read from the account, has no B", until(4.0, [&] { return carolAgain.friendLists > 0; }) && !carolAgain.blockedOne(b));

    std::printf("the name again\n");
    Seen newBob;
    error = connect(newBob, host, port0, b, "another-password");
    check("the name can be registered again", error.empty());
    wait(1.5);
    check("as a new account: on nobody's lists", !alice.listed(b) && !carolAgain.blockedOne(b));
    check("with no friends of the old one", until(4.0, [&] { return newBob.friendLists > 0; }) && !newBob.listed(a));
    clearAll();
    newBob.net.sendChat("/deleteaccount " + b);
    check("and deleted again (on the first server this time)", until(5.0, [&] { return !newBob.net.isConnected(); }));
    drop(newBob);
    wait(2.0);
    check("gone from both servers", !refused(host, port0, b, "another-password").empty() && !refused(host, port1, b, "another-password").empty());

    if (argc >= 6) {
        std::printf("files\n");
        // (Accounts are written on a thread of their own, soon after a change.)
        wait(1.5);
        bool read0 = false, read1 = false;
        const bool in0 = fileHas(argv[4], b, read0);
        const bool in1 = fileHas(argv[5], b, read1);
        check("both accounts files read", read0 && read1);
        check("B's name is in neither (no line, on no list)", !in0 && !in1);
        // (The servers write reports.txt next to their accounts file.)
        std::string reports = argv[5];
        const size_t slash = reports.find_last_of("/\\");
        reports = (slash == std::string::npos ? std::string() : reports.substr(0, slash + 1)) + "reports.txt";
        std::ifstream in(reports, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        const std::string all = text.str();
        check("the report B made is kept, with B's name taken out of it", in && all.find("(deleted-account) reported " + a) != std::string::npos);
        check("B's name is nowhere in the reports", in && all.find(b) == std::string::npos);
    }

    std::printf("%s (%d failed)\n", failures == 0 ? "all good" : "FAILURES", failures);
    for (Seen* seen : everyone) seen->net.disconnect();
    wait(0.5);
    return failures == 0 ? 0 : 1;
}
