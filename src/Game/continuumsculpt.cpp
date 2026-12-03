#include "Game/continuumsculpt.hpp"

#include "tinygltf/json.hpp"

#include <monocypher.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>

namespace Tomulo {
    namespace Continuum {
        using Json = nlohmann::ordered_json;

        namespace {
            std::string hex(const uint8_t* bytes, size_t count) {
                static const char digits[] = "0123456789abcdef";
                std::string out;
                for (size_t i = 0; i < count; i++) {
                    out += digits[bytes[i] >> 4];
                    out += digits[bytes[i] & 15];
                }
                return out;
            }
            // A linear 0-1 colour as the 0-255 sRGB a screen shows it in (the client's swapchain encodes it so).
            int srgbByte(float linear) {
                const float c = std::max(0.0f, std::min(1.0f, linear));
                const float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
                return static_cast<int>(std::lround(s * 255.0f));
            }
            void putU32(std::string& out, uint32_t value) {
                for (int i = 0; i < 4; i++) out += static_cast<char>((value >> (8 * i)) & 0xFF);
            }
            uint32_t getU32(const std::string& in, size_t at) {
                uint32_t value = 0;
                for (int i = 0; i < 4; i++) value |= static_cast<uint32_t>(static_cast<unsigned char>(in[at + static_cast<size_t>(i)])) << (8 * i);
                return value;
            }
            void putFloat(std::string& out, float value) {
                uint32_t bits;
                std::memcpy(&bits, &value, 4);
                putU32(out, bits);
            }

            int centimetres(int cells) {
                return static_cast<int>(std::lround(cells * Sculpt::CellSize * 100.0f));
            }
            // What a behaviour makes it do, for the description.
            const char* behaviorWords(uint8_t behavior) {
                switch (behavior) {
                    case Sculpt::TurnOnE: return "turns a quarter round when used";
                    case Sculpt::LightOnE: return "lights up when used";
                    case Sculpt::SpinOnE: return "starts or stops spinning when used";
                    case Sculpt::AlwaysSpin: return "spins slowly";
                    case Sculpt::SwingOnE: return "swings open like a door when used";
                    case Sculpt::PassOn: return "wakes the sculptures next to it when used";
                    case Sculpt::MirrorOnE: return "mirrors itself left to right when used";
                    case Sculpt::FlipOnE: return "turns upside down when used";
                    case Sculpt::AlwaysLit: return "glows like a lantern";
                    case Sculpt::AlwaysBob: return "bobs gently up and down";
                    case Sculpt::PublicE: return "can be used by anyone";
                    case Sculpt::TurnBackOnE: return "turns a quarter round the other way when used";
                    case Sculpt::SitOnE: return "can be sat on";
                    case Sculpt::PushOnE: return "pushes the sculpture in front of it a metre when used";
                    case Sculpt::PullOnE: return "pulls the sculpture in front of it a metre closer when used";
                }
                return nullptr;
            }
        }

        std::string authorHandle(const std::string& secret, const std::string& playerName) {
            std::string name;
            for (char c : playerName) name += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            const std::string message = "hiili-continuum-author:" + name;
            uint8_t key[64];
            const size_t keySize = std::min<size_t>(secret.size(), sizeof(key));
            std::memcpy(key, secret.data(), keySize);
            uint8_t hash[16];
            crypto_blake2b_keyed(hash, sizeof(hash), key, keySize, reinterpret_cast<const uint8_t*>(message.data()), message.size());
            crypto_wipe(key, sizeof(key));
            return "p-" + hex(hash, 6);
        }

