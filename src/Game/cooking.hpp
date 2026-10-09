#pragma once

#include <cstdint>
#include <string>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Food. Health does not come back by itself: it comes back by eating. Raw meat (raw chicken, raw beef, raw duck, frog
    // legs, and the raw meat of sheep, wolves, horses and pigs) and fish are cooked on a campfire (the placeable asset CampfireAsset, a loot made at a crafting table): a left
    // click on the fire with a raw piece selected on the hotbar puts that one piece on it, and after cookSeconds it is cooked, as long as
    // the cook stays by the fire. Holding the right button with cooked food on the hotbar for EatSeconds eats one (the
    // next takes pressing it again), and each gives back some health (eating at full health is allowed; it gives nothing then). The
    // server checks with the same rules the client uses to show them. No rendering or networking code.
    namespace Cooking {
        constexpr const char* CampfireAsset = "campfire";
        // How close (meters) a player must be to the middle of a campfire to cook on it, and to stay while it cooks; the
        // server allows a little more.
        constexpr float Reach = 4.0f;
        // How long the right button is held to eat one piece. The server takes at most one about this often.
        constexpr float EatSeconds = 1.2f;

        bool isCampfire(const std::string& assetId);
        // The cooked loot (Terrain loot kind) a raw loot turns into on the fire, -1 for what does not cook. Every fish cooks
        // into cooked fish; the old boot and the pearl do not.
        int cookedOf(int loot);
        // How long a raw loot takes on the fire (seconds), 0 for what does not cook.
        float cookSeconds(int loot);
        // How much health (0 to 1) eating one gives back, 0 for what is not food.
        float healthOf(int loot);
        // Item kind versions (Terrain::lootItem): what cooks, and what is eaten.
        bool cooks(Tomulo::Terrain::ItemKind kind);
        bool edible(Tomulo::Terrain::ItemKind kind);
        // Turns one raw piece of that kind in the bag into its cooked food. False (the bag unchanged) when there is none of
        // it, it does not cook, or the cooked piece has no room (the raw one is taken out first, so its slot counts).
        bool cookOne(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind raw);
    }
}
