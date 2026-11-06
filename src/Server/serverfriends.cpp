// Friends, blocks and private messages: /friend add|remove, /friends, /block, /unblock, /blocked, /msg (/w, /tell) and /r. The
// client's FRIENDS menu sends these same commands. The lists are kept on the account (Accounts::List), so they last and go to
// the other servers of a cluster with the account's line; friends need no accepting. A private message reaches the player
// anywhere in the world, on whichever server of the cluster (Cluster::Type::Tell), after the sender's mute and the chat
// filter (moderateChat). Blocking someone hides their private messages and their chat, stops their friend requests (the one
// who blocked them is not told of them), and to them that one is not online (in their friends list, and to /msg).
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <enet/enet.h>

#include "server.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <iostream>

namespace Tomulo {
    namespace {
        double steadyNow() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        std::string lower(std::string text) {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }
        std::string joinFrom(const std::vector<std::string>& words, size_t from) {
            std::string out;
            for (size_t i = from; i < words.size(); i++) {
                out += (out.empty() ? "" : " ") + words[i];
            }
            return out;
        }
    }

    void Server::NameList::assign(std::vector<std::string> list) {
        names = std::move(list);
        keys.clear();
        keys.reserve(names.size());
        for (const std::string& name : names) {
            keys.push_back(lower(name));
        }
        std::sort(keys.begin(), keys.end());
    }

    const Server::Player* Server::worldPlayer(const std::string& name) const {
        auto found = onlineByName.find(lower(name));
        if (found == onlineByName.end()) {
            return nullptr;
        }
        auto it = players.find(found->second);
        return it != players.end() && !it->second.bot ? &it->second : nullptr;
    }

    bool Server::hasBlocked(const std::string& name, const std::string& other) const {
        const Player* player = worldPlayer(name);
        if (player != nullptr && !player->remote()) {
            return player->blocked.has(lower(other));
        }
        return config.requireAccounts && accounts.isListed(name, Accounts::List::Blocked, other);
    }

    void Server::friendJoined(Player& player) {
        if (player.bot) {
            return;
        }
        onlineByName[lower(player.name)] = player.id;
        // (Without accounts there are no lists: the client's FRIENDS page says so.)
        if (!player.remote() && config.requireAccounts) {
            player.friends.assign(accounts.listed(player.name, Accounts::List::Friends));
            player.blocked.assign(accounts.listed(player.name, Accounts::List::Blocked));
            sendFriends(player);
        }
        refreshFriendsOf(player.name);
    }

    void Server::friendLeft(const Player& player) {
        if (player.bot) {
            return;
        }
        auto found = onlineByName.find(lower(player.name));
        if (found == onlineByName.end() || found->second != player.id) {
            return;
        }
        onlineByName.erase(found);
        refreshFriendsOf(player.name);
    }

    void Server::sendFriends(const Player& player) {
        if (player.peer == nullptr || player.bot || player.remote()) {
            return;
        }
        Net::FriendsMessage message;
        message.friends.reserve(player.friends.names.size());
        for (const std::string& name : player.friends.names) {
            Net::FriendsMessage::Friend entry;
            entry.name = name;
            const Player* other = worldPlayer(name);
            entry.online = other != nullptr && !hasBlocked(other->name, player.name);
            message.friends.push_back(std::move(entry));
        }
        message.blocked = player.blocked.names;
        send(player.peer, Net::encode(message), Net::ReliableChannel, true);
    }

    void Server::refreshFriendsOf(const std::string& name) {
        const std::string key = lower(name);
        for (const auto& entry : players) {
            const Player& player = entry.second;
            if (player.bot || player.remote() || player.peer == nullptr || !player.friends.has(key) || lower(player.name) == key) {
                continue;
            }
            sendFriends(player);
        }
    }

    void Server::sendWhisper(Player& from, const std::string& to, std::string text) {
        text = Net::sanitizeChat(text);
        if (text.empty() || from.peer == nullptr) {
            return;
        }
        const Player* target = worldPlayer(to);
        // (One who blocked the sender is not online to them.)
        if (target == nullptr || hasBlocked(target->name, from.name)) {
            std::string canonical;
            if (config.requireAccounts && !accounts.find(to, canonical)) {
                tellPlayer(from, "There is no player called " + to);
            } else {
                tellPlayer(from, (canonical.empty() ? to : canonical) + " is not online");
            }
            return;
        }
        const std::string name = target->name;
        if (lower(name) == lower(from.name)) {
            tellPlayer(from, "That is you");
            return;
        }
        if (from.blocked.has(lower(name))) {
            tellPlayer(from, "You have blocked " + name + ": /unblock " + name + " first");
            return;
        }
        // Muted, or the filter's: told, and not sent (or the words masked).
        if (!moderateChat(from, text)) {
            return;
        }
        Net::WhisperMessage echo;
        echo.name = name;
        echo.outgoing = true;
        echo.text = text;
        send(from.peer, Net::encode(echo), Net::ReliableChannel, true);
        if (target->remote()) {
            Cluster::TellMessage tell;
            tell.kind = Cluster::TellMessage::Whisper;
            tell.from = from.name;
            tell.to = name;
            tell.text = text;
            clusterSend(target->node, Cluster::encode(tell));
        } else {
            Player& other = players[target->id];
            other.replyTo = from.name;
            Net::WhisperMessage message;
            message.name = from.name;
            message.text = text;
            send(other.peer, Net::encode(message), Net::ReliableChannel, true);
        }
        std::cout << "[server] " << from.name << " sent a private message to " << name << (target->remote() ? " on server " + std::to_string(target->node) : std::string()) << std::endl;
    }

