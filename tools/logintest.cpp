// Tests how a login is protected, against a real server with accounts:
//   HiiliServer --port 7790 --world none --accounts test-accounts.txt
//   hiili_logintest --port 7790
// With --mail-file FILE, also a lost password: start the server with --mail-webhook pointing at a relay that writes every mail's
// JSON to FILE (tools/mailrelay.py does), and the test e-mails itself a code and sets a new password with it.
// With --idle-test (the server started with --idle-minutes 0.1), a player who does nothing is sent away after 6 seconds.
// A password and a date of birth are sealed to the server's key, all after the Hello is sealed both ways with the connection's own
// keys (a packet changed, made up or sent again is refused), a recording can't be sent again, the server refuses those under
// 13 and those who did not accept the Terms, and the client refuses a server whose key has changed. The server says its version
// before its key, and the client tells a pretend server of a newer or an older protocol which of them has to update, without
// sending it a password (that part needs no server). Exit code 0: all good.

#include "Game/market.hpp"
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"
#include "Net/sealed.hpp"
#include "Terrain/terrain.hpp"

#include <enet/enet.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>

using namespace Tomulo;

namespace {
    int failures = 0;
    void check(const std::string& what, bool good) {
        std::cout << (good ? "PASS " : "FAIL ") << what << std::endl;
        failures += good ? 0 : 1;
    }

    uint32_t yearsAgo(int years) {
        const std::time_t now = std::time(nullptr);
        const std::tm* utc = std::gmtime(&now);
        return static_cast<uint32_t>((utc->tm_year + 1900 - years) * 10000 + 101);
    }

