#pragma once

#include <string>
#include <vector>

namespace Tomulo {
    namespace Continuum {
        // The beasts as Continuum records (Game/continuumworld.hpp's mobRecord) with their looks as glTF models: the boxes the
        // client draws each with (Client/animallooks.hpp's lookOf, standing, facing +X), each box in the colour of its texture
        // (the texture's average, read from textures/ in the working folder), metres, Y up, standing on the origin. Made where
        // the textures are: by the game for an admin's /continuum publish, which sends them to the server, and by
        // hiili_continuummobs. No window, no GPU, no network.
        struct Mob {
            std::string id;
            std::string record;
            std::string glb;
            // Why its record did not pass Continuum's checks (not to be published), else empty.
            std::string error;
        };
        // Every beast that has looks (or only the one named), published then.
        std::vector<Mob> makeMobs(const std::string& published, const std::string& only = std::string());
    }
}
