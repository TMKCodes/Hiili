#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <string>

#include "application.hpp"

// Options: --stats (print simulation and render rates once per second), --tick-rate N (simulation Hz).
static Tomulo::ApplicationConfig parseArguments(int argc, char* argv[]) {
    Tomulo::ApplicationConfig config;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--stats") {
            config.printStats = true;
        } else if (arg == "--tick-rate" && i + 1 < argc) {
            config.tickRate = std::stod(argv[++i]);
            if (config.tickRate <= 0.0 || config.tickRate > 1000.0) {
                throw std::invalid_argument("--tick-rate must be between 0 and 1000");
            }
        } else {
            throw std::invalid_argument("Unknown argument: " + arg + " (options: --stats, --tick-rate N)");
        }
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
