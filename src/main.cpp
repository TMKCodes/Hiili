#include <cctype>
#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <string>

#include "application.hpp"

// Options: --stats (print simulation and render rates once per second), --tick-rate N (simulation Hz),
//          --connect HOST[:PORT] (join a TerraForgeServer, default port 7777), --name NAME,
//          --password PASSWORD (else TERRAFORGE_PASSWORD, else the login screen asks), --register (create the account if
//          the server has none for the name),
//          --demo-input (player walks in a circle by itself, for tests), --demo-build (places and removes
//          a few objects by script, for tests), --demo-dig (digs a pit and piles soil by script, for
//          tests), --sim-latency MS, --sim-jitter MS, --sim-loss PERCENT (simulate a slower network
//          on this client's connection), --world PATH (offline: load and save placed objects, carried
//          material and the terrain).
static Tomulo::ApplicationConfig parseArguments(int argc, char* argv[]) {
    Tomulo::ApplicationConfig config;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        bool hasValue = i + 1 < argc;
        if (arg == "--stats") {
            config.printStats = true;
        } else if (arg == "--tick-rate" && hasValue) {
            config.tickRate = std::stod(argv[++i]);
            if (config.tickRate <= 0.0 || config.tickRate > 1000.0) {
                throw std::invalid_argument("--tick-rate must be between 0 and 1000");
            }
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
        } else if (arg == "--time" && hasValue) {
            config.timeOfDay = std::stof(argv[++i]);
            if (config.timeOfDay < 0.0f || config.timeOfDay >= 24.0f) {
                throw std::invalid_argument("--time expects an hour from 0 to 24");
            }
        } else if (arg == "--camera" && i + 3 < argc) {
            config.hasCameraStart = true;
            for (int k = 0; k < 3; k++) {
                config.cameraStart[k] = std::stof(argv[++i]);
            }
            // An optional yaw in degrees (0 looks along +X, -90 along -Z).
            if (i + 1 < argc && (std::isdigit(static_cast<unsigned char>(argv[i + 1][0])) || argv[i + 1][0] == '-')) {
                config.cameraStart[3] = std::stof(argv[++i]);
            }
        } else if (arg == "--offline") {
            config.offline = true;
        } else if (arg == "--demo-input") {
            config.demoInput = true;
        } else if (arg == "--demo-build") {
            config.demoBuild = true;
        } else if (arg == "--demo-dig") {
            config.demoDig = true;
        } else if (arg == "--sim-latency" && hasValue) {
            config.simLatencyMs = std::stod(argv[++i]);
            if (config.simLatencyMs < 0.0 || config.simLatencyMs > 5000.0) throw std::invalid_argument("--sim-latency must be 0-5000 ms");
        } else if (arg == "--sim-jitter" && hasValue) {
            config.simJitterMs = std::stod(argv[++i]);
            if (config.simJitterMs < 0.0 || config.simJitterMs > 5000.0) throw std::invalid_argument("--sim-jitter must be 0-5000 ms");
        } else if (arg == "--sim-loss" && hasValue) {
            config.simLossPercent = std::stod(argv[++i]);
            if (config.simLossPercent < 0.0 || config.simLossPercent > 100.0) throw std::invalid_argument("--sim-loss must be 0-100 percent");
        } else if (arg == "--world" && hasValue) {
            config.worldPath = argv[++i];
        } else {
            throw std::invalid_argument("Unknown argument: " + arg + " (options: --stats, --tick-rate N, --connect HOST[:PORT], --name NAME, --password PASSWORD, --register, --offline, --time HOUR, --camera X Y Z [YAW], --demo-input, --demo-build, --demo-dig, --sim-latency MS, --sim-jitter MS, --sim-loss PERCENT, --world PATH)");
        }
    }
    // The password from the environment if not given (else the login screen asks for it).
    if (config.password.empty()) {
        if (const char* fromEnvironment = std::getenv("TERRAFORGE_PASSWORD")) {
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
    if (!config.worldPath.empty() && !config.connectHost.empty()) {
        throw std::invalid_argument("--world is for offline play; online the server keeps the world (TerraForgeServer --world)");
    }
    return config;
}

int main(int argc, char* argv[]) {
    try {
        Tomulo::Application app(parseArguments(argc, argv));
        app.run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
