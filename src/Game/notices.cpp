#include "notices.hpp"

#include <sstream>

#include "Game/crafting.hpp"
#include "Game/storage.hpp"

namespace Tomulo {
    namespace Notices {
        namespace {
            // Room enough for anything: a holding place, not a bag.
            constexpr uint32_t Unlimited = 1u << 30;
        }

        bool isBoard(const std::string& assetId) {
            const std::string prefix = std::string(Tomulo::Terrain::woodPieceName(Tomulo::Terrain::PieceNoticeBoard)) + "_";
            return assetId.rfind(prefix, 0) == 0;
        }

        bool tradable(Tomulo::Terrain::ItemKind kind) {
            return kind != Tomulo::Terrain::Water && !Tomulo::Terrain::isStatueItem(kind) && Tomulo::Storage::storable(kind);
        }

        bool take(Tomulo::Terrain::Inventory& bag, Tomulo::Terrain::ItemKind kind, uint32_t count) {
            if (!tradable(kind) || count == 0 || bag.items(kind) < count) {
                return false;
            }
            Tomulo::Terrain::Inventory held;
            uint32_t moved = 0;
            Tomulo::Storage::move(bag, held, Unlimited, kind, count, &moved);
            if (moved != count) {
                Tomulo::Storage::move(held, bag, Unlimited, kind, moved);
                return false;
            }
            return true;
        }

        bool give(Tomulo::Terrain::Inventory& bag, Tomulo::Terrain::ItemKind kind, uint32_t count) {
            if (!tradable(kind) || count == 0) {
                return false;
            }
            const uint32_t moved = Tomulo::Storage::conjure(bag, Tomulo::Terrain::InventorySlots, kind, count);
            if (moved != count) {
                Tomulo::Terrain::Inventory back;
                Tomulo::Storage::move(bag, back, Unlimited, kind, moved);
                return false;
            }
            return true;
        }

        std::string cleanMessage(const std::string& text) {
            std::string out;
            for (char c : text) {
                const unsigned char u = static_cast<unsigned char>(c);
                if (u < 32 || u > 126 || (c == ' ' && (out.empty() || out.back() == ' '))) {
                    continue;
                }
                out += c;
                if (out.size() >= MessageLength) {
                    break;
                }
            }
            while (!out.empty() && out.back() == ' ') {
                out.pop_back();
            }
            return out;
        }

        std::string describe(const Notice& notice) {
            if (notice.isMessage()) {
                return "\"" + notice.text + "\"";
            }
            std::ostringstream text;
            text << notice.wantCount << " " << Tomulo::Crafting::kindName(notice.wantKind) << " for " << notice.payCount << " "
                 << Tomulo::Crafting::kindName(notice.payKind);
            return text.str();
        }
    }
}