        std::string rfc3339(int64_t unixSeconds) {
            // Days to a civil date (Howard Hinnant's days_from_civil, backwards), so no gmtime is needed.
            int64_t days = unixSeconds / 86400;
            int64_t rest = unixSeconds % 86400;
            if (rest < 0) {
                rest += 86400;
                days--;
            }
            days += 719468;
            const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
            const int64_t doe = days - era * 146097;
            const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
            const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
            const int64_t mp = (5 * doy + 2) / 153;
            const int64_t day = doy - (153 * mp + 2) / 5 + 1;
            const int64_t month = mp < 10 ? mp + 3 : mp - 9;
            const int64_t year = yoe + era * 400 + (month <= 2 ? 1 : 0);
            char text[32];
            std::snprintf(text, sizeof(text), "%04d-%02d-%02dT%02d:%02d:%02dZ", static_cast<int>(year), static_cast<int>(month), static_cast<int>(day),
                          static_cast<int>(rest / 3600), static_cast<int>(rest / 60 % 60), static_cast<int>(rest % 60));
            return text;
        }

        std::vector<SculptureMaterial> sculptureMaterials(const Sculpt::Block& block) {
            std::array<uint32_t, 256> counts{};
            for (uint8_t cell : block.cells) {
                if (cell != 0) counts[cell]++;
            }
            std::vector<SculptureMaterial> out;
            for (int cell = 1; cell < 256; cell++) {
                if (counts[static_cast<size_t>(cell)] > 0) out.push_back({static_cast<uint8_t>(cell), counts[static_cast<size_t>(cell)]});
            }
            std::stable_sort(out.begin(), out.end(), [](const SculptureMaterial& a, const SculptureMaterial& b) { return a.cells > b.cells; });
            return out;
        }

        std::string cellHex(uint8_t cell) {
            const glm::vec3 c = Sculpt::cellColor(cell);
            char text[8];
            std::snprintf(text, sizeof(text), "#%02x%02x%02x", srgbByte(c.r), srgbByte(c.g), srgbByte(c.b));
            return text;
        }