    // A connection by hand, to say what the real client never would.
    struct Raw {
        ENetHost* host = nullptr;
        ENetPeer* peer = nullptr;
        Net::ServerKeyMessage key;
        // What the server said it is before its key, and whether it said so.
        Net::ServerVersionMessage version;
        bool versionFirst = false;
        Net::PublicKey publicKey{};
        Net::Challenge challenge{};
        Net::PublicKey ephemeral{};
        Net::Session session;
        // Whether the Welcome came sealed (and not as it is).
        bool welcomeSealed = false;
        bool open(uint16_t port, bool askForKey = true) {
            ENetAddress address;
            enet_address_set_host(&address, "127.0.0.1");
            address.port = port;
            host = enet_host_create(nullptr, 1, Net::ChannelCount, 0, 0);
            peer = enet_host_connect(host, &address, Net::ChannelCount, 0);
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (std::chrono::steady_clock::now() < deadline) {
                ENetEvent event;
                if (enet_host_service(host, &event, 50) <= 0) {
                    continue;
                }
                if (event.type == ENET_EVENT_TYPE_CONNECT && askForKey) {
                    const std::vector<uint8_t> request = Net::encodeKeyRequest();
                    enet_peer_send(peer, Net::ReliableChannel, enet_packet_create(request.data(), request.size(), ENET_PACKET_FLAG_RELIABLE));
                }
                if (event.type == ENET_EVENT_TYPE_CONNECT && !askForKey) {
                    return true;
                }
                if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                    if (Net::decode(event.packet->data, event.packet->dataLength, version)) {
                        versionFirst = true;
                        enet_packet_destroy(event.packet);
                        continue;
                    }
                    const bool got = Net::decode(event.packet->data, event.packet->dataLength, key);
                    enet_packet_destroy(event.packet);
                    if (got) {
                        std::copy(key.publicKey.begin(), key.publicKey.end(), publicKey.begin());
                        std::copy(key.challenge.begin(), key.challenge.end(), challenge.begin());
                        std::copy(key.ephemeral.begin(), key.ephemeral.end(), ephemeral.begin());
                        return true;
                    }
                }
            }
            return false;
        }
        // A Hello sealed for this connection, and the keys for what follows it.
        std::vector<uint8_t> hello(const std::string& name, const std::string& password, Net::SessionKeys& keys) {
            Net::HelloMessage message;
            message.name = name;
            message.sealed = Net::sealHello(publicKey, ephemeral, challenge, password, 0, keys);
            message.terms = Net::TermsVersion;
            return Net::encode(message);
        }
        // The server's answer: why it disconnected, or -1 if it welcomed us, or -2 if it said nothing. With keys: the message
        // was a Hello, and what follows is sealed.
        int say(const std::vector<uint8_t>& message, const Net::SessionKeys* keys = nullptr) {
            enet_peer_send(peer, Net::ReliableChannel, enet_packet_create(message.data(), message.size(), ENET_PACKET_FLAG_RELIABLE));
            if (keys != nullptr) {
                session.start(*keys, false);
            }
            return listen();
        }
        // Sent as it is, not sealed (after the Hello the server must not take it).
        int sayPlain(const std::vector<uint8_t>& message) {
            enet_peer_send(peer, Net::ReliableChannel, enet_packet_create(message.data(), message.size(), ENET_PACKET_FLAG_RELIABLE));
            return listen();
        }
        int listen() {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (std::chrono::steady_clock::now() < deadline) {
                ENetEvent event;
                if (enet_host_service(host, &event, 50) <= 0) {
                    continue;
                }
                if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                    peer = nullptr;
                    return static_cast<int>(event.data);
                }
                if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                    std::vector<uint8_t> opened;
                    const bool sealed = session.active() && session.open(event.packet->data, event.packet->dataLength, event.channelID,
                                                                         (event.packet->flags & ENET_PACKET_FLAG_RELIABLE) != 0, opened);
                    if (!sealed) {
                        opened.assign(event.packet->data, event.packet->data + event.packet->dataLength);
                    }
                    const bool unread = session.active() && !sealed;
                    enet_packet_destroy(event.packet);
                    if (unread) {
                        continue;
                    }
                    if (Net::peekType(opened.data(), opened.size()) == static_cast<uint8_t>(Net::MessageType::Welcome)) {
                        welcomeSealed = sealed;
                        return -1;
                    }
                }
            }
            return -2;
        }
        ~Raw() {
            if (peer != nullptr) {
                // (Said, so a login made here does not stay online until it times out.)
                enet_peer_disconnect_now(peer, 0);
            }
            if (host != nullptr) {
                enet_host_destroy(host);
            }
        }
    };

    void testSealing() {
        Net::SecretKey secret, otherSecret;
        Net::PublicKey publicKey, otherPublic;
        check("makes key pairs", Net::makeKeyPair(secret, publicKey) && Net::makeKeyPair(otherSecret, otherPublic));
        Net::Challenge challenge{}, otherChallenge{};
        Net::randomBytes(challenge.data(), challenge.size());
        Net::randomBytes(otherChallenge.data(), otherChallenge.size());
        const std::string password = "correct-horse-battery";
        const std::string sealed = Net::sealCredentials(publicKey, challenge, password, 19991231);

        std::string opened;
        uint32_t birth = 0;
        check("the server opens what was sealed to it", Net::openCredentials(secret, publicKey, challenge, sealed, opened, birth) && opened == password && birth == 19991231);
        check("the password can't be seen in the message", sealed.find(password) == std::string::npos);
        check("another key can't open it", !Net::openCredentials(otherSecret, otherPublic, challenge, sealed, opened, birth));
        check("another connection's challenge can't open it", !Net::openCredentials(secret, publicKey, otherChallenge, sealed, opened, birth));
        std::string changed = sealed;
        changed[changed.size() - 1] = static_cast<char>(changed[changed.size() - 1] ^ 1);
        check("a changed message is refused", !Net::openCredentials(secret, publicKey, challenge, changed, opened, birth));
        check("a cut message is refused", !Net::openCredentials(secret, publicKey, challenge, sealed.substr(0, 20), opened, birth));
        check("sealing twice gives different bytes", Net::sealCredentials(publicKey, challenge, password, 0) != Net::sealCredentials(publicKey, challenge, password, 0));
        check("a password's length does not show", Net::sealCredentials(publicKey, challenge, "abcd", 0).size() == Net::sealCredentials(publicKey, challenge, std::string(64, 'x'), 0).size());
        check("a sealed message fits a one-byte string", Net::sealCredentials(publicKey, challenge, std::string(1000, 'x'), 0).size() <= 255);
        std::string longOpened;
        check("a long password stays too long for the server to accept", Net::openCredentials(secret, publicKey, challenge, Net::sealCredentials(publicKey, challenge, std::string(1000, 'x'), 0), longOpened, birth) && longOpened.size() > 64);

        // The connection's keys: the client's from its Hello, the server's from the same Hello.
        Net::SecretKey ephemeralSecret, otherEphemeralSecret;
        Net::PublicKey ephemeral, otherEphemeral;
        Net::makeKeyPair(ephemeralSecret, ephemeral);
        Net::makeKeyPair(otherEphemeralSecret, otherEphemeral);
        Net::SessionKeys clientKeys, serverKeys, otherKeys;
        const std::string hello = Net::sealHello(publicKey, ephemeral, challenge, password, 0, clientKeys);
        check("a Hello's credentials open as before", Net::openCredentials(secret, publicKey, challenge, hello, opened, birth) && opened == password);
        check("the server makes the same keys from the Hello",
              Net::helloSessionKeys(secret, publicKey, ephemeralSecret, ephemeral, challenge, hello, serverKeys) && serverKeys.toServer == clientKeys.toServer
              && serverKeys.toClient == clientKeys.toClient && clientKeys.toServer != clientKeys.toClient);
        check("another server key makes other keys", Net::helloSessionKeys(otherSecret, otherPublic, ephemeralSecret, ephemeral, challenge, hello, otherKeys)
              && otherKeys.toClient != clientKeys.toClient);
        check("another connection key makes other keys", Net::helloSessionKeys(secret, publicKey, otherEphemeralSecret, otherEphemeral, challenge, hello, otherKeys)
              && otherKeys.toClient != clientKeys.toClient);
        check("another challenge makes other keys", Net::helloSessionKeys(secret, publicKey, ephemeralSecret, ephemeral, otherChallenge, hello, otherKeys)
              && otherKeys.toClient != clientKeys.toClient);
        check("a client key of no use is refused", !Net::helloSessionKeys(secret, publicKey, ephemeralSecret, ephemeral, challenge, std::string(Net::Session::TagSize + 80, '\0'), otherKeys));

        Net::Session client, server, wrong;
        client.start(clientKeys, false);
        server.start(serverKeys, true);
        wrong.start(clientKeys, true);
        auto sealWith = [](Net::Session& session, const std::string& text, uint8_t channel, bool reliable) {
            std::vector<uint8_t> out(Net::Session::sealedSize(text.size(), reliable));
            if (!session.seal(reinterpret_cast<const uint8_t*>(text.data()), text.size(), channel, reliable, out.data())) {
                out.clear();
            }
            return out;
        };
        auto openWith = [](Net::Session& session, const std::vector<uint8_t>& sealed, uint8_t channel, bool reliable, std::string& text) {
            std::vector<uint8_t> out;
            const bool good = session.open(sealed.data(), sealed.size(), channel, reliable, out);
            text.assign(out.begin(), out.end());
            return good;
        };
        const std::string chat = "meet me by the old oak at dusk";
        std::string got;
        const std::vector<uint8_t> first = sealWith(client, chat, Net::ReliableChannel, true);
        check("a sealed chat can't be read on the way", std::search(first.begin(), first.end(), chat.begin(), chat.end()) == first.end());
        check("the server opens the client's reliable packet", openWith(server, first, Net::ReliableChannel, true, got) && got == chat);
        check("the same reliable packet again is refused", !openWith(server, first, Net::ReliableChannel, true, got));
        const std::vector<uint8_t> second = sealWith(client, "two", Net::ReliableChannel, true);
        const std::vector<uint8_t> third = sealWith(client, "three", Net::ReliableChannel, true);
        check("reliable packets out of order are refused", !openWith(server, third, Net::ReliableChannel, true, got));
        check("in order they open", openWith(server, second, Net::ReliableChannel, true, got) && got == "two" && openWith(server, third, Net::ReliableChannel, true, got) && got == "three");
        const std::vector<uint8_t> back = sealWith(server, "welcome", Net::ReliableChannel, true);
        check("the client opens the server's packet", openWith(client, back, Net::ReliableChannel, true, got) && got == "welcome");
        check("one sealed by the client can't be sent back to it as the server's", !openWith(client, sealWith(wrong, "x", Net::ReliableChannel, true), Net::ReliableChannel, true, got));
        const std::vector<uint8_t> u1 = sealWith(client, "move 1", Net::UnreliableChannel, false);
        const std::vector<uint8_t> u2 = sealWith(client, "move 2", Net::UnreliableChannel, false);
        const std::vector<uint8_t> u3 = sealWith(client, "move 3", Net::UnreliableChannel, false);
        check("a lost unreliable packet costs nothing", openWith(server, u2, Net::UnreliableChannel, false, got) && got == "move 2");
        check("an older unreliable packet is refused", !openWith(server, u1, Net::UnreliableChannel, false, got));
        check("an unreliable packet again is refused", !openWith(server, u2, Net::UnreliableChannel, false, got));
        check("on another channel it is refused", !openWith(server, u3, Net::ReliableChannel, false, got));
        std::vector<uint8_t> changed3 = u3;
        changed3[6] ^= 1;
        check("a changed unreliable packet is refused", !openWith(server, changed3, Net::UnreliableChannel, false, got));
        std::vector<uint8_t> renumbered = u3;
        renumbered[0] ^= 8;
        check("one with a changed number is refused", !openWith(server, renumbered, Net::UnreliableChannel, false, got));
        check("the newer one still opens", openWith(server, u3, Net::UnreliableChannel, false, got) && got == "move 3");
        check("a reliable one is not taken as unreliable", !openWith(server, sealWith(client, "r", Net::UnreliableChannel, true), Net::UnreliableChannel, false, got));
    }

    // A pretend server that says it runs another protocol: the client has to leave at once, say who has to update, and send no
    // Hello (an old server would never read its password).
    void testOtherProtocol(uint16_t protocol, const char* version, bool clientOld) {
        const std::string what = std::string(clientOld ? "a newer" : "an older") + " server";
        ENetAddress address;
        enet_address_set_host(&address, "127.0.0.1");
        address.port = 47791;
        ENetHost* server = enet_host_create(&address, 4, Net::ChannelCount, 0, 0);
        if (server == nullptr) {
            check(what + ": the pretend server starts", false);
            return;
        }
        std::atomic<bool> hello{false};
        std::atomic<bool> stop{false};
        std::thread serving([&]() {
            while (!stop) {
                ENetEvent event;
                if (enet_host_service(server, &event, 10) <= 0) {
                    continue;
                }
                if (event.type != ENET_EVENT_TYPE_RECEIVE) {
                    continue;
                }
                const uint8_t type = Net::peekType(event.packet->data, event.packet->dataLength);
                enet_packet_destroy(event.packet);
                if (type == static_cast<uint8_t>(Net::MessageType::KeyRequest)) {
                    Net::ServerVersionMessage told;
                    told.protocol = protocol;
                    told.version = version;
                    const std::vector<uint8_t> first = Net::encode(told);
                    enet_peer_send(event.peer, Net::ReliableChannel, enet_packet_create(first.data(), first.size(), ENET_PACKET_FLAG_RELIABLE));
                    Net::ServerKeyMessage key;
                    key.publicKey.assign(32, '');
                    key.challenge.assign(16, '');
                    key.ephemeral.assign(32, '');
                    const std::vector<uint8_t> second = Net::encode(key);
                    enet_peer_send(event.peer, Net::ReliableChannel, enet_packet_create(second.data(), second.size(), ENET_PACKET_FLAG_RELIABLE));
                } else if (type == static_cast<uint8_t>(Net::MessageType::Hello)) {
                    hello = true;
                }
            }
        });
        NetClient client;
        client.setVerbose(false);
        client.setKnownServers("hiili-logintest-servers.txt");
        std::string error;
        const auto start = std::chrono::steady_clock::now();
        try {
            client.connect("127.0.0.1", address.port, "someone", "secret-1234", false, 0, 5.0);
        } catch (const std::exception& e) {
            error = e.what();
        }
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        // Long enough for a Hello to have come, had one been sent.
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        stop = true;
        serving.join();
        enet_host_destroy(server);
        std::remove("hiili-logintest-servers.txt");
        std::cout << "INFO " << what << ": \"" << error << "\"" << std::endl;
        check(what + ": refused at once (" + std::to_string(took).substr(0, 4) + " s)", !error.empty() && took < 2.0);
        check(what + ": no password sent", !hello);
        check(what + ": its version kept", client.getServerVersion() == version && client.getServerProtocol() == protocol);
        if (clientOld) {
            check(what + ": this client is the one to update", client.needsUpdate() && error.find("out of date") != std::string::npos
                  && error.find(Net::DownloadUrl) != std::string::npos);
        } else {
            check(what + ": the server is the one to update", !client.needsUpdate() && error.find("has to be updated") != std::string::npos);
        }
    }

    std::string connectError(NetClient& client, uint16_t port, const std::string& name, const std::string& password, bool create, uint32_t birth) {
        try {
            client.connect("127.0.0.1", port, name, password, create, birth);
        } catch (const std::exception& error) {
            return error.what();
        }
        return std::string();
    }

    // The newest 8-digit code in the mail relay's file ("Your code: 12345678"), empty if none (yet).
    std::string mailedCode(const std::string& file) {
        for (int i = 0; i < 100; i++) {
            std::ifstream in(file);
            std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            const size_t at = text.rfind("Your code: ");
            if (at != std::string::npos && text.size() >= at + 11 + 8) {
                return text.substr(at + 11, 8);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return std::string();
    }

    void testReset(uint16_t port, const std::string& mailFile) {
        const std::string tag = std::to_string(static_cast<long long>(std::time(nullptr)) % 1000000);
        const std::string name = "lost" + tag;
        std::remove(mailFile.c_str());
        {
            NetClient client;
            client.setVerbose(false);
            check("reset: an account registers", connectError(client, port, name, "old-pass-1", true, yearsAgo(30)).empty());
            client.sendChat("/email lost" + tag + "@example.com");
            for (int i = 0; i < 20; i++) {
                client.service();
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
        std::string message;
        {
            NetClient client;
            client.setVerbose(false);
            check("reset: a code is asked for (" + message + ")", client.resetPassword("127.0.0.1", port, name, 0, std::string(), message));
        }
        const std::string code = mailedCode(mailFile);
        check("reset: the code arrives by mail (" + code + ")", code.size() == 8);
        {
            NetClient client;
            client.setVerbose(false);
            check("reset: asking again at once waits", !client.resetPassword("127.0.0.1", port, name, 0, std::string(), message) && message.find("wait") != std::string::npos);
        }
        {
            NetClient client;
            client.setVerbose(false);
            const uint32_t wrong = (static_cast<uint32_t>(std::stoul(code)) + 1) % 100000000u;
            check("reset: a wrong code is refused (" + message + ")", !client.resetPassword("127.0.0.1", port, name, wrong, "new-pass-1", message) && message.find("code") != std::string::npos);
        }
        {
            NetClient client;
            client.setVerbose(false);
            check("reset: a too short password is refused, the code stays good", !client.resetPassword("127.0.0.1", port, name, static_cast<uint32_t>(std::stoul(code)), "abc", message));
        }
        {
            NetClient client;
            client.setVerbose(false);
            check("reset: the right code sets the new password (" + message + ")", client.resetPassword("127.0.0.1", port, name, static_cast<uint32_t>(std::stoul(code)), "new-pass-1", message));
        }
        {
            NetClient client;
            client.setVerbose(false);
            check("reset: the code works once", !client.resetPassword("127.0.0.1", port, name, static_cast<uint32_t>(std::stoul(code)), "other-pass-1", message));
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
        {
            NetClient client;
            client.setVerbose(false);
            check("reset: the old password is refused", connectError(client, port, name, "old-pass-1", false, 0).find("wrong password") != std::string::npos);
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
        {
            NetClient client;
            client.setVerbose(false);
            check("reset: the new password logs in", connectError(client, port, name, "new-pass-1", false, 0).empty());
        }
        {
            NetClient client;
            client.setVerbose(false);
            check("reset: a name without an account is answered the same", client.resetPassword("127.0.0.1", port, "nobody" + tag, 0, std::string(), message));
        }
    }

    void testIdle(uint16_t port) {
        const std::string tag = std::to_string(static_cast<long long>(std::time(nullptr)) % 1000000);
        NetClient client;
        client.setVerbose(false);
        check("idle: an account registers", connectError(client, port, "idle" + tag, "secret-1234", true, yearsAgo(30)).empty());
        // Chat is something done: it keeps the player here past the first 6 seconds.
        const auto start = std::chrono::steady_clock::now();
        bool chatted = false;
        while (client.isConnected() && std::chrono::steady_clock::now() - start < std::chrono::seconds(15)) {
            if (!chatted && std::chrono::steady_clock::now() - start > std::chrono::seconds(4)) {
                client.sendChat("still here");
                chatted = true;
            }
            client.service();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        const double stayed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        check("idle: sent away after being quiet (stayed " + std::to_string(stayed) + " s, " + client.getDisconnectReason() + ")",
              !client.isConnected() && stayed > 9.0 && stayed < 14.0 && client.getDisconnectReason().find("away") != std::string::npos);
    }

    void testServer(uint16_t port) {
        const std::string tag = std::to_string(static_cast<long long>(std::time(nullptr)) % 1000000);
        const std::string adult = "adult" + tag;
        {
            NetClient client;
            client.setVerbose(false);
            check("an adult can register", connectError(client, port, adult, "secret-1234", true, yearsAgo(30)).empty());
        }
        {
            NetClient client;
            client.setVerbose(false);
            check("a 13 year old can register", connectError(client, port, "teen" + tag, "secret-1234", true, yearsAgo(14)).empty());
        }
        {
            NetClient client;
            client.setVerbose(false);
            const std::string error = connectError(client, port, "child" + tag, "secret-1234", true, yearsAgo(10));
            check("a 10 year old is refused (" + error + ")", error.find("13") != std::string::npos);
        }
        {
            NetClient client;
            client.setVerbose(false);
            const std::string error = connectError(client, port, "child" + tag, "secret-1234", false, 0);
            check("the refused child's account was not kept (" + error + ")", error.find("no such account") != std::string::npos);
        }
        {
            NetClient client;
            client.setVerbose(false);
            check("a wrong password is still refused", connectError(client, port, adult, "wrong-1234", false, 0).find("wrong password") != std::string::npos);
        }

        // Accepting the Terms is the server's to check.
        {
            Raw raw;
            check("the server sends its key on connecting", raw.open(port) && raw.key.publicKey.size() == 32 && raw.key.challenge.size() == 16);
            check("before the key, the server says its protocol and build (" + raw.version.version + ")",
                  raw.versionFirst && raw.version.protocol == Net::ProtocolVersion && raw.version.version == Net::gameVersion());
            check("the server gives the connection a key of its own", raw.key.ephemeral.size() == 32 && raw.ephemeral != raw.publicKey);
            Net::HelloMessage hello;
            hello.name = adult;
            hello.sealed = Net::sealCredentials(raw.publicKey, raw.challenge, "secret-1234", 0);
            hello.terms = 0;
            check("no accepted Terms: refused", raw.say(Net::encode(hello)) == Net::ReasonTerms);
        }
        // A login that never asked for a key can't have been sealed for this connection.
        {
            Raw raw;
            raw.open(port, false);
            Net::HelloMessage hello;
            hello.name = adult;
            hello.sealed = std::string(141, 'x');
            hello.terms = Net::TermsVersion;
            check("a login without a challenge is refused", raw.say(Net::encode(hello)) == Net::ReasonBadMessage);
        }
        // An old client's message only gets the version answer.
        {
            Raw raw;
            raw.open(port);
            Net::HelloMessage hello;
            hello.version = static_cast<uint16_t>(Net::ProtocolVersion - 1);
            hello.name = adult;
            check("another version: refused for that", raw.say(Net::encode(hello)) == Net::ReasonVersionMismatch);
        }
        // A recording of a good login, sent again on another connection.
        {
            std::vector<uint8_t> recorded;
            {
                Raw first;
                first.open(port);
                Net::SessionKeys keys;
                recorded = first.hello(adult, "secret-1234", keys);
                check("a good login by hand works", first.say(recorded, &keys) == -1);
                check("the Welcome comes sealed", first.welcomeSealed);
                Net::ChatMessage chat;
                chat.text = "not sealed";
                check("a message not sealed after the Hello ends the connection", first.sayPlain(Net::encode(chat, Net::MessageType::ChatRequest)) == Net::ReasonBadMessage);
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
            {
                Raw other;
                other.open(port);
                Net::SessionKeys keys, guessed;
                const std::vector<uint8_t> hello = other.hello(adult, "secret-1234", keys);
                guessed.toServer.fill(7);
                guessed.toClient.fill(7);
                check("what the server sends can't be opened without the connection's keys", other.say(hello, &guessed) != -1 && !other.welcomeSealed);
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
            Raw second;
            second.open(port);
            check("the same message again is refused", second.say(recorded) == Net::ReasonBadAccount);
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));

        // The client remembers the server's key.
        const std::string known = "logintest-known-servers.txt";
        std::remove(known.c_str());
        {
            NetClient client;
            client.setVerbose(false);
            client.setKnownServers(known);
            check("first visit: remembered", connectError(client, port, "first" + tag, "secret-1234", true, yearsAgo(30)).empty());
        }
        std::ifstream remembered(known);
        std::string line;
        std::getline(remembered, line);
        remembered.close();
        check("the key is in the file", line.size() > 64);
        std::this_thread::sleep_for(std::chrono::seconds(1));
        {
            NetClient client;
            client.setVerbose(false);
            client.setKnownServers(known);
            check("same key: goes in", connectError(client, port, "first" + tag, "secret-1234", false, 0).empty());
        }
        {
            std::ofstream file(known, std::ios::trunc);
            file << "127.0.0.1:" << port << " " << std::string(64, 'a') << "\n";
        }
        {
            NetClient client;
            client.setVerbose(false);
            client.setKnownServers(known);
            const std::string error = connectError(client, port, "first" + tag, "secret-1234", false, 0);
            check("changed key: the password is not sent (" + error + ")", error.find("key changed") != std::string::npos);
        }
        std::remove(known.c_str());
    }
}

int main(int argc, char** argv) {
    uint16_t port = 0;
    std::string mailFile;
    bool idleTest = false;
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--port" && i + 1 < argc) {
            port = static_cast<uint16_t>(std::stoi(argv[i + 1]));
        }
        if (std::string(argv[i]) == "--idle-test") {
            idleTest = true;
        }
        if (std::string(argv[i]) == "--mail-file" && i + 1 < argc) {
            mailFile = argv[i + 1];
        }
    }
    enet_initialize();
    testSealing();
    testOtherProtocol(static_cast<uint16_t>(Net::ProtocolVersion + 1), "9.0.0", true);
    testOtherProtocol(static_cast<uint16_t>(Net::ProtocolVersion - 1), "0.1.0", false);
    if (port != 0) {
        if (idleTest) {
            testIdle(port);
        } else {
            testServer(port);
        }
        if (!mailFile.empty()) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            testReset(port, mailFile);
        }
    }
    std::cout << "INFO coins can be sold on a market stall: " << (Market::sellable(Terrain::CoinItem) ? "yes" : "no") << std::endl;
    enet_deinitialize();
    std::cout << (failures == 0 ? "ALL GOOD" : std::to_string(failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
