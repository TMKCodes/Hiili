#include "application.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <string>
#include <vector>

// What we sold on a market stall, kept for taxes: when the server says a lot of ours was paid for (MarketSold) we ask the price sources (Server/pricefeed.hpp)
// for the HTN/USD price at that moment and append the sale and the price to hiili-sales-<player>.csv. The HTN itself went
// straight to our wallet; this only notes it. Sales while we are away are not noted here (the server's own log has them).
namespace Tomulo {
void Application::noteSale(const Net::MarketSoldMessage& sold) {
    PendingSale sale;
    sale.what = std::to_string(sold.count) + " " + Tomulo::Crafting::kindName(sold.kind) + " to " + sold.buyer;
    sale.sompi = sold.price;
    sale.time = static_cast<int64_t>(std::time(nullptr));
    sale.asked = glfwGetTime();
    pendingSales.push_back(sale);
}

void Application::writeSales(size_t count, double usdPerHtn, int64_t rateAt, const char* source) {
    count = std::min(count, pendingSales.size());
    if (count == 0) return;
    const std::string file = "hiili-sales-" + config.playerName + ".csv";
    bool header = false;
    {
        std::ifstream probe(file, std::ios::binary);
        header = !probe || probe.peek() == std::ifstream::traits_type::eof();
    }
    std::ofstream out(file, std::ios::app);
    if (out) {
        if (header) out << "time,sold,sompi_received,htn_received,usd_per_htn,usd_per_htn_at,usd_value,rate_source\n";
        for (size_t i = 0; i < count; i++) {
            const PendingSale& sale = pendingSales[i];
            const double htn = static_cast<double>(sale.sompi) / static_cast<double>(Tomulo::Parcels::SompiPerHtn);
            char rateText[64], usdText[64];
            std::snprintf(rateText, sizeof(rateText), "%.12g", usdPerHtn);
            std::snprintf(usdText, sizeof(usdText), "%.4f", htn * usdPerHtn);
            // (The item names have no commas; quoted anyway.)
            out << sale.time << ",\"" << sale.what << "\"," << sale.sompi << "," << htn << "," << rateText << "," << rateAt << "," << usdText << ","
                << source << "\n";
        }
        out.flush();
    }
    pendingSales.erase(pendingSales.begin(), pendingSales.begin() + static_cast<std::ptrdiff_t>(count));
}

void Application::updateSales() {
    if (pendingSales.empty()) return;
    if (!salesPrices) {
        salesPrices.reset(new Prices::Worker(Prices::defaultSources(), Prices::httpFetch()));
    }
    // The server's own price (what the parcel offer showed) is all there is when the sources do not answer.
    auto fallback = [&](size_t count) {
        writeSales(count, static_cast<double>(parcelOffer.usdPicoPerHtn) / 1e12, 0, parcelOffer.usdPicoPerHtn > 0 ? "server" : "none");
    };
    // Sales since the round that is running began get a round of their own.
    if (pendingSales.size() > salesCovered && salesPrices->ask()) {
        salesCovered = pendingSales.size();
    }
    Prices::Fetched fetched;
    if (salesPrices->poll(fetched)) {
        const size_t covered = salesCovered;
        salesCovered = 0;
        std::vector<double> quotes;
        for (const auto& quote : fetched.quotes) quotes.push_back(quote.second);
        double rate = 0.0;
        if (Prices::combine(quotes, rate)) {
            writeSales(covered, rate, static_cast<int64_t>(std::time(nullptr)), "live");
        } else {
            fallback(covered);
        }
    }
    // No answer within 3 minutes: the server's price.
    if (!pendingSales.empty() && glfwGetTime() - pendingSales.front().asked > 180.0) {
        fallback(pendingSales.size());
        salesCovered = 0;
    }
}

} // namespace Tomulo
