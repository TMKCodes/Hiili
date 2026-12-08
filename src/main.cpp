#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <algorithm>
#include <string>

#include "application.hpp"
#include "Client/crashlog.hpp"
#include "Client/vulkancheck.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif
#include <vector>

// Options: --stats (print rates once per second),
//          --connect HOST[:PORT] (join a HiiliServer, default port 7777), --name NAME,
//          --password PASSWORD (else HIILI_PASSWORD, else the login screen asks), --register (create the account if
//          the server has none for the name), --time HOUR (a fixed hour of the day),
//          --demo-input (player walks in a circle by itself, for tests), --sim-latency MS, --sim-jitter MS,
//          --sim-loss PERCENT (simulate a slower network on this client's connection),
//          --no-update-check (do not look for a newer Hiili this time), --version (print the version and quit).
//          The game always plays on a server: without --connect the login screen asks for one.
static Tomulo::ApplicationConfig parseArguments(int argc, char* argv[]) {
    Tomulo::ApplicationConfig config;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        bool hasValue = i + 1 < argc;
        if (arg == "--stats") {
            config.printStats = true;
        } else if (arg == "--connect" && hasValue) {
            if (!Tomulo::Net::parseHostPort(argv[++i], config.connectHost, config.connectPort)) {
                throw std::invalid_argument("--connect expects HOST or HOST:PORT");
            }
        } else if (arg == "--name" && hasValue) {
            config.playerName = Tomulo::Net::sanitizeName(argv[++i]);
        } else if (arg == "--password" && hasValue) {
            config.password = argv[++i];
        } else if (arg == "--register") {
            config.registerAccount = true;
        } else if (arg == "--birth" && hasValue) {
            // YYYY-MM-DD, for --register.
            std::string digits = argv[++i];
            digits.erase(std::remove(digits.begin(), digits.end(), '-'), digits.end());
            if (digits.size() != 8 || digits.find_first_not_of("0123456789") != std::string::npos) {
                throw std::invalid_argument("--birth expects YYYY-MM-DD");
            }
            config.birth = static_cast<uint32_t>(std::stoul(digits));
        } else if (arg == "--time" && hasValue) {
            config.timeOfDay = std::stof(argv[++i]);
            if (config.timeOfDay < 0.0f || config.timeOfDay >= 24.0f) {
                throw std::invalid_argument("--time expects an hour from 0 to 24");
            }
        } else if (arg == "--demo-input") {
            config.demoInput = true;
        } else if (arg == "--sim-latency" && hasValue) {
            config.simLatencyMs = std::stod(argv[++i]);
            if (config.simLatencyMs < 0.0 || config.simLatencyMs > 5000.0) throw std::invalid_argument("--sim-latency must be 0-5000 ms");
        } else if (arg == "--sim-jitter" && hasValue) {
            config.simJitterMs = std::stod(argv[++i]);
            if (config.simJitterMs < 0.0 || config.simJitterMs > 5000.0) throw std::invalid_argument("--sim-jitter must be 0-5000 ms");
        } else if (arg == "--sim-loss" && hasValue) {
            config.simLossPercent = std::stod(argv[++i]);
            if (config.simLossPercent < 0.0 || config.simLossPercent > 100.0) throw std::invalid_argument("--sim-loss must be 0-100 percent");
        } else if (arg == "--no-update-check") {
            config.updateCheck = false;
        } else {
            throw std::invalid_argument("Unknown argument: " + arg + " (options: --stats, --connect HOST[:PORT], --name NAME, --password PASSWORD, --register, --time HOUR, --demo-input, --sim-latency MS, --sim-jitter MS, --sim-loss PERCENT, --no-update-check, --version)");
        }
    }
    // The password from the environment if not given (else the login screen asks for it).
    if (config.password.empty()) {
        if (const char* fromEnvironment = std::getenv("HIILI_PASSWORD")) {
            config.password = fromEnvironment;
        }
    }
    if (config.demoInput && config.connectHost.empty()) {
        throw std::invalid_argument("--demo-input needs --connect");
    }
    bool simulated = config.simLatencyMs > 0.0 || config.simJitterMs > 0.0 || config.simLossPercent > 0.0;
    if (simulated && config.connectHost.empty()) {
        throw std::invalid_argument("--sim-latency, --sim-jitter and --sim-loss need --connect");
    }
    return config;
}

// The game was called TerraForge up to 0.28.0: its files next to the game (the wallet, the login, the options and the
// inventory layouts) take the new name, so nobody loses their wallet or settings. Never over a newer file.
static void renameOldFiles() {
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(".", error)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("terraforge-", 0) != 0) {
            continue;
        }
        const std::filesystem::path renamed = "hiili-" + name.substr(std::strlen("terraforge-"));
        std::error_code renameError;
        if (!std::filesystem::exists(renamed, renameError)) {
            std::filesystem::rename(entry.path(), renamed, renameError);
        }
    }
}

// After LOG OUT in the menu: the game starts again, at the login screen. The options stay, but not the ones that log in by
// themselves (a --connect would log straight back in), nor HIILI_PASSWORD. A new process, so nothing of the last session is left.
static void startAgainAtLogin(int argc, char* argv[]) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--register" || arg == "--demo-input") {
            continue;
        }
        if (arg == "--connect" || arg == "--name" || arg == "--password" || arg == "--birth" || arg == "--sim-latency" || arg == "--sim-jitter" || arg == "--sim-loss") {
            i++;
            continue;
        }
        args.push_back(arg);
    }
#ifdef _WIN32
    _putenv_s("HIILI_PASSWORD", "");
    char path[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameA(nullptr, path, sizeof(path));
    if (length == 0 || length >= sizeof(path)) {
        return;
    }
    std::string command = std::string("\"") + path + "\"";
    for (const std::string& arg : args) {
        command += " \"" + arg + "\"";
    }
    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION started{};
    if (CreateProcessA(path, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &started)) {
        CloseHandle(started.hThread);
        CloseHandle(started.hProcess);
    }
#else
    unsetenv("HIILI_PASSWORD");
    std::vector<char*> list;
    list.push_back(argv[0]);
    for (std::string& arg : args) {
        list.push_back(&arg[0]);
    }
    list.push_back(nullptr);
    execv("/proc/self/exe", list.data());
#endif
}

int main(int argc, char* argv[]) {
    // A crash or an uncaught exception, on any thread, leaves its stack in hiili-crash.txt.
    Tomulo::CrashLog::install();
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--version") == 0) {
            std::cout << Tomulo::Net::productText("Hiili") << std::endl;
            return 0;
        }
    }
    try {
        renameOldFiles();
        // No usable Vulkan driver: says so and offers the driver page, instead of a bare error later.
        if (!Tomulo::VulkanCheck::ensureAvailable()) {
            Tomulo::CrashLog::write("error: no usable Vulkan driver");
            return Tomulo::VulkanCheck::NoDriverExitCode;
        }
        bool loggedOut = false;
        {
            Tomulo::Application app(parseArguments(argc, argv));
            app.run();
            loggedOut = app.logoutRequested;
        }
        // (The window and the connection are closed by now.)
        if (loggedOut) {
            startAgainAtLogin(argc, argv);
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        // Started from Explorer the console goes with the game: the error stays in hiili-crash.txt, and is said once.
        Tomulo::CrashLog::write(std::string("error: ") + e.what());
#ifdef _WIN32
        MessageBoxA(nullptr, (std::string(e.what()) + "\n\n(Also in hiili-crash.txt.)").c_str(), "Hiili stopped", MB_OK | MB_ICONERROR);
#endif
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
