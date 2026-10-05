#include <csignal>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

#include "server.hpp"

// TomuloServer: headless game server.
// Options: --bind ADDRESS (default all interfaces), --port N (default 7777), --tick-rate N (Hz),
//          --bots N, --duration SECONDS, --stats
static Tomulo::ServerConfig parseArguments(int argc, char* argv[]) {
    Tomulo::ServerConfig config;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        bool hasValue = i + 1 < argc;
        if (arg == "--stats") {
            config.printStats = true;
        } else if (arg == "--bind" && hasValue) {
            config.bindAddress = argv[++i];
        } else if (arg == "--port" && hasValue) {
            int port = std::stoi(argv[++i]);
            if (port < 1 || port > 65535) throw std::invalid_argument("--port must be 1-65535");
            config.port = static_cast<uint16_t>(port);
        } else if (arg == "--tick-rate" && hasValue) {
            config.tickRate = std::stod(argv[++i]);
            if (config.tickRate <= 0.0 || config.tickRate > 1000.0) throw std::invalid_argument("--tick-rate must be between 0 and 1000");
        } else if (arg == "--bots" && hasValue) {
            config.bots = std::stoi(argv[++i]);
            if (config.bots < 0 || config.bots > 8) throw std::invalid_argument("--bots must be 0-8");
        } else if (arg == "--duration" && hasValue) {
            config.duration = std::stod(argv[++i]);
        } else {
            throw std::invalid_argument("Unknown argument: " + arg + " (options: --bind ADDRESS, --port N, --tick-rate N, --bots N, --duration SECONDS, --stats)");
        }
    }
    return config;
}

static void onSignal(int) {
    Tomulo::Server::stop();
}

int main(int argc, char* argv[]) {
    try {
        Tomulo::ServerConfig config = parseArguments(argc, argv);
        std::signal(SIGINT, onSignal);
        std::signal(SIGTERM, onSignal);
        Tomulo::Server server(config);
        server.run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
