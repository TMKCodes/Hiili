#include "pricefeed.hpp"

#include "Net/http.hpp"
#include "Wallet/wallet_internal.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#include <time.h>
#endif

namespace Tomulo {
namespace Prices {

std::vector<Source> defaultSources() {
    return {
        Source{"nonkyc", "https://api.nonkyc.io/api/v2/ticker/KAS_USDT", "last_price"},
        Source{"coinpaprika", "https://api.coinpaprika.com/v1/tickers/kas-hoosat-network", "quotes.USD.price"},
    };
}

bool extract(const std::string& body, const std::string& path, double& value, std::string& error) {
    Kas::Json json;
    std::string why;
    if (!Kas::parseJson(body, json, why)) {
        error = "the answer is not JSON: \"" + body.substr(0, 40) + "\"";
        return false;
    }
    const Kas::Json* at = &json;
    size_t start = 0;
    while (start <= path.size()) {
        const size_t dot = path.find('.', start);
        const std::string name = path.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        at = at->kind == Kas::Json::Object ? at->find(name.c_str()) : nullptr;
        if (at == nullptr) {
            error = "no " + path + " in the answer";
            return false;
        }
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    if (at->kind != Kas::Json::Number && at->kind != Kas::Json::String) {
        error = path + " is not a number";
        return false;
    }
    char* end = nullptr;
    const double number = std::strtod(at->text.c_str(), &end);
    if (at->text.empty() || end == nullptr || *end != '\0' || !std::isfinite(number) || number <= 0.0) {
        error = path + " is not a price: \"" + at->text.substr(0, 40) + "\"";
        return false;
    }
    value = number;
    return true;
}

namespace {
double median(std::vector<double> values) {
    std::sort(values.begin(), values.end());
    const size_t n = values.size();
    return n % 2 == 1 ? values[n / 2] : 0.5 * (values[n / 2 - 1] + values[n / 2]);
}
}

bool combine(const std::vector<double>& quotes, double& value, double maxSpread) {
    std::vector<double> sane;
    for (double q : quotes) {
        if (std::isfinite(q) && q > 0.0) sane.push_back(q);
    }
    if (sane.empty()) return false;
    const double middle = median(sane);
    std::vector<double> close;
    for (double q : sane) {
        if (std::fabs(q - middle) <= maxSpread * middle) close.push_back(q);
    }
    if (close.empty()) return false;
    value = median(close);
    return std::isfinite(value) && value > 0.0;
}

Fetch httpFetch() {
    return [](const std::string& url, std::string& body, std::string& error) {
        int status = 0;
        if (!Net::httpRequest("GET", url, nullptr, 15, status, body, error)) return false;
        if (status != 200) {
            error = "answered " + std::to_string(status);
            return false;
        }
        return true;
    };
}

Fetched fetchAll(const std::vector<Source>& sources, const Fetch& fetch) {
    Fetched result;
    for (const Source& source : sources) {
        std::string body, error;
        double price = 0.0;
        if (fetch(source.url, body, error) && extract(body, source.path, price, error)) {
            result.quotes.push_back({source.name, price});
        } else {
            result.errors.push_back(source.name + ": " + error);
        }
    }
    return result;
}

struct Worker::Shared {
    std::vector<Source> sources;
    Fetch fetch;
    std::atomic<bool> stopping{false};
    bool wanted = false;
    bool running = false;
    bool done = false;
    Fetched result;
#ifdef _WIN32
    CRITICAL_SECTION lock;
    HANDLE thread = nullptr;
    void enter() { EnterCriticalSection(&lock); }
    void leave() { LeaveCriticalSection(&lock); }
    static void nap() { Sleep(50); }
    static unsigned __stdcall threadMain(void* self) {
        static_cast<Shared*>(self)->loop();
        return 0;
    }
#else
    pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_t thread;
    bool started = false;
    void enter() { pthread_mutex_lock(&lock); }
    void leave() { pthread_mutex_unlock(&lock); }
    static void nap() {
        timespec pause{0, 50 * 1000 * 1000};
        nanosleep(&pause, nullptr);
    }
    static void* threadMain(void* self) {
        static_cast<Shared*>(self)->loop();
        return nullptr;
    }
#endif
    void loop() {
        while (!stopping.load()) {
            enter();
            const bool go = wanted;
            wanted = false;
            if (go) running = true;
            leave();
            if (!go) {
                nap();
                continue;
            }
            Fetched fetched = fetchAll(sources, fetch);
            enter();
            result = fetched;
            running = false;
            done = true;
            leave();
        }
    }
};

Worker::Worker(std::vector<Source> sources, Fetch fetch) : shared(new Shared()) {
    shared->sources = std::move(sources);
    shared->fetch = std::move(fetch);
#ifdef _WIN32
    InitializeCriticalSection(&shared->lock);
    shared->thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, Shared::threadMain, shared.get(), 0, nullptr));
#else
    shared->started = pthread_create(&shared->thread, nullptr, Shared::threadMain, shared.get()) == 0;
#endif
}

Worker::~Worker() {
    shared->stopping.store(true);
#ifdef _WIN32
    if (shared->thread != nullptr) {
        WaitForSingleObject(shared->thread, INFINITE);
        CloseHandle(shared->thread);
    }
    DeleteCriticalSection(&shared->lock);
#else
    if (shared->started) pthread_join(shared->thread, nullptr);
    pthread_mutex_destroy(&shared->lock);
#endif
}

bool Worker::ask() {
    shared->enter();
    const bool start = !shared->running && !shared->wanted;
    if (start) shared->wanted = true;
    shared->leave();
    return start;
}

bool Worker::poll(Fetched& out) {
    shared->enter();
    const bool have = shared->done;
    if (have) {
        out = shared->result;
        shared->done = false;
    }
    shared->leave();
    return have;
}

} // namespace Prices
} // namespace Tomulo