    void Server::handleTell(const Cluster::TellMessage& tell) {
        auto found = onlineByName.find(lower(tell.to));
        auto it = found != onlineByName.end() ? players.find(found->second) : players.end();
        if (it == players.end() || it->second.bot || it->second.remote() || it->second.peer == nullptr || it->second.blocked.has(lower(tell.from))) {
            return;
        }
        Player& player = it->second;
        const std::string from = Net::sanitizeName(tell.from);
        if (tell.kind == Cluster::TellMessage::Friended) {
            tellPlayer(player, from + " made you a friend. /friend add " + from + " adds them back, /block " + from + " stops them");
            return;
        }
        if (tell.kind != Cluster::TellMessage::Whisper) {
            return;
        }
        Net::WhisperMessage message;
        message.name = from;
        message.text = Net::sanitizeChat(tell.text);
        if (message.text.empty()) {
            return;
        }
        player.replyTo = from;
        send(player.peer, Net::encode(message), Net::ReliableChannel, true);
    }

    void Server::sendChatWithin(const glm::dvec3& at, float range, const std::vector<uint8_t>& bytes) {
        Net::ChatMessage chat;
        if (!Net::decode(bytes.data(), bytes.size(), chat, Net::MessageType::Chat)) {
            return;
        }
        const std::string speaker = lower(chat.name);
        std::vector<ENetPeer*> peers;
        for (const auto& entry : players) {
            const Tomulo::GameObject* object = entry.second.peer != nullptr ? scene.findById(entry.first) : nullptr;
            if (object != nullptr && glm::distance(object->transform.position, at) <= range && !entry.second.blocked.has(speaker)) {
                peers.push_back(entry.second.peer);
            }
        }
        sendToPeers(peers, bytes, Net::ReliableChannel, true);
    }

