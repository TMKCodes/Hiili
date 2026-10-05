#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <string>

#include "application.hpp"

// Options: --stats (print simulation and render rates once per second), --tick-rate N (simulation Hz),
//          --connect HOST[:PORT] (join a TomuloServer, default port 7777), --name NAME,
//          --demo-input (player walks in a circle by itself, for tests).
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
        } else if (arg == "--demo-input") {
            config.demoInput = true;
        } else {
            throw std::invalid_argument("Unknown argument: " + arg + " (options: --stats, --tick-rate N, --connect HOST[:PORT], --name NAME, --demo-input)");
        }
    }
    if (config.demoInput && config.connectHost.empty()) {
        throw std::invalid_argument("--demo-input needs --connect");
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
