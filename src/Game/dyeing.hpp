#pragma once

#include <cstdint>
#include <glm/glm.hpp>

#include "Game/herblore.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Dyeing: herbs pressed with water into a vial of dye (Herblore), two vials of dye mixed into a third colour, and a vial
    // of dye turning wool that colour at a crafting table (Game/crafting.hpp). Dyed wool is sculpted with like any material
    // (Game/sculpt.hpp: a cell of wool in its colour). No rendering or networking code.
    namespace Dyeing {
        // The colours: shade 1 to DyeShades (0 is plain wool, undyed). Loot numbers: Terrain::FirstDyeVialLoot + shade - 1 for
        // the vial and Terrain::FirstDyedWoolLoot + shade - 1 for the wool.
        enum Shade : int {
            NoShade = 0,
            Red, Orange, Yellow, Lime, Green, Teal, Cyan, Blue, Indigo, Violet, Magenta, Pink, Brown, White, Grey, Black
        };
        static_assert(Black == Terrain::DyeShades, "a name and a colour for every shade");

        constexpr bool valid(int shade) { return shade >= 1 && shade <= Terrain::DyeShades; }
        constexpr int vialLoot(int shade) { return Terrain::FirstDyeVialLoot + shade - 1; }
        constexpr int woolLoot(int shade) { return shade == NoShade ? Terrain::WoolLoot : Terrain::FirstDyedWoolLoot + shade - 1; }
        constexpr Terrain::ItemKind vialItem(int shade) { return Terrain::lootItem(vialLoot(shade)); }
        constexpr Terrain::ItemKind woolItem(int shade) { return Terrain::lootItem(woolLoot(shade)); }
        // The shade of a vial of dye, or of dyed wool (plain wool is NoShade too), by loot number; -1 for anything else.
        constexpr int shadeOfVial(int loot) { return loot >= Terrain::FirstDyeVialLoot && loot < Terrain::FirstDyeVialLoot + Terrain::DyeShades ? loot - Terrain::FirstDyeVialLoot + 1 : -1; }
        constexpr int shadeOfWool(int loot) {
            return loot == Terrain::WoolLoot ? NoShade
                   : loot >= Terrain::FirstDyedWoolLoot && loot < Terrain::FirstDyedWoolLoot + Terrain::DyeShades ? loot - Terrain::FirstDyedWoolLoot + 1 : -1;
        }

        inline const char* name(int shade) {
            static const char* names[Terrain::DyeShades + 1] = {"natural", "red", "orange", "yellow", "lime", "green", "teal", "cyan", "blue",
                                                                "indigo", "violet", "magenta", "pink", "brown", "white", "grey", "black"};
            return shade >= 0 && shade <= Terrain::DyeShades ? names[shade] : "natural";
        }
        // How the colour looks (0 to 1 each); plain wool is off-white.
        inline glm::vec3 color(int shade) {
            static const glm::vec3 colors[Terrain::DyeShades + 1] = {
                {0.93f, 0.91f, 0.85f}, {0.82f, 0.14f, 0.14f}, {0.95f, 0.52f, 0.12f}, {0.95f, 0.86f, 0.20f}, {0.60f, 0.85f, 0.20f},
                {0.20f, 0.60f, 0.25f}, {0.12f, 0.58f, 0.55f}, {0.30f, 0.82f, 0.90f}, {0.18f, 0.34f, 0.82f}, {0.22f, 0.16f, 0.55f},
                {0.52f, 0.28f, 0.78f}, {0.82f, 0.20f, 0.62f}, {0.96f, 0.60f, 0.74f}, {0.45f, 0.28f, 0.14f}, {0.97f, 0.97f, 0.96f},
                {0.52f, 0.52f, 0.54f}, {0.10f, 0.10f, 0.12f}};
            return colors[shade >= 0 && shade <= Terrain::DyeShades ? shade : 0];
        }

        // Pressed from herbs: the herb (Herblore::Herb) and the colour it gives, two of it with a measure of water over a vial.
        // Seven colours; the rest are mixed from those.
        struct HerbDye {
            int herb;
            int shade;
        };
        constexpr int HerbDyeCount = 7;
        constexpr HerbDye herbDye(int index) {
            constexpr HerbDye list[HerbDyeCount] = {
                {Herblore::Emberleaf, Red}, {Herblore::Chamomile, Yellow}, {Herblore::Windthistle, Blue}, {Herblore::Yarrow, White},
                {Herblore::Barkmoss, Black}, {Herblore::Comfrey, Brown}, {Herblore::Mugwort, Green}};
            return list[index];
        }
        // The Herblore level and xp of pressing a dye.
        constexpr int HerbDyeLevel = 2;
        constexpr float HerbDyeXp = 8.0f;

        // Mixed: two vials of dye beside each other make two of the colour they mix to. Order does not matter.
        struct Mix {
            int a;
            int b;
            int result;
            int level;
        };
        constexpr int MixCount = 9;
        constexpr Mix mix(int index) {
            constexpr Mix list[MixCount] = {
                {Red, Yellow, Orange, 6}, {Red, Blue, Violet, 6}, {Red, White, Pink, 6}, {White, Black, Grey, 6}, {Blue, White, Cyan, 8},
                {Yellow, Green, Lime, 10}, {Green, Blue, Teal, 10}, {Blue, Black, Indigo, 12}, {Violet, Pink, Magenta, 20}};
            return list[index];
        }
        constexpr float mixXp(int level) { return 6.0f + static_cast<float>(level); }
        // Wool a vial of dye colours, and how many it makes (three wools around a vial).
        constexpr int WoolPerVial = 3;
    }
}
