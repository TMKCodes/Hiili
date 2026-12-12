// hiili_continuummobs (draft): Hiili's beasts (Game/beasts.hpp) for other games through Continuum, export only. For every
// beast it writes a record of kind "thing" (docs/content.md#thing), "like": "creature", and its look as a glTF model: the
// boxes the client draws it with (Client/animallooks.hpp's lookOf, standing, facing +X), each box in the colour of its
// texture (the texture's average), metres, Y up, standing on the origin. What only Hiili knows (level, health, blow, temper,
// where it lives, what it drops) is in its own component "hiili/mob": systems don't travel, another game reads numbers.
// No network, no keys, nothing stored: a publisher uploads the files (Server/continuumpublisher.cpp, /continuum publish).
// The game makes the same (Client/continuummobs.hpp) and sends them along with an admin's /continuum publish; this tool is
// for a server whose admins publish some other way (--continuum-update-minutes, a probe), or to look at them.
//
//   hiili_continuummobs <out folder> [name]   writes <out>/<id>/record.json and mob.glb for every beast (or the one named);
//                                             run from the repo's root or the build folder (textures/ is read)
#include "Client/continuummobs.hpp"
#include "Game/continuumsculpt.hpp"

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

using namespace Tomulo;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: hiili_continuummobs <out folder> [beast name]   (run from the repo's root)\n");
        return 2;
    }
    const std::filesystem::path out = argv[1];
    const std::string only = argc > 2 ? argv[2] : "";
    int written = 0, bad = 0;
    for (const Continuum::Mob& mob : Continuum::makeMobs(Continuum::rfc3339(static_cast<int64_t>(std::time(nullptr))), only)) {
        if (!mob.error.empty()) {
            std::printf("FAIL %s: %s\n", mob.id.c_str(), mob.error.c_str());
            bad++;
            continue;
        }
        std::filesystem::create_directories(out / mob.id);
        std::ofstream(out / mob.id / "record.json", std::ios::binary) << mob.record;
        std::ofstream(out / mob.id / "mob.glb", std::ios::binary) << mob.glb;
        written++;
    }
    std::printf("%d beasts written to %s, %d failed\n", written, out.string().c_str(), bad);
    return bad == 0 && written > 0 ? 0 : 1;
}