        // ---- The model ----
        // Cells of any size (dims[0] x dims[1] x dims[2]) as a GLB, standing on the origin in the middle across.
        std::string gridGlb(const int dims[3], const std::function<uint8_t(int, int, int)>& cell, const std::vector<SculptureMaterial>& materials, const std::string& name) {
            if (materials.empty()) return std::string();
            auto at = [&](int x, int y, int z) -> uint8_t {
                return x >= 0 && y >= 0 && z >= 0 && x < dims[0] && y < dims[1] && z < dims[2] ? cell(x, y, z) : static_cast<uint8_t>(0);
            };
            // Each material's triangles: positions and normals (3 floats each), and indices.
            struct Part {
                std::vector<float> positions, normals;
                std::vector<uint32_t> indices;
            };
            std::vector<Part> parts(materials.size());
            std::array<int, 256> partOf;
            partOf.fill(-1);
            for (size_t i = 0; i < materials.size(); i++) partOf[materials[i].cell] = static_cast<int>(i);

            // Greedy meshing: for each of the six sides, each slice's faces open to air, merged into rectangles of one material.
            const int most = std::max({dims[0], dims[1], dims[2]});
            std::vector<uint8_t> maskCells(static_cast<size_t>(most) * static_cast<size_t>(most));
            auto mask = [&](int a, int b) -> uint8_t& { return maskCells[static_cast<size_t>(a) * static_cast<size_t>(most) + static_cast<size_t>(b)]; };
            for (int d = 0; d < 3; d++) {
                const int u = (d + 1) % 3, v = (d + 2) % 3;
                const int su = dims[u], sv = dims[v];
                for (int sign = -1; sign <= 1; sign += 2) {
                    for (int slice = 0; slice < dims[d]; slice++) {
                        for (int a = 0; a < su; a++) {
                            for (int b = 0; b < sv; b++) {
                                int c[3];
                                c[d] = slice;
                                c[u] = a;
                                c[v] = b;
                                const uint8_t here = at(c[0], c[1], c[2]);
                                c[d] += sign;
                                mask(a, b) = here != 0 && at(c[0], c[1], c[2]) == 0 ? here : 0;
                            }
                        }
                        for (int a = 0; a < su; a++) {
                            for (int b = 0; b < sv;) {
                                const uint8_t m = mask(a, b);
                                if (m == 0) {
                                    b++;
                                    continue;
                                }
                                int h = 1;
                                while (b + h < sv && mask(a, b + h) == m) h++;
                                int w = 1;
                                for (; a + w < su; w++) {
                                    bool row = true;
                                    for (int k = 0; k < h && row; k++) row = mask(a + w, b + k) == m;
                                    if (!row) break;
                                }
                                for (int i = 0; i < w; i++) {
                                    for (int k = 0; k < h; k++) mask(a + i, b + k) = 0;
                                }
                                // The rectangle's corners, counter-clockwise seen from outside (u x v is d).
                                Part& part = parts[static_cast<size_t>(partOf[m])];
                                const uint32_t first = static_cast<uint32_t>(part.positions.size() / 3);
                                const int corners[4][2] = {{a, b}, {a + w, b}, {a + w, b + h}, {a, b + h}};
                                for (const auto& corner : corners) {
                                    float p[3];
                                    p[d] = static_cast<float>(slice + (sign > 0 ? 1 : 0));
                                    p[u] = static_cast<float>(corner[0]);
                                    p[v] = static_cast<float>(corner[1]);
                                    // Metres, standing on the origin: the block's bottom, in the middle across.
                                    part.positions.push_back((p[0] - dims[0] * 0.5f) * Sculpt::CellSize);
                                    part.positions.push_back(p[1] * Sculpt::CellSize);
                                    part.positions.push_back((p[2] - dims[2] * 0.5f) * Sculpt::CellSize);
                                    for (int axis = 0; axis < 3; axis++) part.normals.push_back(axis == d ? static_cast<float>(sign) : 0.0f);
                                }
                                const uint32_t order[6] = {0, 1, 2, 0, 2, 3};
                                for (int i = 0; i < 6; i++) {
                                    const uint32_t corner = sign > 0 ? order[i] : order[5 - i];
                                    part.indices.push_back(first + corner);
                                }
                                b += h;
                            }
                        }
                    }
                }
            }

            // The binary buffer and the JSON that points into it.
            std::string bin;
            Json gltfMaterials = Json::array(), primitives = Json::array(), views = Json::array(), accessors = Json::array();
            auto view = [&](const std::string& bytes, int target) {
                while (bin.size() % 4 != 0) bin += '\0';
                Json v;
                v["buffer"] = 0;
                v["byteOffset"] = bin.size();
                v["byteLength"] = bytes.size();
                v["target"] = target;
                views.push_back(v);
                bin += bytes;
                return views.size() - 1;
            };
            for (size_t i = 0; i < materials.size(); i++) {
                const Part& part = parts[i];
                const glm::vec3 color = Sculpt::cellColor(materials[i].cell);
                Json material;
                material["name"] = Sculpt::cellName(materials[i].cell);
                material["pbrMetallicRoughness"] = {{"baseColorFactor", {color.r, color.g, color.b, 1.0}}, {"metallicFactor", 0.0}, {"roughnessFactor", 0.9}};
                if (materials[i].cell == Terrain::Lava) material["emissiveFactor"] = {color.r, color.g, color.b};
                gltfMaterials.push_back(material);
                if (part.indices.empty()) continue;
                std::string positions, normals, indices;
                float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
                for (size_t k = 0; k < part.positions.size(); k++) {
                    putFloat(positions, part.positions[k]);
                    lo[k % 3] = std::min(lo[k % 3], part.positions[k]);
                    hi[k % 3] = std::max(hi[k % 3], part.positions[k]);
                }
                for (float n : part.normals) putFloat(normals, n);
                for (uint32_t index : part.indices) putU32(indices, index);
                const size_t vertexCount = part.positions.size() / 3;
                Json position;
                position["bufferView"] = view(positions, 34962);
                position["componentType"] = 5126;
                position["count"] = vertexCount;
                position["type"] = "VEC3";
                position["min"] = {lo[0], lo[1], lo[2]};
                position["max"] = {hi[0], hi[1], hi[2]};
                accessors.push_back(position);
                Json normal;
                normal["bufferView"] = view(normals, 34962);
                normal["componentType"] = 5126;
                normal["count"] = vertexCount;
                normal["type"] = "VEC3";
                accessors.push_back(normal);
                Json index;
                index["bufferView"] = view(indices, 34963);
                index["componentType"] = 5125;
                index["count"] = part.indices.size();
                index["type"] = "SCALAR";
                accessors.push_back(index);
                Json primitive;
                primitive["attributes"] = {{"POSITION", accessors.size() - 3}, {"NORMAL", accessors.size() - 2}};
                primitive["indices"] = accessors.size() - 1;
                primitive["material"] = i;
                primitives.push_back(primitive);
            }
            while (bin.size() % 4 != 0) bin += '\0';
            Json gltf;
            gltf["asset"] = {{"version", "2.0"}, {"generator", "Hiili (Continuum sculpture export)"}};
            gltf["scene"] = 0;
            gltf["scenes"] = Json::array({{{"nodes", {0}}}});
            gltf["nodes"] = Json::array({{{"mesh", 0}, {"name", name}}});
            gltf["meshes"] = Json::array({{{"name", name}, {"primitives", primitives}}});
            gltf["materials"] = gltfMaterials;
            gltf["buffers"] = Json::array({{{"byteLength", bin.size()}}});
            gltf["bufferViews"] = views;
            gltf["accessors"] = accessors;
            std::string json = gltf.dump();
            while (json.size() % 4 != 0) json += ' ';
            std::string glb;
            putU32(glb, 0x46546C67u);  // "glTF"
            putU32(glb, 2);
            putU32(glb, static_cast<uint32_t>(12 + 8 + json.size() + 8 + bin.size()));
            putU32(glb, static_cast<uint32_t>(json.size()));
            putU32(glb, 0x4E4F534Au);  // "JSON"
            glb += json;
            putU32(glb, static_cast<uint32_t>(bin.size()));
            putU32(glb, 0x004E4942u);  // "BIN"
            glb += bin;
            return glb;
        }
        std::string sculptureGlb(const Sculpt::Block& block, const std::string& name) {
            const int dims[3] = {Sculpt::Side, Sculpt::Side, Sculpt::Side};
            return gridGlb(dims, [&](int x, int y, int z) { return block.cells[static_cast<size_t>(Sculpt::index(x, y, z))]; }, sculptureMaterials(block), name);
        }
        std::string modelGlb(const Model& model, const std::string& name) {
            std::array<uint32_t, 256> counts{};
            for (uint8_t c : model.cells) {
                if (c != 0) counts[c]++;
            }
            std::vector<SculptureMaterial> materials;
            for (int c = 1; c < 256; c++) {
                if (counts[static_cast<size_t>(c)] > 0) materials.push_back({static_cast<uint8_t>(c), counts[static_cast<size_t>(c)]});
            }
            const int dims[3] = {model.w, model.h, model.d};
            return gridGlb(dims, [&](int x, int y, int z) { return model.cells[model.index(x, y, z)]; }, materials, name);
        }

