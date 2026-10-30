// hiili_loadtest: many headless players against a running HiiliServer, to find how many it can carry.
// Every bot is a real network client (Net/netclient.hpp, its own ENet connection): it logs in, sends its
// input every tick and takes the server's snapshots, walking about at random. Once a second it prints how
// the clients fare; run the server with --stats alongside for how the server fares.
//
//   HiiliServer --world none --no-accounts --max-clients 2100 --stats
//   hiili_loadtest --bots 2000 --join-rate 50 --duration 120
//
// Options: --host HOST (default 127.0.0.1), --port N (default 7777), --ports N,N,... (the bots take turns at these:
//          the servers of a cluster on one machine, see Server/cluster.hpp), --bots N (default 100),
//          --join-rate N (logins per second, default 20), --duration SECONDS (0 = until Ctrl+C),
//          --name PREFIX (bot names PREFIX1, PREFIX2..., default lt), --password TEXT (registers the accounts if
//          the server keeps accounts), --latency MS and --loss PERCENT (simulated on every bot), --threads N (that
//          many threads play the bots, each a share of them; default half the threads this process may use), --predict
//          (each bot predicts its own steps as the game does, on the terrain of the server's seed without the objects,
//          and tells the server where they took it: Net::MoveClaim; the server takes those that check out).
//          With --predict the bots make terrain as they go, as a server does: fewer of them on one machine.
// Run it on another machine than the server for real numbers: here the bots and the server share the CPU.
#include "Net/netclient.hpp"
#include "Game/appearance.hpp"
#include "Game/world.hpp"
#include "Simulation/threads.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <deque>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace {

struct Options {
    std::string host = "127.0.0.1";
    uint16_t port = Tomulo::Net::DefaultPort;
    // More than one: bot n plays on ports[n % size].
    std::vector<uint16_t> ports;
    int bots = 100;
    double joinRate = 20.0;
    double duration = 0.0;
    std::string prefix = "lt";
    std::string password = "loadtest";
    double latencyMs = 0.0;
    double lossPercent = 0.0;
    int threads = 0;
    bool predict = false;
};

// Logins run on this many threads: each waits for its Welcome (a tick or two), so one alone could not keep up.
constexpr int ConnectThreads = 8;
// Bots walk in a direction for a while, then turn; now and then they stand, jump or sprint.
constexpr double MinWalkSeconds = 2.0;
constexpr double MaxWalkSeconds = 8.0;

enum class State { Waiting, Connecting, Playing, Failed, Dropped };

struct Bot {
    std::unique_ptr<Tomulo::NetClient> net;
    std::string name;
    std::atomic<State> state{State::Waiting};
    std::string error;
    float yaw = 0.0f;
    uint8_t buttons = 0;
    double nextTurn = 0.0;
    // Written by the thread that plays the bot, read for the stats once a second: snapshots taken since, the
    // round trip time, and how many others are in its snapshots.
    std::atomic<uint32_t> snapshots{0};
    std::atomic<uint32_t> rtt{0};
    std::atomic<uint32_t> inView{0};
    // (Stats only.) Played for the whole of the last stats window.
    bool wholeWindow = false;
    // --predict: where the bot's own steps have it (from the server's last word on, replayed when the two differ), and
    // its inputs since that word with where each took it.
    bool predicting = false;
    Tomulo::Transform predicted;
    float verticalSpeed = 0.0f;
    glm::vec3 push = glm::vec3(0.0f);
    bool crouched = false;
    struct Step {
        uint32_t sequence = 0;
        Tomulo::PlayerInput input;
        glm::dvec3 position = glm::dvec3(0.0);
    };
    std::deque<Step> steps;
};

std::atomic<bool> stopRequested{false};

void onSignal(int) {
    stopRequested = true;
}

