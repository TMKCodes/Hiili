#include "Client/continuummobs.hpp"

#include "Client/animallooks.hpp"
#include "Game/beasts.hpp"
#include "Game/continuum.hpp"
#include "Game/continuumworld.hpp"
#include "tinygltf/json.hpp"

// (A copy of its own, as Game/continuummodel.cpp has: hiili_continuummobs links no renderer.)
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>

namespace Tomulo {
    namespace Continuum {
        namespace {
            using Json = nlohmann::json;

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

            // The boxes (and a monster's own shapes) as one glTF: a material per texture, a primitive per material. Height (m) of its top comes back in top.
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
                    // (A monster's own shapes as they are: the box round a raised wing or a ridge of spikes is mostly air.)
                    if (part.segment >= BeastShapes::MonsterSegment) {
                        const BeastShapes::Mesh shape = BeastShapes::build(BeastShapes::shapeFor(part.size, part.leg != 0, part.texture, part.segment));
                        const uint32_t first = static_cast<uint32_t>(mesh.positions.size() / 3);
                        for (size_t k = 0; k < shape.positions.size(); k++) {
                            const glm::vec3 at = part.offset + shape.positions[k] * part.size, normal = glm::normalize(shape.normals[k] / part.size);
                            for (int a = 0; a < 3; a++) {
                                mesh.positions.push_back(at[a]);
                                mesh.normals.push_back(normal[a]);
                                lo[a] = std::min(lo[a], at[a]);
                                hi[a] = std::max(hi[a], at[a]);
                            }
                        }
                        for (const uint32_t k : shape.indices) mesh.indices.push_back(first + k);
                        continue;
                    }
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
        }

        std::vector<Mob> makeMobs(const std::string& published, const std::string& only) {
            std::vector<Mob> mobs;
            for (int i = 0; i < Beasts::Count; i++) {
                const Beasts::Beast& beast = Beasts::List[i];
                if (!only.empty() && only != beast.name) continue;
                const SpeciesLook& look = lookOf(static_cast<uint8_t>(Beasts::FirstSpecies + i));
                if (look.parts == nullptr || look.count == 0) continue;
                Mob mob;
                mob.id = mobId(beast);
                std::string name = beast.name;
                name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
                float top = 0.0f;
                std::vector<std::string> palette;
                mob.glb = mobGlb(look, name, top, palette);
                mob.record = mobRecord(beast, static_cast<int>(std::lround(top * 100.0f)), palette, published);
                const Validation check = validateThingRecord(mob.record);
                if (!check.ok) mob.error = check.errors.empty() ? std::string("not valid") : check.errors.front().path + " " + check.errors.front().message;
                mobs.push_back(std::move(mob));
            }
            return mobs;
        }
    }
}