        // ---- The voxels (MagicaVoxel's .vox, version 150) ----
        std::string sculptureVox(const Sculpt::Block& block) {
            const std::vector<SculptureMaterial> materials = sculptureMaterials(block);
            if (materials.empty()) return std::string();
            std::array<uint8_t, 256> paletteOf{};
            for (size_t i = 0; i < materials.size() && i < 255; i++) paletteOf[materials[i].cell] = static_cast<uint8_t>(i + 1);
            constexpr int S = Sculpt::Side;
            std::string xyzi;
            uint32_t count = 0;
            for (int i = 0; i < Sculpt::Cells; i++) {
                const uint8_t cell = block.cells[static_cast<size_t>(i)];
                if (cell == 0) continue;
                int x, y, z;
                Sculpt::coords(i, x, y, z);
                // Z is up in .vox, and its Y runs the other way to ours (the usual (x, y, z) -> (x, z, -y)).
                xyzi += static_cast<char>(x);
                xyzi += static_cast<char>(S - 1 - z);
                xyzi += static_cast<char>(y);
                xyzi += static_cast<char>(paletteOf[cell]);
                count++;
            }
            std::string chunks;
            auto chunk = [&](const char* id, const std::string& content) {
                chunks.append(id, 4);
                putU32(chunks, static_cast<uint32_t>(content.size()));
                putU32(chunks, 0);
                chunks += content;
            };
            std::string size;
            putU32(size, S);
            putU32(size, S);
            putU32(size, S);
            chunk("SIZE", size);
            std::string voxels;
            putU32(voxels, count);
            voxels += xyzi;
            chunk("XYZI", voxels);
            std::string rgba;
            for (int i = 0; i < 256; i++) {
                // Entry i is palette index i + 1; the unused ones a plain grey.
                uint8_t c[4] = {200, 200, 200, 255};
                if (static_cast<size_t>(i) < materials.size()) {
                    const glm::vec3 color = Sculpt::cellColor(materials[static_cast<size_t>(i)].cell);
                    c[0] = static_cast<uint8_t>(srgbByte(color.r));
                    c[1] = static_cast<uint8_t>(srgbByte(color.g));
                    c[2] = static_cast<uint8_t>(srgbByte(color.b));
                }
                rgba.append(reinterpret_cast<const char*>(c), 4);
            }
            chunk("RGBA", rgba);
            std::string vox = "VOX ";
            putU32(vox, 150);
            vox += "MAIN";
            putU32(vox, 0);
            putU32(vox, static_cast<uint32_t>(chunks.size()));
            vox += chunks;
            return vox;
        }