Options parseArguments(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        bool hasValue = i + 1 < argc;
        if (arg == "--host" && hasValue) {
            options.host = argv[++i];
        } else if (arg == "--port" && hasValue) {
            int port = std::stoi(argv[++i]);
            if (port < 1 || port > 65535) throw std::invalid_argument("--port must be 1-65535");
            options.port = static_cast<uint16_t>(port);
        } else if (arg == "--ports" && hasValue) {
            const std::string list = argv[++i];
            options.ports.clear();
            for (size_t start = 0; start <= list.size();) {
                const size_t comma = list.find(',', start);
                const int port = std::stoi(list.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
                if (port < 1 || port > 65535) throw std::invalid_argument("--ports must be 1-65535 each");
                options.ports.push_back(static_cast<uint16_t>(port));
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
        } else if (arg == "--bots" && hasValue) {
            options.bots = std::stoi(argv[++i]);
            if (options.bots < 1 || options.bots > 10000) throw std::invalid_argument("--bots must be 1-10000");
        } else if (arg == "--join-rate" && hasValue) {
            options.joinRate = std::stod(argv[++i]);
            if (options.joinRate <= 0.0) throw std::invalid_argument("--join-rate must be above 0");
        } else if (arg == "--duration" && hasValue) {
            options.duration = std::stod(argv[++i]);
        } else if (arg == "--name" && hasValue) {
            options.prefix = argv[++i];
        } else if (arg == "--password" && hasValue) {
            options.password = argv[++i];
        } else if (arg == "--latency" && hasValue) {
            options.latencyMs = std::stod(argv[++i]);
        } else if (arg == "--loss" && hasValue) {
            options.lossPercent = std::stod(argv[++i]);
        } else if (arg == "--predict") {
            options.predict = true;
        } else if (arg == "--threads" && hasValue) {
            options.threads = std::stoi(argv[++i]);
            if (options.threads < 1 || options.threads > 4096) throw std::invalid_argument("--threads must be 1-4096");
        } else {
            throw std::invalid_argument("Unknown argument: " + arg + " (options: --host HOST, --port N, --ports N,N,..., --bots N, --join-rate N, --duration SECONDS, --name PREFIX, --password TEXT, --latency MS, --loss PERCENT, --threads N, --predict)");
        }
    }
    return options;
}

double percentile(std::vector<uint32_t>& values, double fraction) {
    if (values.empty()) {
        return 0.0;
    }
    size_t index = std::min(values.size() - 1, static_cast<size_t>(fraction * values.size()));
    std::nth_element(values.begin(), values.begin() + index, values.end());
    return values[index];
}

void steer(Bot& bot, double time, std::mt19937& random) {
    if (time < bot.nextTurn) {
        return;
    }
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    bot.yaw = static_cast<float>(unit(random) * 360.0 - 180.0);
    double roll = unit(random);
    using Input = Tomulo::PlayerInput;
    bot.buttons = roll < 0.15 ? 0 : roll < 0.3 ? Input::Forward | Input::Sprint : roll < 0.4 ? Input::Forward | Input::Jump : Input::Forward;
    bot.nextTurn = time + MinWalkSeconds + unit(random) * (MaxWalkSeconds - MinWalkSeconds);
}

} // namespace

