#pragma once

#include "Terrain/terrain.hpp"

#include <cstdint>
#include <string>

namespace Tomulo {
    // Items dropped on the ground: in the inventory, a stack on the mouse clicked outside the windows goes down by the
    // player's feet (right click: one of it). Each drop is a placed object of the asset "dropped:<item kind>" (the kind
    // it shows), owned by whoever dropped it, holding the items like a chest (PlacedObjects::setChest), so it saves with
    // the world and goes to the other servers of a cluster as its record. It is not solid, does not hold up or keep out
    // the ground, and nothing is built against it. F by one picks it up (as much as the bag takes); whoever likes may. It
    // is gone DropSeconds after it was dropped (or last added to). No rendering or networking code.
    namespace Drops {
        constexpr const char* AssetPrefix = "dropped:";
        // The placed asset for every drop (Building::findAsset gives it for any "dropped:<kind>").
        constexpr const char* Asset = "dropped";
        // How close (meters, from the feet to the drop) F picks one up; the server allows a little more.
        constexpr float Reach = 2.5f;
        // A drop of the same kind closer than this (meters) to where a new one would go takes it in instead.
        constexpr float MergeRadius = 0.8f;
        // How far in front of the feet a drop goes down (meters).
        constexpr float Ahead = 0.5f;
        // What one drop holds at most (stacks, as a chest counts them).
        constexpr uint32_t Slots = 24;
        constexpr double DropSeconds = 600.0;

        inline bool isDrop(const std::string& assetId) { return assetId.rfind(AssetPrefix, 0) == 0; }
        inline std::string assetFor(Tomulo::Terrain::ItemKind kind) { return std::string(AssetPrefix) + std::to_string(kind); }
        // The item kind a drop shows, 0 for anything else.
        inline Tomulo::Terrain::ItemKind kindOf(const std::string& assetId) {
            if (!isDrop(assetId)) {
                return 0;
            }
            const size_t from = std::char_traits<char>::length(AssetPrefix);
            if (assetId.size() == from || assetId.size() > from + 5) {
                return 0;
            }
            uint32_t kind = 0;
            for (size_t i = from; i < assetId.size(); i++) {
                if (assetId[i] < '0' || assetId[i] > '9') {
                    return 0;
                }
                kind = kind * 10 + static_cast<uint32_t>(assetId[i] - '0');
            }
            return kind < Tomulo::Terrain::ItemKindEnd ? static_cast<Tomulo::Terrain::ItemKind>(kind) : 0;
        }
    }
}