        bool readVox(const std::string& bytes, std::vector<uint8_t>& cells, std::vector<uint32_t>& rgba, std::string& error) {
            cells.assign(Sculpt::Cells, 0);
            rgba.clear();
            constexpr int S = Sculpt::Side;
            if (bytes.size() < 20 || bytes.compare(0, 4, "VOX ") != 0 || bytes.compare(8, 4, "MAIN") != 0) {
                error = "not a .vox file";
                return false;
            }
            size_t at = 20;
            bool sized = false;
            while (at + 12 <= bytes.size()) {
                const std::string id = bytes.substr(at, 4);
                const uint32_t content = getU32(bytes, at + 4);
                const size_t body = at + 12;
                if (body + content > bytes.size()) {
                    error = "chunk " + id + " runs past the end";
                    return false;
                }
                if (id == "SIZE") {
                    if (content < 12 || getU32(bytes, body) != S || getU32(bytes, body + 4) != S || getU32(bytes, body + 8) != S) {
                        error = "not 32 x 32 x 32";
                        return false;
                    }
                    sized = true;
                } else if (id == "XYZI") {
                    const uint32_t count = content >= 4 ? getU32(bytes, body) : 0;
                    if (!sized || content < 4 || 4 + static_cast<size_t>(count) * 4 > content) {
                        error = "bad XYZI chunk";
                        return false;
                    }
                    for (uint32_t i = 0; i < count; i++) {
                        const size_t p = body + 4 + static_cast<size_t>(i) * 4;
                        const int x = static_cast<unsigned char>(bytes[p]), vy = static_cast<unsigned char>(bytes[p + 1]), vz = static_cast<unsigned char>(bytes[p + 2]);
                        const int y = vz, z = S - 1 - vy;
                        if (!Sculpt::inside(x, y, z)) {
                            error = "a voxel outside the block";
                            return false;
                        }
                        cells[static_cast<size_t>(Sculpt::index(x, y, z))] = static_cast<uint8_t>(bytes[p + 3]);
                    }
                } else if (id == "RGBA") {
                    for (uint32_t i = 0; i + 4 <= content && i < 1024; i += 4) rgba.push_back(getU32(bytes, body + i));
                }
                at = body + content;
            }
            if (!sized) {
                error = "no SIZE chunk";
                return false;
            }
            return true;
        }

