// hiili_waterview: the ground and the water round a point of a saved world as a picture, with no window, no GPU and no game: a
// software rasterizer over Terrain::buildChunkMesh and Terrain::buildWaterMesh. The ground is shaded by its slope (earth
// brown where dug steep, grey-green flat), poured water is blended over it in blue (falls lighter), so a gap between water and
// where it runs to shows as ground. Lets the water run --steps first, a bucket's stream poured at --stream X Y Z meanwhile.
//
//   hiili_waterview --load PATH --out OUT.png --eye X Y Z --at X Y Z [--steps N] [--stream X Y Z] [--fov DEG] [--size W H]
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace Tomulo;
using namespace Tomulo::Terrain;

namespace {
    struct Image {
        int width = 0;
        int height = 0;
        std::vector<glm::vec3> colour;
        std::vector<float> depth;
    };
    void writePng(const std::string& path, const Image& image) {
        const int width = image.width, height = image.height;
        std::vector<uint8_t> raw;
        raw.reserve(static_cast<size_t>(height) * (static_cast<size_t>(width) * 3 + 1));
        const auto encode = [](float v) { return static_cast<uint8_t>(std::clamp(std::pow(std::clamp(v, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f + 0.5f, 0.0f, 255.0f)); };
        for (int y = 0; y < height; y++) {
            raw.push_back(0);
            for (int x = 0; x < width; x++) {
                const glm::vec3 c = image.colour[static_cast<size_t>(y) * width + x];
                raw.push_back(encode(c.x));
                raw.push_back(encode(c.y));
                raw.push_back(encode(c.z));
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
        const auto chunk = [&](const char* kind, const std::vector<uint8_t>& data) {
            const uint32_t size = static_cast<uint32_t>(data.size());
            const uint8_t sizeBytes[4] = {static_cast<uint8_t>(size >> 24), static_cast<uint8_t>(size >> 16), static_cast<uint8_t>(size >> 8), static_cast<uint8_t>(size)};
            std::fwrite(sizeBytes, 1, 4, file);
            std::fwrite(kind, 1, 4, file);
            std::fwrite(data.data(), 1, data.size(), file);
            uint32_t crc = 0xffffffffu;
            for (int i = 0; i < 4; i++) crc = table[(crc ^ static_cast<uint8_t>(kind[i])) & 0xff] ^ (crc >> 8);
            for (uint8_t byte : data) crc = table[(crc ^ byte) & 0xff] ^ (crc >> 8);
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
}

int main(int argc, char** argv) {
    std::string loadPath, outPath = "waterview.png";
    glm::dvec3 eye(0.0), at(0.0, 0.0, 1.0), pour(0.0);
    bool stream = false;
    int steps = 0, width = 1280, height = 720;
    float fov = 70.0f;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--load") && i + 1 < argc) loadPath = argv[++i];
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) outPath = argv[++i];
        else if (!std::strcmp(argv[i], "--eye") && i + 3 < argc) { eye = {std::atof(argv[i + 1]), std::atof(argv[i + 2]), std::atof(argv[i + 3])}; i += 3; }
        else if (!std::strcmp(argv[i], "--at") && i + 3 < argc) { at = {std::atof(argv[i + 1]), std::atof(argv[i + 2]), std::atof(argv[i + 3])}; i += 3; }
        else if (!std::strcmp(argv[i], "--stream") && i + 3 < argc) { pour = {std::atof(argv[i + 1]), std::atof(argv[i + 2]), std::atof(argv[i + 3])}; stream = true; i += 3; }
        else if (!std::strcmp(argv[i], "--steps") && i + 1 < argc) steps = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--fov") && i + 1 < argc) fov = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--size") && i + 2 < argc) { width = std::atoi(argv[i + 1]); height = std::atoi(argv[i + 2]); i += 2; }
        else {
            std::fprintf(stderr, "usage: hiili_waterview --load PATH --out OUT.png --eye X Y Z --at X Y Z [--steps N] [--stream X Y Z] [--fov DEG] [--size W H]\n");
            return 2;
        }
    }
    auto field = std::make_unique<Field>(DefaultSeed);
    std::string error;
    if (loadPath.empty() || !field->load(loadPath, error)) {
        std::fprintf(stderr, "%s: %s\n", loadPath.c_str(), error.c_str());
        return 2;
    }
    field->setWaterFlow(true);
    field->wakeAllWater();
    Edit edit;
    for (int step = 0; step < steps; step++) {
        if (stream) {
            Edit poured;
            field->place(Water, PlaceRadius, pour, glm::vec3(0.0f, 1.0f, 0.0f), 1u << 24, poured);
        }
        field->flow(FlowBudget, edit);
        Edit slump;
        field->slump(SlumpBudget, slump);
    }
    Image image;
    image.width = width;
    image.height = height;
    image.colour.assign(static_cast<size_t>(width) * height, glm::vec3(0.55f, 0.7f, 0.9f));
    image.depth.assign(static_cast<size_t>(width) * height, 1.0e9f);
    // The camera: looking from eye at at; the scene in coordinates relative to eye (float keeps them small).
    const glm::vec3 forward = glm::normalize(glm::vec3(at - eye));
    const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 up = glm::cross(right, forward);
    const float focal = 0.5f * static_cast<float>(height) / std::tan(glm::radians(fov) * 0.5f);
    const glm::vec3 sun = glm::normalize(glm::vec3(0.4f, 0.8f, 0.3f));
    // Clips a triangle against the near plane and rasterizes it; shade gives each pixel's colour, blend mixes it over what is
    // there (water) instead of writing it (ground), not writing depth.
    auto draw = [&](const glm::vec3 tri[3], const glm::vec3& colour, float alpha) {
        glm::vec3 v[3];
        for (int k = 0; k < 3; k++) v[k] = glm::vec3(glm::dot(tri[k], right), glm::dot(tri[k], up), glm::dot(tri[k], forward));
        if (v[0].z < 0.05f || v[1].z < 0.05f || v[2].z < 0.05f) return;
        glm::vec2 s[3];
        for (int k = 0; k < 3; k++) s[k] = glm::vec2(0.5f * width + focal * v[k].x / v[k].z, 0.5f * height - focal * v[k].y / v[k].z);
        auto edge = [](const glm::vec2& a, const glm::vec2& b, const glm::vec2& p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x); };
        const float area = edge(s[0], s[1], s[2]);
        if (std::fabs(area) < 1e-6f) return;
        const int minX = std::max(0, static_cast<int>(std::floor(std::min({s[0].x, s[1].x, s[2].x}))));
        const int maxX = std::min(width - 1, static_cast<int>(std::ceil(std::max({s[0].x, s[1].x, s[2].x}))));
        const int minY = std::max(0, static_cast<int>(std::floor(std::min({s[0].y, s[1].y, s[2].y}))));
        const int maxY = std::min(height - 1, static_cast<int>(std::ceil(std::max({s[0].y, s[1].y, s[2].y}))));
        for (int py = minY; py <= maxY; py++) {
            for (int px = minX; px <= maxX; px++) {
                const glm::vec2 p(px + 0.5f, py + 0.5f);
                const float w0 = edge(s[1], s[2], p) / area, w1 = edge(s[2], s[0], p) / area, w2 = edge(s[0], s[1], p) / area;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                const float z = 1.0f / (w0 / v[0].z + w1 / v[1].z + w2 / v[2].z);
                const size_t index = static_cast<size_t>(py) * width + px;
                if (z >= image.depth[index]) continue;
                if (alpha >= 1.0f) {
                    image.colour[index] = colour;
                    image.depth[index] = z;
                } else {
                    image.colour[index] = glm::mix(image.colour[index], colour, alpha);
                }
            }
        }
    };
    // The chunks within 28 m of the eye, from 12 m under it to 12 m over it.
    std::set<ChunkIndex> chunks;
    for (double dz = -28.0; dz <= 28.0; dz += 8.0) {
        for (double dx = -28.0; dx <= 28.0; dx += 8.0) {
            for (double dy = -16.0; dy <= 16.0; dy += 8.0) {
                const int x = static_cast<int>(std::floor((eye.x + dx - OriginX) / VoxelSize));
                const int y = static_cast<int>(std::floor((eye.y + dy - OriginY) / VoxelSize));
                const int z = static_cast<int>(std::floor((eye.z + dz - OriginZ) / VoxelSize));
                chunks.insert(Field::chunkOf(x, std::clamp(y, 0, SizeY - 1), z));
            }
        }
    }
    struct Translucent {
        glm::vec3 tri[3];
        glm::vec3 colour;
        float alpha;
    };
    std::vector<Translucent> water;
    size_t groundTriangles = 0;
    for (ChunkIndex chunk : chunks) {
        const glm::vec3 offset = glm::vec3(Field::chunkCorner(chunk) - eye);
        std::vector<MeshVertex> vertices;
        std::vector<uint32_t> indices;
        buildChunkMesh(*field, chunk, vertices, indices);
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            glm::vec3 tri[3];
            for (int k = 0; k < 3; k++) tri[k] = vertices[indices[i + k]].position + offset;
            glm::vec3 n = glm::cross(tri[1] - tri[0], tri[2] - tri[0]);
            if (glm::length(n) < 1e-9f) continue;
            n = glm::normalize(n);
            if (n.y < 0.0f && glm::dot(n, -tri[0]) < 0.0f) n = -n;
            const float slope = std::fabs(n.y);
            const glm::vec3 base = glm::mix(glm::vec3(0.45f, 0.3f, 0.18f), glm::vec3(0.42f, 0.48f, 0.38f), std::clamp((slope - 0.6f) / 0.35f, 0.0f, 1.0f));
            const float light = 0.35f + 0.65f * std::max(0.0f, glm::dot(n, sun) * (n.y < 0.0f ? -1.0f : 1.0f));
            draw(tri, base * light, 1.0f);
            groundTriangles++;
        }
        vertices.clear();
        indices.clear();
        buildWaterMesh(*field, chunk, vertices, indices);
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            Translucent t;
            for (int k = 0; k < 3; k++) t.tri[k] = vertices[indices[i + k]].position + offset;
            // (Falls, uv.x 0.5: lighter, the foam.)
            const bool fall = vertices[indices[i]].uv.x == 0.5f && vertices[indices[i + 1]].uv.x == 0.5f && vertices[indices[i + 2]].uv.x == 0.5f;
            t.colour = fall ? glm::vec3(0.75f, 0.88f, 1.0f) : glm::vec3(0.1f, 0.3f, 0.9f);
            t.alpha = fall ? 0.55f : 0.6f;
            water.push_back(t);
        }
    }
    // Water far to near (blended over what is behind it).
    std::sort(water.begin(), water.end(), [&](const Translucent& a, const Translucent& b) {
        return glm::dot(a.tri[0] + a.tri[1] + a.tri[2], forward) > glm::dot(b.tri[0] + b.tri[1] + b.tri[2], forward);
    });
    for (const Translucent& t : water) draw(t.tri, t.colour, t.alpha);
    writePng(outPath, image);
    std::printf("%s: %zu chunks, %zu ground triangles, %zu water triangles\n", outPath.c_str(), chunks.size(), groundTriangles, water.size());
    return 0;
}
