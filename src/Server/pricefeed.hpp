#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Tomulo {
    // The HTN price in US dollars for land parcel prices (Server/parcelledger.hpp, usd-per-m2 in parcels.cfg): public tickers
    // read over HTTPS, read only. Several sources give one value (the median of the sane ones), so one broken or rigged
    // ticker can't set the price.
    namespace Prices {
        struct Source {
            std::string name;
            std::string url;
            // Where the price is in the JSON answer: field names separated by dots ("quotes.USD.price").
            std::string path;
        };
        // The sources parcels.cfg starts with: NonKYC's HTN/USDT market (the exchange that trades HTN) and CoinPaprika.
        std::vector<Source> defaultSources();
        // The number (or number in a string) at path in a JSON text. False if it is missing or not a finite number above 0.
        bool extract(const std::string& body, const std::string& path, double& value, std::string& error);
        // One value from several quotes: the median of those above 0, then the median again of those within maxSpread of
        // it (0.3: 30 %). False if none is left (no quote, or quotes too far apart to trust any).
        bool combine(const std::vector<double>& quotes, double& value, double maxSpread = 0.3);

        struct Fetched {
            // Each source that answered and its price, and why the others didn't.
            std::vector<std::pair<std::string, double>> quotes;
            std::vector<std::string> errors;
        };
        // GET url: the body of a 200 answer (false and why otherwise).
        using Fetch = std::function<bool(const std::string& url, std::string& body, std::string& error)>;
        Fetch httpFetch();
        Fetched fetchAll(const std::vector<Source>& sources, const Fetch& fetch);

        // Fetches all sources on its own thread so the game never waits: ask() starts a round (unless one is running),
        // poll() hands out the finished one.
        class Worker {
            public:
                Worker(std::vector<Source> sources, Fetch fetch);
                ~Worker();
                Worker(const Worker&) = delete;
                Worker& operator=(const Worker&) = delete;
                bool ask();
                bool poll(Fetched& out);
            private:
                struct Shared;
                std::unique_ptr<Shared> shared;
        };
    }
}