        // ---- What a thing says of it ----
        bool sculptureBox(const Sculpt::Block& block, int lo[3], int hi[3]) {
            bool any = false;
            for (int i = 0; i < Sculpt::Cells; i++) {
                if (block.cells[static_cast<size_t>(i)] == 0) continue;
                int c[3];
                Sculpt::coords(i, c[0], c[1], c[2]);
                for (int a = 0; a < 3; a++) {
                    lo[a] = any ? std::min(lo[a], c[a]) : c[a];
                    hi[a] = any ? std::max(hi[a], c[a]) : c[a];
                }
                any = true;
            }
            return any;
        }
        int sculptureSizeCm(const Sculpt::Block& block) {
            int lo[3], hi[3];
            if (!sculptureBox(block, lo, hi)) return 0;
            int largest = 0;
            for (int a = 0; a < 3; a++) largest = std::max(largest, centimetres(hi[a] - lo[a] + 1));
            return largest;
        }
        std::string sculptureName(const Sculpt::Carried& sculpture) {
            const std::string cleaned = Sculpt::cleanName(sculpture.name);
            return cleaned.empty() ? std::string("Sculpture") : cleaned;
        }
        const char* sculptureLike(const Sculpt::Carried& sculpture) {
            const Sculpt::State& state = sculpture.state;
            return state.has(Sculpt::SitOnE) ? "seat" : (state.glows() || state.has(Sculpt::LightOnE)) ? "light" : sculptureSizeCm(sculpture.block) <= 35 ? "item" : "structure";
        }
        std::vector<std::string> sculptureVerbs(const Sculpt::Carried& sculpture) {
            std::vector<std::string> verbs;
            if (sculpture.state.has(Sculpt::SitOnE)) verbs.push_back("sit");
            if (sculpture.state.has(Sculpt::SwingOnE)) verbs.push_back("open");
            if (sculpture.state.usesE()) verbs.push_back("use");
            return verbs;
        }
        std::string sculptureDescription(const Sculpt::Carried& sculpture) {
            const std::vector<SculptureMaterial> materials = sculptureMaterials(sculpture.block);
            int lo[3], hi[3];
            if (materials.empty() || !sculptureBox(sculpture.block, lo, hi)) return "An empty sculpture.";
            const int tall = centimetres(hi[1] - lo[1] + 1), wide = centimetres(hi[0] - lo[0] + 1), deep = centimetres(hi[2] - lo[2] + 1);
            std::vector<std::string> names;
            for (size_t i = 0; i < materials.size() && i < 4; i++) names.push_back(Sculpt::cellName(materials[i].cell));
            if (materials.size() > 4) names.push_back(std::to_string(materials.size() - 4) + (materials.size() == 5 ? " more material" : " more materials"));
            std::string made;
            for (size_t i = 0; i < names.size(); i++) made += (i == 0 ? "" : (i + 1 == names.size() ? " and " : ", ")) + names[i];
            std::string description = sculptureName(sculpture) + (sculpture.blueprint ? ", the blueprint of a sculpture" : ", a sculpture") + " carved by a player in Hiili out of " + made
                + ", " + std::to_string(tall) + " cm tall, " + std::to_string(wide) + " cm wide and " + std::to_string(deep) + " cm deep.";
            const Sculpt::State& state = sculpture.state;
            std::vector<std::string> does;
            for (uint8_t behavior : state.behaviors) {
                if (const char* words = behaviorWords(behavior)) does.push_back(words);
            }
            if (state.lit && !state.has(Sculpt::AlwaysLit)) does.push_back("is lit up");
            if (state.spinning && !state.has(Sculpt::AlwaysSpin)) does.push_back("is spinning");
            for (size_t i = 0; i < does.size(); i++) description += (i == 0 ? " It " : (i + 1 == does.size() ? " and " : ", ")) + does[i];
            if (!does.empty()) description += ".";
            return description + " Its exact shape is in its glTF model and MagicaVoxel voxels.";
        }
    }
}
