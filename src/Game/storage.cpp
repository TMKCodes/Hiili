#include "storage.hpp"

#include <algorithm>

namespace Tomulo {
    namespace Storage {
        namespace {
            using Tomulo::Terrain::Inventory;

            bool validKind(Tomulo::Terrain::ItemKind kind) {
                if (kind == 0) {
                    return false;
                }
                return kind < Tomulo::Terrain::lootItem(0) || Tomulo::Terrain::isMaterialItem(kind) || Tomulo::Terrain::isLoot(kind) || Tomulo::Terrain::isTool(kind)
                    || Tomulo::Terrain::isWoodPiece(kind) || Tomulo::Terrain::isWoodItem(kind);
            }
            // The counter of a kind that is not a material (a material is kept in units).
            uint32_t* counter(Inventory& inventory, Tomulo::Terrain::ItemKind kind) {
                if (Tomulo::Terrain::isChisel(kind)) {
                    return &inventory.chisels[static_cast<size_t>(Tomulo::Terrain::chiselTierOf(kind))];
                }
                if (Tomulo::Terrain::isTieredPickaxe(kind)) {
                    return &inventory.pickaxeTiers[static_cast<size_t>(kind - Tomulo::Terrain::PickaxeTierBase)];
                }
                if (Tomulo::Terrain::isTieredAxe(kind)) {
                    return &inventory.axeTiers[static_cast<size_t>(kind - Tomulo::Terrain::AxeTierBase)];
                }
                if (Tomulo::Terrain::isBucket(kind)) {
                    return &inventory.buckets[static_cast<size_t>(kind - Tomulo::Terrain::BucketItemBase)];
                }
                if (Tomulo::Terrain::isLeveller(kind)) {
                    return &inventory.levellers;
                }
                if (Tomulo::Terrain::isTool(kind)) {
                    return &inventory.tools[static_cast<size_t>(kind - Tomulo::Terrain::toolItem(0))];
                }
                if (Tomulo::Terrain::isWoodPiece(kind)) {
                    return &inventory.built[static_cast<size_t>(Tomulo::Terrain::pieceSlot(kind))];
                }
                if (Tomulo::Terrain::isLoot(kind)) {
                    return &inventory.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(kind))];
                }
                if (Tomulo::Terrain::isWoodItem(kind)) {
                    return &inventory.woods[static_cast<size_t>(Tomulo::Terrain::woodOfItem(kind))];
                }
                return nullptr;
            }
            // Moves n items (exactly; the caller checked there are that many). Materials move in units.
            void shift(Inventory& from, Inventory& to, Tomulo::Terrain::ItemKind kind, uint32_t n) {
                if (Tomulo::Terrain::isMaterialItem(kind)) {
                    const uint8_t m = Tomulo::Terrain::itemMaterial(kind);
                    const uint32_t all = from.units[m];
                    const uint32_t units = n >= from.items(kind) ? all : std::min(all, n * Tomulo::Terrain::itemUnits(m));
                    from.units[m] -= units;
                    to.units[m] += units;
                    return;
                }
                *counter(from, kind) -= n;
                *counter(to, kind) += n;
            }
            bool fits(const Inventory& before, const Inventory& after, uint32_t slots) {
                const uint32_t used = after.slotsUsed();
                // A bag already over its limit may still take what joins a stack it has.
                return used <= slots || used <= before.slotsUsed();
            }
        }

        bool isChest(const std::string& assetId) {
            return assetId.rfind(std::string(Tomulo::Terrain::woodPieceName(Tomulo::Terrain::PieceChest)) + "_", 0) == 0 || assetId == "raid_chest";
        }

        bool storable(Tomulo::Terrain::ItemKind kind) {
            return (validKind(kind) && kind != Tomulo::Terrain::TableItem) || Tomulo::Terrain::isStatueItem(kind);
        }

        bool empty(const Inventory& contents) {
            return contents.slotsUsed() == 0 && contents.loot[static_cast<size_t>(Tomulo::Terrain::CoinLoot)] == 0;
        }

        Outcome move(Inventory& from, Inventory& to, uint32_t toSlots, Tomulo::Terrain::ItemKind kind, uint32_t items, uint32_t* moved) {
            if (moved != nullptr) {
                *moved = 0;
            }
            // A sculpture is one of a kind: the server moves it with what it is (its place changes), not by count.
            if (!storable(kind) || Tomulo::Terrain::isStatueItem(kind)) {
                return Outcome::NotStorable;
            }
            const uint32_t have = std::min(items, from.items(kind));
            if (have == 0) {
                return Outcome::Nothing;
            }
            // The most that fits: slots only grow with the count, so search for it.
            uint32_t low = 0, high = have;
            while (low < high) {
                const uint32_t mid = low + (high - low + 1) / 2;
                Inventory tryFrom = from;
                Inventory tryTo = to;
                shift(tryFrom, tryTo, kind, mid);
                if (fits(to, tryTo, toSlots)) {
                    low = mid;
                } else {
                    high = mid - 1;
                }
            }
            if (low == 0) {
                return Outcome::NoRoom;
            }
            shift(from, to, kind, low);
            if (moved != nullptr) {
                *moved = low;
            }
            return Outcome::Ok;
        }

        uint32_t conjure(Inventory& to, uint32_t slots, Tomulo::Terrain::ItemKind kind, uint32_t items) {
            if (!storable(kind) || Tomulo::Terrain::isStatueItem(kind) || items == 0) {
                return 0;
            }
            Inventory held;
            if (Tomulo::Terrain::isMaterialItem(kind)) {
                const uint8_t material = Tomulo::Terrain::itemMaterial(kind);
                held.units[material] = items * Tomulo::Terrain::itemUnits(material);
            } else if (uint32_t* count = counter(held, kind)) {
                *count = items;
            } else {
                return 0;
            }
            uint32_t moved = 0;
            move(held, to, slots, kind, items, &moved);
            return moved;
        }
    }
}
