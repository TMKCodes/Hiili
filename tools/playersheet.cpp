// hiili_playersheet: draws the player's body (Primitives::playerPart, the armour and the jewellery) with no window, no GPU
// and no game, into a PNG to look at: a software rasterizer with the game's joints (Application::updateRigs), its back face
// culling and its atlas. Also checks the meshes: triangle counts, normals that point out, and how the parts fit.
//
//   hiili_playersheet OUT.png [faces|bodies|armour|poses|hands|fists|items|strikes|riding|rolls|elbows|boats|ships]     run from the build directory (textures/player_base.png)
//   hiili_playersheet OUT.png items [NAME|far] [X Y Z ZOOM]     what a hand holds (textures/items.png): only those named so, bigger, or
//                                                               all as a body far off holds them; looking at X Y Z, ZOOM times nearer
#include "Renderer/primitives.hpp"
#include "Game/building.hpp"
#include "Scene/transform.hpp"
#include "Terrain/terrain.hpp"
#include "Client/ankle.hpp"
#include "Client/strikes.hpp"
#include "Client/tumble.hpp"

#include <glm/gtc/matrix_transform.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace {
    using namespace Tomulo;
    using Look = Appearance::Look;
    struct Mesh {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
    };
    struct Atlas {
        int width = 0, height = 0;
        std::vector<glm::vec3> linear;
        // A texture that repeats (the wood's) rather than an atlas.
        bool wrap = false;
        glm::vec3 sample(glm::vec2 uv) const {
            if (wrap) uv = glm::fract(uv);
            // Bilinear, like the game's sampler (mip 0).
            const float x = std::clamp(uv.x, 0.0f, 1.0f) * static_cast<float>(width) - 0.5f, y = std::clamp(uv.y, 0.0f, 1.0f) * static_cast<float>(height) - 0.5f;
            const int x0 = std::clamp(static_cast<int>(std::floor(x)), 0, width - 1), y0 = std::clamp(static_cast<int>(std::floor(y)), 0, height - 1);
            const int x1 = std::min(x0 + 1, width - 1), y1 = std::min(y0 + 1, height - 1);
            const float fx = std::clamp(x - static_cast<float>(x0), 0.0f, 1.0f), fy = std::clamp(y - static_cast<float>(y0), 0.0f, 1.0f);
            const auto at = [&](int px, int py) -> const glm::vec3& { return linear[static_cast<size_t>(py * width + px)]; };
            return glm::mix(glm::mix(at(x0, y0), at(x1, y0), fx), glm::mix(at(x0, y1), at(x1, y1), fx), fy);
        }
    };
    struct Image {
        int width, height;
        std::vector<glm::vec3> colour;
        std::vector<float> depth;
        Image(int w, int h, glm::vec3 background) : width(w), height(h), colour(static_cast<size_t>(w) * h, background), depth(static_cast<size_t>(w) * h, std::numeric_limits<float>::max()) {}
    };
    struct Camera {
        glm::mat4 viewProj;
        glm::vec3 eye;
        // Where on the image this view goes.
        int x, y, width, height;
    };
    Camera lookAt(glm::vec3 eye, glm::vec3 target, float fovDegrees, int x, int y, int width, int height) {
        const glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::mat4 proj = glm::perspective(glm::radians(fovDegrees), static_cast<float>(width) / static_cast<float>(height), 0.05f, 50.0f);
        return {proj * view, eye, x, y, width, height};
    }
    float edge(glm::vec2 a, glm::vec2 b, glm::vec2 p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x); }
    void draw(Image& image, const Camera& camera, const Atlas& atlas, const Mesh& mesh, const glm::mat4& model) {
        const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));
        const glm::vec3 sun = glm::normalize(glm::vec3(0.45f, 0.8f, 0.4f));
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            glm::vec4 clip[3];
            glm::vec2 screen[3];
            float inverse[3];
            bool behind = false;
            const Vertex* corners[3];
            for (int c = 0; c < 3; c++) {
                corners[c] = &mesh.vertices[mesh.indices[i + static_cast<size_t>(c)]];
                clip[c] = camera.viewProj * model * glm::vec4(corners[c]->pos, 1.0f);
                if (clip[c].w <= 0.01f) {
                    behind = true;
                    break;
                }
                inverse[c] = 1.0f / clip[c].w;
                screen[c] = glm::vec2(static_cast<float>(camera.x) + (clip[c].x * inverse[c] * 0.5f + 0.5f) * static_cast<float>(camera.width),
                                      static_cast<float>(camera.y) + (0.5f - clip[c].y * inverse[c] * 0.5f) * static_cast<float>(camera.height));
            }
            if (behind) {
                continue;
            }
            // Counter clockwise seen from outside, with y down on the screen: the area is negative. The game culls the rest too.
            const float area = edge(screen[0], screen[1], screen[2]);
            if (area >= 0.0f) {
                continue;
            }
            const int minX = std::max(camera.x, static_cast<int>(std::floor(std::min({screen[0].x, screen[1].x, screen[2].x}))));
            const int maxX = std::min(camera.x + camera.width - 1, static_cast<int>(std::ceil(std::max({screen[0].x, screen[1].x, screen[2].x}))));
            const int minY = std::max(camera.y, static_cast<int>(std::floor(std::min({screen[0].y, screen[1].y, screen[2].y}))));
            const int maxY = std::min(camera.y + camera.height - 1, static_cast<int>(std::ceil(std::max({screen[0].y, screen[1].y, screen[2].y}))));
            for (int py = minY; py <= maxY; py++) {
                for (int px = minX; px <= maxX; px++) {
                    const glm::vec2 p(static_cast<float>(px) + 0.5f, static_cast<float>(py) + 0.5f);
                    const float w0 = edge(screen[1], screen[2], p) / area, w1 = edge(screen[2], screen[0], p) / area, w2 = edge(screen[0], screen[1], p) / area;
                    if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) {
                        continue;
                    }
                    const float depth = w0 * clip[0].z * inverse[0] + w1 * clip[1].z * inverse[1] + w2 * clip[2].z * inverse[2];
                    const size_t index = static_cast<size_t>(py) * image.width + px;
                    if (depth >= image.depth[index]) {
                        continue;
                    }
                    const float perspective = 1.0f / (w0 * inverse[0] + w1 * inverse[1] + w2 * inverse[2]);
                    const float a = w0 * inverse[0] * perspective, b = w1 * inverse[1] * perspective, c = w2 * inverse[2] * perspective;
                    const glm::vec3 tint = corners[0]->color * a + corners[1]->color * b + corners[2]->color * c;
                    const glm::vec2 uv = corners[0]->texCoord * a + corners[1]->texCoord * b + corners[2]->texCoord * c;
                    const glm::vec3 normal = glm::normalize(normalMatrix * (corners[0]->normal * a + corners[1]->normal * b + corners[2]->normal * c));
                    const float direct = std::max(glm::dot(normal, sun), 0.0f);
                    const float sky = 0.5f + 0.5f * normal.y;
                    const glm::vec3 light = glm::vec3(1.0f, 0.96f, 0.9f) * direct * 1.15f + glm::mix(glm::vec3(0.16f, 0.15f, 0.13f), glm::vec3(0.42f, 0.47f, 0.55f), sky);
                    image.colour[index] = tint * atlas.sample(uv) * light;
                    image.depth[index] = depth;
                }
            }
        }
    }
    // Stored (not compressed) deflate: this is for looking at once.
    void writePng(const std::string& path, const Image& image, int down) {
        const int width = image.width / down, height = image.height / down;
        std::vector<uint8_t> raw;
        raw.reserve(static_cast<size_t>(height) * (static_cast<size_t>(width) * 3 + 1));
        const auto encode = [](float v) { return static_cast<uint8_t>(std::clamp(std::pow(std::clamp(v, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f + 0.5f, 0.0f, 255.0f)); };
        for (int y = 0; y < height; y++) {
            raw.push_back(0);
            for (int x = 0; x < width; x++) {
                glm::vec3 sum(0.0f);
                for (int sy = 0; sy < down; sy++) {
                    for (int sx = 0; sx < down; sx++) {
                        sum += image.colour[static_cast<size_t>((y * down + sy)) * image.width + x * down + sx];
                    }
                }
                sum /= static_cast<float>(down * down);
                raw.push_back(encode(sum.x));
                raw.push_back(encode(sum.y));
                raw.push_back(encode(sum.z));
            }
        }
        std::vector<uint32_t> table(256);
        for (uint32_t n = 0; n < 256; n++) {
            uint32_t c = n;
            for (int k = 0; k < 8; k++) {
                c = (c & 1) != 0 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            }
            table[n] = c;
        }
        FILE* file = std::fopen(path.c_str(), "wb");
        if (file == nullptr) {
            std::fprintf(stderr, "cannot write %s\n", path.c_str());
            std::exit(1);
        }
        const auto chunk = [&](const char* kind, const std::vector<uint8_t>& data) {
            const uint32_t size = static_cast<uint32_t>(data.size());
            const uint8_t sizeBytes[4] = {static_cast<uint8_t>(size >> 24), static_cast<uint8_t>(size >> 16), static_cast<uint8_t>(size >> 8), static_cast<uint8_t>(size)};
            std::fwrite(sizeBytes, 1, 4, file);
            std::fwrite(kind, 1, 4, file);
            std::fwrite(data.data(), 1, data.size(), file);
            uint32_t crc = 0xffffffffu;
            for (int i = 0; i < 4; i++) {
                crc = table[(crc ^ static_cast<uint8_t>(kind[i])) & 0xff] ^ (crc >> 8);
            }
            for (uint8_t byte : data) {
                crc = table[(crc ^ byte) & 0xff] ^ (crc >> 8);
            }
            crc ^= 0xffffffffu;
            const uint8_t crcBytes[4] = {static_cast<uint8_t>(crc >> 24), static_cast<uint8_t>(crc >> 16), static_cast<uint8_t>(crc >> 8), static_cast<uint8_t>(crc)};
            std::fwrite(crcBytes, 1, 4, file);
        };
        const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
        std::fwrite(signature, 1, 8, file);
        const uint32_t w = static_cast<uint32_t>(width), h = static_cast<uint32_t>(height);
        chunk("IHDR", {static_cast<uint8_t>(w >> 24), static_cast<uint8_t>(w >> 16), static_cast<uint8_t>(w >> 8), static_cast<uint8_t>(w),
                       static_cast<uint8_t>(h >> 24), static_cast<uint8_t>(h >> 16), static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h), 8, 2, 0, 0, 0});
        std::vector<uint8_t> packed = {0x78, 0x01};
        uint32_t s1 = 1, s2 = 0;
        for (uint8_t byte : raw) {
            s1 = (s1 + byte) % 65521;
            s2 = (s2 + s1) % 65521;
        }
        for (size_t at = 0; at < raw.size();) {
            const size_t length = std::min<size_t>(raw.size() - at, 65535);
            packed.push_back(at + length == raw.size() ? 1 : 0);
            packed.push_back(static_cast<uint8_t>(length));
            packed.push_back(static_cast<uint8_t>(length >> 8));
            packed.push_back(static_cast<uint8_t>(~length));
            packed.push_back(static_cast<uint8_t>((~length) >> 8));
            packed.insert(packed.end(), raw.begin() + static_cast<std::ptrdiff_t>(at), raw.begin() + static_cast<std::ptrdiff_t>(at + length));
            at += length;
        }
        const uint32_t adler = (s2 << 16) | s1;
        packed.push_back(static_cast<uint8_t>(adler >> 24));
        packed.push_back(static_cast<uint8_t>(adler >> 16));
        packed.push_back(static_cast<uint8_t>(adler >> 8));
        packed.push_back(static_cast<uint8_t>(adler));
        chunk("IDAT", packed);
        chunk("IEND", {});
        std::fclose(file);
    }
    // A pose, as Application::updateRigs turns the parts.
    struct Pose {
        float armL = 0.0f, armR = 0.0f, legL = 0.0f, legR = 0.0f, lean = 0.0f;
        float elbowL = 8.0f, elbowR = 8.0f, kneeL = 4.0f, kneeR = 4.0f;
        // How much of the feet's rise the hips come down by (Application::updateRigs: 1 standing, 0.42 in a stride, 0 seated).
        float settle = 1.0f;
        // Arms in toward the middle (degrees), the thighs out (riding), the hips' distance from the middle.
        float acrossL = 0.0f, acrossR = 0.0f, splay = 0.0f, hip = 0.115f;
        // What is held: a weapon's type (-1 nothing) turned to tool, and a shield (0 none, 1 carried, 2 raised).
        int weapon = -1;
        float tool = 0.0f;
        int shield = 0;
        // Head over heels (Client/tumble.hpp): the feet go on with the shins, and the head's nod from the body's line.
        bool tumbling = false;
        float head = 0.0f;
    };
    struct Figure {
        Look look;
        // The metals one up (0: none): helmet, chestplate, leggings, boots.
        int armour[4] = {0, 0, 0, 0};
        // The jewellery worn: -1 none, else its metal (0 silver, 1 gold). The stone is gem 0.
        int ring = -1, necklace = -1;
        bool far = false;
    };
    const Atlas* itemsAtlas = nullptr;
    glm::vec3 limbTurned(float degrees, const glm::vec3& along) {
        const float angle = glm::radians(degrees);
        return glm::vec3(along.x, along.y * std::cos(angle) - along.z * std::sin(angle), along.y * std::sin(angle) + along.z * std::cos(angle));
    }
    glm::mat4 partMatrix(const glm::mat4& base, const glm::vec3& pivot, float side, float swing, float about = 0.0f) {
        return glm::rotate(glm::rotate(glm::rotate(glm::translate(base, pivot), glm::radians(about), glm::vec3(0.0f, 1.0f, 0.0f)), glm::radians(side), glm::vec3(1.0f, 0.0f, 0.0f)), glm::radians(swing), glm::vec3(0.0f, 0.0f, 1.0f));
    }
    void drawFigure(Image& image, const Camera& camera, const Atlas& atlas, const Figure& figure, Pose pose, glm::vec3 at, float yaw) {
        Mesh parts[9];
        for (int part = 0; part < 9; part++) {
            Primitives::playerPart(static_cast<Primitives::PlayerPart>(part), figure.look, parts[part].vertices, parts[part].indices, figure.far);
        }
        Mesh plates[8];
        Primitives::armourOnPart(0, figure.armour[0] - 1, -1, plates[0].vertices, plates[0].indices);
        Primitives::armourOnPart(1, figure.armour[1] - 1, figure.armour[2] - 1, plates[1].vertices, plates[1].indices);
        Primitives::armourOnPart(figure.far ? Primitives::ArmourWholeArm : 2, figure.armour[1] - 1, -1, plates[2].vertices, plates[2].indices);
        Primitives::armourOnPart(figure.far ? Primitives::ArmourWholeLeg : 3, figure.armour[2] - 1, figure.far ? figure.armour[3] - 1 : -1, plates[3].vertices, plates[3].indices);
        Primitives::armourOnPart(4, figure.armour[1] - 1, -1, plates[4].vertices, plates[4].indices);
        Primitives::armourOnPart(5, figure.armour[2] - 1, figure.armour[3] - 1, plates[5].vertices, plates[5].indices);
        // (A near leg: the shin to the ankle, and the foot.)
        Primitives::armourOnPart(Primitives::ArmourOnAnkleShin, figure.armour[2] - 1, figure.armour[3] - 1, plates[6].vertices, plates[6].indices);
        Primitives::armourOnPart(Primitives::ArmourOnFoot, -1, figure.armour[3] - 1, plates[7].vertices, plates[7].indices);
        Mesh ring, necklace;
        if (figure.ring >= 0) {
            Primitives::jewellery(figure.ring, 0, 0, true, ring.vertices, ring.indices);
        }
        if (figure.necklace >= 0) {
            Primitives::jewellery(figure.necklace, 1, 0, true, necklace.vertices, necklace.indices);
        }
        const float reachL = Primitives::ThighLength * std::cos(glm::radians(pose.legL)) + Primitives::ShinLength * std::cos(glm::radians(pose.legL - pose.kneeL));
        const float reachR = Primitives::ThighLength * std::cos(glm::radians(pose.legR)) + Primitives::ShinLength * std::cos(glm::radians(pose.legR - pose.kneeR));
        const float drop = (Primitives::ThighLength + Primitives::ShinLength - std::max(reachL, reachR)) * pose.settle;
        const glm::mat4 base = glm::translate(glm::rotate(glm::translate(glm::mat4(1.0f), at), glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f)), glm::vec3(0.0f, -drop, 0.0f));
        if (figure.far) {
            // As updateRigs: straight from the joint to where the bones would end.
            const auto chord = [](float upper, float bend, float a, float b) {
                const float from = glm::radians(upper), to = glm::radians(upper + bend);
                return glm::degrees(std::atan2(a * std::sin(from) + b * std::sin(to), a * std::cos(from) + b * std::cos(to)));
            };
            pose.armL = chord(pose.armL, pose.elbowL, Primitives::UpperArmLength, Primitives::ForearmLength);
            pose.armR = chord(pose.armR, pose.elbowR, Primitives::UpperArmLength, Primitives::ForearmLength);
            pose.legL = chord(pose.legL, -pose.kneeL, Primitives::ThighLength, Primitives::ShinLength);
            pose.legR = chord(pose.legR, -pose.kneeR, Primitives::ThighLength, Primitives::ShinLength);
        }
        const glm::vec3 hips(0.0f, 0.76f, 0.0f);
        const float cosLean = std::cos(glm::radians(pose.lean)), sinLean = std::sin(glm::radians(pose.lean));
        const auto put = [&](int kind, int plateKind, glm::vec3 pivot, float swing, float side, const Mesh* jewel, float about = 0.0f) {
            const glm::mat4 model = partMatrix(base, pivot, side, swing, about);
            draw(image, camera, atlas, parts[kind], model);
            draw(image, camera, atlas, plates[plateKind], model);
            if (jewel != nullptr && !jewel->vertices.empty()) {
                draw(image, camera, atlas, *jewel, model);
            }
        };
        const auto upperPivot = [&](glm::vec3 pivot) {
            const glm::vec3 relative = pivot - hips;
            return hips + glm::vec3(relative.x * cosLean - relative.y * sinLean, relative.x * sinLean + relative.y * cosLean, relative.z);
        };
        // A limb: the upper bone from its joint, then the lower one from its end. Gives where the lower one ends, and its angle.
        struct End {
            glm::vec3 hand;
            float swing;
        };
        const auto limb = [&](int upperKind, int lowerKind, int lowerPlate, glm::vec3 pivot, float swing, float bend, float length, float lowerLength, float side, float lowerSide, const Mesh* jewel, float lowerAbout = 0.0f) {
            put(upperKind, upperKind, pivot, swing, side, nullptr);
            End end{pivot, swing};
            const float above = glm::radians(swing);
            const glm::vec3 joint = pivot + limbTurned(side, length * glm::vec3(std::sin(above), -std::cos(above), 0.0f));
            if (!figure.far) {
                put(lowerKind, lowerPlate, joint, swing + bend, lowerSide, jewel, lowerAbout);
            }
            const float below = glm::radians(swing + bend);
            end.hand = joint + Strikes::turnedAboutUp(lowerAbout, limbTurned(lowerSide, lowerLength * glm::vec3(std::sin(below), -std::cos(below), 0.0f)));
            end.swing = swing + bend;
            return end;
        };
        put(0, 0, upperPivot(glm::vec3(0.0f, 1.40f, 0.0f)), pose.lean + pose.head, 0.0f, nullptr);
        put(1, 1, hips, pose.lean, 0.0f, &necklace);
        const float shoulder = Primitives::playerShoulder(figure.look);
        const End left = limb(2, pose.shield == 2 ? 6 : 4, 4, upperPivot(glm::vec3(0.0f, 1.30f, -shoulder)), pose.armL + pose.lean, pose.elbowL, Primitives::UpperArmLength, Primitives::ForearmLength,
                              figure.far ? -pose.acrossL : -Strikes::elbowSide(pose.acrossL, pose.armL + pose.lean), figure.far ? -pose.acrossL : Strikes::forearmSide(-pose.acrossL, pose.armL + pose.lean + pose.elbowL),
                              pose.shield != 0 ? nullptr : &ring, figure.far ? 0.0f : Strikes::forearmTurn(-pose.acrossL, pose.armL + pose.lean + pose.elbowL));
        const End right = limb(2, pose.weapon >= 0 ? 6 : 4, 4, upperPivot(glm::vec3(0.0f, 1.30f, shoulder)), pose.armR + pose.lean, pose.elbowR, Primitives::UpperArmLength, Primitives::ForearmLength,
                               figure.far ? pose.acrossR : Strikes::elbowSide(pose.acrossR, pose.armR + pose.lean), figure.far ? pose.acrossR : Strikes::forearmSide(pose.acrossR, pose.armR + pose.lean + pose.elbowR),
                               nullptr, figure.far ? 0.0f : Strikes::forearmTurn(pose.acrossR, pose.armR + pose.lean + pose.elbowR));
        // A leg, as Application::updateRigs: the thigh, the shin to the ankle and the foot turning there.
        const float lowest = std::max(reachL, reachR);
        const auto leg = [&](glm::vec3 pivot, float swing, float knee, float side, float lowerSide, float reach) {
            const End end = limb(3, 7, 6, pivot, swing, -knee, Primitives::ThighLength, Primitives::ShinLength, side, lowerSide, nullptr);
            (void)end;
            if (figure.far) {
                return;
            }
            const float above = glm::radians(swing);
            const glm::vec3 kneeAt = pivot + limbTurned(side, Primitives::ThighLength * glm::vec3(std::sin(above), -std::cos(above), 0.0f));
            const float shin = swing - knee;
            const float phi = glm::radians(shin);
            const glm::vec3 ankle(-Primitives::AnkleBack, -Primitives::ShinToAnkle, 0.0f);
            const glm::vec3 at = kneeAt + limbTurned(lowerSide, glm::vec3(ankle.x * std::cos(phi) - ankle.y * std::sin(phi), ankle.x * std::sin(phi) + ankle.y * std::cos(phi), 0.0f));
            put(8, 7, at, pose.tumbling ? shin : Ankle::pitch(swing, lowest - reach), lowerSide, nullptr);
        };
        leg(glm::vec3(0.0f, 0.76f, -pose.hip), pose.legL, pose.kneeL, pose.splay, -pose.splay * 0.22f, reachL);
        leg(glm::vec3(0.0f, 0.76f, pose.hip), pose.legR, pose.kneeR, -pose.splay, pose.splay * 0.22f, reachR);
        // What is held, as Application::updateRigs places it.
        if (pose.weapon >= 0 && itemsAtlas != nullptr) {
            Mesh weapon;
            Primitives::weapon(pose.weapon, 1, weapon.vertices, weapon.indices);
            const glm::vec3 scale = Strikes::weaponScale(pose.weapon);
            const glm::vec3 grip(0.0f, Strikes::weaponGrip(pose.weapon), 0.0f);
            const glm::mat4 turned = glm::rotate(glm::mat4(1.0f), glm::radians(pose.tool), glm::vec3(0.0f, 0.0f, 1.0f));
            const glm::vec3 place = right.hand + glm::vec3(turned * glm::vec4(-grip * scale, 0.0f));
            draw(image, camera, *itemsAtlas, weapon, glm::scale(partMatrix(base, place, 0.0f, pose.tool), glm::vec3(scale)));
        }
        if (pose.shield != 0 && itemsAtlas != nullptr) {
            Mesh shield;
            Primitives::shield(1, false, shield.vertices, shield.indices);
            if (pose.shield == 2) {
                draw(image, camera, *itemsAtlas, shield, glm::translate(base, left.hand + glm::vec3(0.065f, 0.0f, 0.0f)));
            } else {
                const float forearm = glm::radians(left.swing);
                const glm::vec3 middle = left.hand - 0.5f * Primitives::ForearmLength * glm::vec3(std::sin(forearm), -std::cos(forearm), 0.0f);
                glm::mat4 model = glm::rotate(glm::translate(base, middle + glm::vec3(0.0f, 0.0f, -0.075f)), glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                model = glm::rotate(model, glm::radians(-left.swing * 0.5f), glm::vec3(1.0f, 0.0f, 0.0f));
                draw(image, camera, *itemsAtlas, shield, model);
            }
        }
    }
    Look makeLook(int body, int skin, int hairStyle, int hair, int shirt, int trousers) {
        Look look;
        look.body = static_cast<uint8_t>(body);
        look.skin = static_cast<uint8_t>(skin);
        look.hairStyle = static_cast<uint8_t>(hairStyle);
        look.hair = static_cast<uint8_t>(hair);
        look.shirt = static_cast<uint8_t>(shirt);
        look.trousers = static_cast<uint8_t>(trousers);
        return look;
    }
    int failures = 0;
    void checkMesh(const char* name, const Mesh& mesh) {
        // Which way the triangles wind against their normals, and whether the normals are unit length.
        int inside = 0, bad = 0, triangles = 0;
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const Vertex& a = mesh.vertices[mesh.indices[i]];
            const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
            const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
            const glm::vec3 face = glm::cross(b.pos - a.pos, c.pos - a.pos);
            if (glm::length(face) < 1.0e-9f) {
                continue;
            }
            triangles++;
            if (glm::dot(face, a.normal + b.normal + c.normal) <= 0.0f) {
                inside++;
            }
        }
        for (const Vertex& vertex : mesh.vertices) {
            if (std::fabs(glm::length(vertex.normal) - 1.0f) > 0.01f || !(vertex.pos == vertex.pos)) {
                bad++;
            }
        }
        std::printf("  %-26s %6d vertices %6d triangles", name, static_cast<int>(mesh.vertices.size()), triangles);
        if (inside != 0 || bad != 0) {
            std::printf("   %d wound against their normals, %d bad normals", inside, bad);
            // (On a far mesh a triangle or two folds over where the hair's edge drops steeply and turns in. Not a part drawn inside out.)
            if (inside * 100 > triangles || bad != 0) {
                failures++;
            }
        }
        std::printf("\n");
    }
    void checkMeshes() {
        const char* partNames[7] = {"head", "torso", "arm", "leg", "forearm", "shin", "gripping forearm"};
        for (int far = 0; far <= 1; far++) {
            std::printf("%s:\n", far != 0 ? "far" : "near");
            int largest = 0;
            for (int body = 0; body < Appearance::Bodies; body++) {
                for (int style = 0; style < Appearance::HairStyles; style++) {
                    Look look = makeLook(body, 1, style, 1, 0, 0);
                    int total = 0;
                    for (int part = 0; part < (far != 0 ? 4 : 7); part++) {
                        Mesh mesh;
                        Primitives::playerPart(static_cast<Primitives::PlayerPart>(part), look, mesh.vertices, mesh.indices, far != 0);
                        total += part == 6 ? 0 : static_cast<int>(mesh.indices.size()) / 3 * (part >= 2 ? 2 : 1);
                        const std::string name = std::string(partNames[part]) + (body != 0 ? " female" : " male") + " " + Appearance::choiceName(Appearance::Part::HairStyle, style);
                        checkMesh(name.c_str(), mesh);
                    }
                    largest = std::max(largest, total);
                }
            }
            std::printf("  the largest whole body: %d triangles\n", largest);
        }
        std::printf("armour and hands:\n");
        for (int part = 0; part < 6; part++) {
            Mesh mesh;
            Primitives::armourOnPart(part, 1, part == 5 ? 1 : -1, mesh.vertices, mesh.indices);
            checkMesh((std::string("armour on ") + partNames[part]).c_str(), mesh);
        }
        Mesh arm;
        Primitives::firstPersonArm(makeLook(0, 1, 0, 0, 0, 0), arm.vertices, arm.indices);
        checkMesh("first person arm", arm);
        Mesh fist, leftFist;
        Primitives::firstPersonFist(makeLook(0, 1, 0, 0, 0, 0), false, fist.vertices, fist.indices);
        checkMesh("first person fist", fist);
        Primitives::firstPersonFist(makeLook(0, 1, 0, 0, 0, 0), true, leftFist.vertices, leftFist.indices);
        checkMesh("first person left fist", leftFist);
        // The armour must lie outside the body it covers, for both bodies: no vertex of the body beyond its shell on either
        // side, over the stretch each plate covers (in each part's own coordinates).
        for (int body = 0; body < 2; body++) {
            for (int part = 1; part < 6; part++) {
                Mesh skin, plates;
                Primitives::playerPart(static_cast<Primitives::PlayerPart>(part), makeLook(body, 1, 0, 0, 0, 0), skin.vertices, skin.indices);
                Primitives::armourOnPart(part, 1, part == 5 || part == 1 ? 1 : -1, plates.vertices, plates.indices);
                glm::vec3 skinMin(1e9f), skinMax(-1e9f), plateMin(1e9f), plateMax(-1e9f);
                const float lows[6] = {0.0f, -0.2f, -0.08f, -0.3f, -0.15f, -0.2f};
                const float highs[6] = {0.0f, 0.58f, 0.1f, 0.0f, -0.05f, -0.1f};
                const float low = lows[part], high = highs[part];
                for (const Vertex& vertex : skin.vertices) {
                    if (vertex.pos.y > low && vertex.pos.y < high) {
                        skinMin = glm::min(skinMin, vertex.pos);
                        skinMax = glm::max(skinMax, vertex.pos);
                    }
                }
                for (const Vertex& vertex : plates.vertices) {
                    if (vertex.pos.y > low && vertex.pos.y < high) {
                        plateMin = glm::min(plateMin, vertex.pos);
                        plateMax = glm::max(plateMax, vertex.pos);
                    }
                }
                const bool fits = plateMin.x <= skinMin.x && plateMin.z <= skinMin.z && plateMax.x >= skinMax.x && plateMax.z >= skinMax.z;
                std::printf("  %-26s %s: body x %.3f..%.3f z +-%.3f, plates x %.3f..%.3f z +-%.3f\n", partNames[part], body != 0 ? "female" : "male", skinMin.x, skinMax.x, skinMax.z, plateMin.x, plateMax.x, plateMax.z);
                if (!fits) {
                    std::printf("    the body shows through\n");
                    failures++;
                }
            }
        }
        // A joint bent as far as it goes must stay closed: the ends of the two bones are balls of one size about the joint.
        for (int body = 0; body < 2; body++) {
            for (int part : {2, 3}) {
                Mesh upper, lower;
                Primitives::playerPart(static_cast<Primitives::PlayerPart>(part), makeLook(body, 1, 0, 0, 0, 0), upper.vertices, upper.indices);
                Primitives::playerPart(static_cast<Primitives::PlayerPart>(part + 2), makeLook(body, 1, 0, 0, 0, 0), lower.vertices, lower.indices);
                const float length = part == 2 ? Primitives::UpperArmLength : Primitives::ThighLength;
                float upperEnd = 1e9f, lowerEnd = -1e9f;
                for (const Vertex& vertex : upper.vertices) upperEnd = std::min(upperEnd, vertex.pos.y);
                for (const Vertex& vertex : lower.vertices) lowerEnd = std::max(lowerEnd, vertex.pos.y);
                std::printf("  %-26s %s: past the joint by %.3f and %.3f\n", part == 2 ? "elbow" : "knee", body != 0 ? "female" : "male", -upperEnd - length, lowerEnd);
                if (-upperEnd - length < 0.03f || lowerEnd < 0.03f) {
                    std::printf("    the joint opens when it bends\n");
                    failures++;
                }
            }
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: hiili_playersheet OUT.png [faces|bodies|armour|poses|hands|fists|items|strikes|riding|rolls|elbows|boats|ships]\n");
        return 2;
    }
    const std::string what = argc > 2 ? argv[2] : "bodies";
    checkMeshes();
    Atlas atlas;
    {
        int channels = 0;
        stbi_uc* pixels = stbi_load("textures/player_base.png", &atlas.width, &atlas.height, &channels, 3);
        if (pixels == nullptr) {
            std::fprintf(stderr, "run from the build directory: no textures/player_base.png\n");
            return 1;
        }
        atlas.linear.resize(static_cast<size_t>(atlas.width) * atlas.height);
        for (size_t i = 0; i < atlas.linear.size(); i++) {
            atlas.linear[i] = glm::pow(glm::vec3(pixels[i * 3], pixels[i * 3 + 1], pixels[i * 3 + 2]) / 255.0f, glm::vec3(2.2f));
        }
        stbi_image_free(pixels);
    }
    Atlas items;
    {
        int channels = 0;
        stbi_uc* pixels = stbi_load("textures/items.png", &items.width, &items.height, &channels, 3);
        if (pixels != nullptr) {
            items.linear.resize(static_cast<size_t>(items.width) * items.height);
            for (size_t i = 0; i < items.linear.size(); i++) {
                items.linear[i] = glm::pow(glm::vec3(pixels[i * 3], pixels[i * 3 + 1], pixels[i * 3 + 2]) / 255.0f, glm::vec3(2.2f));
            }
            stbi_image_free(pixels);
            itemsAtlas = &items;
        }
    }
    const int SS = 3;
    const glm::vec3 background(0.30f, 0.34f, 0.30f);
    if (what == "ships") {
        // The ships in oak: moored (Primitives::woodForm, the sails furled) on the top row and sailing (boatHullOf with a set of
        // Primitives::shipSail on each mast, braced 25 degrees) on the bottom one; "ships N" (0 or 1) for one, bigger, and
        // "ships N side" for it from abeam, "ships N deck" from over its stern.
        Atlas wood;
        int channels = 0;
        stbi_uc* pixels = stbi_load("textures/wood_oak.png", &wood.width, &wood.height, &channels, 3);
        if (pixels == nullptr) {
            std::fprintf(stderr, "run from the build directory: no textures/wood_oak.png\n");
            return 1;
        }
        wood.linear.resize(static_cast<size_t>(wood.width) * wood.height);
        for (size_t i = 0; i < wood.linear.size(); i++) {
            wood.linear[i] = glm::pow(glm::vec3(pixels[i * 3], pixels[i * 3 + 1], pixels[i * 3 + 2]) / 255.0f, glm::vec3(2.2f));
        }
        stbi_image_free(pixels);
        wood.wrap = true;
        const int only = argc > 3 ? std::clamp(std::atoi(argv[3]), 0, 1) : -1;
        const std::string view = argc > 4 ? argv[4] : "";
        const int pieces[2] = {Terrain::PieceBrigantine, Terrain::PieceGalleon};
        const int cell = (only >= 0 ? 900 : 480) * SS;
        Image image(cell * (only >= 0 ? 1 : 2), cell * 2, glm::vec3(0.18f, 0.32f, 0.42f));
        for (int i = 0; i < 2; i++) {
            if (only >= 0 && i != only) continue;
            const int column = only >= 0 ? 0 : i;
            const Building::Asset* asset = Building::findAsset(std::string(Terrain::woodPieceName(pieces[i])) + "_" + Terrain::woodId(0));
            const glm::vec3 size = asset->size;
            const glm::vec3 center(0.0f, size.y * 0.5f, 0.0f);
            const float deck = Building::boatHullHeight(*asset) - Building::ShipBulwark;
            for (int row = 0; row < 2; row++) {
                glm::vec3 eye(size.x * 0.75f, size.y * 0.75f, size.x * 1.05f);
                glm::vec3 target(0.0f, size.y * 0.38f, 0.0f);
                if (view == "side") {
                    eye = glm::vec3(0.0f, deck + 1.0f, size.x * 1.35f);
                } else if (view == "deck") {
                    eye = glm::vec3(-size.x * 0.62f, deck + 6.0f, size.z * 0.9f);
                    target = glm::vec3(size.x * 0.1f, deck, 0.0f);
                }
                const Camera camera = lookAt(eye, target, 40.0f, column * cell, row * cell, cell, cell);
                Mesh mesh;
                if (row == 0) {
                    Primitives::woodForm(pieces[i], mesh.vertices, mesh.indices);
                } else {
                    Primitives::boatHullOf(pieces[i], mesh.vertices, mesh.indices);
                }
                draw(image, camera, wood, mesh, glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), size));
                if (row == 0) continue;
                Mesh sail;
                Primitives::shipSail(sail.vertices, sail.indices);
                for (const Building::ShipMast& mast : Building::shipMasts(pieces[i])) {
                    const Transform set(glm::vec3(mast.along, deck, 0.0f), glm::vec3(0.0f, 25.0f, 0.0f), glm::vec3(mast.height / Building::ShipSailMast));
                    draw(image, camera, atlas, sail, glm::translate(glm::mat4(1.0f), glm::vec3(set.position)) * set.local());
                }
            }
        }
        writePng(argv[1], image, SS);
        return 0;
    }
    if (what == "boats") {
        // The boats (World::BoatKind) in oak: put down (Primitives::woodForm) on the top row, and rowed (boatHullOf, the oars at
        // mid-stroke and a sloop's sail set) on the bottom one, as Application::updateBoats places them.
        Atlas wood;
        int channels = 0;
        stbi_uc* pixels = stbi_load("textures/wood_oak.png", &wood.width, &wood.height, &channels, 3);
        if (pixels == nullptr) {
            std::fprintf(stderr, "run from the build directory: no textures/wood_oak.png\n");
            return 1;
        }
        wood.linear.resize(static_cast<size_t>(wood.width) * wood.height);
        for (size_t i = 0; i < wood.linear.size(); i++) {
            wood.linear[i] = glm::pow(glm::vec3(pixels[i * 3], pixels[i * 3 + 1], pixels[i * 3 + 2]) / 255.0f, glm::vec3(2.2f));
        }
        stbi_image_free(pixels);
        wood.wrap = true;
        // (A number after "boats", 0 to 3: only that one, bigger.)
        const int only = argc > 3 ? std::clamp(std::atoi(argv[3]), 0, 3) : -1;
        const int pieces[4] = {Terrain::PieceBoat, Terrain::PieceSkiff, Terrain::PieceSloop, Terrain::PieceLongship};
        const int cell = (only >= 0 ? 720 : 360) * SS;
        Image image(cell * (only >= 0 ? 1 : 4), cell * 2, glm::vec3(0.18f, 0.32f, 0.42f));
        for (int i = 0; i < 4; i++) {
            if (only >= 0 && i != only) continue;
            const int column = only >= 0 ? 0 : i;
            const Building::Asset* asset = Building::findAsset(std::string(Terrain::woodPieceName(pieces[i])) + "_" + Terrain::woodId(0));
            const glm::vec3 size = asset->size;
            const glm::vec3 center(0.0f, size.y * 0.5f, 0.0f);
            const float reach = std::max(size.x * 1.45f, size.y * 1.3f) + 1.0f;
            const glm::vec3 target(0.0f, std::min(size.y, 1.2f) * 0.5f, 0.0f);
            for (int row = 0; row < 2; row++) {
                const Camera camera = lookAt(target + glm::vec3(reach * 0.55f, reach * 0.42f, reach * 0.75f), target, 38.0f, column * cell, row * cell, cell, cell);
                Mesh mesh;
                if (row == 0) {
                    Primitives::woodForm(pieces[i], mesh.vertices, mesh.indices);
                } else {
                    Primitives::boatHullOf(pieces[i], mesh.vertices, mesh.indices);
                }
                draw(image, camera, wood, mesh, glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), size));
                if (row == 0) continue;
                // The oars, as updateBoats lays them out (the kind's oarlocks, its oar's length, dipped to the water).
                Mesh oar;
                Primitives::boatOar(oar.vertices, oar.indices);
                const bool longship = pieces[i] == Terrain::PieceLongship, sloop = pieces[i] == Terrain::PieceSloop;
                const float hullTop = Building::boatHullHeight(*asset);
                const float lockY = -size.y * 0.5f + hullTop * 1.05f;
                const float lockOut = sloop ? 0.66f : longship ? 0.82f : size.z * 0.44f;
                const float scale = longship ? 1.35f : sloop ? 1.15f : 1.0f;
                const float dip = std::max(21.0f, glm::degrees(std::asin(std::clamp((hullTop * 1.05f - 0.05f) / (1.45f * scale), 0.0f, 0.95f))) + 2.0f);
                const int oars = longship ? 6 : 2;
                for (int o = 0; o < oars; o++) {
                    const float out = o % 2 == 0 ? 1.0f : -1.0f;
                    const float along = longship ? 1.3f - 1.4f * static_cast<float>(o / 2) : sloop ? -0.9f : 0.0f;
                    const Transform placed(center + glm::vec3(along, lockY, out * lockOut), glm::vec3(dip, o % 2 == 0 ? 10.0f : 170.0f, 0.0f), glm::vec3(scale));
                    draw(image, camera, wood, oar, glm::translate(glm::mat4(1.0f), glm::vec3(placed.position)) * placed.local());
                }
                if (sloop) {
                    Mesh sail;
                    Primitives::boatSail(sail.vertices, sail.indices);
                    const Transform set(glm::vec3(0.55f, 0.0f, 0.0f), glm::vec3(0.0f, 40.0f, 0.0f), glm::vec3(1.0f));
                    draw(image, camera, atlas, sail, glm::translate(glm::mat4(1.0f), glm::vec3(set.position)) * set.local());
                }
            }
        }
        writePng(argv[1], image, SS);
        return 0;
    }
    if (what == "faces") {
        // Every hair style on both bodies, from in front and turned, with their skins and hair.
        const int cell = 260 * SS;
        Image image(cell * 6, cell * 4, background);
        const int skins[6] = {0, 1, 3, 5, 7, 2};
        const int hairs[6] = {1, 4, 0, 6, 8, 9};
        for (int body = 0; body < 2; body++) {
            for (int style = 0; style < 6; style++) {
                Figure figure;
                figure.look = makeLook(body, skins[style], style, hairs[style], style * 2, 0);
                const glm::vec3 head(0.0f, 1.56f, 0.0f);
                const Camera front = lookAt(head + glm::vec3(1.25f, 0.05f, 0.0f), head, 26.0f, style * cell, (body * 2) * cell, cell, cell);
                drawFigure(image, front, atlas, figure, Pose{}, glm::vec3(0.0f), 0.0f);
                const Camera turned = lookAt(head + glm::vec3(-0.7f, 0.15f, 1.05f), head, 26.0f, style * cell, (body * 2 + 1) * cell, cell, cell);
                drawFigure(image, turned, atlas, figure, Pose{}, glm::vec3(0.0f), 0.0f);
            }
        }
        writePng(argv[1], image, SS);
    } else if (what == "armour") {
        const int cell = 300 * SS;
        Image image(cell * 6, static_cast<int>(cell * 1.6f) * 2, background);
        const int cellHigh = static_cast<int>(cell * 1.6f);
        const int metals[6] = {2, 3, 5, 8, 11, 13};
        for (int row = 0; row < 2; row++) {
            for (int i = 0; i < 6; i++) {
                Figure figure;
                figure.look = makeLook(i % 2, 1 + i, i % 6, i, i * 2, i);
                const int metal = metals[i];
                figure.armour[0] = i == 5 && row == 0 ? 0 : metal;
                figure.armour[1] = metal;
                figure.armour[2] = i == 1 ? 0 : metal;
                figure.armour[3] = metal;
                figure.ring = i % 2;
                figure.necklace = i == 5 ? 1 : -1;
                const glm::vec3 eye = row == 0 ? glm::vec3(3.0f, 1.25f, 1.7f) : glm::vec3(-2.6f, 1.5f, -1.9f);
                const Camera camera = lookAt(eye, glm::vec3(0.0f, 0.93f, 0.0f), 32.0f, i * cell, row * cellHigh, cell, cellHigh);
                drawFigure(image, camera, atlas, figure, Pose{}, glm::vec3(0.0f), 0.0f);
            }
        }
        writePng(argv[1], image, SS);
    } else if (what == "hands") {
        // The arms in first person, where Application::updateHands puts them at rest, in the view's frame (x forward, z right),
        // each weapon and a tool in the right hand.
        const int width = 560 * SS, height = 350 * SS;
        const int panels = 6, across = 3;
        Image image(width * across, height * (panels / across), background);
        const float armScale = 0.34f;
        Mesh armMesh, fistMesh, leftFistMesh;
        Primitives::firstPersonArm(makeLook(0, 2, 0, 0, 6, 0), armMesh.vertices, armMesh.indices);
        Primitives::firstPersonFist(makeLook(0, 2, 0, 0, 6, 0), false, fistMesh.vertices, fistMesh.indices);
        Primitives::firstPersonFist(makeLook(0, 2, 0, 0, 6, 0), true, leftFistMesh.vertices, leftFistMesh.indices);
        for (int panel = 0; panel < panels; panel++) {
            const glm::mat4 view = glm::lookAt(glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::mat4 proj = glm::perspective(glm::radians(70.0f), static_cast<float>(width) / static_cast<float>(height), 0.01f, 50.0f);
            const Camera camera{proj * view, glm::vec3(0.0f), (panel % across) * width, (panel / across) * height, width, height};
            const auto armAxes = [](const glm::vec3& reach) {
                const glm::vec3 armY = -reach;
                const glm::vec3 armZ = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), armY));
                return glm::mat3(glm::cross(armY, armZ), armY, armZ);
            };
            const auto placeArm = [&](glm::vec3 hand, glm::vec3 reach, glm::vec3 handle, bool left = false) {
                const glm::mat3 axes = armAxes(reach);
                if (glm::dot(handle, axes[0]) < 0.0f) {
                    handle = -handle;
                }
                const glm::mat3 fistAxes = Primitives::fistTurn(handle, axes[1]);
                const glm::vec3 y = fistAxes[1];
                const glm::vec3 at = hand - reach * (0.04f * armScale);
                glm::mat4 fistModel(fistAxes);
                fistModel[3] = glm::vec4(at, 1.0f);
                draw(image, camera, atlas, left ? leftFistMesh : fistMesh, glm::scale(fistModel, glm::vec3(armScale)));
                // The forearm reaches to the fist's wrist, as in Application::updateHands.
                const glm::vec3 shoulder = hand - reach * (0.64f * armScale);
                const glm::vec3 wrist = at + y * (0.17f * armScale);
                const glm::vec3 toWrist = glm::normalize(wrist - shoulder);
                glm::mat4 model(armAxes(toWrist));
                model[3] = glm::vec4(wrist - toWrist * (0.43f * armScale), 1.0f);
                draw(image, camera, atlas, armMesh, glm::scale(model, glm::vec3(armScale)));
            };
            const glm::vec3 leftReach = glm::normalize(glm::vec3(0.6f, 0.3f, 0.5f));
            placeArm(glm::vec3(0.35f, -0.19f, -0.205f), leftReach, Primitives::emptyFistHandle(armAxes(leftReach)[0], leftReach), true);
            const glm::vec3 reach = glm::normalize(glm::vec3(0.62f, 0.26f, -0.55f));
            const glm::vec3 hand(0.36f, -0.17f, 0.19f);
            const glm::vec3 restUp = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) - reach * reach.y);
            const glm::vec3 lean = glm::normalize(restUp * std::cos(glm::radians(52.0f)) + reach * std::sin(glm::radians(52.0f)));
            // Sword, dagger, spear, warhammer, then the sword mid strike and the empty hand.
            const int type = panel < 4 ? panel : 0;
            const glm::vec3 handleAxis = type == 2 ? glm::normalize(glm::vec3(1.0f, 0.2f, -0.08f)) : lean;
            if (panel == 5) {
                placeArm(hand, reach, Primitives::emptyFistHandle(armAxes(reach)[0], reach));
                continue;
            }
            placeArm(hand, reach, handleAxis);
            if (itemsAtlas != nullptr) {
                const glm::vec3 fist = hand - reach * (0.04f * armScale);
                const glm::vec3 ahead(0.8f, -0.1f, -0.8f);
                const glm::vec3 x = glm::normalize(ahead - handleAxis * glm::dot(ahead, handleAxis));
                const glm::mat3 pose(x, handleAxis, glm::cross(x, handleAxis));
                const float scale = 2.4f * armScale * 0.66f;
                glm::mat4 model(pose);
                model[3] = glm::vec4(fist - pose * glm::vec3(0.0f, Strikes::weaponGrip(type), 0.0f) * scale, 1.0f);
                Mesh weapon;
                Primitives::weapon(type, 1, weapon.vertices, weapon.indices);
                draw(image, camera, *itemsAtlas, weapon, glm::scale(model, glm::vec3(scale)));
            }
        }
        writePng(argv[1], image, SS);
    } else if (what == "fists") {
        // The first person hands close up: top row from the eye, zoomed in on the right hand empty, holding a sword, and the
        // left hand; bottom row the fist alone from the back of the hand, the side and the knuckles, and on its arm.
        const int cell = 360 * SS;
        Image image(cell * 4, cell * 2, background);
        const float armScale = 0.34f;
        Mesh armMesh, fistMesh, leftFistMesh;
        Primitives::firstPersonArm(makeLook(0, 2, 0, 0, 6, 0), armMesh.vertices, armMesh.indices);
        Primitives::firstPersonFist(makeLook(0, 2, 0, 0, 6, 0), false, fistMesh.vertices, fistMesh.indices);
        Primitives::firstPersonFist(makeLook(0, 2, 0, 0, 6, 0), true, leftFistMesh.vertices, leftFistMesh.indices);
        const auto armAxes = [](const glm::vec3& reach) {
            const glm::vec3 armY = -reach;
            const glm::vec3 armZ = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), armY));
            return glm::mat3(glm::cross(armY, armZ), armY, armZ);
        };
        const auto placeArm = [&](const Camera& camera, glm::vec3 hand, glm::vec3 reach, glm::vec3 handle, bool left = false, glm::vec3 thumb = glm::vec3(0.0f)) {
            const glm::mat3 axes = armAxes(reach);
            if (glm::dot(handle, thumb == glm::vec3(0.0f) ? axes[0] : thumb) < 0.0f) {
                handle = -handle;
            }
            const glm::mat3 fistAxes = Primitives::fistTurn(handle, axes[1]);
            const glm::vec3 y = fistAxes[1];
            const glm::vec3 at = hand - reach * (0.04f * armScale);
            glm::mat4 fistModel(fistAxes);
            fistModel[3] = glm::vec4(at, 1.0f);
            draw(image, camera, atlas, left ? leftFistMesh : fistMesh, glm::scale(fistModel, glm::vec3(armScale)));
            // The forearm reaches to the fist's wrist, as in Application::updateHands.
            const glm::vec3 shoulder = hand - reach * (0.64f * armScale);
            const glm::vec3 wrist = at + y * (0.17f * armScale);
            const glm::vec3 toWrist = glm::normalize(wrist - shoulder);
            glm::mat4 model(armAxes(toWrist));
            model[3] = glm::vec4(wrist - toWrist * (0.43f * armScale), 1.0f);
            draw(image, camera, atlas, armMesh, glm::scale(model, glm::vec3(armScale)));
        };
        const glm::vec3 reach = glm::normalize(glm::vec3(0.62f, 0.26f, -0.55f));
        const glm::vec3 hand(0.36f, -0.17f, 0.19f);
        const glm::vec3 leftReach = glm::normalize(glm::vec3(0.6f, 0.3f, 0.5f));
        const glm::vec3 leftHand(0.35f, -0.19f, -0.205f);
        const glm::vec3 restUp = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) - reach * reach.y);
        const glm::vec3 lean = glm::normalize(restUp * std::cos(glm::radians(52.0f)) + reach * std::sin(glm::radians(52.0f)));
        for (int panel = 0; panel < 3; panel++) {
            const glm::vec3 target = panel == 2 ? leftHand + glm::vec3(0.0f, 0.01f, 0.02f) : hand + glm::vec3(0.0f, 0.02f, -0.02f);
            const Camera camera = lookAt(glm::vec3(0.0f), target, 22.0f, panel * cell, 0, cell, cell);
            if (panel == 2) {
                placeArm(camera, leftHand, leftReach, Primitives::emptyFistHandle(armAxes(leftReach)[0], leftReach), true);
                continue;
            }
            placeArm(camera, hand, reach, panel == 0 ? Primitives::emptyFistHandle(armAxes(reach)[0], reach) : lean);
            if (panel == 1 && itemsAtlas != nullptr) {
                const glm::vec3 fist = hand - reach * (0.04f * armScale);
                const glm::vec3 ahead(0.8f, -0.1f, -0.8f);
                const glm::vec3 x = glm::normalize(ahead - lean * glm::dot(ahead, lean));
                const glm::mat3 pose(x, lean, glm::cross(x, lean));
                const float scale = 2.4f * armScale * 0.66f;
                glm::mat4 model(pose);
                model[3] = glm::vec4(fist - pose * glm::vec3(0.0f, Strikes::weaponGrip(0), 0.0f) * scale, 1.0f);
                Mesh weapon;
                Primitives::weapon(0, 1, weapon.vertices, weapon.indices);
                draw(image, camera, *itemsAtlas, weapon, glm::scale(model, glm::vec3(scale)));
            }
        }
        // The shield raised, from the eye: the left fist round its level grip, the thumb toward the middle of the view, as
        // Application::updateHands holds it.
        {
            const glm::vec3 raisedHand(0.29f, -0.045f, -0.1f);
            const glm::vec3 raisedReach = glm::normalize(glm::vec3(0.42f, 0.55f, 0.5f));
            const Camera camera = lookAt(glm::vec3(0.0f), raisedHand + glm::vec3(0.0f, -0.02f, 0.03f), 40.0f, 3 * cell, 0, cell, cell);
            const glm::vec3 face = glm::normalize(glm::vec3(1.0f, 0.0f, 0.26f));
            const glm::vec3 top = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) - face * face.y);
            const glm::mat3 shieldAxes(face, top, glm::cross(face, top));
            placeArm(camera, raisedHand, raisedReach, shieldAxes[2], true, glm::vec3(0.0f, 0.0f, 1.0f));
            if (itemsAtlas != nullptr) {
                Mesh shield;
                Primitives::shield(1, false, shield.vertices, shield.indices);
                glm::mat4 model(shieldAxes);
                model[3] = glm::vec4(raisedHand - raisedReach * (0.04f * armScale), 1.0f);
                draw(image, camera, *itemsAtlas, shield, glm::scale(model, glm::vec3(0.56f)));
            }
        }
        // The fist on its own in its own frame (x along the handle, the wrist toward +y), on the end of its arm (the shoulder
        // 0.6 up +y), seen from four sides.
        const glm::vec3 eyes[4] = {{0.0f, 0.1f, 0.6f}, {0.0f, 0.1f, -0.6f}, {0.6f, 0.15f, 0.1f}, {0.25f, -0.55f, 0.2f}};
        for (int panel = 0; panel < 4; panel++) {
            const Camera camera = lookAt(eyes[panel], glm::vec3(0.0f, 0.02f, 0.0f), 32.0f, panel * cell, cell, cell, cell);
            draw(image, camera, atlas, fistMesh, glm::mat4(1.0f));
            draw(image, camera, atlas, armMesh, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.6f, 0.0f)));
        }
        writePng(argv[1], image, SS);
    } else if (what == "items") {
        // What a hand holds, close up on the item atlas: each item from its face (three quarters) above and along its edge
        // below, framed to its size, with its triangle count printed.
        struct Item {
            const char* name;
            Mesh mesh;
            size_t farTriangles = 0;
        };
        std::vector<Item> list;
        // An optional third argument keeps only the items whose names hold it, drawn bigger; "far" draws them all as a body
        // far off holds them.
        const bool drawFar = argc > 3 && std::strcmp(argv[3], "far") == 0;
        const std::string only = argc > 3 && !drawFar ? argv[3] : "";
        const Primitives::FarItems farPage(drawFar);
        const auto add = [&](const char* name, auto build) {
            if (!only.empty() && std::string(name).find(only) == std::string::npos) {
                return;
            }
            Item item{name, {}};
            build(item.mesh.vertices, item.mesh.indices);
            {
                // Its far mesh (what a body past 40 m holds), only counted.
                const Primitives::FarItems far(true);
                Mesh fewer;
                build(fewer.vertices, fewer.indices);
                item.farTriangles = fewer.indices.size() / 3;
            }
            list.push_back(std::move(item));
        };
        add("pickaxe wood", [](auto& v, auto& i) { Primitives::pickaxe(0, v, i); });
        add("pickaxe stone", [](auto& v, auto& i) { Primitives::pickaxe(1, v, i); });
        add("pickaxe iron", [](auto& v, auto& i) { Primitives::pickaxe(3, v, i); });
        add("axe stone", [](auto& v, auto& i) { Primitives::axe(1, v, i); });
        add("axe gold", [](auto& v, auto& i) { Primitives::axe(4, v, i); });
        add("chisel", [](auto& v, auto& i) { Primitives::chisel(3, v, i); });
        add("shovel", [](auto& v, auto& i) { Primitives::shovel(v, i); });
        add("leveller", [](auto& v, auto& i) { Primitives::leveller(v, i); });
        add("fishing rod", [](auto& v, auto& i) { Primitives::fishingRod(0, 1, v, i); });
        add("sword", [](auto& v, auto& i) { Primitives::weapon(0, 1, v, i); });
        add("dagger", [](auto& v, auto& i) { Primitives::weapon(1, 0, v, i); });
        add("spear", [](auto& v, auto& i) { Primitives::weapon(2, 1, v, i); });
        add("warhammer", [](auto& v, auto& i) { Primitives::weapon(3, 4, v, i); });
        add("stone sword", [](auto& v, auto& i) { Primitives::weapon(0, 9, v, i); });
        add("staff", [](auto& v, auto& i) { Primitives::staff(3, v, i); });
        add("bow", [](auto& v, auto& i) { Primitives::bow(0.0f, 0, v, i); });
        add("bow drawn", [](auto& v, auto& i) { Primitives::bow(1.0f, 7, v, i); });
        add("shield wood", [](auto& v, auto& i) { Primitives::shield(0, false, v, i); });
        add("shield iron", [](auto& v, auto& i) { Primitives::shield(1, false, v, i); });
        add("torch", [](auto& v, auto& i) { Primitives::torch(v, i); });
        const int across = std::min<int>(5, static_cast<int>(list.size())), cellW = (only.empty() ? 300 : 520) * SS, cellH = cellW;
        const int rows = (static_cast<int>(list.size()) + across - 1) / across;
        Image image(cellW * across, cellH * 2 * rows, background);
        for (size_t n = 0; n < list.size(); n++) {
            const Mesh& mesh = list[n].mesh;
            glm::vec3 low(1e9f), high(-1e9f);
            for (const Vertex& vertex : mesh.vertices) {
                low = glm::min(low, vertex.pos);
                high = glm::max(high, vertex.pos);
            }
            const glm::vec3 middle = (low + high) * 0.5f;
            const float radius = glm::length(high - low) * 0.5f;
            std::printf("  %-14s %6zu triangles (far %4zu)  %.2f x %.2f x %.2f\n", list[n].name, mesh.indices.size() / 3, list[n].farTriangles, high.x - low.x,
                        high.y - low.y, high.z - low.z);
            const int x = static_cast<int>(n % across) * cellW, y = static_cast<int>(n / across) * cellH * 2;
            // The shield's face is toward +X, the rest lie in XY: look at the face first.
            const bool shieldFace = std::strncmp(list[n].name, "shield", 6) == 0;
            const glm::vec3 face = shieldFace ? glm::normalize(glm::vec3(1.0f, 0.25f, 0.45f)) : glm::normalize(glm::vec3(0.4f, 0.3f, 1.0f));
            const glm::vec3 edgeOn = shieldFace ? glm::normalize(glm::vec3(-0.35f, 0.2f, 1.0f)) : glm::normalize(glm::vec3(1.0f, 0.35f, 0.3f));
            // A fourth argument zooms in (x y z of the point to look at, then how many times nearer).
            glm::vec3 target = middle;
            float distance = radius / std::tan(glm::radians(16.0f)) * 1.05f;
            if (argc > 7) {
                target = glm::vec3(std::stof(argv[4]), std::stof(argv[5]), std::stof(argv[6]));
                distance /= std::stof(argv[7]);
            }
            draw(image, lookAt(target + face * distance, target, 32.0f, x, y, cellW, cellH), *itemsAtlas, mesh, glm::mat4(1.0f));
            draw(image, lookAt(target + edgeOn * distance, target, 32.0f, x, y + cellH, cellW, cellH), *itemsAtlas, mesh, glm::mat4(1.0f));
        }
        writePng(argv[1], image, SS);
    } else if (what == "strikes") {
        // Each weapon's strike, ready then at its keys, then the shield carried and raised, and riding.
        const int cell = 240 * SS;
        const int cellHigh = static_cast<int>(cell * 1.4f);
        const int rows = 5, columns = 5;
        Image image(cell * columns, cellHigh * rows, background);
        const auto bodyPose = [](Strikes::Style style, const Strikes::Pose& strike, int weapon) {
            Pose pose;
            pose.armR = strike.arm;
            pose.elbowR = strike.elbow;
            pose.acrossR = strike.across;
            pose.armL = strike.other;
            pose.lean = strike.lean;
            pose.legL = 9.0f * strike.step + (style == Strikes::SwordSlash ? 9.0f : 0.0f);
            pose.legR = -9.0f * strike.step - (style == Strikes::SwordSlash ? 7.0f : 0.0f);
            pose.kneeL = 8.0f + strike.knees;
            pose.kneeR = 12.0f + strike.knees;
            pose.weapon = weapon;
            pose.tool = strike.tool;
            return pose;
        };
        const Strikes::Style styles[4] = {Strikes::SwordSlash, Strikes::DaggerStab, Strikes::SpearThrust, Strikes::HammerSmash};
        for (int row = 0; row < 4; row++) {
            int count = 0;
            const Strikes::Key* list = Strikes::keys(styles[row], count);
            const float times[5] = {0.0f, list[0].at * 0.6f, list[0].at, glm::mix(list[0].at, list[1].at, 0.5f), list[1].at};
            for (int column = 0; column < 5; column++) {
                Figure figure;
                figure.look = makeLook(row % 2, 1 + row, row, row * 2, row * 3, row);
                const Camera camera = lookAt(glm::vec3(1.0f, 1.25f, 4.4f), glm::vec3(0.1f, 0.9f, 0.0f), 32.0f, column * cell, row * cellHigh, cell, cellHigh);
                drawFigure(image, camera, atlas, figure, bodyPose(styles[row], Strikes::at(styles[row], times[column]), row), glm::vec3(0.0f), 0.0f);
            }
        }
        Pose carried;
        carried.shield = 1;
        carried.elbowL = 20.0f;
        carried.weapon = 0;
        carried.armR = 16.0f;
        carried.elbowR = 66.0f;
        carried.tool = -22.0f;
        Pose raised = carried;
        raised.shield = 2;
        raised.armL = 40.0f;
        raised.elbowL = 98.0f;
        raised.acrossL = Strikes::ShieldAcross;
        raised.lean = -8.0f;
        raised.kneeL = 18.0f;
        raised.kneeR = 26.0f;
        raised.legL = 12.0f;
        raised.legR = -4.0f;
        Pose riding;
        riding.armL = riding.armR = 26.0f;
        riding.elbowL = riding.elbowR = 56.0f;
        riding.acrossL = riding.acrossR = 12.0f;
        riding.legL = riding.legR = 24.0f;
        riding.kneeL = riding.kneeR = 42.0f;
        riding.splay = glm::degrees(std::asin(std::min(0.94f, (0.21f + 0.23f - 0.165f) / (Primitives::ThighLength * std::cos(glm::radians(24.0f))))));
        riding.hip = 0.165f;
        riding.settle = 0.0f;
        const Pose extras[5] = {carried, raised, riding, riding, raised};
        const glm::vec3 eyes[5] = {glm::vec3(1.0f, 1.25f, -4.4f), glm::vec3(3.6f, 1.3f, -2.2f), glm::vec3(3.8f, 1.2f, 1.2f), glm::vec3(-3.8f, 1.6f, 1.0f), glm::vec3(1.0f, 1.25f, 4.4f)};
        for (int column = 0; column < 5; column++) {
            Figure figure;
            figure.look = makeLook(column % 2, 2, 0, 1, 6, 0);
            if (column != 2) {
                figure.armour[0] = figure.armour[1] = figure.armour[2] = figure.armour[3] = 2;
            }
            const Camera camera = lookAt(eyes[column], glm::vec3(0.0f, 0.9f, 0.0f), 32.0f, column * cell, 4 * cellHigh, cell, cellHigh);
            drawFigure(image, camera, atlas, figure, extras[column], glm::vec3(0.0f), 0.0f);
        }
        writePng(argv[1], image, SS);
    } else if (what == "riding") {
        // A rider on a mock of the horse's back (Client/chickenview.cpp's: its body, the seat, the cantle and the flaps) at the
        // saddle's height of each kind of mount (World::MountKind): horse, cow, pig.
        const int cell = 300 * SS;
        const int cellHigh = static_cast<int>(cell * 1.1f);
        Image image(cell * 4, cellHigh * 3, background);
        const struct { float saddle, astride, straddle, seatWide; } mounts[3] = {{1.45f, 24.0f, 0.21f, 0.42f}, {1.33f, 30.0f, 0.26f, 0.42f}, {0.8f, 62.0f, 0.2f, 0.42f}};
        const glm::vec3 eyes[4] = {glm::vec3(0.4f, 1.7f, 4.6f), glm::vec3(4.6f, 2.0f, 1.0f), glm::vec3(-4.6f, 2.0f, 1.0f), glm::vec3(2.4f, 2.6f, 3.6f)};
        for (int row = 0; row < 3; row++) {
            const auto& mount = mounts[row];
            Pose riding;
            riding.armL = riding.armR = 26.0f;
            riding.elbowL = riding.elbowR = 56.0f;
            riding.acrossL = riding.acrossR = 12.0f;
            riding.legL = riding.legR = mount.astride;
            riding.kneeL = riding.kneeR = mount.astride + 18.0f;
            const float reach = (mount.straddle + 0.23f - 0.165f) / (Primitives::ThighLength * std::max(std::cos(glm::radians(mount.astride)), 0.35f));
            riding.splay = glm::degrees(std::asin(std::min(0.94f, reach)));
            riding.hip = 0.165f;
            riding.settle = 0.0f;
            const float half = mount.straddle + 0.07f;
            Mesh horse, tack;
            const glm::vec2 plain(0.375f, 0.125f);
            const float top = mount.saddle - 0.04f;
            Primitives::coloredBox(horse.vertices, horse.indices, {0.0f, top - 0.33f, 0.0f}, {1.5f, 0.66f, 2.0f * half}, plain, 0.05f, glm::vec3(0.42f, 0.2f, 0.5f));
            Primitives::coloredBox(horse.vertices, horse.indices, {0.68f, top + 0.05f, 0.0f}, {0.34f, 0.5f, 0.34f}, plain, 0.05f, glm::vec3(0.42f, 0.2f, 0.5f));
            Primitives::coloredBox(tack.vertices, tack.indices, {0.0f, mount.saddle - 0.005f, 0.0f}, {0.5f, 0.07f, mount.seatWide}, plain, 0.05f, glm::vec3(0.3f, 0.14f, 0.06f));
            Primitives::coloredBox(tack.vertices, tack.indices, {-0.2f, mount.saddle + 0.05f, 0.0f}, {0.08f, 0.1f, 0.38f}, plain, 0.05f, glm::vec3(0.3f, 0.14f, 0.06f));
            for (float side : {-1.0f, 1.0f}) {
                Primitives::coloredBox(tack.vertices, tack.indices, {0.0f, top - 0.27f, side * (half + 0.015f)}, {0.1f, 0.56f, 0.02f}, plain, 0.05f, glm::vec3(0.3f, 0.14f, 0.06f));
            }
            for (int column = 0; column < 4; column++) {
                Figure figure;
                figure.look = makeLook(column % 2, 2, 0, 1, 6, 0);
                if (column >= 2) {
                    figure.armour[0] = figure.armour[1] = figure.armour[2] = figure.armour[3] = 2;
                }
                const Camera camera = lookAt(eyes[column], glm::vec3(0.0f, mount.saddle * 0.75f + 0.1f, 0.0f), 32.0f, column * cell, row * cellHigh, cell, cellHigh);
                draw(image, camera, atlas, horse, glm::mat4(1.0f));
                draw(image, camera, atlas, tack, glm::mat4(1.0f));
                drawFigure(image, camera, atlas, figure, riding, glm::vec3(0.0f, mount.saddle - 0.76f + 0.1f, 0.0f), 0.0f);
            }
        }
        writePng(argv[1], image, SS);
    } else if (what == "elbows") {
        // The arms coming in across the body, from the front and from above: the shield carried and raised, the hands on the reins, a
        // sword's blow and the guard. An elbow stays out, the forearm brings the hand in (Strikes::elbowSide).
        const int cell = 260 * SS;
        const int cellHigh = static_cast<int>(cell * 1.15f);
        const int columns = 5;
        Pose carried;
        carried.shield = 1;
        carried.elbowL = 20.0f;
        carried.armR = 16.0f;
        carried.elbowR = 66.0f;
        Pose raised = carried;
        raised.shield = 2;
        raised.armL = 40.0f;
        raised.elbowL = 98.0f;
        raised.acrossL = Strikes::ShieldAcross;
        raised.lean = -8.0f;
        Pose reins;
        reins.armL = reins.armR = 26.0f;
        reins.elbowL = reins.elbowR = 56.0f;
        reins.acrossL = reins.acrossR = 12.0f;
        const auto struck = [](Strikes::Style style, float at) {
            const Strikes::Pose strike = Strikes::at(style, at);
            Pose pose;
            pose.armR = strike.arm;
            pose.elbowR = strike.elbow;
            pose.acrossR = strike.across;
            pose.armL = strike.other;
            pose.lean = strike.lean;
            pose.weapon = 0;
            pose.tool = strike.tool;
            return pose;
        };
        const Pose poses[columns] = {carried, raised, reins, struck(Strikes::SwordSlash, 0.56f), struck(Strikes::SkillGuard, 0.5f)};
        Image image(cell * columns, cellHigh * 2, background);
        for (int i = 0; i < columns * 2; i++) {
            Figure figure;
            figure.look = makeLook(0, 2, 0, 1, 6, 3);
            figure.armour[1] = 5;
            const glm::vec3 eye = i < columns ? glm::vec3(4.6f, 1.3f, 0.0f) : glm::vec3(-1.3f, 5.2f, 0.0f);
            const Camera camera = lookAt(eye, glm::vec3(0.1f, i < columns ? 0.95f : 1.0f, 0.0f), 30.0f, (i % columns) * cell, (i / columns) * cellHigh, cell, cellHigh);
            drawFigure(image, camera, atlas, figure, poses[i % columns], glm::vec3(0.0f), 0.0f);
        }
        writePng(argv[1], image, SS);
    } else if (what == "rolls") {
        // A roll's frames in the top rows, a leap's below them and a slide's at the bottom, side on, with the ground marked: as
        // Application::updateRigs mixes them over a body standing still.
        const int cell = 220 * SS;
        const int cellHigh = static_cast<int>(cell * 1.25f);
        const int columns = 6;
        const auto posed = [](const Tumble::Pose& t, glm::vec3& at) {
            Pose pose;
            pose.tumbling = true;
            pose.settle = 0.0f;
            pose.lean = t.turn;
            pose.legL = glm::mix(0.0f, t.legL, t.weight) + t.turn;
            pose.legR = glm::mix(0.0f, t.legR, t.weight) + t.turn;
            pose.kneeL = glm::mix(4.0f, t.kneeL, t.weight);
            pose.kneeR = glm::mix(4.0f, t.kneeR, t.weight);
            pose.armL = glm::mix(0.0f, t.armL, t.weight);
            pose.armR = glm::mix(0.0f, t.armR, t.weight);
            pose.elbowL = glm::mix(8.0f, t.elbowL, t.weight);
            pose.elbowR = glm::mix(8.0f, t.elbowR, t.weight);
            pose.head = t.head * t.weight;
            at = glm::vec3(t.hipsAhead * t.weight, t.hipsUp * t.weight, 0.0f);
            return pose;
        };
        Image image(cell * columns, cellHigh * 4, background);
        Figure figure;
        figure.look = makeLook(0, 2, 0, 1, 6, 3);
        for (int i = 0; i < columns * 4; i++) {
            const int column = i % columns, row = i / columns;
            const Camera camera = lookAt(glm::vec3(0.0f, 0.9f, 4.4f), glm::vec3(0.0f, 0.9f, 0.0f), 32.0f, column * cell, row * cellHigh, cell, cellHigh);
            // The ground.
            const glm::vec4 clip = camera.viewProj * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
            const int groundY = camera.y + static_cast<int>((0.5f - 0.5f * clip.y / clip.w) * static_cast<float>(cellHigh));
            for (int x = camera.x; x < camera.x + cell; x++) {
                for (int y = groundY; y < groundY + 2 * SS && y < image.height; y++) image.colour[static_cast<size_t>(y) * image.width + x] = glm::vec3(0.15f);
            }
            glm::vec3 at(0.0f);
            Tumble::Pose t;
            if (row < 2) {
                t = Tumble::roll(static_cast<float>(i) / static_cast<float>(columns * 2 - 1));
            } else if (row == 3) {
                t = Tumble::slide(static_cast<float>(column) / static_cast<float>(columns - 1));
            } else {
                const float age = static_cast<float>(column) * 0.11f;
                t = Tumble::leap(column == columns - 1 ? 0.4f : std::min(1.0f, age * 11.0f), age);
            }
            drawFigure(image, camera, atlas, figure, posed(t, at), at, 0.0f);
        }
        writePng(argv[1], image, SS);
    } else if (what == "poses") {
        const int cell = 300 * SS;
        const int cellHigh = static_cast<int>(cell * 1.45f);
        const int columns = 5;
        // As Application::updateRigs makes them. The sheet shows them from the side and turned a little.
        const auto stride = [](float phase) {
            Pose pose;
            const float s = std::sin(phase);
            const auto lift = [](float at) { const float k = std::max(0.0f, std::cos(at + 0.35f)); return k * k; };
            pose.legL = 8.0f + 30.0f * s;
            pose.legR = 8.0f - 30.0f * s;
            pose.kneeL = 12.0f + 58.0f * lift(phase);
            pose.kneeR = 12.0f + 58.0f * lift(phase + 3.14159265f);
            pose.armL = -34.0f * s;
            pose.armR = 34.0f * s;
            pose.elbowL = pose.elbowR = 48.0f;
            pose.lean = -7.0f;
            pose.settle = 0.42f;
            return pose;
        };
        Pose run = stride(0.6f);
        run.legL = 8.0f + 38.0f * std::sin(0.6f);
        run.legR = 8.0f - 38.0f * std::sin(0.6f);
        run.kneeL = 12.0f + 88.0f * 0.28f;
        run.kneeR = 12.0f + 2.0f;
        run.armL = -34.0f * std::sin(0.6f);
        run.armR = 34.0f * std::sin(0.6f);
        run.elbowL = run.elbowR = 83.0f;
        run.lean = -13.0f;
        Pose ready;
        ready.armR = 16.0f;
        ready.elbowR = 66.0f;
        ready.legL = 9.0f;
        ready.legR = -7.0f;
        ready.kneeL = 12.0f;
        ready.kneeR = 19.0f;
        Pose windup = ready;
        windup.armR = 128.0f;
        windup.elbowR = 66.0f;
        windup.lean = 6.0f;
        Pose strike = ready;
        strike.armR = 58.0f;
        strike.elbowR = 6.0f;
        strike.armL = -26.0f;
        strike.legL = 16.0f;
        strike.legR = -16.0f;
        strike.lean = -13.0f;
        Pose block;
        block.armL = 40.0f;
        block.elbowL = 98.0f;
        block.armR = 8.0f;
        block.elbowR = 30.0f;
        block.legL = 12.0f;
        block.legR = -4.0f;
        block.kneeL = 18.0f;
        block.kneeR = 26.0f;
        block.lean = -8.0f;
        Pose bow;
        bow.armR = 84.0f;
        bow.elbowR = 4.0f;
        bow.armL = 76.0f;
        bow.elbowL = 128.0f;
        Pose crouch;
        crouch.legL = 52.0f * 0.85f;
        crouch.legR = 44.0f * 0.85f;
        crouch.kneeL = 4.0f + 90.0f * 0.85f;
        crouch.kneeR = 4.0f + 84.0f * 0.85f;
        crouch.elbowL = crouch.elbowR = 8.0f + 22.0f * 0.85f;
        crouch.lean = -14.0f * 0.85f;
        Pose sit;
        sit.armL = sit.armR = 18.0f;
        sit.elbowL = sit.elbowR = 58.0f;
        sit.legL = sit.legR = 84.0f;
        sit.kneeL = sit.kneeR = 88.0f;
        sit.lean = -3.0f;
        sit.settle = 0.0f;
        Pose jump;
        jump.armL = 68.0f;
        jump.elbowL = 62.0f;
        jump.armR = 56.0f;
        jump.elbowR = 74.0f;
        jump.legL = 62.0f;
        jump.kneeL = 92.0f;
        jump.legR = -6.0f;
        jump.kneeR = 34.0f;
        jump.settle = 0.0f;
        const Pose poses[10] = {stride(0.0f), stride(1.57f), run, ready, windup, strike, block, bow, crouch, sit};
        Image image(cell * columns, cellHigh * 2, background);
        for (int i = 0; i < 10; i++) {
            Figure figure;
            figure.look = makeLook(i % 2, 1 + i % 7, i % 6, i % 10, (i * 2 + 1) % 12, i % 8);
            if (i >= 3 && i <= 6) {
                figure.armour[1] = i == 6 ? 5 : 0;
            }
            const Camera camera = lookAt(glm::vec3(0.9f, 1.3f, 4.1f), glm::vec3(0.0f, 0.86f, 0.0f), 32.0f, (i % columns) * cell, (i / columns) * cellHigh, cell, cellHigh);
            drawFigure(image, camera, atlas, figure, poses[i], glm::vec3(0.0f), 0.0f);
        }
        writePng(argv[1], image, SS);
    } else {
        // The whole bodies, from four sides, near and far meshes.
        const int cell = 300 * SS;
        const int cellHigh = static_cast<int>(cell * 1.6f);
        Image image(cell * 6, cellHigh * 2, background);
        for (int row = 0; row < 2; row++) {
            const glm::vec3 eyes[3] = {glm::vec3(3.9f, 1.15f, 0.0f), glm::vec3(2.7f, 1.3f, 2.5f), glm::vec3(-3.0f, 1.3f, 2.2f)};
            for (int i = 0; i < 6; i++) {
                Figure figure;
                const int body = i / 3;
                figure.look = row == 0 ? makeLook(body, body == 0 ? 2 : 4, body == 0 ? 0 : 4, body == 0 ? 1 : 2, body == 0 ? 6 : 0, body == 0 ? 3 : 0)
                                       : makeLook(body, body == 0 ? 6 : 1, body == 0 ? 3 : 1, body == 0 ? 0 : 4, body == 0 ? 4 : 8, body == 0 ? 4 : 5);
                figure.far = row == 1 && i % 3 == 2;
                const Camera camera = lookAt(eyes[i % 3], glm::vec3(0.0f, 0.93f, 0.0f), 32.0f, i * cell, row * cellHigh, cell, cellHigh);
                drawFigure(image, camera, atlas, figure, Pose{}, glm::vec3(0.0f), 0.0f);
            }
        }
        writePng(argv[1], image, SS);
    }
    std::printf("wrote %s\n", argv[1]);
    if (failures != 0) {
        std::printf("%d FAILED\n", failures);
        return 1;
    }
    return 0;
}
