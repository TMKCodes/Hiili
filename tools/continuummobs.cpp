// hiili_continuummobs (draft): Hiili's beasts (Game/beasts.hpp) for other games through Continuum, export only. For every
// beast it writes a record of kind "thing" (docs/content.md#thing), "like": "creature", and its look as a glTF model: the
// boxes the client draws it with (Client/animallooks.hpp's lookOf, standing, facing +X), each box in the colour of its
// texture (the texture's average), metres, Y up, standing on the origin. What only Hiili knows (level, health, blow, temper,
// where it lives, what it drops) is in its own component "hiili/mob": systems don't travel, another game reads numbers.
// No network, no keys, nothing stored: a publisher uploads the files (Server/continuumpublisher.cpp does that for statues).
//
//   hiili_continuummobs <out folder> [name]   writes <out>/<id>/record.json and mob.glb for every beast (or the one named);
//                                             run from the repo's root or the build folder (textures/ is read)
#include "Client/animallooks.hpp"
#include "Game/beasts.hpp"
#include "Game/continuum.hpp"
#include "Game/continuumsculpt.hpp"
#include "Terrain/terrain.hpp"
#include "tinygltf/json.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#include "stb/stb_image.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace Tomulo;
using Json = nlohmann::json;

namespace {
    void putU32(std::string& out, uint32_t v) {
        for (int i = 0; i < 4; i++) out += static_cast<char>((v >> (8 * i)) & 0xff);
    }
    void putFloat(std::string& out, float f) {
        uint32_t u;
        std::memcpy(&u, &f, 4);
        putU32(out, u);
    }
    // A texture's average colour (sRGB 0-1), read once; grey for one that can't be read.
    glm::vec3 textureColour(const char* path) {
        static std::map<std::string, glm::vec3> cache;
        auto found = cache.find(path);
        if (found != cache.end()) return found->second;
        int w = 0, h = 0, n = 0;
        glm::vec3 colour(0.6f);
        if (unsigned char* pixels = stbi_load(path, &w, &h, &n, 4)) {
            double sum[3] = {0, 0, 0};
            double count = 0;
            for (int i = 0; i < w * h; i++) {
                const unsigned char* p = pixels + 4 * i;
                if (p[3] < 128) continue;
                for (int c = 0; c < 3; c++) sum[c] += p[c];
                count++;
            }
            if (count > 0) colour = glm::vec3(static_cast<float>(sum[0] / count / 255.0), static_cast<float>(sum[1] / count / 255.0), static_cast<float>(sum[2] / count / 255.0));
            stbi_image_free(pixels);
        } else {
            std::fprintf(stderr, "can't read %s: grey\n", path);
        }
        cache[path] = colour;
        return colour;
    }
    float linear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
    std::string hex(const glm::vec3& c) {
        char text[8];
        std::snprintf(text, sizeof text, "#%02x%02x%02x", static_cast<int>(std::lround(c.r * 255)), static_cast<int>(std::lround(c.g * 255)), static_cast<int>(std::lround(c.b * 255)));
        return text;
    }
    std::string slug(const std::string& name) {
        std::string out;
        for (char ch : name) {
            const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
            else if (!out.empty() && out.back() != '-') out += '-';
        }
        while (!out.empty() && out.back() == '-') out.pop_back();
        return out;
    }

