#pragma once

#include "Game/combat.hpp"
#include "Game/gems.hpp"
#include "Game/skills.hpp"
#include "Game/sorcery.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Tomulo {
    // Jewellery: rings and necklaces of silver or gold, made at a crafting table from a silver bar or a gold ingot, and a cut
    // gem set in one there (the gem over the piece) makes it a gem's ring or necklace. Worn in the two jewellery slots
    // under the shield (Inventory::jewellery), a gem's piece helps in every fight: a ring brings the mana back faster
    // (manaBonus) and lifts the Melee, Archery and Toughness levels (liftLevel), a necklace makes spells, melee blows and
    // arrows strike harder (spellBonus, blowBonus, arrowBonus); the rarer the gem the more, and gold half as much
    // again as silver. Putting one on takes the Sorcery level of its gem's spell (Sorcery::level); a plain one takes
    // nothing and gives nothing. Jewellery does not wear out. No rendering or networking code.
    namespace Jewellery {
        enum Type : int { Ring = 0, Necklace = 1 };
        enum Metal : int { Silver = 0, Gold = 1 };
        constexpr int Types = 2;
        constexpr int Metals = 2;
        constexpr int Pieces = Types * Metals;
        static_assert(Types == Terrain::JewellerySlots, "a jewellery slot for every type");
        static_assert(Pieces * (1 + Terrain::GemKinds) == Terrain::JewelleryKinds, "a plain piece and one with every gem");
        // The equip slots (Net::EquipMessage::piece) after the armour's and the shield's.
        constexpr int RingSlot = Combat::ShieldSlot + 1;
        constexpr int NecklaceSlot = RingSlot + 1;
        constexpr int slotOf(int type) { return RingSlot + type; }

        // The loot number of a piece (gem -1: plain): the four plain ones first (Terrain::FirstJewelleryLoot, metal * Types +
        // type), then ten of each piece, one for each gem in Gems::Gem order.
        constexpr int loot(int metal, int type, int gem = -1) {
            return Terrain::FirstJewelleryLoot + (gem < 0 ? metal * Types + type : Pieces + (metal * Types + type) * Terrain::GemKinds + gem);
        }
        inline Terrain::ItemKind item(int metal, int type, int gem = -1) { return Terrain::lootItem(loot(metal, type, gem)); }
        // The metal, type and gem (-1: plain) of a jewellery item kind; false for any other item.
        inline bool of(Terrain::ItemKind kind, int& metal, int& type, int& gem) {
            if (!Terrain::isLoot(kind)) {
                return false;
            }
            const int index = Terrain::lootOf(kind) - Terrain::FirstJewelleryLoot;
            if (index < 0 || index >= Terrain::JewelleryKinds) {
                return false;
            }
            const int piece = index < Pieces ? index : (index - Pieces) / Terrain::GemKinds;
            metal = piece / Types;
            type = piece % Types;
            gem = index < Pieces ? -1 : (index - Pieces) % Terrain::GemKinds;
            return true;
        }
        inline bool isJewellery(Terrain::ItemKind kind) {
            int metal = 0, type = 0, gem = 0;
            return of(kind, metal, type, gem);
        }
        // What a piece is made of, as a Combat::Metal (for its colour and its name).
        constexpr int combatMetal(int metal) { return metal == Gold ? Combat::Gold : Combat::Silver; }

        // Making it (Crafting, as Old School RuneScape's jewellery where it has it): a plain silver ring 1, silver necklace 4,
        // gold ring 5, gold necklace 6; a gem's piece the gem's cut level (Gems::cutLevel), 2 more for a necklace and 3 more
        // in gold.
        constexpr int craftLevel(int metal, int type, int gem) {
            constexpr int plain[Pieces] = {1, 4, 5, 6};
            const int base = plain[metal * Types + type];
            return gem < 0 ? base : std::min(Skills::MaxLevel, std::max(base, Gems::cutLevel(gem) + (type == Necklace ? 2 : 0) + (metal == Gold ? 3 : 0)));
        }
        constexpr float craftXp(int metal, int type, int gem) {
            constexpr float plain[Pieces] = {10.0f, 20.0f, 15.0f, 20.0f};
            return gem < 0 ? plain[metal * Types + type] : Gems::cutXp(gem) * (type == Necklace ? 1.1f : 0.8f) * (metal == Gold ? 1.25f : 1.0f);
        }
        // The Sorcery level putting it on takes (1 for a plain piece).
        constexpr int wearLevel(int gem) { return gem < 0 ? 1 : Sorcery::level(gem); }

        // What a gem's piece adds (a share; 0 plain): a ring to how fast the mana comes back, an opal silver ring 10% up to a
        // sunstone gold ring 82%; a necklace to the damage of a spell, a blow or an arrow, 4% up to 33% (49% in gold).
        constexpr float bonus(int metal, int type, int gem) {
            if (gem < 0) {
                return 0.0f;
            }
            const float base = type == Ring ? 0.10f + 0.05f * static_cast<float>(gem) : 0.04f + 0.02f * static_cast<float>(gem);
            return base * (metal == Gold ? 1.5f : 1.0f);
        }
        inline float wornBonus(const Terrain::Inventory& bag, int type) {
            int metal = 0, kindType = 0, gem = 0;
            const Terrain::ItemKind kind = bag.jewellery[static_cast<size_t>(type)];
            return kind != 0 && of(kind, metal, kindType, gem) && kindType == type ? bonus(metal, type, gem) : 0.0f;
        }
        inline float manaBonus(const Terrain::Inventory& bag) { return wornBonus(bag, Ring); }
        inline float spellBonus(const Terrain::Inventory& bag) { return wornBonus(bag, Necklace); }
        // The ring also lifts the effective Melee and Archery levels (more of every blow and arrow lands) and the Toughness
        // one (less of every hit taken lands) by a share of its bonus (LevelShare: a sunstone gold ring 82% mana, +25%);
        // the necklace makes a melee blow (Might) and an arrow (Archery) strike harder by its whole bonus, as a spell.
        constexpr float LevelShare = 0.3f;
        inline int liftLevel(const Terrain::Inventory& bag, int level) {
            return static_cast<int>(std::lround(static_cast<float>(level) * (1.0f + wornBonus(bag, Ring) * LevelShare)));
        }
        inline float blowBonus(const Terrain::Inventory& bag) { return wornBonus(bag, Necklace); }
        inline float arrowBonus(const Terrain::Inventory& bag) { return wornBonus(bag, Necklace); }

        // Takes the piece worn as type off into the bag; false (nothing changed) when there is none or no room.
        inline bool takeOff(Terrain::Inventory& bag, int type) {
            if (type < 0 || type >= Types) {
                return false;
            }
            const Terrain::ItemKind kind = bag.jewellery[static_cast<size_t>(type)];
            if (kind == 0 || !isJewellery(kind) || bag.roomFor(kind) < 1) {
                return false;
            }
            bag.loot[static_cast<size_t>(Terrain::lootOf(kind))] += 1;
            bag.jewellery[static_cast<size_t>(type)] = 0;
            return true;
        }
        // Puts a piece on from the bag (the one worn in its slot goes back to the bag first); false (nothing changed) when
        // there is none in the bag or no room for the one worn.
        inline bool putOn(Terrain::Inventory& bag, Terrain::ItemKind kind) {
            int metal = 0, type = 0, gem = 0;
            if (!of(kind, metal, type, gem) || bag.items(kind) < 1) {
                return false;
            }
            const Terrain::ItemKind before = bag.jewellery[static_cast<size_t>(type)];
            if (before == kind) {
                return true;
            }
            if (before != 0 && !takeOff(bag, type)) {
                return false;
            }
            bag.loot[static_cast<size_t>(Terrain::lootOf(kind))] -= 1;
            bag.jewellery[static_cast<size_t>(type)] = kind;
            return true;
        }

        // Packed for the snapshots, drawn on the body: a byte a slot (the ring low, the necklace high), 0 none, else 1 +
        // metal + Metals * (gem + 1).
        inline uint16_t pack(const Terrain::Inventory& bag) {
            uint16_t packed = 0;
            for (int type = 0; type < Types; type++) {
                int metal = 0, kindType = 0, gem = 0;
                const Terrain::ItemKind kind = bag.jewellery[static_cast<size_t>(type)];
                if (kind != 0 && of(kind, metal, kindType, gem)) {
                    packed |= static_cast<uint16_t>((1 + metal + Metals * (gem + 1)) << (8 * type));
                }
            }
            return packed;
        }
        // One slot of pack's: false for none.
        inline bool unpack(uint16_t packed, int type, int& metal, int& gem) {
            const int code = (packed >> (8 * type)) & 0xFF;
            if (code == 0 || code > Metals * (1 + Terrain::GemKinds)) {
                return false;
            }
            metal = (code - 1) % Metals;
            gem = (code - 1) / Metals - 1;
            return true;
        }
    }
}