    bool Server::handleFriendCommand(Player& player, const std::string& command, const std::vector<std::string>& args) {
        if (command == "msg" || command == "w" || command == "tell") {
            if (args.size() < 2) {
                tellPlayer(player, "Usage: /msg <player> <message> (anywhere in the world; /r <message> answers the last one who messaged you)");
            } else {
                sendWhisper(player, args[0], joinFrom(args, 1));
            }
            return true;
        }
        if (command == "r") {
            if (args.empty()) {
                tellPlayer(player, "Usage: /r <message> answers the last one who messaged you");
            } else if (player.replyTo.empty()) {
                tellPlayer(player, "Nobody has messaged you yet: /msg <player> <message>");
            } else {
                sendWhisper(player, player.replyTo, joinFrom(args, 0));
            }
            return true;
        }
        if (command != "friend" && command != "friends" && command != "block" && command != "unblock" && command != "blocked") {
            return false;
        }
        if (!config.requireAccounts) {
            tellPlayer(player, "This server has no accounts to keep friends on");
            return true;
        }
        // A list in as few chat lines as it takes.
        auto tellList = [&](std::string line, const NameList& list, bool online) {
            for (size_t i = 0; i < list.names.size(); i++) {
                const Player* other = online ? worldPlayer(list.names[i]) : nullptr;
                const std::string item = std::string(i == 0 ? " " : ", ") + list.names[i] + (other != nullptr && !hasBlocked(other->name, player.name) ? " (online)" : "");
                if (line.size() + item.size() > Net::MaxChatLength) {
                    tellPlayer(player, line);
                    line.clear();
                }
                line += item;
            }
            tellPlayer(player, line);
        };
        const bool listing = (command == "friends" || command == "friend") && args.empty();
        if (listing || command == "blocked") {
            if (command == "blocked") {
                if (player.blocked.names.empty()) {
                    tellPlayer(player, "You have not blocked anyone (/block <player>)");
                } else {
                    tellList("Blocked (" + std::to_string(player.blocked.names.size()) + "):", player.blocked, false);
                }
            } else if (player.friends.names.empty()) {
                tellPlayer(player, "No friends on your list yet: /friend add <player>, or FRIENDS in the menu (Esc)");
            } else {
                tellList("Friends (" + std::to_string(player.friends.names.size()) + "):", player.friends, true);
            }
            return true;
        }
        std::string verb, who;
        if (command == "block" || command == "unblock") {
            if (args.size() != 1) {
                tellPlayer(player, "Usage: /" + command + " <player>");
                return true;
            }
            verb = command;
            who = args[0];
        } else {
            verb = args.size() == 2 ? lower(args[0]) : std::string();
            if (verb != "add" && verb != "remove") {
                tellPlayer(player, "Usage: /friend add <player>, /friend remove <player>; /friends lists them");
                return true;
            }
            who = args[1];
        }
        std::string name;
        if (!accounts.find(who, name)) {
            tellPlayer(player, "There is no player called " + who);
            return true;
        }
        if (lower(name) == lower(player.name)) {
            tellPlayer(player, verb == "block" || verb == "unblock" ? "You cannot block yourself" : "You cannot be your own friend");
            return true;
        }
        const bool friends = verb == "add" || verb == "remove";
        const bool on = verb == "add" || verb == "block";
        if (verb == "add" && player.blocked.has(lower(name))) {
            tellPlayer(player, "You have blocked " + name + ": /unblock " + name + " first");
            return true;
        }
        std::string error;
        const Accounts::ListChange change = accounts.setListed(player.name, friends ? Accounts::List::Friends : Accounts::List::Blocked, name, on, error);
        if (change == Accounts::ListChange::NoAccount) {
            tellPlayer(player, "There is no player called " + who);
            return true;
        }
        if (change == Accounts::ListChange::Full) {
            tellPlayer(player, std::string("Your ") + (friends ? "friends" : "blocked") + " list is full (" + std::to_string(Accounts::MaxListed) + ")");
            return true;
        }
        if (change == Accounts::ListChange::Already) {
            tellPlayer(player, verb == "add" ? name + " is already your friend" : verb == "remove" ? name + " is not on your friends list"
                                                                              : verb == "block" ? "You have already blocked " + name : name + " is not blocked");
            return true;
        }
        // A blocked player is no friend.
        if (verb == "block") {
            accounts.setListed(player.name, Accounts::List::Friends, name, false, error);
            if (lower(player.replyTo) == lower(name)) {
                player.replyTo.clear();
            }
        }
        if (!error.empty()) {
            std::cout << "[server] saving the accounts failed: " << error << std::endl;
        }
        player.friends.assign(accounts.listed(player.name, Accounts::List::Friends));
        player.blocked.assign(accounts.listed(player.name, Accounts::List::Blocked));
        sendFriends(player);
        sendAccount(player.name);
        std::cout << "[server] " << player.name << (verb == "add" ? " made " : verb == "remove" ? " no longer has as a friend " : verb == "block" ? " blocked " : " unblocked ") << name
                  << (verb == "add" ? " a friend" : "") << std::endl;
        const Player* other = worldPlayer(name);
        const bool otherOnline = other != nullptr && !hasBlocked(name, player.name);
        if (verb == "add") {
            tellPlayer(player, name + " is now your friend" + (otherOnline ? " (online)" : ""));
            // Told, unless they blocked this one (or were told of it lately).
            const std::string noticeKey = lower(player.name) + " " + lower(name);
            const double now = steadyNow();
            auto told = friendNotices.find(noticeKey);
            if (otherOnline && (told == friendNotices.end() || now - told->second >= FriendNoticeSeconds)) {
                if (friendNotices.size() > 4096) {
                    for (auto it = friendNotices.begin(); it != friendNotices.end();) {
                        it = now - it->second >= FriendNoticeSeconds ? friendNotices.erase(it) : std::next(it);
                    }
                }
                friendNotices[noticeKey] = now;
                if (other->remote()) {
                    Cluster::TellMessage tell;
                    tell.kind = Cluster::TellMessage::Friended;
                    tell.from = player.name;
                    tell.to = name;
                    clusterSend(other->node, Cluster::encode(tell));
                } else {
                    tellPlayer(*other, player.name + " made you a friend. /friend add " + player.name + " adds them back, /block " + player.name + " stops them");
                }
            }
        } else if (verb == "remove") {
            tellPlayer(player, name + " is no longer your friend");
        } else {
            tellPlayer(player, verb == "block" ? "You blocked " + name + ": you no longer get their messages or see their chat, they cannot make you a friend, and you are offline to them. /unblock " + name + " undoes it"
                                               : "You unblocked " + name);
            // Whoever has this player as a friend here sees them online or not again (the blocked one, if here; the other servers
            // do it when the account's line comes).
            refreshFriendsOf(player.name);
        }
        return true;
    }
}