int main(int argc, char* argv[]) {
    Options options;
    try {
        options = parseArguments(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        return EXIT_FAILURE;
    }
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
#ifdef _WIN32
    // Millisecond sleeps, so the bots' ticks keep time.
    timeBeginPeriod(1);
#endif

    // Created here, on one thread (NetClient counts ENet users without a lock); the login threads only connect them.
    std::vector<std::unique_ptr<Bot>> bots;
    for (int i = 0; i < options.bots; i++) {
        auto bot = std::make_unique<Bot>();
        bot->net = std::make_unique<Tomulo::NetClient>();
        bot->net->setVerbose(false);
        bot->name = options.prefix + std::to_string(i + 1);
        bots.push_back(std::move(bot));
    }
    std::cout << "[loadtest] " << options.bots << " bots to " << options.host << ":" << options.port << ", " << options.joinRate << " logins/s" << std::endl;

    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    std::atomic<int> nextBot{0};
    std::vector<std::thread> connectors;
    for (int t = 0; t < ConnectThreads; t++) {
        connectors.emplace_back([&]() {
            while (!stopRequested) {
                int index = nextBot++;
                if (index >= options.bots) {
                    return;
                }
                std::this_thread::sleep_until(start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(index / options.joinRate)));
                if (stopRequested) {
                    return;
                }
                Bot& bot = *bots[index];
                bot.state = State::Connecting;
                try {
                    const uint16_t port = options.ports.empty() ? options.port : options.ports[static_cast<size_t>(index) % options.ports.size()];
                    bot.net->connect(options.host, port, bot.name, options.password, true, 20000101, 15.0);
                    if (options.latencyMs > 0.0 || options.lossPercent > 0.0) {
                        bot.net->simulateNetwork(options.latencyMs, options.latencyMs * 0.1, options.lossPercent);
                    }
                    if (bot.net->needsLook()) {
                        bot.net->sendLook(Tomulo::Appearance::defaultLook(index % Tomulo::World::PlayerColors));
                    }
                    bot.state = State::Playing;
                } catch (const std::exception& e) {
                    bot.error = e.what();
                    bot.state = State::Failed;
                }
            }
        });
    }

    // The players: each thread plays every threads-th bot, 20 times a second like a client.
    const int threads = options.threads > 0 ? options.threads : std::max(1, Tomulo::hardwareThreads() / 2);
    const double tickSeconds = 1.0 / 20.0;
    // --predict: the terrain the bots step on (the server's seed, made when the first bot hears it).
    std::unique_ptr<Tomulo::Terrain::Field> field;
    std::once_flag fieldMade;
    std::mutex problemsMutex;
    std::map<std::string, int> problems;
    // Microseconds each thread spent working (not sleeping) since the last stats line.
    std::vector<std::atomic<uint64_t>> busy(static_cast<size_t>(threads));
    std::vector<std::thread> players;
    for (int t = 0; t < threads; t++) {
        players.emplace_back([&, t]() {
            std::mt19937 random(1234 + t);
            auto nextFrame = start;
            auto last = start;
            uint64_t frames = 0;
            while (!stopRequested) {
                nextFrame += std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(tickSeconds));
                std::this_thread::sleep_until(nextFrame);
                const auto woke = Clock::now();
                const double time = std::chrono::duration<double>(woke - start).count();
                const double frame = std::chrono::duration<double>(woke - last).count();
                last = woke;
                if (woke - nextFrame > std::chrono::seconds(1)) {
                    // Far behind (this machine is the bottleneck): don't try to make up the lost frames.
                    nextFrame = woke;
                }
                const bool countView = ++frames % 20 == 0;
                for (size_t index = static_cast<size_t>(t); index < bots.size(); index += static_cast<size_t>(threads)) {
                    Bot& bot = *bots[index];
                    if (bot.state != State::Playing) {
                        continue;
                    }
                    Tomulo::NetClient& net = *bot.net;
                    net.advanceClock(frame);
                    net.service();
                    if (!net.isConnected()) {
                        bot.state = State::Dropped;
                        std::lock_guard<std::mutex> lock(problemsMutex);
                        // How long the server had been silent to it before: it stopped sending, or the bot stopped hearing it.
                        const double silent = net.secondsSinceHeard();
                        problems["dropped: " + net.getDisconnectReason() + (silent < 1.0 ? " (heard the server under 1 s before)" : silent < 5.0 ? " (silent 1-5 s before)" : " (silent 5+ s before)")]++;
                        continue;
                    }
                    net.takeWorldEvents();
                    uint32_t ack;
                    Tomulo::Transform transform;
                    float verticalSpeed;
                    glm::vec3 push;
                    const bool told = net.takeOwnState(ack, transform, verticalSpeed, push);
                    if (options.predict && told) {
                        std::call_once(fieldMade, [&] {
                            field = std::make_unique<Tomulo::Terrain::Field>(net.getTerrainSeed());
                            // (Read by every bot thread at once, as a server's movers do.)
                            field->beginParallel();
                        });
                        // The inputs the server has stepped go; where it put us after the last one is where we start again
                        // if our own step had us elsewhere (then the ones since are stepped again from there).
                        bool same = false;
                        while (!bot.steps.empty() && bot.steps.front().sequence <= ack) {
                            same = bot.steps.front().sequence == ack && bot.steps.front().position == transform.position;
                            bot.steps.pop_front();
                        }
                        if (!bot.predicting || !same) {
                            bot.predicting = true;
                            bot.predicted = transform;
                            bot.verticalSpeed = verticalSpeed;
                            bot.push = push;
                            for (Bot::Step& step : bot.steps) {
                                Tomulo::World::applyInput(bot.predicted, bot.verticalSpeed, step.input, static_cast<float>(tickSeconds), field.get(), nullptr, nullptr, &bot.push, nullptr, &bot.crouched);
                                step.position = bot.predicted.position;
                            }
                        }
                    }
                    bot.snapshots += net.takeSnapshotCount();
                    bot.rtt = net.getRoundTripMs();
                    if (countView) {
                        uint32_t seen = 0;
                        for (const auto& entity : net.getEntities()) {
                            seen += entity.second.inRange && entity.first != net.getPlayerId() ? 1 : 0;
                        }
                        bot.inView = seen;
                    }
                    steer(bot, time, random);
                    Tomulo::PlayerInput input;
                    input.buttons = bot.buttons;
                    input.yaw = Tomulo::Net::quantizedYaw(bot.yaw);
                    if (options.predict && bot.predicting) {
                        Tomulo::World::applyInput(bot.predicted, bot.verticalSpeed, input, static_cast<float>(tickSeconds), field.get(), nullptr, nullptr, &bot.push, nullptr, &bot.crouched);
                        Tomulo::Net::MoveClaim claim;
                        claim.position = bot.predicted.position;
                        claim.verticalSpeed = bot.verticalSpeed;
                        claim.crouched = bot.crouched;
                        Bot::Step step;
                        step.sequence = net.sendInput(input, &claim);
                        step.input = input;
                        step.position = bot.predicted.position;
                        bot.steps.push_back(step);
                        while (bot.steps.size() > 200) {
                            bot.steps.pop_front();
                        }
                    } else {
                        net.sendInput(input);
                    }
                }
                busy[static_cast<size_t>(t)] += static_cast<uint64_t>(std::chrono::duration<double, std::micro>(Clock::now() - woke).count());
            }
        });
    }

    auto statsStart = start;
    while (!stopRequested) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        const auto now = Clock::now();
        const double time = std::chrono::duration<double>(now - start).count();
        const double statsSeconds = std::chrono::duration<double>(now - statsStart).count();
        statsStart = now;
        int counts[5] = {};
        std::vector<uint32_t> rtts;
        std::vector<uint32_t> rates;
        // Other players in the bots' snapshots (near them, Net::SnapshotRange).
        uint64_t inView = 0;
        uint32_t mostInView = 0;
        for (auto& entry : bots) {
            Bot& bot = *entry;
            State state = bot.state;
            counts[static_cast<int>(state)]++;
            if (state == State::Failed && !bot.error.empty()) {
                std::lock_guard<std::mutex> lock(problemsMutex);
                problems["failed: " + bot.error]++;
                bot.error.clear();
            }
            const uint32_t snapshots = bot.snapshots.exchange(0);
            if (state == State::Playing) {
                rtts.push_back(bot.rtt);
                inView += bot.inView;
                mostInView = std::max(mostInView, bot.inView.load());
                if (bot.wholeWindow) {
                    rates.push_back(static_cast<uint32_t>(snapshots / statsSeconds + 0.5));
                }
                bot.wholeWindow = true;
            }
        }
        double busiest = 0.0;
        for (auto& spent : busy) {
            busiest = std::max(busiest, static_cast<double>(spent.exchange(0)) * 1e-6 / statsSeconds);
        }
        double rttSum = 0.0;
        for (uint32_t rtt : rtts) rttSum += rtt;
        const double rttAverage = rtts.empty() ? 0.0 : rttSum / rtts.size();
        const double rttP99 = percentile(rtts, 0.99);
        const double rateLow = percentile(rates, 0.01);
        const double rateMedian = percentile(rates, 0.5);
        std::cout << std::fixed << std::setprecision(1) << "[loadtest] " << time << " s: playing " << counts[static_cast<int>(State::Playing)]
                  << ", joining " << counts[static_cast<int>(State::Connecting)] + counts[static_cast<int>(State::Waiting)]
                  << ", failed " << counts[static_cast<int>(State::Failed)] << ", dropped " << counts[static_cast<int>(State::Dropped)]
                  << ", rtt avg " << rttAverage << " ms p99 " << rttP99 << " ms"
                  << ", snapshots/s median " << rateMedian << " low 1% " << rateLow
                  << ", in view avg " << (rtts.empty() ? 0.0 : static_cast<double>(inView) / rtts.size()) << " max " << mostInView
                  << ", loadtest busiest thread " << 100.0 * busiest << "% (" << threads << " threads)" << std::endl;
        {
            std::lock_guard<std::mutex> lock(problemsMutex);
            for (const auto& problem : problems) {
                std::cout << "[loadtest]   " << problem.second << " x " << problem.first << std::endl;
            }
            problems.clear();
        }
        if (options.duration > 0.0 && time >= options.duration) {
            break;
        }
    }

    stopRequested = true;
    for (std::thread& connector : connectors) {
        connector.join();
    }
    for (std::thread& player : players) {
        player.join();
    }
    // Leave properly, so the server frees the players now and not after its timeout. Each waits for the
    // server's acknowledgement, so many threads share the waiting.
    std::cout << "[loadtest] disconnecting" << std::endl;
    std::atomic<size_t> nextLeave{0};
    std::vector<std::thread> leavers;
    for (int t = 0; t < 32; t++) {
        leavers.emplace_back([&]() {
            for (size_t index = nextLeave++; index < bots.size(); index = nextLeave++) {
                bots[index]->net->disconnect();
            }
        });
    }
    for (std::thread& leaver : leavers) {
        leaver.join();
    }
    bots.clear();
#ifdef _WIN32
    timeEndPeriod(1);
#endif
    return EXIT_SUCCESS;
}
