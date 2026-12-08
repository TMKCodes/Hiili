// Moderation: admins mute players (/mute, kept on the account like a ban, so it lasts through relogs and restarts), players report
// one another (/report, which the client's REPORT menu sends; written to reports.txt with the reported player's last lines and
// where they were, told to the admins online, read with /reports), and every chat line and new account's name goes through the
// chat filter (Server/chatfilter.hpp) here on the server, where it cannot be skipped.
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
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace Tomulo {
    namespace {
        double steadyNow() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        int64_t unixNow() {
            return static_cast<int64_t>(std::time(nullptr));
        }
        std::string lower(std::string text) {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }
        bool digitsOnly(const std::string& text) {
            return !text.empty() && text.size() <= 9 && text.find_first_not_of("0123456789") == std::string::npos;
        }
        std::string joinFrom(const std::vector<std::string>& words, size_t from) {
            std::string out;
            for (size_t i = from; i < words.size(); i++) {
                out += (out.empty() ? "" : " ") + words[i];
            }
            return out;
        }
        // "45 minutes", "3 hours 10 minutes", "2 days 4 hours".
        std::string howLong(int64_t seconds) {
            const int64_t minutes = std::max<int64_t>(1, (seconds + 59) / 60);
            auto unit = [](int64_t n, const char* one) { return std::to_string(n) + " " + one + (n == 1 ? "" : "s"); };
            if (minutes < 60) {
                return unit(minutes, "minute");
            }
            if (minutes < 48 * 60) {
                return unit(minutes / 60, "hour") + (minutes % 60 != 0 ? " " + unit(minutes % 60, "minute") : "");
            }
            const int64_t hours = minutes / 60;
            return unit(hours / 24, "day") + (hours % 24 != 0 ? " " + unit(hours % 24, "hour") : "");
        }
        std::string utcText(int64_t seconds, const char* format) {
            const std::time_t t = static_cast<std::time_t>(seconds);
            std::tm day{};
#ifdef _WIN32
            gmtime_s(&day, &t);
#else
            gmtime_r(&t, &day);
#endif
            char text[40];
            std::strftime(text, sizeof(text), format, &day);
            return text;
        }
        std::string placeText(const glm::dvec3& at) {
            std::ostringstream out;
            out << std::fixed << std::setprecision(1) << "x " << at.x << " y " << at.y << " z " << at.z;
            return out.str();
        }
        const char* const ReportReasons[] = {"chat", "griefing", "cheating", "name", "other"};
        // The report headers in the file ("#12 2026-11-06 14:03:22 UTC Bob reported Alice for chat: ..."), each with the lines
        // under it.
        struct ReportBlock {
            long number = 0;
            std::vector<std::string> lines;
        };
        std::vector<ReportBlock> readReports(const std::string& path) {
            std::vector<ReportBlock> blocks;
            std::ifstream file(path, std::ios::binary);
            if (!file) {
                return blocks;
            }
            // The last half megabyte is plenty for what an admin reads in the game.
            file.seekg(0, std::ios::end);
            const std::streamoff size = file.tellg();
            const std::streamoff tail = 512 * 1024;
            file.seekg(size > tail ? size - tail : 0);
            std::string line;
            if (size > tail) {
                std::getline(file, line);
            }
            while (std::getline(file, line)) {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (line.size() > 1 && line[0] == '#' && std::isdigit(static_cast<unsigned char>(line[1]))) {
                    ReportBlock block;
                    block.number = std::strtol(line.c_str() + 1, nullptr, 10);
                    block.lines.push_back(line);
                    blocks.push_back(std::move(block));
                } else if (!blocks.empty() && !line.empty() && line[0] == ' ') {
                    blocks.back().lines.push_back(line);
                }
            }
            return blocks;
        }
        // Who reported whom, from a header.
        bool reportNames(const std::string& header, std::string& reporter, std::string& reported, std::string& reason) {
            std::istringstream in(header);
            std::string number, date, time, utc, verb, forWord;
            in >> number >> date >> time >> utc >> reporter >> verb >> reported >> forWord >> reason;
            if (!reason.empty() && reason.back() == ':') {
                reason.pop_back();
            }
            return verb == "reported" && forWord == "for";
        }
    }

    void Server::loadModeration() {
        const size_t slash = config.accountsPath.find_last_of("/\\");
        const std::string folder = slash == std::string::npos ? std::string() : config.accountsPath.substr(0, slash + 1);
        chatFilter.setPath(config.chatFilterPath.empty() ? folder + "chatfilter.txt" : config.chatFilterPath);
        reportsPath = config.reportsPath.empty() ? folder + "reports.txt" : config.reportsPath;
        std::string error;
        if (!chatFilter.load(error)) {
            std::cout << "[server] chat filter: " << error << " (the chat goes unfiltered until it can be read)" << std::endl;
        } else {
            std::cout << "[server] chat filter: " << chatFilter.size() << " words, mode " << ChatFilter::modeName(chatFilter.mode()) << " (" << chatFilter.getPath()
                      << "); reports go to " << reportsPath << std::endl;
        }
    }

    void Server::updateModeration() {
        std::string error;
        if (chatFilter.reloadIfChanged(error)) {
            if (!error.empty()) {
                std::cout << "[server] chat filter: " << error << std::endl;
            } else {
                std::cout << "[server] chat filter read again: " << chatFilter.size() << " words, mode " << ChatFilter::modeName(chatFilter.mode()) << std::endl;
            }
        }
    }

    void Server::rememberChat(Player& player, const std::string& text, const char* how) {
        SaidLine line;
        line.when = unixNow();
        line.text = text;
        line.how = how;
        player.recentChat.push_back(std::move(line));
        while (player.recentChat.size() > RecentChatLines) {
            player.recentChat.pop_front();
        }
    }

    void Server::keepLeftChat(const Player& player) {
        if (player.bot || player.remote()) {
            return;
        }
        const double now = steadyNow();
        for (auto it = leftChat.begin(); it != leftChat.end();) {
            it = now - it->second.leftAt > LeftChatSeconds ? leftChat.erase(it) : std::next(it);
        }
        LeftChatter& left = leftChat[lower(player.name)];
        left.leftAt = now;
        left.name = player.name;
        left.lines = player.recentChat;
        if (const Tomulo::GameObject* body = scene.findById(player.id)) {
            left.position = body->transform.position;
        }
    }

    void Server::takeLeftChat(Player& player) {
        auto left = leftChat.find(lower(player.name));
        if (left == leftChat.end()) {
            return;
        }
        if (steadyNow() - left->second.leftAt <= LeftChatSeconds) {
            player.recentChat = std::move(left->second.lines);
        }
        leftChat.erase(left);
    }

    bool Server::moderateChat(Player& player, std::string& text) {
        if (config.requireAccounts) {
            const int64_t now = unixNow();
            std::string why;
            const int64_t until = accounts.mutedUntil(player.name, now, &why);
            if (until != 0) {
                rememberChat(player, text, "muted");
                tellPlayer(player, std::string("You are muted ") + (until == Accounts::MuteForever ? "until an admin unmutes you" : "for " + howLong(until - now) + " more")
                                       + (why.empty() ? "" : ": " + why) + ". Commands still work.");
                std::cout << "[server] " << player.name << " is muted: " << text << std::endl;
                return false;
            }
        }
        std::string masked, found;
        if (chatFilter.check(text, masked, found)) {
            rememberChat(player, text, "");
            return true;
        }
        if (chatFilter.mode() == ChatFilter::Mode::Block) {
            rememberChat(player, text, "blocked");
            tellPlayer(player, "Not sent: this server's chat filter does not allow a word in it");
            std::cout << "[server] chat filter blocked " << player.name << " (" << found << "): " << text << std::endl;
            return false;
        }
        rememberChat(player, text, "masked");
        std::cout << "[server] chat filter masked " << found << " for " << player.name << ": " << text << std::endl;
        text = masked;
        return true;
    }

    bool Server::nameAllowed(const std::string& name) {
        std::string found;
        if (chatFilter.nameAllowed(name, found)) {
            return true;
        }
        std::cout << "[server] refused the new name " << name << ": the chat filter's " << found << std::endl;
        return false;
    }

    bool Server::handleModerationCommand(Player& player, const std::string& command, const std::vector<std::string>& args) {
        if (command == "report") {
            handleReport(player, args);
            return true;
        }
        if (!player.admin || (command != "mute" && command != "unmute" && command != "mutes" && command != "reports" && command != "filter")) {
            return false;
        }
        if (command == "reports") {
            listReports(player, args);
            return true;
        }
        if (command == "filter") {
            handleFilterCommand(player, args);
            return true;
        }
        if (!config.requireAccounts) {
            tellPlayer(player, "This server has no accounts to keep a mute on");
            return true;
        }
        const int64_t now = unixNow();
        if (command == "mutes") {
            const std::vector<std::pair<std::string, int64_t>> list = accounts.muted(now);
            std::string line = "Muted:";
            if (list.empty()) {
                line += " none";
            }
            for (const auto& entry : list) {
                const std::string item = " " + entry.first + " (" + (entry.second == Accounts::MuteForever ? std::string("until /unmute") : howLong(entry.second - now)) + ")";
                if (line.size() + item.size() > Net::MaxChatLength) {
                    tellPlayer(player, line);
                    line.clear();
                }
                line += item;
            }
            tellPlayer(player, line);
            return true;
        }
        if (args.empty() || (command == "unmute" && args.size() != 1)) {
            tellPlayer(player, command == "mute" ? "Usage: /mute <player> [minutes] [reason] (without minutes: until /unmute)" : "Usage: /unmute <player>");
            return true;
        }
        std::string name;
        if (!accounts.find(args[0], name)) {
            tellPlayer(player, "There is no account called " + args[0]);
            return true;
        }
        Player* target = findOnline(name);
        std::string error;
        if (command == "unmute") {
            if (!accounts.setMuted(name, 0, std::string(), now, error)) {
                tellPlayer(player, name + " is not muted");
                return true;
            }
            std::cout << "[server] admin " << player.name << " unmuted " << name << std::endl;
            tellPlayer(player, "Unmuted " + name);
            if (target != nullptr) {
                tellPlayer(*target, "You can chat again");
            }
        } else {
            if (lower(name) == lower(player.name)) {
                tellPlayer(player, "You cannot mute yourself");
                return true;
            }
            if (accounts.isAdmin(name)) {
                tellPlayer(player, name + " is an admin: admins cannot be muted");
                return true;
            }
            int64_t minutes = 0;
            size_t reasonFrom = 1;
            if (args.size() > 1 && digitsOnly(args[1])) {
                minutes = std::stoll(args[1]);
                reasonFrom = 2;
                if (minutes < 1 || minutes > 10LL * 365 * 24 * 60) {
                    tellPlayer(player, "Minutes from 1 to " + std::to_string(10LL * 365 * 24 * 60) + " (ten years), or none: until /unmute");
                    return true;
                }
            }
            const std::string why = joinFrom(args, reasonFrom).substr(0, 120);
            const int64_t until = minutes == 0 ? Accounts::MuteForever : now + minutes * 60;
            accounts.setMuted(name, until, why, now, error);
            const std::string span = minutes == 0 ? std::string("until an admin unmutes you") : "for " + howLong(minutes * 60);
            std::cout << "[server] admin " << player.name << " muted " << name << " " << (minutes == 0 ? std::string("until unmuted") : "for " + howLong(minutes * 60))
                      << (why.empty() ? "" : ": " + why) << std::endl;
            tellPlayer(player, "Muted " + name + " " + (minutes == 0 ? std::string("until /unmute") : "for " + howLong(minutes * 60)));
            if (target != nullptr) {
                tellPlayer(*target, "An admin muted you " + span + (why.empty() ? "" : ": " + why) + ". You can still play and use commands.");
            }
        }
        if (!error.empty()) {
            std::cout << "[server] saving the accounts failed: " << error << std::endl;
            tellPlayer(player, "Done for now, but saving the accounts failed (see the server log)");
        }
        sendAccount(name);
        return true;
    }

    void Server::handleReport(Player& player, const std::vector<std::string>& args) {
        const std::string usage = "Usage: /report <player> <chat|griefing|cheating|name|other> [what happened]";
        if (args.size() < 2) {
            tellPlayer(player, usage);
            return;
        }
        const std::string reason = lower(args[1]);
        if (std::find(std::begin(ReportReasons), std::end(ReportReasons), reason) == std::end(ReportReasons)) {
            tellPlayer(player, usage);
            return;
        }
        const std::string note = joinFrom(args, 2).substr(0, 200);
        const std::string wanted = lower(args[0]);
        if (wanted == lower(player.name)) {
            tellPlayer(player, "You cannot report yourself");
            return;
        }
        // Who: playing here, on another server of the cluster, left a little while ago, or an account.
        std::string name;
        std::string where;
        const std::deque<SaidLine>* lines = nullptr;
        if (Player* online = findOnline(args[0])) {
            name = online->name;
            lines = &online->recentChat;
            const Tomulo::GameObject* body = scene.findById(online->id);
            where = "playing here" + (body != nullptr ? ", at " + placeText(body->transform.position) : std::string());
        }
        if (name.empty()) {
            for (const auto& entry : players) {
                if (entry.second.remote() && lower(entry.second.name) == wanted) {
                    name = entry.second.name;
                    const Tomulo::GameObject* body = scene.findById(entry.second.id);
                    where = "playing on server " + std::to_string(entry.second.node) + " (its chat is not kept here)"
                            + (body != nullptr ? ", at " + placeText(body->transform.position) : std::string());
                    break;
                }
            }
        }
        if (name.empty()) {
            auto left = leftChat.find(wanted);
            if (left != leftChat.end() && steadyNow() - left->second.leftAt <= LeftChatSeconds) {
                name = left->second.name;
                lines = &left->second.lines;
                where = "left " + howLong(static_cast<int64_t>(steadyNow() - left->second.leftAt)) + " ago, at " + placeText(left->second.position);
            }
        }
        if (name.empty() && config.requireAccounts && accounts.find(args[0], name)) {
            where = "not playing (nothing of theirs is kept here)";
        }
        if (name.empty()) {
            tellPlayer(player, "No player called " + args[0]);
            return;
        }
        // How often: once in ReportSeconds, ReportsPerHour an hour, the same player once in ReportSameSeconds.
        const double now = steadyNow();
        const std::string reporterKey = lower(player.name);
        std::deque<double>& times = reportTimes[reporterKey];
        while (!times.empty() && now - times.front() > 3600.0) {
            times.pop_front();
        }
        for (auto it = reportedPairs.begin(); it != reportedPairs.end();) {
            it = now - it->second > ReportSameSeconds ? reportedPairs.erase(it) : std::next(it);
        }
        if (!times.empty() && now - times.back() < ReportSeconds) {
            tellPlayer(player, "Wait " + std::to_string(static_cast<int>(ReportSeconds - (now - times.back())) + 1) + " seconds before your next report");
            return;
        }
        if (static_cast<int>(times.size()) >= ReportsPerHour) {
            tellPlayer(player, "You have sent " + std::to_string(times.size()) + " reports in the last hour: the admins have them. Wait a while for more");
            return;
        }
        const std::pair<std::string, std::string> pair(reporterKey, lower(name));
        if (reportedPairs.count(pair) != 0) {
            tellPlayer(player, "You reported " + name + " a moment ago: the admins have it");
            return;
        }
        // The number: one more than the file's last.
        if (reportNumber == 0) {
            const std::vector<ReportBlock> known = readReports(reportsPath);
            reportNumber = known.empty() ? -1 : known.back().number;
        }
        const long number = std::max(0L, reportNumber) + 1;
        const int64_t when = unixNow();
        std::ostringstream block;
        block << "#" << number << " " << utcText(when, "%Y-%m-%d %H:%M:%S") << " UTC " << player.name << " reported " << name << " for " << reason
              << (note.empty() ? "" : ": " + note) << "\n";
        block << "  " << name << ": " << where << "\n";
        if (const Tomulo::GameObject* body = scene.findById(player.id)) {
            block << "  " << player.name << " (reporting): at " << placeText(body->transform.position) << "\n";
        }
        if (lines != nullptr) {
            if (lines->empty()) {
                block << "  " << name << " said nothing lately\n";
            } else {
                block << "  " << name << "'s last lines (UTC):\n";
                for (const SaidLine& said : *lines) {
                    block << "    " << utcText(said.when, "%H:%M:%S") << " " << (said.how[0] != 0 ? std::string("(") + said.how + ") " : std::string()) << said.text << "\n";
                }
            }
        }
        {
            std::ofstream file(reportsPath, std::ios::binary | std::ios::app);
            file << block.str() << "\n";
            file.flush();
            if (!file) {
                std::cout << "[server] could not write the report to " << reportsPath << ":\n" << block.str() << std::endl;
                tellPlayer(player, "Your report could not be saved: try again later");
                return;
            }
        }
        reportNumber = number;
        times.push_back(now);
        reportedPairs[pair] = now;
        std::cout << "[server] report " << block.str() << std::flush;
        tellPlayer(player, "Thank you: your report #" + std::to_string(number) + " on " + name + " is with the admins");
        const std::string notice = "Report #" + std::to_string(number) + ": " + player.name + " reported " + name + " for " + reason + (note.empty() ? "" : " (" + note + ")");
        for (auto& entry : players) {
            if (entry.second.admin && !entry.second.bot && !entry.second.remote() && entry.second.peer != nullptr) {
                tellPlayer(entry.second, notice.substr(0, Net::MaxChatLength));
                tellPlayer(entry.second, "/reports #" + std::to_string(number) + " shows it");
            }
        }
    }

    void Server::listReports(Player& player, const std::vector<std::string>& args) {
        const std::vector<ReportBlock> blocks = readReports(reportsPath);
        // Long lines of the file go out in pieces (a chat line holds MaxChatLength).
        auto tell = [&](const std::string& text) {
            for (size_t at = 0; at < text.size(); at += Net::MaxChatLength) {
                tellPlayer(player, text.substr(at, Net::MaxChatLength));
            }
        };
        if (blocks.empty()) {
            tellPlayer(player, "No reports yet (" + reportsPath + ")");
            return;
        }
        if (args.size() == 1 && args[0].size() > 1 && args[0][0] == '#' && digitsOnly(args[0].substr(1))) {
            const long wanted = std::strtol(args[0].c_str() + 1, nullptr, 10);
            for (const ReportBlock& block : blocks) {
                if (block.number == wanted) {
                    for (const std::string& line : block.lines) {
                        tell(line.find_first_not_of(' ') == std::string::npos ? line : line.substr(std::min<size_t>(line.find_first_not_of(' '), 2)));
                    }
                    return;
                }
            }
            tellPlayer(player, "No report " + args[0] + " in the last of " + reportsPath);
            return;
        }
        size_t count = 5;
        std::string who;
        if (args.size() == 1 && digitsOnly(args[0])) {
            count = static_cast<size_t>(std::clamp(std::stoi(args[0]), 1, 20));
        } else if (args.size() == 1) {
            who = lower(args[0]);
        } else if (!args.empty()) {
            tellPlayer(player, "Usage: /reports [count | player | #number]");
            return;
        }
        std::vector<const ReportBlock*> shown;
        for (auto it = blocks.rbegin(); it != blocks.rend() && shown.size() < count; ++it) {
            std::string reporter, reported, reason;
            if (!who.empty() && !(reportNames(it->lines[0], reporter, reported, reason) && (lower(reported) == who || lower(reporter) == who))) {
                continue;
            }
            shown.push_back(&*it);
        }
        if (shown.empty()) {
            tellPlayer(player, "No reports on or by " + args[0]);
            return;
        }
        tellPlayer(player, std::string(who.empty() ? "The last reports" : "The last reports on or by " + args[0]) + " (/reports #number shows one):");
        for (auto it = shown.rbegin(); it != shown.rend(); ++it) {
            // "#12 2026-11-06 14:03:22 UTC Bob reported ..." without the year, the seconds and "UTC".
            std::string line = (*it)->lines[0];
            std::istringstream in(line);
            std::string number, date, time, utc;
            in >> number >> date >> time >> utc;
            std::string rest;
            std::getline(in, rest);
            tell(number + " " + (date.size() == 10 ? date.substr(5) : date) + " " + time.substr(0, 5) + rest);
        }
    }

    void Server::handleFilterCommand(Player& player, const std::vector<std::string>& args) {
        const std::string sub = args.empty() ? std::string() : lower(args[0]);
        std::string error;
        if (sub.empty()) {
            tellPlayer(player, "Chat filter: " + std::to_string(chatFilter.size()) + " words, mode " + ChatFilter::modeName(chatFilter.mode()) + " (" + chatFilter.getPath() + ")");
            tellPlayer(player, "/filter mask|block, /filter add <word>, /filter remove <word>, /filter test <text>, /filter reload");
            tellPlayer(player, "word: on its own, word*: words starting with it, *word: ending with it, *word*: anywhere");
            return;
        }
        if (sub == "mask" || sub == "block") {
            if (!chatFilter.setMode(sub == "mask" ? ChatFilter::Mode::Mask : ChatFilter::Mode::Block, error)) {
                tellPlayer(player, std::string("The filter already ") + (sub == "mask" ? "masks words" : "blocks lines"));
                return;
            }
            std::cout << "[server] admin " << player.name << " set the chat filter to " << sub << std::endl;
            tellPlayer(player, sub == "mask" ? "The filter now shows a word it finds as ***" : "The filter now stops a line with a word it finds");
        } else if ((sub == "add" || sub == "remove") && args.size() >= 2) {
            const std::string word = joinFrom(args, 1);
            const bool changed = sub == "add" ? chatFilter.add(word, error) : chatFilter.remove(word, error);
            if (!changed) {
                tellPlayer(player, sub == "add" ? word + " is in the list already (or is not a word)" : word + " is not in the list (write it as the list does, stars too)");
                return;
            }
            std::cout << "[server] admin " << player.name << (sub == "add" ? " added " : " removed ") << word << (sub == "add" ? " to" : " from") << " the chat filter" << std::endl;
            tellPlayer(player, (sub == "add" ? "Added " : "Removed ") + word + " (" + std::to_string(chatFilter.size()) + " words)");
        } else if (sub == "test" && args.size() >= 2) {
            const std::string text = joinFrom(args, 1);
            std::string masked, found;
            if (chatFilter.check(text, masked, found)) {
                tellPlayer(player, "Allowed in the chat" + std::string(chatFilter.nameAllowed(text, found) ? " and as a name" : ", not as a name (" + found + ")"));
            } else {
                tellPlayer(player, std::string(chatFilter.mode() == ChatFilter::Mode::Block ? "Blocked" : "Masked") + " (" + found + "): " + masked);
            }
            return;
        } else if (sub == "reload") {
            if (!chatFilter.load(error)) {
                tellPlayer(player, "Could not read the filter: " + error);
                return;
            }
            tellPlayer(player, "Read the filter again: " + std::to_string(chatFilter.size()) + " words, mode " + ChatFilter::modeName(chatFilter.mode()));
            return;
        } else {
            tellPlayer(player, "/filter mask|block, /filter add <word>, /filter remove <word>, /filter test <text>, /filter reload");
            return;
        }
        if (!error.empty()) {
            std::cout << "[server] saving the chat filter failed: " << error << std::endl;
            tellPlayer(player, "Done for now, but saving the filter failed (see the server log)");
        }
    }

    // ---- Deleting an account (Server::deleteAccount). ----

    void Server::handleDeleteAccount(Player& player, const std::vector<std::string>& args) {
        if (!config.requireAccounts) {
            tellPlayer(player, "This server has no accounts to delete");
            return;
        }
        if (args.empty()) {
            // What it does, and the line that does it: the player types their own name, so it is never done by a slip.
            tellPlayer(player, "/deleteaccount " + player.name + " deletes your account for good: your bag, skills, quests, look, tagged animals, explored map, "
                               "e-mail address, friends, land parcels and linked wallet go. What you built stays but becomes anyone's. It cannot be undone");
            if (player.admin) {
                tellPlayer(player, "/deleteaccount <player> deletes another player's account the same way");
            }
            return;
        }
        if (args.size() != 1) {
            tellPlayer(player, "Usage: /deleteaccount " + player.name + (player.admin ? " (or another player's name)" : ""));
            return;
        }
        if (lower(args[0]) == lower(player.name)) {
            std::cout << "[server] " << player.name << " deleted their account" << std::endl;
            deleteAccount(player.name, true);
            return;
        }
        if (!player.admin) {
            tellPlayer(player, "To delete your account, type your own name after it: /deleteaccount " + player.name);
            return;
        }
        std::string name;
        if (!accounts.find(args[0], name)) {
            tellPlayer(player, "There is no account called " + args[0]);
            return;
        }
        if (accounts.isAdmin(name)) {
            tellPlayer(player, name + " is an admin: take the admin flag off in the accounts file first");
            return;
        }
        std::cout << "[server] admin " << player.name << " deleted the account " << name << std::endl;
        deleteAccount(name, true);
        tellPlayer(player, "Deleted the account " + name + " and everything kept of it");
    }

    void Server::deleteAccount(const std::string& name, bool tellCluster) {
        // (As registered. One another server deleted may not have reached this one's file yet: what is kept of it goes anyway.)
        std::string canonical = name;
        accounts.find(name, canonical);
        const std::string key = lower(canonical);
        std::string error;
        const bool had = accounts.remove(canonical, error);
        if (!error.empty()) {
            std::cout << "[server] saving the accounts failed: " << error << std::endl;
        }
        if (tellCluster) {
            sendAccountDeleted(canonical);
        }
        // Sent away if playing here; removePlayer then keeps nothing of them.
        for (auto& entry : players) {
            Player& target = entry.second;
            if (target.bot || target.remote() || lower(target.name) != key) {
                continue;
            }
            target.forgotten = true;
            kick(target, Net::ReasonAccountDeleted, "Your account was deleted, and everything kept of it");
        }
        const Building::PlacedObjects::Forgotten freed = world.forgetPlayer(canonical);
        const int pets = flock.releaseAll(canonical);
        if (maps) {
            maps->forgetExplored(canonical);
        }
        // The parcels, wallet links and payments (only the server that sells them keeps them).
        bool parcels = false;
        if (ledger && ledger->forget(canonical)) {
            parcels = true;
            std::string parcelError;
            if (!ledger->save(parcelError)) {
                std::cout << "[server] saving the parcels failed: " << parcelError << std::endl;
            }
            parcelMap.set(ledger->active());
            broadcastParcels(parcelMap.all(), true);
        }
        forgetReporter(canonical);
        // What is held while the server runs.
        leftHealth.erase(canonical);
        leftChat.erase(key);
        reportTimes.erase(key);
        for (auto it = reportedPairs.begin(); it != reportedPairs.end();) {
            it = it->first.first == key || it->first.second == key ? reportedPairs.erase(it) : std::next(it);
        }
        resetCodes.erase(key);
        resetAsked.erase(key);
        piecesTakenDown.erase(canonical);
        for (auto it = raidRewards.begin(); it != raidRewards.end();) {
            it = it->first.second == canonical ? raidRewards.erase(it) : std::next(it);
        }
        for (auto it = friendNotices.begin(); it != friendNotices.end();) {
            // (Keyed "from to", both lower case.)
            const size_t space = it->first.find(' ');
            const bool theirs = space != std::string::npos && (it->first.substr(0, space) == key || it->first.substr(space + 1) == key);
            it = theirs ? friendNotices.erase(it) : std::next(it);
        }
        // Off the friends and blocked lists of those playing here (Accounts::remove took it off the accounts).
        for (auto& entry : players) {
            Player& other = entry.second;
            if (other.bot || other.remote() || other.forgotten) {
                continue;
            }
            if (lower(other.replyTo) == key) {
                other.replyTo.clear();
            }
            if (other.friends.has(key) || other.blocked.has(key)) {
                other.friends.assign(accounts.listed(other.name, Accounts::List::Friends));
                other.blocked.assign(accounts.listed(other.name, Accounts::List::Blocked));
                sendFriends(other);
            }
        }
        std::cout << "[server] deleted " << (had ? "the account " : "what was kept of ") << canonical << ": " << freed.pieces << " piece(s) now anyone's, "
                  << freed.notices << " notice(s) taken down, " << pets << " tagged animal(s) let go" << (parcels ? ", their parcels and wallet links" : "") << std::endl;
    }

    void Server::forgetReporter(const std::string& name) {
        std::ifstream in(reportsPath, std::ios::binary);
        if (!in) {
            return;
        }
        // "#12 2026-11-06 14:03:22 UTC Bob reported Alice for chat: ..." and "  Bob (reporting): at x .. y .. z ..": the name in
        // the header and that line of each report Bob made.
        // (No space in it: the header is still read as one, reportNames.)
        const std::string replacement = "(deleted-account)";
        const std::string reporting = "  " + name + " (reporting):";
        std::string text, line;
        bool theirs = false, changed = false;
        while (std::getline(in, line)) {
            const bool carriageReturn = !line.empty() && line.back() == '\r';
            if (carriageReturn) {
                line.pop_back();
            }
            if (line.size() > 1 && line[0] == '#' && std::isdigit(static_cast<unsigned char>(line[1]))) {
                std::string reporter, reported, reason;
                theirs = reportNames(line, reporter, reported, reason) && reporter == name;
                if (theirs) {
                    const size_t at = line.find(" UTC " + name + " reported ");
                    if (at != std::string::npos) {
                        line.replace(at + 5, name.size(), replacement);
                        changed = true;
                    }
                }
            } else if (theirs && line.compare(0, reporting.size(), reporting) == 0) {
                line = "  " + replacement + " (reporting)";
                changed = true;
            }
            text += line;
            text += carriageReturn ? "\r\n" : "\n";
        }
        in.close();
        if (!changed) {
            return;
        }
        std::string error;
        if (!writeAtomic(reportsPath, text, error)) {
            std::cout << "[server] could not take a deleted account's name out of " << reportsPath << ": " << error << std::endl;
        }
    }
}