    // The boxes as one glTF: a material per texture, a primitive per material. Height (m) of its top comes back in top.
    std::string mobGlb(const SpeciesLook& look, const std::string& name, float& top, std::vector<std::string>& palette) {
        struct Mesh {
            std::vector<float> positions, normals;
            std::vector<uint32_t> indices;
        };
        std::map<std::string, Mesh> meshes;
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        static const int faces[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (size_t p = 0; p < look.count; p++) {
            const Part& part = look.parts[p];
            if (part.saddle) continue;  // only on a ridden horse
            Mesh& mesh = meshes[part.texture];
            for (const auto& f : faces) {
                const int d = f[0] ? 0 : f[1] ? 1 : 2, sign = f[0] + f[1] + f[2];
                int u = (d + 1) % 3, v = (d + 2) % 3;
                if (sign < 0) std::swap(u, v);
                const uint32_t first = static_cast<uint32_t>(mesh.positions.size() / 3);
                for (int k = 0; k < 4; k++) {
                    float c[3];
                    c[d] = 0.5f * sign;
                    c[u] = (k == 1 || k == 2) ? 0.5f : -0.5f;
                    c[v] = (k == 2 || k == 3) ? 0.5f : -0.5f;
                    for (int a = 0; a < 3; a++) {
                        const float w = part.offset[a] + c[a] * part.size[a];
                        mesh.positions.push_back(w);
                        lo[a] = std::min(lo[a], w);
                        hi[a] = std::max(hi[a], w);
                        mesh.normals.push_back(a == d ? static_cast<float>(sign) : 0.0f);
                    }
                }
                for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(first + k);
            }
        }
        top = hi[1];
        // Standing on the origin, in the middle across (the parts' own frame has the ground at y 0 already).
        const float cx = 0.5f * (lo[0] + hi[0]), cz = 0.5f * (lo[2] + hi[2]);
        std::string bin;
        Json materials = Json::array(), primitives = Json::array(), views = Json::array(), accessors = Json::array();
        auto view = [&](const std::string& bytes, int target) {
            while (bin.size() % 4 != 0) bin += '\0';
            views.push_back({{"buffer", 0}, {"byteOffset", bin.size()}, {"byteLength", bytes.size()}, {"target", target}});
            bin += bytes;
            return views.size() - 1;
        };
        for (auto& [texture, mesh] : meshes) {
            const glm::vec3 colour = textureColour(texture.c_str());
            if (palette.size() < 16 && std::find(palette.begin(), palette.end(), hex(colour)) == palette.end()) palette.push_back(hex(colour));
            std::string positions, normals, indices;
            float mlo[3] = {1e9f, 1e9f, 1e9f}, mhi[3] = {-1e9f, -1e9f, -1e9f};
            for (size_t k = 0; k < mesh.positions.size(); k++) {
                const float value = mesh.positions[k] - (k % 3 == 0 ? cx : k % 3 == 2 ? cz : 0.0f);
                putFloat(positions, value);
                mlo[k % 3] = std::min(mlo[k % 3], value);
                mhi[k % 3] = std::max(mhi[k % 3], value);
            }
            for (float n : mesh.normals) putFloat(normals, n);
            for (uint32_t i : mesh.indices) putU32(indices, i);
            const size_t vertices = mesh.positions.size() / 3;
            accessors.push_back({{"bufferView", view(positions, 34962)}, {"componentType", 5126}, {"count", vertices}, {"type", "VEC3"},
                                 {"min", {mlo[0], mlo[1], mlo[2]}}, {"max", {mhi[0], mhi[1], mhi[2]}}});
            accessors.push_back({{"bufferView", view(normals, 34962)}, {"componentType", 5126}, {"count", vertices}, {"type", "VEC3"}});
            accessors.push_back({{"bufferView", view(indices, 34963)}, {"componentType", 5125}, {"count", mesh.indices.size()}, {"type", "SCALAR"}});
            std::string material = std::filesystem::path(texture).stem().string();
            materials.push_back({{"name", material},
                                 {"pbrMetallicRoughness", {{"baseColorFactor", {linear(colour.r), linear(colour.g), linear(colour.b), 1.0}}, {"metallicFactor", 0.0}, {"roughnessFactor", 0.9}}}});
            primitives.push_back({{"attributes", {{"POSITION", accessors.size() - 3}, {"NORMAL", accessors.size() - 2}}}, {"indices", accessors.size() - 1}, {"material", materials.size() - 1}});
        }
        while (bin.size() % 4 != 0) bin += '\0';
        Json gltf;
        gltf["asset"] = {{"version", "2.0"}, {"generator", "Hiili (Continuum mob export, draft)"}};
        gltf["scene"] = 0;
        gltf["scenes"] = Json::array({{{"nodes", {0}}}});
        gltf["nodes"] = Json::array({{{"mesh", 0}, {"name", name}}});
        gltf["meshes"] = Json::array({{{"name", name}, {"primitives", primitives}}});
        gltf["materials"] = materials;
        gltf["buffers"] = Json::array({{{"byteLength", bin.size()}}});
        gltf["bufferViews"] = views;
        gltf["accessors"] = accessors;
        std::string json = gltf.dump();
        while (json.size() % 4 != 0) json += ' ';
        std::string glb;
        putU32(glb, 0x46546C67u);
        putU32(glb, 2);
        putU32(glb, static_cast<uint32_t>(12 + 8 + json.size() + 8 + bin.size()));
        putU32(glb, static_cast<uint32_t>(json.size()));
        putU32(glb, 0x4E4F534Au);
        glb += json;
        putU32(glb, static_cast<uint32_t>(bin.size()));
        putU32(glb, 0x004E4942u);
        glb += bin;
        return glb;
    }

    // A tuning number as written (3 decimals: 0.164, not 0.164000004529953).
    double tidy(float value) { return std::round(static_cast<double>(value) * 1000.0) / 1000.0; }
    const char* temperWord(uint8_t temper) { return temper == Beasts::Temper::Skittish ? "skittish" : temper == Beasts::Temper::Neutral ? "neutral" : "aggressive"; }
    const char* landWord(uint8_t land) {
        static const char* words[] = {"grass", "forest", "mountain", "snow", "hot", "lowland", "cave", "desert", "dungeon", "any"};
        return land < 10 ? words[land] : "any";
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: hiili_continuummobs <out folder> [beast name]   (run from the repo's root)\n");
        return 2;
    }
    const std::filesystem::path out = argv[1];
    const std::string only = argc > 2 ? argv[2] : "";
    const std::string published = Continuum::rfc3339(static_cast<int64_t>(std::time(nullptr)));
    int written = 0, bad = 0;
    for (int i = 0; i < Beasts::Count; i++) {
        const Beasts::Beast& beast = Beasts::List[i];
        if (!only.empty() && only != beast.name) continue;
        const uint8_t species = static_cast<uint8_t>(Beasts::FirstSpecies + i);
        const SpeciesLook& look = lookOf(species);
        if (look.parts == nullptr || look.count == 0) continue;
        const std::string id = "mob-" + slug(beast.name);
        std::string name = beast.name;
        name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        float top = 0.0f;
        std::vector<std::string> palette;
        const std::string glb = mobGlb(look, name, top, palette);

        Json drops = Json::array();
        for (const Beasts::Drop& drop : beast.drops) {
            if (drop.percent == 0) continue;
            drops.push_back({{"item", Terrain::lootName(drop.loot)}, {"low", drop.low}, {"high", drop.high}, {"percent", drop.percent}});
        }
        Json mob;
        mob["v"] = 1;
        mob["species"] = species;
        mob["chimera"] = beast.chimera;
        mob["level"] = beast.level;
        mob["health"] = tidy(beast.health);
        mob["damage"] = tidy(beast.damage);
        mob["temper"] = temperWord(beast.temper);
        mob["walk_mps"] = tidy(beast.walk);
        mob["run_mps"] = tidy(beast.run);
        mob["herd"] = {beast.herdLow, beast.herdHigh};
        mob["land"] = landWord(beast.land);
        mob["drops"] = drops;
        Json thing;
        thing["id"] = "thing";
        thing["is"] = "hiili/mob";
        thing["like"] = "creature";
        thing["name"] = name;
        thing["description"] = std::string(beast.chimera ? "A chimera" : "A beast") + " of Hiili's land, level " + std::to_string(beast.level) + ", "
                               + temperWord(beast.temper) + ", " + std::to_string(static_cast<int>(std::lround(top * 100.0f))) + " cm tall.";
        thing["verbs"] = beast.temper == Beasts::Temper::Skittish ? Json::array({"look"}) : Json::array({"look", "fight"});
        thing["hints"] = {{"palette", palette}, {"style", "low-poly boxes"}};
        thing["components"] = {{"model", {{"glb", "mob.glb"}}},
                               {"size", {{"value", static_cast<int>(std::lround(top * 100.0f))}, {"unit", "cm"}}},
                               {"hiili/mob", mob}};
        Json record;
        record["schema"] = "continuum.content/0";
        record["game"] = "hiili";
        record["kind"] = "thing";
        record["id"] = id;
        record["name"] = name;
        record["origin"] = {{"author", "hiili"}, {"parent", nullptr}, {"game", "hiili"}};
        record["published"] = published;
        record["license"] = "CC0-1.0";
        record["assets"] = {{"mob.glb", "mob.glb"}};
        record["body"] = {{"vocab", "continuum.vocab/0"}, {"rating", "everyone"}, {"thing", thing}};
        const std::string text = record.dump() + "\n";
        const Continuum::Validation check = Continuum::validateThingRecord(text);
        if (!check.ok) {
            std::printf("FAIL %s: %s\n", id.c_str(), check.errors.empty() ? "" : (check.errors.front().path + " " + check.errors.front().message).c_str());
            bad++;
            continue;
        }
        std::filesystem::create_directories(out / id);
        std::ofstream(out / id / "record.json", std::ios::binary) << text;
        std::ofstream(out / id / "mob.glb", std::ios::binary) << glb;
        written++;
    }
    std::printf("%d beasts written to %s, %d failed\n", written, out.string().c_str(), bad);
    return bad == 0 && written > 0 ? 0 : 1;
}
