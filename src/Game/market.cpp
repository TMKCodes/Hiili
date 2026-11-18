#include "market.hpp"

#include "Game/crafting.hpp"
#include "Game/notices.hpp"
#include "Game/parcels.hpp"

namespace Tomulo {
    namespace Market {
        static_assert(SompiPerKas == Tomulo::Parcels::SompiPerKas, "one KAS is one KAS");

        bool isStall(const std::string& assetId) {
            const std::string prefix = std::string(Tomulo::Terrain::woodPieceName(Tomulo::Terrain::PieceStall)) + "_";
            return assetId.rfind(prefix, 0) == 0;
        }

        bool sellable(Tomulo::Terrain::ItemKind kind) { return Tomulo::Notices::tradable(kind); }

        bool parsePrice(const std::string& text, uint64_t& sompi) {
            uint64_t whole = 0;
            uint64_t fraction = 0;
            int decimals = 0;
            bool point = false;
            bool digits = false;
            for (char c : text) {
                if (c == '.' && !point) {
                    point = true;
                    continue;
                }
                if (c < '0' || c > '9') {
                    return false;
                }
                digits = true;
                const uint64_t digit = static_cast<uint64_t>(c - '0');
                if (point) {
                    if (++decimals > 8) {
                        return false;
                    }
                    fraction = fraction * 10 + digit;
                } else {
                    if (whole > MaxPrice / SompiPerKas) {
                        return false;
                    }
                    whole = whole * 10 + digit;
                }
            }
            if (!digits || whole > MaxPrice / SompiPerKas) {
                return false;
            }
            for (; decimals < 8; decimals++) {
                fraction *= 10;
            }
            sompi = whole * SompiPerKas + fraction;
            return sompi >= MinPrice && sompi <= MaxPrice;
        }

        std::string describe(const Lot& lot) {
            return std::to_string(lot.count) + " " + Tomulo::Crafting::kindName(lot.kind) + " for " + Tomulo::Parcels::formatKas(lot.price) + " KAS";
        }
    }
}
