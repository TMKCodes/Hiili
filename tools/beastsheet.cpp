// hiili_beastsheet: draws the animals' looks (Client/animallooks.hpp) in their head poses (Client/gait.hpp) with no window, no
// GPU and no game, into a PNG to look at: a software rasterizer with the game's shapes and textures. Facing right, one row an
// animal: head up, half way down, on the ground, looking aside, charging low. Also prints every walker's neck, and fails if
// a head comes apart or goes through the ground.
//
//   hiili_beastsheet OUT.png [NAME ...]     run from the build directory (textures/); names as Beasts::List or a base animal's
//   hiili_beastsheet OUT.png --page N       every walker standing, a page of 72 of them
//   hiili_beastsheet OUT.png --walk NAME... a step of each, in five stages
//   hiili_beastsheet OUT.png --monsters N   the chimeras standing, larger, a page of 30 of them
//   hiili_beastsheet OUT.png --hybrid BODY HEAD TAIL WINGS   a hybrid's head poses (- for the body's own)
//   hiili_beastsheet OUT.png --parts NAME   every part of it, as text
//   hiili_beastsheet OUT.png --owl [FROM COUNT]  the Majestic Owl (Client/owllook.hpp) in its moves, from the side and from the front
//   hiili_beastsheet OUT.png --boss [FROM COUNT]  Krikkenkakkelkookel (Client/bosslook.hpp) the same way
//   hiili_beastsheet OUT.png --birds        the crow, the eagle and the owl sitting (their parts as they are folded), three ways
//   hiili_beastsheet OUT.png --look NAME... any animals just as their parts are, a swimmer too, the same three ways
#include "Client/animallooks.hpp"
#include "Client/bosslook.hpp"
#include "Client/owllook.hpp"

#include <glm/gtc/matrix_transform.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

#include <cstdio>
#include <cstring>
#include <limits>

