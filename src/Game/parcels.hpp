#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Tomulo {
    // Land parcels: a circle of land a player bought with KAS (paid from the player's own wallet, checked on the chain by the
    // server, see Server/parcelledger.hpp) and activated where the player stood. Inside an active parcel only its owner digs,
    // builds, takes things down, opens chests and doors, and nobody fights. Shared by the server (which decides) and the client
    // (which predicts, warns and draws the wall). No rendering or networking code.
    namespace Parcels {
        // 1 KAS in sompi.
        constexpr uint64_t SompiPerKas = 100000000ull;
        // Radii a server may sell (meters).
        constexpr float MinRadius = 2.0f;
        constexpr float MaxRadius = 128.0f;
        // How big a parcel may grow by extending it with more bought parcels (meters).
        constexpr float MaxGrownRadius = 512.0f;
        // Extending: the player stands in his parcel or at most this far outside its edge (meters).
        constexpr float ExtendReach = 12.0f;
        // At most this many sizes on sale, and active parcels in a world (one Parcels message lists them all).
        constexpr size_t MaxTiers = 6;
        constexpr size_t MaxActive = 4000;
        // Space between the walls of two parcels, and between a parcel and the world's edge (meters).
        constexpr float Gap = 1.0f;
        // How tall the wall is drawn above the ground (meters; it fades out going up).
        constexpr float WallHeight = 4.0f;

        struct Parcel {
            uint32_t id = 0;
            // The player who owns it (the account name).
            std::string owner;
            // The middle (meters) and how far it reaches. (Floats, as the ledger and the network keep them: the very same
            // numbers everywhere, so the server and every client agree on the edge to the last bit.)
            float x = 0.0f;
            float z = 0.0f;
            float radius = 0.0f;
            // The owner's shirt colour (Appearance::shirtColor), the colour of the wall.
            uint8_t shirt = 0;
        };

        // Square meters of a parcel of this radius.
        double area(float radius);
        // The radius of a parcel that has the area of both (extending one with the other: the middle stays).
        float grownRadius(float radius, float added);

        // The active parcels of a world.
        class Map {
            public:
                void clear();
                void set(const std::vector<Parcel>& list);
                // Adds a parcel, or replaces the one with its id.
                void put(const Parcel& parcel);
                bool remove(uint32_t id);
                const std::vector<Parcel>& all() const;
                bool empty() const;
                const Parcel* find(uint32_t id) const;
                // Changes with every edit (the client rebuilds the walls then).
                uint64_t revision() const;

                // The parcel that (x, z) lies in, or null.
                const Parcel* at(double x, double z) const;
                // A parcel of someone other than who that (x, z) lies in.
                const Parcel* foreignAt(const std::string& who, double x, double z) const;
                // A parcel of someone other than who that a disc (x, z, reach) reaches into.
                const Parcel* foreignTouching(const std::string& who, double x, double z, float reach) const;
                // An active parcel that a circle (x, z, radius) would come closer to than Gap. The parcels of owner (when not
                // empty) don't count: a player's own parcels may overlap and join (see group).
                const Parcel* crowding(double x, double z, float radius, const std::string& owner = std::string()) const;
                // One piece of land: overlapping parcels of one owner are one area. The id of the area a parcel belongs to (the
                // smallest id among them; 0 for an unknown id). Protection is the same either way (it goes by owner); this is
                // for the wall (only around the outside), "Entering ..." (only at the outer edge) and the terrain (ground and
                // water move freely inside one area).
                uint32_t group(uint32_t id) const;
                // The parts of a parcel's edge that are the outside of its area: arcs (from, to) in radians, from <= to, going
                // counterclockwise from +x toward +z (x = cos, z = sin). Empty if other parcels of the area cover all of it.
                std::vector<std::pair<float, float>> outerArcs(const Parcel& parcel) const;
                // Terrain columns (Terrain::Field voxel columns): the area (group) a column's middle lies in (0: none), and the
                // ids of who's parcels.
                uint32_t columnParcel(int column, int row) const;
                std::vector<uint32_t> idsOf(const std::string& who) const;
                // Players in any parcel can't hurt or be hurt by other players.
                bool safe(double x, double z) const;
            private:
                std::vector<Parcel> parcels;
                // Parcels by cell of CellSize meters (indices into parcels): only the few near a point are looked at.
                std::unordered_map<uint64_t, std::vector<size_t>> cells;
                // Parcel id -> area id (group).
                std::unordered_map<uint32_t, uint32_t> groups;
                uint64_t edits = 0;
                void reindex();
                static uint64_t cellKey(int cx, int cz);
        };

        // Can a parcel of this radius be activated at (x, z)? Checked by the server (and by the client first, to say why not).
        enum class Placement : uint8_t {
            Ok = 0,
            // Too close to the edge of the world.
            OutOfWorld = 1,
            // Within spawnExclusion meters of the middle of the world (where players start and come back after dying).
            NearSpawn = 2,
            // Too close to another parcel.
            Crowded = 3,
            // Something another player built stands inside.
            OthersBuilt = 4
        };
        const char* placementText(Placement placement);
        // owner: whose parcel it is (his own parcels may be overlapped). crowdedBy: the other player's parcel in the way.
        Placement checkPlacement(const Map& map, double x, double z, float radius, float spawnExclusion, const std::string& owner = std::string(),
                                 const Parcel** crowdedBy = nullptr);
        // Can owner's active parcel grow to radius newRadius (middle where it is)?
        Placement checkGrowth(const Map& map, const Parcel& parcel, float newRadius, float spawnExclusion, const Parcel** crowdedBy = nullptr);
        // The owner's active parcel that an extension from where he stands (x, z) goes to: the one he stands in, else the one
        // whose edge is nearest within ExtendReach. Null if none.
        const Parcel* extendTarget(const Map& map, const std::string& owner, double x, double z);

        // "1,234,567" (whole KAS, from sompi; decimals only when there are any).
        std::string formatKas(uint64_t sompi);
        // About what an KAS amount is worth in US dollars at the server's rate (usdPicoPerKas, 0: no rate): "~$3.06", or empty.
        std::string usdText(uint64_t sompi, uint64_t usdPicoPerKas);
    }
}