namespace {
    using namespace Tomulo;
    struct Texture {
        int width = 0, height = 0;
        std::vector<glm::vec3> linear;
        glm::vec3 sample(glm::vec2 uv) const {
            if (linear.empty()) return glm::vec3(0.5f);
            const int x = std::clamp(static_cast<int>(glm::fract(uv.x) * static_cast<float>(width)), 0, width - 1);
            const int y = std::clamp(static_cast<int>(glm::fract(uv.y) * static_cast<float>(height)), 0, height - 1);
            return linear[static_cast<size_t>(y * width + x)];
        }
    };
    const Texture& textureOf(const std::string& path) {
        static std::map<std::string, Texture> loaded;
        auto found = loaded.find(path);
        if (found != loaded.end()) return found->second;
        Texture texture;
        int channels = 0;
        stbi_uc* pixels = stbi_load(path.c_str(), &texture.width, &texture.height, &channels, 3);
        if (pixels != nullptr) {
            texture.linear.resize(static_cast<size_t>(texture.width) * texture.height);
            for (size_t i = 0; i < texture.linear.size(); i++) {
                texture.linear[i] = glm::pow(glm::vec3(pixels[i * 3], pixels[i * 3 + 1], pixels[i * 3 + 2]) / 255.0f, glm::vec3(2.2f));
            }
            stbi_image_free(pixels);
        }
        return loaded.emplace(path, std::move(texture)).first->second;
    }
    const BeastShapes::Mesh& meshOf(int shape) {
        static std::map<int, BeastShapes::Mesh> made;
        auto found = made.find(shape);
        if (found == made.end()) found = made.emplace(shape, BeastShapes::build(shape)).first;
        return found->second;
    }
    struct Image {
        int width, height;
        std::vector<glm::vec3> colour;
        std::vector<float> depth;
        Image(int w, int h, glm::vec3 background) : width(w), height(h), colour(static_cast<size_t>(w) * h, background), depth(static_cast<size_t>(w) * h, std::numeric_limits<float>::max()) {}
    };
    struct Camera {
        glm::mat4 viewProj;
        int x, y, width, height;
    };
    float edge(glm::vec2 a, glm::vec2 b, glm::vec2 p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x); }
    void draw(Image& image, const Camera& camera, const Texture& texture, const BeastShapes::Mesh& mesh, const glm::mat4& model) {
        const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));
        const glm::vec3 sun = glm::normalize(glm::vec3(0.45f, 0.8f, 0.4f));
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            glm::vec4 clip[3];
            glm::vec2 screen[3];
            float inverse[3];
            uint32_t corners[3];
            bool behind = false;
            for (int c = 0; c < 3; c++) {
                corners[c] = mesh.indices[i + static_cast<size_t>(c)];
                clip[c] = camera.viewProj * model * glm::vec4(mesh.positions[corners[c]], 1.0f);
                if (clip[c].w <= 0.01f) {
                    behind = true;
                    break;
                }
                inverse[c] = 1.0f / clip[c].w;
                screen[c] = glm::vec2(static_cast<float>(camera.x) + (clip[c].x * inverse[c] * 0.5f + 0.5f) * static_cast<float>(camera.width),
                                      static_cast<float>(camera.y) + (0.5f - clip[c].y * inverse[c] * 0.5f) * static_cast<float>(camera.height));
            }
            if (behind) continue;
            const float area = edge(screen[0], screen[1], screen[2]);
            if (area >= 0.0f) continue;
            const int minX = std::max(camera.x, static_cast<int>(std::floor(std::min({screen[0].x, screen[1].x, screen[2].x}))));
            const int maxX = std::min(camera.x + camera.width - 1, static_cast<int>(std::ceil(std::max({screen[0].x, screen[1].x, screen[2].x}))));
            const int minY = std::max(camera.y, static_cast<int>(std::floor(std::min({screen[0].y, screen[1].y, screen[2].y}))));
            const int maxY = std::min(camera.y + camera.height - 1, static_cast<int>(std::ceil(std::max({screen[0].y, screen[1].y, screen[2].y}))));
            for (int py = minY; py <= maxY; py++) {
                for (int px = minX; px <= maxX; px++) {
                    const glm::vec2 p(static_cast<float>(px) + 0.5f, static_cast<float>(py) + 0.5f);
                    const float w0 = edge(screen[1], screen[2], p) / area, w1 = edge(screen[2], screen[0], p) / area, w2 = edge(screen[0], screen[1], p) / area;
                    if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                    const float depth = w0 * clip[0].z * inverse[0] + w1 * clip[1].z * inverse[1] + w2 * clip[2].z * inverse[2];
                    const size_t index = static_cast<size_t>(py) * image.width + px;
                    if (depth >= image.depth[index]) continue;
                    const float perspective = 1.0f / (w0 * inverse[0] + w1 * inverse[1] + w2 * inverse[2]);
                    const float a = w0 * inverse[0] * perspective, b = w1 * inverse[1] * perspective, c = w2 * inverse[2] * perspective;
                    const glm::vec3 tint = mesh.colors[corners[0]] * a + mesh.colors[corners[1]] * b + mesh.colors[corners[2]] * c;
                    const glm::vec2 uv = mesh.uvs[corners[0]] * a + mesh.uvs[corners[1]] * b + mesh.uvs[corners[2]] * c;
                    const glm::vec3 normal = glm::normalize(normalMatrix * (mesh.normals[corners[0]] * a + mesh.normals[corners[1]] * b + mesh.normals[corners[2]] * c));
                    const float direct = std::max(glm::dot(normal, sun), 0.0f);
                    const float sky = 0.5f + 0.5f * normal.y;
                    const glm::vec3 light = glm::vec3(1.0f, 0.96f, 0.9f) * direct * 1.15f + glm::mix(glm::vec3(0.16f, 0.15f, 0.13f), glm::vec3(0.42f, 0.47f, 0.55f), sky);
                    image.colour[index] = tint * texture.sample(uv) * light;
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
            for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
        FILE* file = std::fopen(path.c_str(), "wb");
        if (file == nullptr) {
            std::fprintf(stderr, "cannot write %s\n", path.c_str());
            std::exit(1);
        }
        const auto big = [](uint32_t v, std::vector<uint8_t>& to) {
            for (int shift = 24; shift >= 0; shift -= 8) to.push_back(static_cast<uint8_t>(v >> shift));
        };
        const auto chunk = [&](const char* kind, const std::vector<uint8_t>& data) {
            std::vector<uint8_t> size;
            big(static_cast<uint32_t>(data.size()), size);
            std::fwrite(size.data(), 1, 4, file);
            std::fwrite(kind, 1, 4, file);
            std::fwrite(data.data(), 1, data.size(), file);
            uint32_t crc = 0xffffffffu;
            for (int i = 0; i < 4; i++) crc = table[(crc ^ static_cast<uint8_t>(kind[i])) & 0xff] ^ (crc >> 8);
            for (uint8_t byte : data) crc = table[(crc ^ byte) & 0xff] ^ (crc >> 8);
            std::vector<uint8_t> sum;
            big(crc ^ 0xffffffffu, sum);
            std::fwrite(sum.data(), 1, 4, file);
        };
        const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
        std::fwrite(signature, 1, 8, file);
        std::vector<uint8_t> header;
        big(static_cast<uint32_t>(width), header);
        big(static_cast<uint32_t>(height), header);
        for (const uint8_t byte : {8, 2, 0, 0, 0}) header.push_back(byte);
        chunk("IHDR", header);
        std::vector<uint8_t> packed = {0x78, 0x01};
        uint32_t adlerA = 1, adlerB = 0;
        for (uint8_t byte : raw) {
            adlerA = (adlerA + byte) % 65521u;
            adlerB = (adlerB + adlerA) % 65521u;
        }
        for (size_t at = 0; at < raw.size();) {
            const size_t take = std::min<size_t>(65535, raw.size() - at);
            packed.push_back(at + take == raw.size() ? 1 : 0);
            packed.push_back(static_cast<uint8_t>(take));
            packed.push_back(static_cast<uint8_t>(take >> 8));
            packed.push_back(static_cast<uint8_t>(~take));
            packed.push_back(static_cast<uint8_t>((~take) >> 8));
            packed.insert(packed.end(), raw.begin() + static_cast<std::ptrdiff_t>(at), raw.begin() + static_cast<std::ptrdiff_t>(at + take));
            at += take;
        }
        big((adlerB << 16) | adlerA, packed);
        chunk("IDAT", packed);
        chunk("IEND", {});
        std::fclose(file);
    }

    std::string nameOf(uint8_t species) {
        if (const Beasts::Beast* beast = Beasts::of(species)) return beast->name;
        static const char* base[] = {"chicken", "cow", "duck", "frog", "boss", "sheep", "wolf", "horse", "unicorn", "pig", "crocodile", "dolphin", "shark", "whale", "octopus", "crow", "eagle", "chimera", "manticore", "scylla", "griffin"};
        return species < sizeof(base) / sizeof(base[0]) ? base[species] : "?";
    }
    bool drawnHere(uint8_t species) {
        const SpeciesLook& look = lookOf(species);
        return look.parts != nullptr && species != Net::Species::Krikkenkakkelkookel && !Npc::person(species) && !Chickens::bird(species) && rigOf(species).walks;
    }
    // Whether a point (in a mesh's own space) is inside it: how many of its faces a ray straight up from it goes through.
    bool insideMesh(const BeastShapes::Mesh& mesh, glm::vec3 point) {
        int crossings = 0;
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const glm::vec3 a = mesh.positions[mesh.indices[i]], b = mesh.positions[mesh.indices[i + 1]], c = mesh.positions[mesh.indices[i + 2]];
            // (A hair off: exactly on an edge the ray would count both faces it joins.)
            const glm::vec2 p2(point.x + 0.00137f, point.z + 0.00071f), a2(a.x, a.z), b2(b.x, b.z), c2(c.x, c.z);
            const float area = edge(a2, b2, c2);
            if (std::fabs(area) < 1.0e-9f) continue;
            const float w0 = edge(b2, c2, p2) / area, w1 = edge(c2, a2, p2) / area, w2 = edge(a2, b2, p2) / area;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
            if (w0 * a.y + w1 * b.y + w2 * c.y > point.y) crossings++;
        }
        return crossings % 2 == 1;
    }
    // The lowest any head part's corner comes, and the farthest a head part moved from where the head's bone says it should be.
    float lowestHead(const SpeciesLook& look, const Gait::Rig& rig, const std::vector<glm::mat4>& bones) {
        float lowest = 1.0e9f;
        for (size_t i = 0; i < look.count; i++) {
            if (rig.role[i] != Gait::Head) continue;
            const Part& p = look.parts[i];
            const glm::mat4 m = bones[i] * glm::translate(glm::mat4(1.0f), p.offset);
            for (const float dx : {-0.5f, 0.5f}) {
                for (const float dy : {-0.5f, 0.5f}) {
                    lowest = std::min(lowest, (m * glm::vec4(dx * p.size.x, dy * p.size.y, 0.0f, 1.0f)).y);
                }
            }
        }
        return lowest;
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: hiili_beastsheet OUT.png [NAME ...]\n");
        return 2;
    }
    const int total = Beasts::FirstSpecies + Beasts::Count;
    // --birds: the birds as they sit, each its own size, from the front, the side and behind.
    // --look: the named ones the same way.
    if (argc > 2 && (!std::strcmp(argv[2], "--birds") || !std::strcmp(argv[2], "--look"))) {
        std::vector<uint8_t> birds = {Net::Species::Crow, Net::Species::Eagle, Net::Species::Owl};
        if (!std::strcmp(argv[2], "--look")) {
            birds.clear();
            for (int a = 3; a < argc; a++) {
                for (int s = 0; s < total; s++) {
                    if (nameOf(static_cast<uint8_t>(s)) == argv[a] && lookOf(static_cast<uint8_t>(s)).parts != nullptr) birds.push_back(static_cast<uint8_t>(s));
                }
            }
        }
        const int shownBirds = static_cast<int>(birds.size());
        constexpr int SS = 2, Cell = 360;
        Image image(shownBirds * Cell * SS, 3 * Cell * SS, glm::vec3(0.55f, 0.7f, 0.85f));
        const Texture grass;
        for (int column = 0; column < shownBirds; column++) {
            const SpeciesLook& look = lookOf(birds[static_cast<size_t>(column)]);
            float tall = look.pivot * 2.6f;
            // (A long one, a swimmer: far enough off for all of it.)
            for (size_t i = 0; i < look.count; i++) tall = std::max(tall, 1.15f * (std::fabs(look.parts[i].offset.x) + 0.5f * look.parts[i].size.x));
            for (int row = 0; row < 3; row++) {
                const glm::vec3 target(0.0f, tall * 0.5f, 0.0f);
                const glm::vec3 way = row == 0 ? glm::vec3(1.0f, 0.15f, 0.3f) : row == 1 ? glm::vec3(0.1f, 0.15f, 1.0f) : glm::vec3(-0.8f, 0.4f, -0.6f);
                const glm::mat4 view = glm::lookAt(target + glm::normalize(way) * (tall * 2.6f), target, glm::vec3(0.0f, 1.0f, 0.0f));
                const glm::mat4 proj = glm::perspective(glm::radians(30.0f), 1.0f, 0.01f, 100.0f);
                const Camera camera{proj * view, column * Cell * SS, row * Cell * SS, Cell * SS, Cell * SS};
                for (size_t i = 0; i < look.count; i++) {
                    const Part& part = look.parts[i];
                    const glm::mat4 model = glm::translate(glm::mat4(1.0f), part.offset) * glm::scale(glm::mat4(1.0f), part.size);
                    draw(image, camera, textureOf(part.texture), meshOf(BeastShapes::shapeFor(part.size, part.leg != 0, part.texture != nullptr ? part.texture : "", part.segment)), model);
                }
                const glm::mat4 plate = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.005f, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(tall * 3.0f, 0.01f, tall * 3.0f));
                draw(image, camera, grass, meshOf(BeastShapes::Box), plate);
            }
        }
        writePng(argv[1], image, SS);
        return 0;
    }
    // --owl: the sky raid's boss in its moves (columns), seen from the front and the side and from behind (rows).
    if (argc > 2 && !std::strcmp(argv[2], "--owl")) {
        struct Shown {
            uint8_t state;
            float t;
            float moving;
            const char* name;
        };
        const Shown moves[] = {{Net::BossState::Asleep, 1.0f, 0.0f, "asleep"},   {Net::BossState::Walking, 0.4f, 0.0f, "standing"}, {Net::BossState::Walking, 0.4f, 1.0f, "walking"},
                               {Net::BossState::Roar, 0.5f, 0.0f, "hoot"},       {Net::BossState::Rear, 0.8f, 0.0f, "puffed"},     {Net::BossState::Scrape, 0.12f, 0.0f, "rising"},
                               {Net::BossState::Charge, 0.5f, 0.0f, "swoop"},    {Net::BossState::Gaze, 0.55f, 0.0f, "gaze"},      {Net::BossState::Spread, 0.6f, 0.0f, "spread"},
                               {Net::BossState::Dazed, 0.5f, 0.0f, "dazed"}};
        // (--owl FROM COUNT: only those moves.)
        const int all = static_cast<int>(sizeof(moves) / sizeof(moves[0])), rows = 3;
        const int from = argc > 3 ? std::clamp(std::atoi(argv[3]), 0, all - 1) : 0;
        const int columns = argc > 4 ? std::clamp(std::atoi(argv[4]), 1, all - from) : all - from;
        constexpr int SS = 2, Cell = 420;
        Image image(columns * Cell * SS, rows * Cell * SS, glm::vec3(0.55f, 0.7f, 0.85f));
        const Texture grass;
        const OwlLook::Look& body = OwlLook::look();
        for (int column = 0; column < columns; column++) {
            const Shown& move = moves[from + column];
            float pose[OwlLook::PoseCount];
            float rate = 0.0f, wingRate = 0.0f;
            OwlLook::wantPose(move.state, move.t, 1.0f, move.moving, 1.2f, pose, rate, wingRate);
            glm::mat4 bones[OwlLook::BoneCount];
            OwlLook::bones(pose, 0.0f, bones);
            for (int row = 0; row < rows; row++) {
                const glm::vec3 target(-0.2f, 2.3f, 0.0f);
                const glm::vec3 way = row == 0 ? glm::vec3(1.0f, 0.18f, 0.35f) : row == 1 ? glm::vec3(0.2f, 0.15f, 1.0f) : glm::vec3(-0.8f, 0.5f, -0.6f);
                const glm::vec3 eye = target + glm::normalize(way) * (std::getenv("HIILI_OWL_FAR") != nullptr ? 34.0f : 15.0f);
                const glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
                const glm::mat4 proj = glm::perspective(glm::radians(30.0f), 1.0f, 0.05f, 400.0f);
                const Camera camera{proj * view, column * Cell * SS, row * Cell * SS, Cell * SS, Cell * SS};
                for (size_t i = 0; i < body.parts.size(); i++) {
                    const OwlLook::Part& part = body.parts[i];
                    const glm::vec3 size = OwlLook::partSize(part, i, pose);
                    const glm::mat4 model = bones[part.bone] * glm::translate(glm::mat4(1.0f), OwlLook::partOffset(part, pose)) * OwlLook::rotY(part.tilt.y) * OwlLook::rotX(part.tilt.x)
                                            * OwlLook::rotZ(part.tilt.z) * glm::scale(glm::mat4(1.0f), size);
                    draw(image, camera, textureOf(part.texture), meshOf(part.shape), model);
                }
                const glm::mat4 plate = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.02f, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(16.0f, 0.04f, 16.0f));
                draw(image, camera, grass, meshOf(BeastShapes::Box), plate);
            }
            std::printf("%d: %s\n", from + column, move.name);
        }
        writePng(argv[1], image, SS);
        return 0;
    }
    // --boss: the solo dungeon's boss in its moves (columns), from the front, the side and behind (rows).
    if (argc > 2 && !std::strcmp(argv[2], "--boss")) {
        struct Shown {
            uint8_t state;
            float t, moving;
            const char* name;
        };
        const Shown moves[] = {{Net::BossState::Walking, 0.4f, 0.0f, "standing"}, {Net::BossState::Walking, 0.4f, 1.0f, "walking"}, {Net::BossState::Roar, 0.5f, 0.0f, "roar"},
                               {Net::BossState::Spread, 0.6f, 0.0f, "wings up"},  {Net::BossState::Charge, 0.5f, 1.0f, "charge"},   {Net::BossState::Asleep, 1.0f, 0.0f, "asleep"},
                               {Net::BossState::Rear, 0.8f, 0.0f, "rearing"},     {Net::BossState::Leap, 0.2f, 0.0f, "leap"},       {Net::BossState::Coil, 0.5f, 0.0f, "coil"},
                               {Net::BossState::Dazed, 0.5f, 0.0f, "dazed"}};
        const int all = static_cast<int>(sizeof(moves) / sizeof(moves[0])), rows = 3;
        const int from = argc > 3 ? std::clamp(std::atoi(argv[3]), 0, all - 1) : 0;
        const int columns = argc > 4 ? std::clamp(std::atoi(argv[4]), 1, all - from) : all - from;
        constexpr int SS = 2, Cell = 420;
        Image image(columns * Cell * SS, rows * Cell * SS, glm::vec3(0.55f, 0.7f, 0.85f));
        const Texture grass;
        const std::vector<BossLook::BossPart>& body = BossLook::bossBody().parts;
        for (int column = 0; column < columns; column++) {
            const Shown& move = moves[from + column];
            BossLook::Doing doing;
            doing.state = move.state;
            doing.t = move.t;
            doing.time = 1.2f;
            doing.phase = 0.6f;
            doing.moving = move.moving;
            float pose[BossLook::PoseCount];
            float rate = 0.0f, wingRate = 0.0f;
            BossLook::wantPose(doing, pose, rate, wingRate);
            for (int row = 0; row < rows; row++) {
                const glm::vec3 target(0.3f, 1.9f, 0.0f);
                const glm::vec3 way = row == 0 ? glm::vec3(1.0f, 0.2f, 0.6f) : row == 1 ? glm::vec3(0.1f, 0.12f, 1.0f) : glm::vec3(-0.8f, 0.5f, -0.6f);
                const glm::vec3 eye = target + glm::normalize(way) * 11.0f;
                const Camera camera{glm::perspective(glm::radians(30.0f), 1.0f, 0.05f, 400.0f) * glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f)), column * Cell * SS, row * Cell * SS,
                                    Cell * SS, Cell * SS};
                size_t at = 0;
                BossLook::frames(doing, pose, [&](const glm::mat4& frame, const glm::vec3& size, bool visible) {
                    const size_t i = at++;
                    if (!visible) return;
                    const size_t tail = body.size() + BossLook::Tentacles * BossLook::TentacleSegments, stars = tail + BossLook::TailStrands * BossLook::TailSegments;
                    const char* texture = i < body.size() ? body[i].texture : i < tail ? BossLook::Tentacle : i < stars ? BossLook::Mane : BossLook::Star;
                    const int shape = i < body.size() ? BossLook::shapeOf(body[i]) : i < stars ? static_cast<int>(BeastShapes::TentaclePiece) : static_cast<int>(BeastShapes::Box);
                    draw(image, camera, textureOf(texture), meshOf(shape), frame * glm::scale(glm::mat4(1.0f), size));
                });
                const glm::mat4 plate = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.02f, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(10.0f, 0.04f, 10.0f));
                draw(image, camera, grass, meshOf(BeastShapes::Box), plate);
            }
            std::printf("%d: %s\n", from + column, move.name);
        }
        writePng(argv[1], image, SS);
        return 0;
    }
    // The numbers, and what must hold: at rest the pose leaves every head and neck part where the look has it, each head part
    // keeps its place on the skull, and on the ground no head goes under it.
    int bad = 0, far = 0;
    std::printf("%-20s %5s %5s %6s %6s %6s %6s %6s %s\n", "animal", "own", "rod", "length", "neck", "head", "longer", "mouth", "idle");
    for (int s = 0; s < total; s++) {
        const uint8_t species = static_cast<uint8_t>(s);
        if (!drawnHere(species)) continue;
        const SpeciesLook& look = lookOf(species);
        const Gait::Rig& rig = rigOf(species);
        std::vector<glm::mat4> bones;
        glm::vec3 breathe;
        float rodLength = 0.0f;
        Gait::Motion motion;
        Gait::pose(rig, motion, bones, breathe, rodLength);
        for (size_t i = 0; i < look.count; i++) {
            if (rig.role[i] != Gait::Head && rig.role[i] != Gait::Neck) continue;
            // (The head may be carried tipped at rest, about the back of its skull. A standing body's breath lifts it by a hair.)
            const glm::vec3 from = rig.role[i] == Gait::Head ? rig.neck.poll : look.parts[i].offset;
            const glm::vec3 at = glm::vec3(bones[i] * glm::vec4(from, 1.0f));
            if (glm::length(at - from) > 0.02f) {
                std::printf("  %s: part %zu is off by %.3f at rest\n", nameOf(species).c_str(), i, glm::length(at - from));
                bad++;
            }
        }
        motion.graze = 1.0f;
        Gait::pose(rig, motion, bones, breathe, rodLength);
        const float mouth = lowestHead(look, rig, bones);
        if (mouth < -0.02f) {
            std::printf("  %s: its head goes %.3f under the ground\n", nameOf(species).c_str(), -mouth);
            bad++;
        }
        if (mouth > 0.25f) far++;
        // Standing, every foot is on the ground and none under it.
        motion = Gait::Motion();
        Gait::pose(rig, motion, bones, breathe, rodLength);
        float lowest = 1.0e9f, lookLowest = 1.0e9f;
        for (size_t i = 0; i < look.count; i++) {
            if (rig.role[i] != Gait::Leg && rig.role[i] != Gait::LowerLeg && rig.role[i] != Gait::Cannon && rig.role[i] != Gait::Foot) continue;
            const Part& leg = look.parts[i];
            const glm::mat4 m = bones[i] * glm::translate(glm::mat4(1.0f), leg.offset);
            lowest = std::min(lowest, (m * glm::vec4(0.0f, -0.5f * leg.size.y, 0.0f, 1.0f)).y);
            lookLowest = std::min(lookLowest, leg.offset.y - 0.5f * leg.size.y);
        }
        // (Some looks set their feet in the ground to begin with.)
        if (std::fabs(lowest - lookLowest) > 0.05f) {
            std::printf("  %s: its feet stand %.3f off the ground\n", nameOf(species).c_str(), lowest);
            bad++;
        }
        int own = 0;
        for (size_t i = 0; i < look.count; i++) own += rig.role[i] == Gait::Neck ? 1 : 0;
        static const char* idles[] = {"graze", "sniff", "peck", "snap"};
        std::printf("%-20s %5d %5s %6.2f %6.0f %6.0f %6.2f %6.2f %s\n", nameOf(species).c_str(), own, rig.neck.rod >= 0 ? "yes" : "-", rig.neck.length, glm::degrees(rig.neck.neckTurn),
                    glm::degrees(rig.neck.headTurn), rig.neck.stretch, mouth, idles[rig.idle]);
    }
    // A hybrid's head goes on its body's neck: whichever kinds, it goes under the ground nowhere.
    int hybrids = 0;
    for (int body = 0; body < total; body += 3) {
        for (int head = 1; head < total; head += 7) {
            const uint8_t b = static_cast<uint8_t>(body), h = static_cast<uint8_t>(head);
            if (b == h || !drawnHere(b) || !drawnHere(h)) continue;
            const SpeciesLook& look = lookFor(b, h, Breeding::NoHead, Breeding::NoHead);
            const Gait::Rig& rig = rigFor(b, h, Breeding::NoHead, Breeding::NoHead);
            if (!rig.walks || rig.role.size() != look.count) continue;
            std::vector<glm::mat4> bones;
            glm::vec3 breathe;
            float rodLength = 0.0f;
            Gait::Motion motion;
            Gait::pose(rig, motion, bones, breathe, rodLength);
            // (A big head on a small low body may reach under the ground as it is: going down must not take it farther.)
            const float atRest = lowestHead(look, rig, bones);
            motion.graze = 1.0f;
            Gait::pose(rig, motion, bones, breathe, rodLength);
            hybrids++;
            const float mouth = lowestHead(look, rig, bones);
            // (And a hybrid given wings wears them on its own body.)
            const Part& hybridTorso = look.parts[rig.torso];
            const BeastShapes::Mesh& hybridMesh = meshOf(BeastShapes::shapeFor(hybridTorso.size, false, hybridTorso.texture != nullptr ? hybridTorso.texture : "", hybridTorso.segment));
            for (size_t i = 0; i < look.count; i++) {
                const Part& w = look.parts[i];
                if (!Hybrid::wing(w, hybridTorso, rig.role[i])) continue;
                const float side = w.offset.z < 0.0f ? -1.0f : 1.0f;
                const glm::vec3 edge = w.offset - glm::vec3(0.0f, 0.2f * w.size.y, side * (0.5f * w.size.z + 0.01f));
                if (!insideMesh(hybridMesh, (edge - hybridTorso.offset) / hybridTorso.size)) {
                    std::printf("  %s with the head of %s: a wing does not touch its body\n", nameOf(b).c_str(), nameOf(h).c_str());
                    bad++;
                    break;
                }
            }
            if (!std::isfinite(mouth) || mouth < std::min(atRest, 0.0f) - 0.06f) {
                std::printf("  %s with the head of %s: its head goes %.3f under the ground\n", nameOf(b).c_str(), nameOf(h).c_str(), -mouth);
                bad++;
            }
        }
    }
    std::printf("%d hybrids tried\n", hybrids);
    // What has legs under it must walk on them: a part that the rig takes for a leg of its own stops it walking.
    int walkers = 0;
    for (int s = 0; s < total; s++) {
        const uint8_t species = static_cast<uint8_t>(s);
        const SpeciesLook& look = lookOf(species);
        if (look.parts == nullptr || Chickens::bird(species) || Chickens::seaAnimal(species) || species == Net::Species::Frog || Npc::person(species)) continue;
        if (drawnHere(species)) {
            walkers++;
            continue;
        }
        // (Rigged again here from the bare look: a snake or a worm has no legs to walk on.)
        int upright = 0;
        for (size_t i = 0; i < look.count; i++) {
            upright += look.parts[i].leg != 0 && look.parts[i].size.y >= 1.5f * std::max(look.parts[i].size.x, look.parts[i].size.z) ? 1 : 0;
        }
        if (upright >= 2) {
            std::printf("  %s: it has legs, and does not walk\n", nameOf(species).c_str());
            bad++;
        }
    }
    std::printf("%d walkers\n", walkers);
    // Every leg goes into the body, standing and all through its step: the middle of the top of each leg's top part is inside
    // the torso's own mesh (or inside what else of the body is over it, a chest or a hump is not counted: this is the strict test).
    int loose = 0;
    for (int s = 0; s < total; s++) {
        const uint8_t species = static_cast<uint8_t>(s);
        if (!drawnHere(species)) continue;
        const SpeciesLook& look = lookOf(species);
        const Gait::Rig& rig = rigOf(species);
        const Part& torso = look.parts[rig.torso];
        const BeastShapes::Mesh& mesh = meshOf(BeastShapes::shapeFor(torso.size, false, torso.texture != nullptr ? torso.texture : "", torso.segment));
        std::vector<int> looseLegs(rig.hip.size(), 0);
        std::vector<glm::mat4> bones;
        glm::vec3 breathe;
        float rodLength = 0.0f;
        for (int step = 0; step < 9; step++) {
            Gait::Motion motion;
            if (step > 0) {
                motion.phase = 6.2831853f * static_cast<float>(step - 1) / 8.0f;
                motion.moving = 1.0f;
            }
            Gait::pose(rig, motion, bones, breathe, rodLength);
            const glm::mat4 toTorso = glm::inverse(bones[rig.torso] * glm::translate(glm::mat4(1.0f), torso.offset) * glm::scale(glm::mat4(1.0f), torso.size));
            for (size_t i = 0; i < look.count; i++) {
                const int l = rig.leg[i];
                if (l < 0 || rig.role[i] != Gait::Leg) continue;
                const Part& leg = look.parts[i];
                // (A leg's top part only: a foot or a shin of a leg in several parts does not reach up here.)
                if (std::fabs(leg.offset.y + 0.5f * leg.size.y - rig.hip[l].y) > 0.001f) continue;
                const glm::vec3 top = glm::vec3(toTorso * bones[i] * glm::vec4(rig.hip[l] - glm::vec3(0.0f, 0.02f * leg.size.y, 0.0f), 1.0f));
                if (insideMesh(mesh, top)) continue;
                // (Or into another part of the body it hangs from: a spider's legs are on its front part, not its abdomen.)
                bool onBody = false;
                const glm::vec3 hip = glm::vec3(bones[i] * glm::vec4(rig.hip[l] - glm::vec3(0.0f, 0.02f * leg.size.y, 0.0f), 1.0f));
                for (size_t j = 0; j < look.count && !onBody; j++) {
                    if (static_cast<int>(j) == rig.torso || rig.role[j] != Gait::Body || look.parts[j].saddle) continue;
                    const glm::vec3 at = glm::vec3(glm::inverse(bones[j]) * glm::vec4(hip, 1.0f)) - look.parts[j].offset;
                    // (Within the leg's own thickness of it: a spider's thin leg stands on the end of its upper part.)
                    onBody = glm::all(glm::lessThanEqual(glm::abs(at), 0.5f * look.parts[j].size + glm::vec3(std::max(leg.size.x, leg.size.z))));
                }
                if (!onBody) looseLegs[static_cast<size_t>(l)] = 1;
            }
        }
        int count = 0;
        for (const int isLoose : looseLegs) count += isLoose;
        if (count > 0) {
            std::printf("  %s: %d of its %zu legs do not reach into its body\n", nameOf(species).c_str(), count, rig.hip.size());
            loose++;
        }
    }
    std::printf("%d walkers with loose legs\n", loose);
    // A tail's root and a wing's inner edge are in the body, too.
    int looseTails = 0, looseWings = 0;
    for (int s = 0; s < total; s++) {
        const uint8_t species = static_cast<uint8_t>(s);
        if (!drawnHere(species)) continue;
        const SpeciesLook& look = lookOf(species);
        const Gait::Rig& rig = rigOf(species);
        const Part& torso = look.parts[rig.torso];
        const BeastShapes::Mesh& mesh = meshOf(BeastShapes::shapeFor(torso.size, false, torso.texture != nullptr ? torso.texture : "", torso.segment));
        const auto inBody = [&](glm::vec3 point) {
            return insideMesh(mesh, (point - torso.offset) / torso.size);
        };
        if (rig.tailChain && !inBody(rig.tailJoint[0])) {
            std::printf("  %s: its tail starts off its body\n", nameOf(species).c_str());
            looseTails++;
        }
        // Walking down the tail from its root, where it first leaves the body: out at the back of it, not under the belly.
        if (rig.tailChain) {
            std::vector<glm::mat4> bones;
            glm::vec3 breathe;
            float rodLength = 0.0f;
            Gait::pose(rig, Gait::Motion(), bones, breathe, rodLength);
            bool checked = false;
            for (size_t i = 0; i < look.count && !checked; i++) {
                if (rig.role[i] != Gait::Tail || rig.tailLink[i] != 0 || look.parts[i].segment == 11 || look.parts[i].size.x < 2.0f * look.parts[i].size.y) continue;
                checked = true;
                const glm::vec3 root = rig.tailJoint[0];
                const float length = look.parts[i].size.x;
                for (int step = 0; step <= 20; step++) {
                    const glm::vec3 at = glm::vec3(bones[i] * glm::vec4(root - glm::vec3(length * static_cast<float>(step) / 20.0f, 0.0f, 0.0f), 1.0f));
                    if (inBody(at)) continue;
                    if (at.x > torso.offset.x - 0.36f * torso.size.x) {
                        std::printf("  %s: its tail comes out of its body at %.2f %.2f, not at its back\n", nameOf(species).c_str(), at.x, at.y);
                        looseTails++;
                    }
                    break;
                }
            }
        }
        for (size_t i = 0; i < look.count; i++) {
            const Part& p = look.parts[i];
            if (!Hybrid::wing(p, torso, rig.role[i])) continue;
            const float side = p.offset.z < 0.0f ? -1.0f : 1.0f;
            // (The wing's inner edge, or a folded wing's inner face a hair in from it, low down where it lies on the flank.)
            const glm::vec3 edge = p.offset - glm::vec3(0.0f, 0.2f * p.size.y, side * (0.5f * p.size.z + 0.01f));
            if (!inBody(edge)) {
                std::printf("  %s: a wing does not touch its body (part %zu at %.2f %.2f %.2f, size %.2f %.2f %.2f)\n", nameOf(species).c_str(), i, p.offset.x, p.offset.y, p.offset.z, p.size.x, p.size.y, p.size.z);
                looseWings++;
                break;
            }
        }
    }
    // Nothing the look had as a tail is left buried in the rump with its end hanging out under the belly.
    for (int s = 0; s < total; s++) {
        const uint8_t species = static_cast<uint8_t>(s);
        if (!drawnHere(species)) continue;
        const SpeciesLook& look = lookOf(species);
        const Gait::Rig& rig = rigOf(species);
        const Part& torso = look.parts[rig.torso];
        for (size_t i = 0; i < look.count; i++) {
            const Part& p = look.parts[i];
            if (p.head || p.leg != 0 || p.saddle || static_cast<int>(i) == rig.torso || rig.role[i] != Gait::Body) continue;
            const bool hangsOut = p.offset.y - 0.5f * p.size.y < torso.offset.y - 0.5f * torso.size.y - 0.02f;
            const bool longThin = p.size.y >= 2.5f * std::max(p.size.x, p.size.z);
            if (hangsOut && longThin && std::fabs(p.offset.z) < 0.01f && p.offset.x < torso.offset.x) {
                std::printf("  %s: part %zu hangs out under its belly at %.2f %.2f (size %.2f %.2f %.2f)\n", nameOf(species).c_str(), i, p.offset.x, p.offset.y, p.size.x, p.size.y, p.size.z);
                looseTails++;
            }
        }
    }
    std::printf("%d loose tails, %d loose wings\n", looseTails, looseWings);
    // Nothing floats: every part is joined, box to box, to the rest of the animal. And no tail goes under the ground.
    int floaters = 0;
    for (int s = 0; s < total; s++) {
        const uint8_t species = static_cast<uint8_t>(s);
        if (!drawnHere(species)) continue;
        const SpeciesLook& look = lookOf(species);
        const Gait::Rig& rig = rigOf(species);
        std::vector<glm::mat4> bones;
        glm::vec3 breathe;
        float rodLength = 0.0f;
        Gait::pose(rig, Gait::Motion(), bones, breathe, rodLength);
        std::vector<glm::vec3> low(look.count), high(look.count);
        float tailLowest = 1.0e9f;
        for (size_t i = 0; i < look.count; i++) {
            // (The torso by what it fills: a box's corner there is empty air.)
            const glm::vec3 half = 0.5f * Gait::neckSized(rig, i, look.parts[i].size, rodLength) * (static_cast<int>(i) == rig.torso ? 0.7f : 1.0f);
            const glm::mat4 m = bones[i] * glm::translate(glm::mat4(1.0f), look.parts[i].offset);
            low[i] = glm::vec3(1.0e9f);
            high[i] = glm::vec3(-1.0e9f);
            for (const float dx : {-1.0f, 1.0f}) {
                for (const float dy : {-1.0f, 1.0f}) {
                    for (const float dz : {-1.0f, 1.0f}) {
                        const glm::vec3 at = glm::vec3(m * glm::vec4(half * glm::vec3(dx, dy, dz), 1.0f));
                        low[i] = glm::min(low[i], at);
                        high[i] = glm::max(high[i], at);
                    }
                }
            }
            if (rig.role[i] == Gait::Tail) tailLowest = std::min(tailLowest, low[i].y);
        }
        if (tailLowest < -0.02f) {
            std::printf("  %s: its tail goes %.2f under the ground\n", nameOf(species).c_str(), -tailLowest);
            bad++;
        }
        std::vector<char> joined(look.count, 0);
        joined[rig.torso] = 1;
        // (A tail meets the rump at its surface, which is out at the box's end there: not by the 70 % box the rest are held to.)
        const Part& body = look.parts[rig.torso];
        for (size_t i = 0; i < look.count; i++) {
            if (rig.role[i] == Gait::Tail && high[i].x > body.offset.x - 0.5f * body.size.x - 0.03f) joined[i] = 1;
            // (A wing lies on the flank, tested on the body's own mesh above.)
            if (Hybrid::wing(look.parts[i], body, rig.role[i])) joined[i] = 1;
        }
        for (bool grew = true; grew;) {
            grew = false;
            for (size_t i = 0; i < look.count; i++) {
                if (joined[i] || look.parts[i].saddle) continue;
                for (size_t j = 0; j < look.count && !joined[i]; j++) {
                    if (joined[j] && glm::all(glm::lessThanEqual(low[i], high[j] + glm::vec3(0.015f))) && glm::all(glm::lessThanEqual(low[j], high[i] + glm::vec3(0.015f)))) {
                        joined[i] = 1;
                        grew = true;
                    }
                }
            }
        }
        for (size_t i = 0; i < look.count; i++) {
            if (joined[i] || look.parts[i].saddle) continue;
            const char* texture = look.parts[i].texture != nullptr ? look.parts[i].texture : "";
            std::printf("  %s: part %zu floats (role %d at %.2f %.2f %.2f, size %.2f %.2f %.2f, %s)\n", nameOf(species).c_str(), i, rig.role[i], look.parts[i].offset.x, look.parts[i].offset.y, look.parts[i].offset.z, look.parts[i].size.x, look.parts[i].size.y, look.parts[i].size.z, texture);
            floaters++;
        }
    }
    std::printf("%d floating parts\n", floaters);
    bad += floaters;
    bad += looseTails + looseWings;
    std::printf("%d walkers with loose legs\n", loose);
    std::printf("arched tails:");
    for (int s = 0; s < total; s++) {
        if (drawnHere(static_cast<uint8_t>(s)) && rigOf(static_cast<uint8_t>(s)).tailArch) std::printf(" %s,", nameOf(static_cast<uint8_t>(s)).c_str());
    }
    std::printf("%c", 10);
    // What it costs to draw them.
    size_t mostTriangles = 0, allTriangles = 0, kinds = 0;
    std::string heaviest;
    for (int s = 0; s < total; s++) {
        const uint8_t species = static_cast<uint8_t>(s);
        if (!drawnHere(species)) continue;
        const SpeciesLook& look = lookOf(species);
        size_t triangles = 0;
        for (size_t i = 0; i < look.count; i++) {
            const Part& part = look.parts[i];
            if (part.saddle) continue;
            triangles += meshOf(BeastShapes::shapeFor(part.size, part.leg != 0, part.texture != nullptr ? part.texture : "", part.segment)).triangles();
        }
        allTriangles += triangles;
        kinds++;
        if (triangles > mostTriangles) {
            mostTriangles = triangles;
            heaviest = nameOf(species);
        }
    }
    std::printf("triangles an animal: %zu on average, %zu at most (%s)\n", kinds > 0 ? allTriangles / kinds : 0, mostTriangles, heaviest.c_str());
    bad += loose;
    std::printf("%d problems; %d mouths stop over 0.25 m off the ground\n", bad, far);

    // --parts NAME: every part of it as its look ends up, for finding out why it looks as it does.
    if (argc > 3 && !std::strcmp(argv[2], "--parts")) {
        for (int s = 0; s < total; s++) {
            if (nameOf(static_cast<uint8_t>(s)) != argv[3]) continue;
            const SpeciesLook& look = lookOf(static_cast<uint8_t>(s));
            const Gait::Rig& rig = rigOf(static_cast<uint8_t>(s));
            std::printf("%s: walks %d, tail chain %d (%d pieces, arch %d)\n", argv[3], rig.walks ? 1 : 0, rig.tailChain ? 1 : 0, rig.tailPieces, rig.tailArch ? 1 : 0);
            for (size_t i = 0; i < look.count; i++) {
                const Part& p = look.parts[i];
                std::printf("  %2zu role %2d seg %2d at %6.2f %6.2f %6.2f size %5.2f %5.2f %5.2f %s\n", i, i < rig.role.size() ? rig.role[i] : -1, p.segment, p.offset.x, p.offset.y, p.offset.z, p.size.x, p.size.y, p.size.z, p.texture != nullptr ? p.texture : "");
            }
        }
        return 0;
    }
    std::vector<uint8_t> shown;
    // --page N: every walker standing, 72 to a page, to look over them all (their names printed, by row).
    const bool monsters = argc > 3 && !std::strcmp(argv[2], "--monsters");
    const bool page = (argc > 3 && !std::strcmp(argv[2], "--page")) || monsters;
    const int PerRow = monsters ? 5 : 8, PerPage = monsters ? 30 : 72;
    if (page) {
        int at = 0;
        for (int s = 0; s < total; s++) {
            if (!drawnHere(static_cast<uint8_t>(s)) || (monsters && !monsterKind(static_cast<uint8_t>(s)))) continue;
            if (at / PerPage == std::atoi(argv[3])) {
                if (at % PerRow == 0) std::printf("\nrow %d:", at % PerPage / PerRow);
                std::printf(" %s,", nameOf(static_cast<uint8_t>(s)).c_str());
                shown.push_back(static_cast<uint8_t>(s));
            }
            at++;
        }
        std::printf("\n");
    }
    // --walk NAME ...: a step of each, in five stages, in place of its head poses.
    const bool walk = argc > 2 && !std::strcmp(argv[2], "--walk");
    // --hybrid BODY HEAD TAIL WINGS: a hybrid, its head poses (- for the body's own).
    const bool hybrid = argc > 6 && !std::strcmp(argv[2], "--hybrid");
    uint8_t hybridHead = Breeding::NoHead, hybridTail = Breeding::NoHead, hybridWings = Breeding::NoHead;
    if (hybrid) {
        for (int s = 0; s < total; s++) {
            const std::string name = nameOf(static_cast<uint8_t>(s));
            if (name == argv[3]) shown.push_back(static_cast<uint8_t>(s));
            if (name == argv[4]) hybridHead = static_cast<uint8_t>(s);
            if (name == argv[5]) hybridTail = static_cast<uint8_t>(s);
            if (name == argv[6]) hybridWings = static_cast<uint8_t>(s);
        }
    }
    for (int a = walk ? 3 : 2; a < argc && !page && !hybrid; a++) {
        for (int s = 0; s < total; s++) {
            if (nameOf(static_cast<uint8_t>(s)) == argv[a] && drawnHere(static_cast<uint8_t>(s))) shown.push_back(static_cast<uint8_t>(s));
        }
    }
    if (shown.empty()) {
        for (const uint8_t species : {Net::Species::Cow, Net::Species::Horse, Net::Species::Sheep, Net::Species::Pig, Net::Species::Wolf, Net::Species::Chicken}) shown.push_back(species);
    }
    constexpr int SS = 2;
    const int Poses = page ? 1 : 5, Cell = page && !monsters ? 210 : 340;
    const int across_ = page ? PerRow : Poses, down_ = page ? (static_cast<int>(shown.size()) + PerRow - 1) / PerRow : static_cast<int>(shown.size());
    Image image(across_ * Cell * SS, std::max(down_, 1) * Cell * SS, glm::vec3(0.55f, 0.7f, 0.85f));
    const Texture grass;
    for (size_t row = 0; row < shown.size(); row++) {
        const uint8_t species = shown[row];
        const SpeciesLook& look = hybrid ? lookFor(species, hybridHead, hybridTail, hybridWings) : lookOf(species);
        const Gait::Rig& rig = hybrid ? rigFor(species, hybridHead, hybridTail, hybridWings) : rigOf(species);
        glm::vec3 low(1.0e9f), high(-1.0e9f);
        for (size_t i = 0; i < look.count; i++) {
            low = glm::min(low, look.parts[i].offset - 0.5f * look.parts[i].size);
            high = glm::max(high, look.parts[i].offset + 0.5f * look.parts[i].size);
        }
        const float across = std::max(high.x - low.x + 0.4f, high.y + 0.3f) * (std::getenv("HIILI_SHEET_FLY") != nullptr ? 1.5f : 1.0f);
        const glm::vec3 target(0.5f * (low.x + high.x) + 0.1f, 0.42f * across - 0.05f, 0.0f);
        for (int column = 0; column < Poses; column++) {
            Gait::Motion motion;
            if (column == 1) motion.graze = 0.5f;
            if (column == 2) motion.graze = 1.0f;
            if (column == 3) {
                motion.lookYaw = glm::radians(38.0f);
                motion.lookPitch = glm::radians(6.0f);
            }
            if (column == 4) motion.lowered = 1.0f;
            if (walk) {
                motion = Gait::Motion();
                motion.moving = 1.0f;
                motion.phase = 6.2831853f * static_cast<float>(column) / static_cast<float>(Poses);
            }
            std::vector<glm::mat4> bones;
            glm::vec3 breathe;
            float rodLength = 0.0f;
            Gait::pose(rig, motion, bones, breathe, rodLength);
            const float distance = across * 0.62f / std::tan(glm::radians(15.0f));
            // (HIILI_SHEET_BEHIND set: from behind and to the side, where the rump and the tail show.)
            const glm::vec3 eye = target + glm::normalize(std::getenv("HIILI_SHEET_BEHIND") != nullptr ? glm::vec3(-1.0f, 0.1f, 0.55f) : glm::vec3(0.45f, 0.12f, 1.0f)) * distance;
            const glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::mat4 proj = glm::perspective(glm::radians(30.0f), 1.0f, 0.05f, 400.0f);
            const int atX = page ? static_cast<int>(row) % PerRow : column, atY = page ? static_cast<int>(row) / PerRow : static_cast<int>(row);
            const Camera camera{proj * view, atX * Cell * SS, atY * Cell * SS, Cell * SS, Cell * SS};
            // (HIILI_SHEET_FLY set: in the air, its wings opening in the first two stages and beating in the rest.)
            const bool flying = std::getenv("HIILI_SHEET_FLY") != nullptr;
            const float openBy = column == 0 ? 0.0f : column == 1 ? 0.5f : 1.0f;
            const float beatAt = 6.2831853f * static_cast<float>(column) / static_cast<float>(Poses);
            const std::vector<char>& wingsOf = wingParts(look, rig);
            for (size_t i = 0; i < look.count; i++) {
                const Part& part = look.parts[i];
                if (part.saddle) continue;
                const glm::vec3 size = Gait::neckSized(rig, i, part.size, rodLength);
                const glm::mat4 beat = flying && i < wingsOf.size() && wingsOf[i] ? wingBeat(part, openBy, beatAt) : glm::mat4(1.0f);
                const glm::mat4 model = bones[i] * beat * glm::translate(glm::mat4(1.0f), part.offset) * glm::scale(glm::mat4(1.0f), size);
                draw(image, camera, textureOf(partTexture(part, 0, false)), meshOf(BeastShapes::shapeFor(part.size, part.leg != 0, part.texture != nullptr ? part.texture : "", part.segment)), model);
            }
            // The ground: a dark plate, so a mouth's reach shows.
            const glm::mat4 plate = glm::translate(glm::mat4(1.0f), glm::vec3(target.x, -0.02f, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(across * 2.0f, 0.04f, across));
            draw(image, camera, grass, meshOf(BeastShapes::Box), plate);
        }
    }
    writePng(argv[1], image, SS);
    return bad == 0 ? 0 : 1;
}
