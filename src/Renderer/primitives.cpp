#include "primitives.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "Terrain/terrain.hpp"
#include "Game/building.hpp"
#include "Game/world.hpp"

namespace Tomulo {
    void Primitives::plane(float size, float uvRepeat, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        float h = size * 0.5f;
        glm::vec3 white(1.0f);
        glm::vec3 up(0.0f, 1.0f, 0.0f);
        // Counter clockwise when seen from above. The sampler repeats UVs beyond 1.0.
        vertices = {
            {{-h, 0.0f,  h}, white, {0.0f, uvRepeat}, up},
            {{ h, 0.0f,  h}, white, {uvRepeat, uvRepeat}, up},
            {{ h, 0.0f, -h}, white, {uvRepeat, 0.0f}, up},
            {{-h, 0.0f, -h}, white, {0.0f, 0.0f}, up}
        };
        indices = {0, 1, 2, 0, 2, 3};
    }
    // Adds an axis-aligned box. Each face is counter clockwise seen from outside. faceUV is the
    // (u0, v0, u1, v1) rectangle for the +X face (v down); all other faces use a small area around uv.
    static void addBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 center, glm::vec3 size, glm::vec2 uv, const glm::vec4* faceUV = nullptr, float spread = 0.1f, glm::vec3 tint = glm::vec3(1.0f), int mappedFace = 0) {
        struct Face { glm::vec3 normal, right, up; };
        // right x up = normal, so the corners below wind counter clockwise seen from outside.
        const Face faces[6] = {
            {{ 1, 0, 0}, { 0, 0, -1}, {0, 1, 0}},
            {{-1, 0, 0}, { 0, 0,  1}, {0, 1, 0}},
            {{ 0, 0, 1}, { 1, 0,  0}, {0, 1, 0}},
            {{ 0, 0,-1}, {-1, 0,  0}, {0, 1, 0}},
            {{ 0, 1, 0}, { 1, 0,  0}, {0, 0, -1}},
            {{ 0,-1, 0}, { 1, 0,  0}, {0, 0,  1}},
        };
        glm::vec3 half = size * 0.5f;
        glm::vec3 white = tint;
        for (int f = 0; f < 6; f++) {
            const Face& face = faces[f];
            glm::vec3 n = face.normal * glm::dot(glm::abs(face.normal), half);
            glm::vec3 r = face.right * glm::dot(glm::abs(face.right), half);
            glm::vec3 u = face.up * glm::dot(glm::abs(face.up), half);
            // Flat faces sample a small square around uv rather than a single point: zero texture
            // coordinate derivatives break anisotropic filtering on some drivers.
            const float e = spread;
            glm::vec2 bl = uv + glm::vec2(-e, e), br = uv + glm::vec2(e, e), tr = uv + glm::vec2(e, -e), tl = uv + glm::vec2(-e, -e);
            if (faceUV != nullptr && f == mappedFace) {
                bl = {faceUV->x, faceUV->w};
                br = {faceUV->z, faceUV->w};
                tr = {faceUV->z, faceUV->y};
                tl = {faceUV->x, faceUV->y};
            }
            uint32_t base = static_cast<uint32_t>(vertices.size());
            vertices.push_back({center + n - r - u, white, bl, face.normal});
            vertices.push_back({center + n + r - u, white, br, face.normal});
            vertices.push_back({center + n + r + u, white, tr, face.normal});
            vertices.push_back({center + n - r + u, white, tl, face.normal});
            for (uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u}) {
                indices.push_back(base + index);
            }
        }
    }
    void Primitives::humanoid(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // Middles of the atlas quadrants (u right, v down).
        const glm::vec2 body(0.75f, 0.25f);
        const glm::vec2 trousers(0.25f, 0.75f);
        const glm::vec2 accent(0.75f, 0.75f);
        const glm::vec4 face(0.0f, 0.0f, 0.5f, 0.5f);
        for (float side : {-1.0f, 1.0f}) {
            addBox(vertices, indices, {0.0f, 0.375f, 0.13f * side}, {0.2f, 0.75f, 0.2f}, trousers);
            addBox(vertices, indices, {0.04f, 0.05f, 0.13f * side}, {0.3f, 0.1f, 0.22f}, accent);
            addBox(vertices, indices, {0.0f, 1.08f, 0.36f * side}, {0.16f, 0.6f, 0.14f}, body);
        }
        addBox(vertices, indices, {0.0f, 1.075f, 0.0f}, {0.3f, 0.65f, 0.56f}, body);
        addBox(vertices, indices, {0.0f, 1.65f, 0.0f}, {0.42f, 0.42f, 0.42f}, body, &face);
        addBox(vertices, indices, {0.26f, 1.62f, 0.0f}, {0.1f, 0.08f, 0.08f}, accent);
    }
    void Primitives::coloredBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 center, glm::vec3 size, glm::vec2 uv, float spread, glm::vec3 tint) {
        addBox(vertices, indices, center, size, uv, nullptr, spread, tint);
    }
    namespace {
        // A cross section of a rounded part: its middle and half sizes along the two axes of its loft. shade darkens the
        // tint there (the folds and the undersides a torch or the sun would not reach).
        struct Ring {
            glm::vec3 center;
            float deep, across;
            float shade = 1.0f;
        };
        // How a loft is drawn. The sections lie in the plane of a and b; square is the exponent of the outline, 2 an
        // ellipse and higher toward a rectangle. A cell of the player atlas fills it from uv - spread to uv + spread.
        struct LoftStyle {
            int sides;
            glm::vec2 uv;
            glm::vec3 tint;
            float square = 2.0f;
            float spread = 0.06f;
            glm::vec3 a = glm::vec3(1.0f, 0.0f, 0.0f);
            glm::vec3 b = glm::vec3(0.0f, 0.0f, 1.0f);
            // The part of the way round (radians, 0 along a): the head's front and back take different cells.
            float from = 0.0f;
            float to = 6.2831853f;
            // Maps the head's front onto the face's cell (u0, v0, u1, v1), not the cell's middle.
            const glm::vec4* faceCell = nullptr;
        };
        constexpr float HeadSize = 0.34f;
        // A point on a rounded outline: cos and sin bent into the exponent 2 / square keeps it on |x|^square + |y|^square = 1.
        float bend(float value, float square) {
            return std::copysign(std::pow(std::fabs(value), 2.0f / square), value);
        }
        // A sheet of quads with smooth normals, from rows of points. A mesh of its own vertices (nothing is shared with the
        // next sheet: that is where a colour changes). Which side is out is told by the rows' middles.
        void addSheet(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const std::vector<glm::vec3>& points, const std::vector<glm::vec3>& colours,
                      const std::vector<glm::vec2>& uvs, const std::vector<glm::vec3>& middles, int rows, int columns, bool closed) {
            const auto at = [&](int row, int column) -> const glm::vec3& { return points[static_cast<size_t>(row * columns + column)]; };
            const int last = closed ? columns - 1 : columns;
            std::vector<glm::vec3> normals(points.size());
            float outward = 0.0f;
            for (int row = 0; row < rows; row++) {
                const int up = std::max(row - 1, 0), down = std::min(row + 1, rows - 1);
                for (int column = 0; column < columns; column++) {
                    int before = column - 1, after = column + 1;
                    if (closed) {
                        before = (column + last - 1) % last;
                        after = (column + 1) % last;
                    } else {
                        before = std::max(before, 0);
                        after = std::min(after, columns - 1);
                    }
                    const glm::vec3 normal = glm::cross(at(row, after) - at(row, before), at(down, column) - at(up, column));
                    normals[static_cast<size_t>(row * columns + column)] = normal;
                    outward += glm::dot(normal, at(row, column) - middles[static_cast<size_t>(row)]);
                }
            }
            const bool flip = outward < 0.0f;
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            for (int row = 0; row < rows; row++) {
                for (int column = 0; column < columns; column++) {
                    const size_t index = static_cast<size_t>(row * columns + column);
                    glm::vec3 normal = normals[index] * (flip ? -1.0f : 1.0f);
                    const float size = glm::length(normal);
                    if (size > 1.0e-9f) {
                        normal /= size;
                    } else {
                        // The tip of a closed end, where its neighbours all meet: straight out along the part.
                        const glm::vec3 inner = middles[static_cast<size_t>(row == 0 ? 1 : rows - 2)];
                        normal = glm::normalize(middles[static_cast<size_t>(row)] - inner + glm::vec3(0.0f, 1.0e-6f, 0.0f));
                    }
                    vertices.push_back({points[index], colours[index], uvs[index], normal});
                }
            }
            for (int row = 0; row + 1 < rows; row++) {
                for (int column = 0; column + 1 < columns; column++) {
                    // (cross(b - a, c - a) is cross(round, along), what the normals above took as out.)
                    const uint32_t a = base + static_cast<uint32_t>(row * columns + column), b = a + 1;
                    const uint32_t d = a + static_cast<uint32_t>(columns), c = d + 1;
                    const uint32_t quad[6] = {a, flip ? c : b, flip ? b : c, a, flip ? d : c, flip ? c : d};
                    indices.insert(indices.end(), quad, quad + 6);
                }
            }
        }
        // A rounded part through these sections, closed where a section has no size.
        void addLoft(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const std::vector<Ring>& rings, const LoftStyle& style) {
            const int rows = static_cast<int>(rings.size()), columns = style.sides + 1;
            const bool closed = style.to - style.from > 6.28f;
            std::vector<glm::vec3> points, colours, middles;
            std::vector<glm::vec2> uvs;
            for (int row = 0; row < rows; row++) {
                const Ring& ring = rings[static_cast<size_t>(row)];
                middles.push_back(ring.center);
                const float along = rows > 1 ? static_cast<float>(row) / static_cast<float>(rows - 1) : 0.0f;
                for (int column = 0; column < columns; column++) {
                    const float round = static_cast<float>(column) / static_cast<float>(style.sides);
                    const float angle = style.from + (style.to - style.from) * round;
                    const glm::vec3 point = ring.center + style.a * (ring.deep * bend(std::cos(angle), style.square)) + style.b * (ring.across * bend(std::sin(angle), style.square));
                    points.push_back(point);
                    colours.push_back(style.tint * ring.shade);
                    if (style.faceCell != nullptr) {
                        const float u = (HeadSize * 0.5f - point.z) / HeadSize, v = (HeadSize - point.y) / HeadSize;
                        uvs.push_back({glm::mix(style.faceCell->x, style.faceCell->z, u), glm::mix(style.faceCell->y, style.faceCell->w, v)});
                    } else {
                        // There and back across the cell, so the two ends of the way round meet.
                        uvs.push_back(style.uv + glm::vec2(std::fabs(round * 2.0f - 1.0f) * 2.0f - 1.0f, along * 2.0f - 1.0f) * style.spread);
                    }
                }
            }
            addSheet(vertices, indices, points, colours, uvs, middles, rows, columns, closed);
        }
        // Half the sections, for a far mesh (the two ends stay). A short loft has none to spare.
        std::vector<Ring> everyOther(const std::vector<Ring>& rings) {
            if (rings.size() < 6) {
                return rings;
            }
            std::vector<Ring> fewer;
            for (size_t i = 0; i < rings.size(); i++) {
                if (i % 2 == 0 || i + 1 == rings.size()) {
                    fewer.push_back(rings[i]);
                }
            }
            return fewer;
        }

        // The round end of a limb at a joint, added to a loft: a ball of the limb's size about the joint, so nothing opens
        // however far the joint bends (deep is also its height: the joint turns in the plane of x and y). Out from the
        // joint to the tip, or in from the tip to the joint.
        void addJointEnd(std::vector<Ring>& rings, glm::vec3 joint, float deep, float across, float direction, bool outward) {
            const float angles[4] = {0.0f, 0.7f, 1.3f, 1.5707963f};
            for (int i = 0; i < 4; i++) {
                const float angle = angles[outward ? i : 3 - i];
                const float round = i == (outward ? 3 : 0) ? 0.0f : std::cos(angle);
                rings.push_back({joint + glm::vec3(0.0f, direction * deep * std::sin(angle), 0.0f), deep * round, across * round});
            }
        }

        // The head, from the chin up, with its origin at the neck: where its surface is, for the face and what lies on it.
        struct HeadSection {
            float y, x, deep, across;
        };
        constexpr float HeadSquare = 2.35f;
        constexpr float HeadTop = 0.34f;
        constexpr HeadSection MaleHeadSections[] = {
            {0.018f, 0.070f, 0.040f, 0.052f}, {0.040f, 0.052f, 0.082f, 0.086f}, {0.075f, 0.030f, 0.118f, 0.114f}, {0.120f, 0.014f, 0.146f, 0.134f},
            {0.175f, 0.004f, 0.163f, 0.147f}, {0.235f, -0.002f, 0.168f, 0.151f}, {0.285f, -0.006f, 0.156f, 0.142f}, {0.320f, -0.009f, 0.124f, 0.112f}, {0.340f, -0.010f, 0.070f, 0.064f},
        };
        constexpr HeadSection FemaleHeadSections[] = {
            {0.026f, 0.066f, 0.032f, 0.040f}, {0.046f, 0.052f, 0.070f, 0.072f}, {0.080f, 0.032f, 0.108f, 0.102f}, {0.125f, 0.015f, 0.141f, 0.127f},
            {0.180f, 0.004f, 0.160f, 0.142f}, {0.235f, -0.002f, 0.165f, 0.147f}, {0.285f, -0.006f, 0.154f, 0.139f}, {0.320f, -0.009f, 0.122f, 0.110f}, {0.340f, -0.010f, 0.070f, 0.064f},
        };
        struct HeadShape {
            const HeadSection* sections;
            int count;
            HeadSection at(float y) const {
                if (y <= sections[0].y) return sections[0];
                for (int i = 0; i + 1 < count; i++) {
                    if (y <= sections[i + 1].y) {
                        const HeadSection& a = sections[i];
                        const HeadSection& b = sections[i + 1];
                        const float t = (y - a.y) / (b.y - a.y);
                        return {y, glm::mix(a.x, b.x, t), glm::mix(a.deep, b.deep, t), glm::mix(a.across, b.across, t)};
                    }
                }
                return sections[count - 1];
            }
            // The front of the head at this height, this far to the side, raised by lift along its normal.
            glm::vec3 front(float y, float z, float lift, glm::vec3* normal = nullptr) const {
                const HeadSection section = at(y);
                const float across = std::min(std::fabs(z) / section.across, 0.999f);
                const float x = section.deep * std::pow(1.0f - std::pow(across, HeadSquare), 1.0f / HeadSquare);
                glm::vec3 out = glm::normalize(glm::vec3(std::pow(x / section.deep, HeadSquare - 1.0f) / section.deep, 0.0f, std::copysign(std::pow(across, HeadSquare - 1.0f), z) / section.across));
                if (normal != nullptr) {
                    *normal = out;
                }
                return glm::vec3(section.x + x, y, z) + out * lift;
            }
        };
        HeadShape headShape(bool female) {
            return female ? HeadShape{FemaleHeadSections, static_cast<int>(std::size(FemaleHeadSections))}
                          : HeadShape{MaleHeadSections, static_cast<int>(std::size(MaleHeadSections))};
        }
        // A shell over the head from the crown down to a line round it (hairline: degrees round from the front to the height
        // there), lift above the skin and folded in under its edge: the hair and a helmet. Below fallBelow it hangs straight.
        template <typename Line>
        void addHeadShell(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const HeadShape& head, Line hairline, float lift, int sides, int rows, glm::vec2 uv, float spread,
                          const glm::vec3& tint, float streaks, float fallBelow) {
            const int columns = sides + 1;
            const float top = 0.345f + lift;
            std::vector<glm::vec3> points, colours, middles;
            std::vector<glm::vec2> uvs;
            for (int row = 0; row <= rows; row++) {
                // (The last row before the edge close to it: the fold in under the edge turns the normals, and that shades only so far.)
                const float t = row >= rows - 1 ? 1.0f : 0.96f * static_cast<float>(row) / static_cast<float>(rows - 2);
                glm::vec3 middle(0.0f);
                for (int column = 0; column < columns; column++) {
                    const float round = static_cast<float>(column) / static_cast<float>(sides);
                    const float degrees = round * 360.0f - 180.0f;
                    const float angle = glm::radians(degrees);
                    const float y = glm::mix(top, hairline(degrees), 1.0f - std::cos(t * 1.5707963f));
                    const HeadSection section = head.at(std::max(y, fallBelow));
                    const float raised = row == rows ? -0.008f : lift * (1.0f - 0.25f * t) + 0.004f * (1.0f - t);
                    // (Above the head's own top it rounds off to a point.)
                    const float above = std::clamp((y - HeadTop) / (top - HeadTop), 0.0f, 1.0f);
                    const float dome = std::sqrt(1.0f - above * above);
                    const float deep = (section.deep + raised) * dome, across = (section.across + raised) * dome;
                    const glm::vec3 point(section.x + deep * bend(std::cos(angle), HeadSquare), y, across * bend(std::sin(angle), HeadSquare));
                    points.push_back(point);
                    middle += glm::vec3(section.x, y, 0.0f);
                    colours.push_back(tint * (1.0f + streaks * std::sin(angle * 7.0f + t * 2.0f)) * (1.04f - 0.2f * t * t));
                    uvs.push_back(uv + glm::vec2(std::fabs(round * 2.0f - 1.0f) * 2.0f - 1.0f, t * 2.0f - 1.0f) * spread);
                }
                middles.push_back(middle / static_cast<float>(columns));
            }
            addSheet(vertices, indices, points, colours, uvs, middles, rows + 1, columns, true);
        }
        // A line drawn on the face: a thin strip lying just above the surface, its two ends tapered.
        void addFaceStroke(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const HeadShape& head, const std::vector<glm::vec2>& line, float width, float lift, const glm::vec3& tint, glm::vec2 uv) {
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            const int count = static_cast<int>(line.size());
            for (int i = 0; i < count; i++) {
                const float end = i == 0 || i == count - 1 ? 0.45f : 1.0f;
                const glm::vec2 point = line[static_cast<size_t>(i)];
                glm::vec3 normal;
                vertices.push_back({head.front(point.y - width * end, point.x, lift), tint, uv, glm::vec3(0.0f)});
                vertices.push_back({head.front(point.y + width * end, point.x, lift, &normal), tint, uv, glm::vec3(0.0f)});
                vertices[vertices.size() - 2].normal = normal;
                vertices[vertices.size() - 1].normal = normal;
            }
            // Seen from in front +z is to the left, so a line going that way winds the other way round.
            const bool toward = line.back().x > line.front().x;
            for (int i = 0; i + 1 < count; i++) {
                const uint32_t a = base + static_cast<uint32_t>(i * 2), b = a + 1, c = a + 2, d = a + 3;
                const uint32_t quad[6] = {a, toward ? b : c, d, a, d, toward ? c : b};
                indices.insert(indices.end(), quad, quad + 6);
            }
        }
        // A flat patch on the face round a point (a fan: the outline of an eye, an iris).
        void addFacePatch(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const HeadShape& head, glm::vec2 center, const std::vector<glm::vec2>& outline, float lift, const glm::vec3& tint, glm::vec2 uv) {
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            glm::vec3 normal;
            const glm::vec3 middle = head.front(center.y, center.x, lift, &normal);
            vertices.push_back({middle, tint, uv, normal});
            for (const glm::vec2& point : outline) {
                vertices.push_back({head.front(center.y + point.y, center.x + point.x, lift), tint, uv, normal});
            }
            const uint32_t count = static_cast<uint32_t>(outline.size());
            for (uint32_t i = 0; i < count; i++) {
                // (Seen from in front +z is to the left: an outline going round from +z to +y to -z winds counter clockwise.)
                const uint32_t tri[3] = {base, base + 1 + (i + 1) % count, base + 1 + i};
                indices.insert(indices.end(), tri, tri + 3);
            }
        }
        std::vector<glm::vec2> ovalOutline(float across, float high, int points) {
            std::vector<glm::vec2> outline;
            for (int i = 0; i < points; i++) {
                const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(points);
                outline.push_back({across * std::cos(angle), high * std::sin(angle)});
            }
            return outline;
        }
        // The cells of the player atlas that are more than a colour (tools/generate_player_textures.py).
        constexpr glm::vec2 HairCell(0.625f, 0.625f);
        constexpr glm::vec2 ClothCell(0.875f, 0.625f);
        constexpr glm::vec2 LeatherCell(0.125f, 0.875f);
        // The face's cell, within its margin.
        constexpr glm::vec4 MaleFaceCell(0.01f, 0.01f, 0.24f, 0.24f);
        constexpr glm::vec4 FemaleFaceCell(0.26f, 0.51f, 0.49f, 0.74f);
        const glm::vec2 PlainCell(0.375f, 0.125f);

        // A foot, along X from the heel to the toe, flat below on the sole at y -0.76 (grown by more, for a metal boot).
        std::vector<Ring> footRings(float more, float shade) {
            return {
                {{-0.102f - more, -0.700f, 0.0f}, 0.0f, 0.0f, shade * 0.85f},
                {{-0.098f - more, -0.700f, 0.0f}, 0.026f + more, 0.028f + more, shade * 0.9f},
                {{-0.075f, -0.694f, 0.0f}, 0.052f + more, 0.052f + more, shade},
                {{-0.020f, -0.690f, 0.0f}, 0.058f + more, 0.058f + more, shade},
                {{0.040f, -0.702f, 0.0f}, 0.046f + more, 0.062f + more, shade},
                {{0.100f, -0.716f, 0.0f}, 0.034f + more, 0.064f + more, shade},
                {{0.160f, -0.725f, 0.0f}, 0.025f + more, 0.058f + more, shade},
                {{0.188f + more, -0.731f, 0.0f}, 0.016f + more * 0.5f, 0.036f + more, shade * 0.95f},
                {{0.196f + more, -0.733f, 0.0f}, 0.0f, 0.0f, shade * 0.9f},
            };
        }
    }
    float Primitives::playerShoulder(const Tomulo::Appearance::Look& look) {
        return look.body == Tomulo::Appearance::Female ? 0.225f : 0.245f;
    }
    void Primitives::playerPart(PlayerPart part, const Tomulo::Appearance::Look& look, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool far) {
        vertices.clear();
        indices.clear();
        // Cell centers of the 4 x 4 atlas (u right, v down), see tools/generate_player_textures.py.
        auto cell = [](int column, int row) { return glm::vec2((static_cast<float>(column) + 0.5f) / 4.0f, (static_cast<float>(row) + 0.5f) / 4.0f); };
        const glm::vec2 skin = cell(1, 0);
        const glm::vec2 belt = cell(3, 1);
        // A female body has its own face (cell (1, 2): lashes and fuller lips), a waist, wider hips and a bust, slimmer limbs,
        // narrower shoulders (playerShoulder) and smaller feet.
        const bool female = look.body == Tomulo::Appearance::Female;
        // The texture is white: the colours come from the vertices.
        const glm::vec3 skinTint = Tomulo::Appearance::skinColor(look.skin);
        const glm::vec3 hairTint = Tomulo::Appearance::hairColor(look.hair);
        const glm::vec3 shirtTint = Tomulo::Appearance::shirtColor(look.shirt);
        const glm::vec3 sleeveTint = shirtTint * 0.92f;
        const glm::vec3 trouserTint = Tomulo::Appearance::trouserColor(look.trousers);
        const glm::vec3 leatherTint(0.085f, 0.052f, 0.032f);
        const glm::vec3 soleTint(0.022f, 0.018f, 0.016f);
        const glm::vec3 beltTint(0.045f, 0.03f, 0.02f);
        const glm::vec3 buckleTint(0.62f, 0.46f, 0.18f);
        auto loft = [&](const std::vector<Ring>& rings, int sides, glm::vec2 uv, const glm::vec3& tint, float square = 2.2f) {
            LoftStyle style{};
            // (Always even: an odd number leaves the face at the back with one u from side to side, and the weave as bands.)
            style.sides = far ? std::max(4, (sides / 4) * 2) : sides;
            style.uv = uv;
            style.tint = tint;
            style.square = square;
            addLoft(vertices, indices, far ? everyOther(rings) : rings, style);
        };
        switch (part) {
            case PlayerHead: {
                // Origin at the neck; the head is 0.34 tall and across, the features facing +X.
                const HeadShape head = headShape(female);
                std::vector<Ring> skull;
                skull.push_back({{head.sections[0].x, head.sections[0].y - 0.006f, 0.0f}, 0.0f, 0.0f, 0.86f});
                for (int i = 0; i < head.count; i++) {
                    const HeadSection& s = head.sections[i];
                    // (Its top a little smaller: what the hair or a helmet lies on, so its corners don't come through their flats.)
                    const float under = glm::smoothstep(0.25f, 0.3f, s.y) * 0.012f;
                    skull.push_back({{s.x, s.y, 0.0f}, s.deep - under, s.across - under, i == 0 ? 0.9f : i == 1 ? 0.96f : 1.0f});
                }
                skull.push_back({{-0.010f, 0.346f, 0.0f}, 0.0f, 0.0f});
                // The face's half and the back's: only the front looks at the face's cell.
                LoftStyle style{};
                style.sides = far ? 6 : 10;
                style.tint = skinTint;
                style.square = HeadSquare;
                style.uv = skin;
                style.from = 1.5707963f;
                style.to = 4.712389f;
                addLoft(vertices, indices, far ? everyOther(skull) : skull, style);
                const glm::vec4 faceCell = female ? FemaleFaceCell : MaleFaceCell;
                style.from = -1.5707963f;
                style.to = 1.5707963f;
                style.faceCell = &faceCell;
                addLoft(vertices, indices, far ? everyOther(skull) : skull, style);
                // The neck goes down into the collar, so it still fills the gap with the head looking up (swimming).
                const float neck = female ? 0.052f : 0.062f;
                loft({{{0.002f, -0.05f, 0.0f}, neck, neck, 0.72f}, {{0.008f, 0.06f, 0.0f}, neck, neck, 0.78f}}, 8, skin, skinTint);
                // The nose, and an ear each side.
                const float noseSize = female ? 0.86f : 1.0f;
                if (!far) {
                    loft({{{0.153f, 0.198f, 0.0f}, 0.008f, 0.011f * noseSize},
                          {{0.158f, 0.165f, 0.0f}, 0.012f * noseSize, 0.0125f * noseSize},
                          {{0.164f, 0.132f, 0.0f}, 0.018f * noseSize, 0.0175f * noseSize},
                          {{0.160f, 0.112f, 0.0f}, 0.015f * noseSize, 0.016f * noseSize, 0.86f},
                          {{0.155f, 0.104f, 0.0f}, 0.0f, 0.0f, 0.8f}}, 8, skin, skinTint);
                } else {
                    loft({{{0.158f, 0.19f, 0.0f}, 0.01f, 0.012f}, {{0.164f, 0.13f, 0.0f}, 0.017f, 0.017f}, {{0.155f, 0.104f, 0.0f}, 0.0f, 0.0f, 0.8f}}, 4, skin, skinTint);
                }
                // (Long hair covers them.)
                for (float side : {-1.0f, 1.0f}) {
                    if (look.hairStyle == 1) {
                        break;
                    }
                    const float z = side * head.at(0.165f).across;
                    LoftStyle ear{};
                    ear.sides = far ? 4 : 8;
                    ear.uv = skin;
                    ear.tint = skinTint;
                    ear.a = glm::vec3(1.0f, 0.0f, 0.0f);
                    ear.b = glm::vec3(0.0f, 1.0f, 0.0f);
                    const std::vector<Ring> rings = {
                        {{-0.012f, 0.165f, z - side * 0.012f}, 0.03f, 0.05f, 0.8f},
                        {{-0.014f, 0.167f, z + side * 0.008f}, 0.030f, 0.050f, 0.92f},
                        {{-0.016f, 0.168f, z + side * 0.016f}, 0.0f, 0.0f, 0.82f},
                    };
                    addLoft(vertices, indices, rings, ear);
                }
                if (!far) {
                    // The eyes: the white, an iris of its own colour (a look has none: it goes with the hair and the skin), the
                    // pupil and a glint, drawn on the face so they stay white on every skin.
                    static const glm::vec3 irises[5] = {{0.13f, 0.06f, 0.025f}, {0.22f, 0.13f, 0.04f}, {0.09f, 0.22f, 0.42f}, {0.09f, 0.26f, 0.13f}, {0.26f, 0.30f, 0.34f}};
                    const glm::vec3 iris = irises[(look.hair * 3 + look.skin * 2) % 5];
                    const glm::vec3 eyeWhite(0.86f, 0.85f, 0.82f);
                    const glm::vec3 lid = skinTint * 0.28f + glm::vec3(0.012f);
                    const glm::vec3 brow = hairTint * 0.7f + glm::vec3(0.004f);
                    const float eyeHigh = female ? 0.0185f : 0.016f, eyeWide = female ? 0.031f : 0.029f;
                    for (float side : {-1.0f, 1.0f}) {
                        const glm::vec2 eye(side * 0.064f, 0.183f);
                        std::vector<glm::vec2> almond;
                        for (int i = 0; i < 10; i++) {
                            const float angle = 6.2831853f * static_cast<float>(i) / 10.0f;
                            const float s = std::sin(angle);
                            almond.push_back({eyeWide * std::cos(angle), eyeHigh * s * (s > 0.0f ? 1.0f : 0.72f)});
                        }
                        addFacePatch(vertices, indices, head, eye, almond, 0.003f, eyeWhite, PlainCell);
                        addFacePatch(vertices, indices, head, eye + glm::vec2(-side * 0.003f, 0.001f), ovalOutline(0.0148f, 0.0148f, 10), 0.0052f, iris, PlainCell);
                        addFacePatch(vertices, indices, head, eye + glm::vec2(-side * 0.003f, 0.001f), ovalOutline(0.0072f, 0.0072f, 8), 0.0068f, glm::vec3(0.008f), PlainCell);
                        addFacePatch(vertices, indices, head, eye + glm::vec2(-side * 0.0005f, 0.0065f), ovalOutline(0.003f, 0.003f, 5), 0.0078f, glm::vec3(1.0f), PlainCell);
                        // The upper lid, heavier on a female face and flicking out at the corner, and the brow.
                        std::vector<glm::vec2> upper;
                        for (int i = 0; i <= 4; i++) {
                            const float f = static_cast<float>(i) / 4.0f;
                            const float out = -1.0f + 2.0f * f;
                            upper.push_back({eye.x + side * eyeWide * out * 1.04f, eye.y + eyeHigh * (1.0f - out * out) + 0.003f});
                        }
                        if (female) {
                            upper.push_back({eye.x + side * eyeWide * 1.32f, eye.y + eyeHigh * 0.62f});
                        }
                        addFaceStroke(vertices, indices, head, upper, female ? 0.0040f : 0.0032f, 0.0058f, lid, PlainCell);
                        const float browY = eye.y + (female ? 0.043f : 0.038f);
                        const std::vector<glm::vec2> browLine = female
                            ? std::vector<glm::vec2>{{side * 0.027f, browY - 0.004f}, {side * 0.052f, browY + 0.004f}, {side * 0.078f, browY + 0.006f}, {side * 0.106f, browY - 0.008f}}
                            : std::vector<glm::vec2>{{side * 0.024f, browY - 0.006f}, {side * 0.052f, browY}, {side * 0.080f, browY + 0.002f}, {side * 0.106f, browY - 0.006f}};
                        addFaceStroke(vertices, indices, head, browLine, female ? 0.0048f : 0.0082f, 0.0065f, brow, PlainCell);
                    }
                }
                // The hair: a shell from the crown to a line round the head (hair just above the skin, nothing under the
                // line). Its front edge is uneven, in locks; pulled back, as for the ponytail, it is even.
                const float fringe = 0.283f;
                auto locks = [](float degrees, float size) {
                    return size * std::fabs(std::sin(glm::radians(degrees) * 9.0f));
                };
                const int hairSides = far ? 10 : 22, hairRows = far ? 6 : 8;
                auto shell = [&](auto line, float lift, float fall = 0.0f) { addHeadShell(vertices, indices, head, line, lift, hairSides, hairRows, HairCell, 0.1f, hairTint, 0.07f, fall); };
                auto backOfHead = [&](float degrees, float frontY, float sideY, float backY, float temple) {
                    const float round = std::fabs(degrees);
                    if (round < temple) {
                        return frontY;
                    }
                    if (round < 95.0f) {
                        return glm::mix(frontY, sideY, glm::smoothstep(temple, 95.0f, round));
                    }
                    return glm::mix(sideY, backY, glm::smoothstep(95.0f, 150.0f, round));
                };
                switch (look.hairStyle) {
                    case 0:
                        // Short: over the top and the back, down to the ears, with an uneven fringe.
                        shell([&](float degrees) { return backOfHead(degrees, fringe - locks(degrees, 0.022f), 0.175f, 0.085f, 58.0f); }, 0.016f);
                        break;
                    case 1:
                        // Long: down the back to the shoulders and along the sides of the face.
                        shell([&](float degrees) {
                            const float round = std::fabs(degrees);
                            if (round < 40.0f) {
                                return fringe - locks(degrees, 0.018f);
                            }
                            if (round < 62.0f) {
                                return glm::mix(fringe - 0.012f, -0.03f, glm::smoothstep(40.0f, 62.0f, round));
                            }
                            return glm::mix(-0.03f, -0.19f, glm::smoothstep(62.0f, 150.0f, round)) - locks(degrees, 0.018f);
                        }, 0.019f, 0.15f);
                        loft({{{-0.085f, 0.15f, 0.0f}, 0.052f, 0.128f, 0.55f}, {{-0.095f, -0.14f, 0.0f}, 0.05f, 0.118f, 0.45f}}, 10, HairCell, hairTint, 2.6f);
                        break;
                    case 2:
                        // Crop: close to the head.
                        shell([&](float degrees) { return backOfHead(degrees, 0.296f, 0.205f, 0.125f, 52.0f); }, 0.0065f);
                        break;
                    case 4:
                    case 5: {
                        // Pulled back, then tied: a ponytail hanging from the back of the head, or a knot on the crown.
                        shell([&](float degrees) { return backOfHead(degrees, 0.297f, 0.18f, 0.09f, 50.0f); }, 0.011f);
                        const glm::vec3 tieTint = hairTint * 0.45f;
                        if (look.hairStyle == 4) {
                            loft({{{-0.172f, 0.285f, 0.0f}, 0.0f, 0.0f, 0.9f},
                                  {{-0.178f, 0.275f, 0.0f}, 0.022f, 0.027f, 0.9f},
                                  {{-0.195f, 0.235f, 0.0f}, 0.027f, 0.033f},
                                  {{-0.213f, 0.15f, 0.0f}, 0.031f, 0.038f},
                                  {{-0.212f, 0.05f, 0.0f}, 0.027f, 0.034f},
                                  {{-0.200f, -0.05f, 0.0f}, 0.016f, 0.02f, 0.86f},
                                  {{-0.195f, -0.09f, 0.0f}, 0.0f, 0.0f, 0.8f}}, 8, HairCell, hairTint);
                            loft({{{-0.183f, 0.268f, 0.0f}, 0.027f, 0.032f}, {{-0.187f, 0.25f, 0.0f}, 0.028f, 0.033f}}, 8, belt, tieTint);
                        } else {
                            loft({{{-0.158f, 0.292f, 0.0f}, 0.0f, 0.0f, 0.82f},
                                  {{-0.166f, 0.302f, 0.0f}, 0.042f, 0.048f, 0.88f},
                                  {{-0.178f, 0.335f, 0.0f}, 0.066f, 0.074f},
                                  {{-0.186f, 0.372f, 0.0f}, 0.058f, 0.064f},
                                  {{-0.190f, 0.402f, 0.0f}, 0.026f, 0.03f},
                                  {{-0.191f, 0.410f, 0.0f}, 0.0f, 0.0f}}, 10, HairCell, hairTint);
                            loft({{{-0.158f, 0.298f, 0.0f}, 0.044f, 0.05f}, {{-0.163f, 0.312f, 0.0f}, 0.05f, 0.056f}}, 8, belt, tieTint);
                        }
                        break;
                    }
                    default:
                        // Bald.
                        break;
                }
                break;
            }
            case PlayerTorso:
                // Origin at the hips, the shoulders at 0.54 (the arms' joints), the neck coming out at 0.6. What it is in a
                // straight line from the belt to the collar: the trousers' seat below, the shirt tucked in above.
                loft({{{0.0f, -0.125f, 0.0f}, 0.0f, 0.0f, 0.82f},
                      {{0.0f, -0.105f, 0.0f}, 0.072f, 0.075f, 0.88f},
                      {{0.0f, -0.03f, 0.0f}, female ? 0.122f : 0.114f, female ? 0.205f : 0.195f},
                      {{0.0f, 0.04f, 0.0f}, female ? 0.112f : 0.112f, female ? 0.188f : 0.184f}}, 12, ClothCell, trouserTint, 2.5f);
                if (female) {
                    // The waist narrower than the shoulders and the hips, and a bust (inside a chestplate's front). The
                    // shoulders go out to the arms' joints, so an arm hangs against the side of the chest.
                    loft({{{0.0f, 0.045f, 0.0f}, 0.104f, 0.172f, 0.9f},
                          {{0.0f, 0.09f, 0.0f}, 0.100f, 0.158f},
                          {{0.0f, 0.19f, 0.0f}, 0.090f, 0.130f},
                          {{0.004f, 0.29f, 0.0f}, 0.098f, 0.146f},
                          {{0.004f, 0.40f, 0.0f}, 0.104f, 0.164f},
                          {{0.002f, 0.47f, 0.0f}, 0.102f, 0.176f},
                          {{0.0f, 0.525f, 0.0f}, 0.092f, 0.212f},
                          {{-0.004f, 0.565f, 0.0f}, 0.076f, 0.208f, 0.98f},
                          {{-0.006f, 0.6f, 0.0f}, 0.058f, 0.125f, 0.94f},
                          {{-0.006f, 0.625f, 0.0f}, 0.0f, 0.0f, 0.86f}}, 14, ClothCell, shirtTint, 2.4f);
                    // One each side, meeting in the middle: fuller low down, sloping up into the chest.
                    for (float side : {-1.0f, 1.0f}) {
                        const float z = side * 0.062f;
                        loft({{{0.040f, 0.285f, z}, 0.0f, 0.0f, 0.9f},
                              {{0.042f, 0.30f, z}, 0.04f, 0.05f, 0.92f},
                              {{0.050f, 0.335f, z}, 0.062f, 0.076f, 0.97f},
                              {{0.054f, 0.375f, z}, 0.068f, 0.084f},
                              {{0.050f, 0.42f, z}, 0.062f, 0.080f},
                              {{0.036f, 0.465f, z}, 0.046f, 0.066f},
                              {{0.020f, 0.51f, z}, 0.022f, 0.038f},
                              {{0.010f, 0.535f, z}, 0.0f, 0.0f}}, 10, ClothCell, shirtTint);
                    }
                } else {
                    loft({{{0.0f, 0.045f, 0.0f}, 0.108f, 0.170f, 0.9f},
                          {{0.0f, 0.09f, 0.0f}, 0.106f, 0.162f},
                          {{0.0f, 0.2f, 0.0f}, 0.106f, 0.158f},
                          {{0.006f, 0.32f, 0.0f}, 0.118f, 0.178f},
                          {{0.009f, 0.42f, 0.0f}, 0.128f, 0.2f},
                          {{0.005f, 0.48f, 0.0f}, 0.124f, 0.212f},
                          {{-0.001f, 0.525f, 0.0f}, 0.108f, 0.24f},
                          {{-0.005f, 0.565f, 0.0f}, 0.086f, 0.232f, 0.98f},
                          {{-0.008f, 0.6f, 0.0f}, 0.066f, 0.155f, 0.94f},
                          {{-0.008f, 0.632f, 0.0f}, 0.0f, 0.0f, 0.86f}}, 14, ClothCell, shirtTint, 2.4f);
                }
                // The belt and its buckle.
                loft({{{0.0f, 0.02f, 0.0f}, 0.0f, 0.0f, 0.7f},
                      {{0.0f, 0.02f, 0.0f}, female ? 0.118f : 0.117f, female ? 0.194f : 0.190f},
                      {{0.0f, 0.072f, 0.0f}, female ? 0.112f : 0.116f, female ? 0.178f : 0.180f},
                      {{0.0f, 0.072f, 0.0f}, female ? 0.09f : 0.09f, female ? 0.15f : 0.15f, 0.7f}}, 12, belt, beltTint, 2.6f);
                addBox(vertices, indices, {female ? 0.117f : 0.118f, 0.046f, 0.0f}, {0.012f, 0.042f, 0.05f}, PlainCell, nullptr, 0.05f, buckleTint);
                if (!far) {
                    // The front of the shirt: a darker band down it, a collar round the neck.
                    addBox(vertices, indices, {female ? 0.098f : 0.108f, 0.15f, 0.0f}, {0.006f, 0.15f, 0.028f}, ClothCell, nullptr, 0.04f, shirtTint * 0.82f);
                    loft({{{-0.008f, 0.585f, 0.0f}, 0.072f, 0.078f, 0.86f}, {{-0.004f, 0.625f, 0.0f}, 0.066f, 0.07f}, {{-0.004f, 0.63f, 0.0f}, 0.052f, 0.056f, 0.7f}}, 10, ClothCell, shirtTint * 0.78f);
                }
                // The neck.
                loft({{{-0.008f, 0.58f, 0.0f}, female ? 0.05f : 0.058f, female ? 0.05f : 0.058f, 0.74f}, {{-0.004f, 0.68f, 0.0f}, female ? 0.05f : 0.058f, female ? 0.05f : 0.058f, 0.8f}}, 8, skin, skinTint);
                break;
            case PlayerArm:
            case PlayerForearm:
            case PlayerGripForearm: {
                // The shoulder's origin, hanging down, the elbow at 0.31 and the wrist at 0.5: a long sleeve with a cuff, then
                // the hand, palm to the body, thumb forward, the fingers ending 0.66 below the shoulder. (One mesh for both
                // arms: it is the same either way.) A forearm is moved up at the end to have its origin at the elbow.
                const float slim = female ? 0.88f : 1.0f;
                const glm::vec3 elbow(0.0f, -UpperArmLength, 0.0f);
                std::vector<Ring> sleeve;
                if (part == PlayerArm) {
                    sleeve = {{{0.0f, 0.056f, 0.0f}, 0.0f, 0.0f},
                              {{0.0f, 0.046f, 0.0f}, 0.04f * slim, 0.042f * slim},
                              {{0.0f, 0.02f, 0.0f}, 0.060f * slim, 0.060f * slim},
                              {{0.0f, -0.04f, 0.0f}, 0.069f * slim, 0.067f * slim},
                              {{0.0f, -0.10f, 0.0f}, 0.071f * slim, 0.068f * slim},
                              {{0.0f, -0.17f, 0.0f}, 0.066f * slim, 0.063f * slim},
                              {{-0.002f, -0.24f, 0.0f}, 0.061f * slim, 0.058f * slim}};
                    if (far) {
                        sleeve.push_back({elbow, 0.059f * slim, 0.055f * slim});
                    } else {
                        addJointEnd(sleeve, elbow, 0.059f * slim, 0.055f * slim, -1.0f, true);
                    }
                } else {
                    addJointEnd(sleeve, elbow, 0.059f * slim, 0.055f * slim, 1.0f, false);
                }
                const bool forearm = part == PlayerForearm || part == PlayerGripForearm;
                if (forearm || far) {
                    sleeve.push_back({{0.0f, -0.40f, 0.0f}, 0.058f * slim, 0.053f * slim});
                    sleeve.push_back({{0.006f, -0.49f, 0.0f}, 0.047f * slim, 0.043f * slim});
                }
                loft(sleeve, 10, ClothCell, sleeveTint);
                if (forearm || far) {
                    loft({{{0.006f, -0.468f, 0.0f}, 0.052f * slim, 0.048f * slim, 0.92f},
                          {{0.007f, -0.505f, 0.0f}, 0.052f * slim, 0.048f * slim},
                          {{0.007f, -0.51f, 0.0f}, 0.034f, 0.03f, 0.6f},
                          {{0.007f, -0.51f, 0.0f}, 0.0f, 0.0f, 0.6f}}, 10, ClothCell, sleeveTint * 0.8f);
                    if (part == PlayerGripForearm) {
                        // The closed fist, its fingers one above another round a handle that runs along x, the thumb over them.
                        loft({{{0.004f, -0.495f, 0.0f}, 0.036f * slim, 0.03f * slim, 0.9f},
                              {{0.0f, -0.54f, 0.0f}, 0.058f * slim, 0.05f * slim},
                              {{0.0f, -0.6f, 0.0f}, 0.065f * slim, 0.056f * slim},
                              {{0.0f, -0.645f, 0.0f}, 0.056f * slim, 0.046f * slim, 0.92f},
                              {{0.0f, -0.655f, 0.0f}, 0.0f, 0.0f, 0.86f}}, 10, skin, skinTint, 2.8f);
                        for (int finger = 0; finger < 4; finger++) {
                            const float x = (static_cast<float>(finger) - 1.5f) * 0.0315f * slim;
                            LoftStyle roll{};
                            roll.sides = 6;
                            roll.uv = skin;
                            roll.tint = skinTint;
                            roll.a = glm::vec3(1.0f, 0.0f, 0.0f);
                            roll.b = glm::vec3(0.0f, 1.0f, 0.0f);
                            addLoft(vertices, indices, {{{x, -0.634f, -0.06f * slim}, 0.0f, 0.0f, 0.86f},
                                                        {{x, -0.634f, -0.054f * slim}, 0.0155f * slim, 0.024f, 0.92f},
                                                        {{x, -0.634f, 0.0f}, 0.0165f * slim, 0.03f},
                                                        {{x, -0.634f, 0.054f * slim}, 0.0155f * slim, 0.024f, 0.92f},
                                                        {{x, -0.634f, 0.06f * slim}, 0.0f, 0.0f, 0.86f}}, roll);
                        }
                        LoftStyle thumb{};
                        thumb.sides = 6;
                        thumb.uv = skin;
                        thumb.tint = skinTint;
                        thumb.a = glm::vec3(1.0f, 0.0f, 0.0f);
                        thumb.b = glm::vec3(0.0f, 1.0f, 0.0f);
                        addLoft(vertices, indices, {{{0.062f * slim, -0.585f, -0.038f * slim}, 0.0f, 0.0f, 0.9f},
                                                    {{0.064f * slim, -0.59f, -0.034f * slim}, 0.0135f, 0.016f},
                                                    {{0.067f * slim, -0.603f, 0.01f * slim}, 0.014f, 0.017f},
                                                    {{0.065f * slim, -0.612f, 0.038f * slim}, 0.011f, 0.013f, 0.94f},
                                                    {{0.064f * slim, -0.615f, 0.044f * slim}, 0.0f, 0.0f, 0.88f}}, thumb);
                        for (Vertex& vertex : vertices) {
                            vertex.pos.y += UpperArmLength;
                        }
                        break;
                    }
                    // The wrist and the palm.
                    loft({{{0.008f, -0.495f, 0.0f}, 0.036f * slim, 0.03f * slim, 0.9f},
                          {{0.01f, -0.53f, 0.0f}, 0.05f * slim, 0.033f * slim},
                          {{0.012f, -0.58f, 0.0f}, 0.058f * slim, 0.036f * slim},
                          {{0.012f, -0.612f, 0.0f}, 0.056f * slim, 0.033f * slim},
                          {{0.012f, -0.625f, 0.0f}, 0.0f, 0.0f, 0.86f}}, 8, skin, skinTint, 2.6f);
                    if (far) {
                        // The fingers as one, and the thumb.
                        loft({{{0.012f, -0.6f, 0.0f}, 0.052f * slim, 0.03f * slim}, {{0.012f, -0.655f, 0.0f}, 0.045f * slim, 0.024f * slim, 0.92f}, {{0.012f, -0.668f, 0.0f}, 0.0f, 0.0f, 0.82f}}, 8, skin, skinTint, 2.6f);
                        loft({{{0.058f * slim, -0.535f, 0.0f}, 0.018f * slim, 0.018f * slim}, {{0.078f * slim, -0.592f, 0.0f}, 0.012f * slim, 0.013f * slim}, {{0.08f * slim, -0.606f, 0.0f}, 0.0f, 0.0f, 0.86f}}, 8, skin, skinTint);
                    } else {
                        // The fingers, the longest in the middle, and the thumb on the front of the hand.
                        const float lengths[4] = {0.052f, 0.062f, 0.058f, 0.046f};
                        for (int finger = 0; finger < 4; finger++) {
                            const float x = 0.012f + (static_cast<float>(finger) - 1.5f) * 0.0275f * slim;
                            const float length = lengths[finger];
                            loft({{{x, -0.60f, 0.0f}, 0.0135f * slim, 0.0165f * slim},
                                  {{x, -0.60f - length * 0.55f, 0.0f}, 0.0125f * slim, 0.015f * slim},
                                  {{x, -0.60f - length, 0.0f}, 0.0098f * slim, 0.0118f * slim, 0.92f},
                                  {{x, -0.60f - length - 0.009f, 0.0f}, 0.0f, 0.0f, 0.86f}}, 6, skin, skinTint, 2.0f);
                        }
                        loft({{{0.058f * slim, -0.53f, 0.0f}, 0.018f * slim, 0.018f * slim},
                              {{0.076f * slim, -0.572f, 0.0f}, 0.015f * slim, 0.016f * slim},
                              {{0.08f * slim, -0.60f, 0.0f}, 0.012f * slim, 0.013f * slim, 0.92f},
                              {{0.08f * slim, -0.61f, 0.0f}, 0.0f, 0.0f, 0.86f}}, 6, skin, skinTint, 2.0f);
                    }
                }
                if (part == PlayerForearm) {
                    for (Vertex& vertex : vertices) {
                        vertex.pos.y += UpperArmLength;
                    }
                }
                break;
            }
            case PlayerLeg:
            case PlayerShin:
            case PlayerAnkleShin:
            case PlayerFoot: {
                // The hip's origin, the knee at 0.37 and the sole at 0.76: the trousers to the top of the boot, then the boot. A
                // shin is moved up at the end to have its origin at the knee; a foot (the boot's ankle and below) is moved to
                // have it at the ankle, which is where the shin's ball ends.
                const float slim = female ? 0.93f : 1.0f;
                const bool foot = part == PlayerFoot;
                const bool split = part == PlayerAnkleShin;
                const bool lower = part == PlayerShin || split || far;
                const glm::vec3 knee(0.0f, -ThighLength, 0.0f);
                std::vector<Ring> trouser;
                if (part == PlayerLeg) {
                    trouser = {{{0.0f, 0.058f, 0.0f}, 0.0f, 0.0f},
                               {{0.0f, 0.045f, 0.0f}, 0.058f * slim, 0.058f * slim},
                               {{0.0f, 0.01f, 0.0f}, 0.094f * slim, 0.09f * slim},
                               {{0.003f, -0.1f, 0.0f}, 0.096f * slim, 0.089f * slim},
                               {{0.004f, -0.23f, 0.0f}, 0.08f * slim, 0.076f * slim},
                               {{0.002f, -0.31f, 0.0f}, 0.069f * slim, 0.066f * slim}};
                    if (far) {
                        trouser.push_back({knee, 0.066f * slim, 0.063f * slim});
                    } else {
                        addJointEnd(trouser, knee, 0.066f * slim, 0.063f * slim, -1.0f, true);
                    }
                } else if (!foot) {
                    addJointEnd(trouser, knee, 0.066f * slim, 0.063f * slim, 1.0f, false);
                }
                if (lower) {
                    trouser.push_back({{-0.006f, -0.46f, 0.0f}, 0.068f * slim, 0.062f * slim});
                    trouser.push_back({{-0.008f, -0.56f, 0.0f}, 0.056f * slim, 0.054f * slim});
                    trouser.push_back({{-0.006f, -0.615f, 0.0f}, 0.062f * slim, 0.06f * slim});
                }
                if (!foot) {
                    loft(trouser, 10, ClothCell, trouserTint);
                }
                if (lower) {
                    loft({{{-0.006f, -0.615f, 0.0f}, 0.0f, 0.0f, 0.7f}, {{-0.006f, -0.615f, 0.0f}, 0.062f * slim, 0.06f * slim, 0.8f}}, 10, ClothCell, trouserTint);
                    if (split) {
                        // The boot's top, down to the ankle and closed inside the foot's ball there.
                        loft({{{-0.008f, -0.58f, 0.0f}, 0.052f * slim, 0.05f * slim, 0.92f},
                              {{-0.012f, -0.66f, 0.0f}, 0.058f * slim, 0.054f * slim},
                              {{-0.012f, -0.69f, 0.0f}, 0.054f * slim, 0.051f * slim},
                              {{-0.012f, -0.70f, 0.0f}, 0.0f, 0.0f, 0.9f}}, 10, LeatherCell, leatherTint, 2.4f);
                    } else {
                        // The boot's top, in the trousers, then the foot.
                        loft({{{-0.008f, -0.58f, 0.0f}, 0.052f * slim, 0.05f * slim, 0.92f}, {{-0.012f, -0.66f, 0.0f}, 0.058f * slim, 0.054f * slim}, {{-0.02f, -0.71f, 0.0f}, 0.062f * slim, 0.056f * slim}}, 10, LeatherCell, leatherTint, 2.4f);
                    }
                }
                if (foot || part == PlayerShin || far) {
                    if (foot) {
                        // The ankle: a ball about the joint, which looks the same however the foot turns in it.
                        std::vector<Ring> ball;
                        const float radius = 0.056f * slim;
                        for (int step = 0; step <= 4; step++) {
                            const float angle = glm::radians(25.0f * static_cast<float>(step));
                            ball.push_back({{-AnkleBack, -(ThighLength + ShinToAnkle) + radius * std::cos(angle), 0.0f}, radius * std::sin(angle), radius * std::sin(angle)});
                        }
                        ball.push_back({{-AnkleBack, -(ThighLength + ShinToAnkle) - 0.03f, 0.0f}, 0.0f, 0.0f});
                        loft(ball, 10, LeatherCell, leatherTint, 2.4f);
                    }
                    LoftStyle shoe{};
                    shoe.sides = far ? 6 : 10;
                    shoe.uv = LeatherCell;
                    shoe.tint = leatherTint;
                    shoe.square = 2.7f;
                    shoe.a = glm::vec3(0.0f, 1.0f, 0.0f);
                    shoe.b = glm::vec3(0.0f, 0.0f, 1.0f);
                    std::vector<Ring> rings = footRings(0.0f, 1.0f);
                    if (female) {
                        for (Ring& ring : rings) {
                            ring.center.x *= 0.92f;
                            ring.across *= slim;
                        }
                    }
                    addLoft(vertices, indices, far ? everyOther(rings) : rings, shoe);
                    // The sole: a flat, darker outline under the foot.
                    const float length = female ? 0.135f : 0.148f;
                    loft({{{0.046f * (female ? 0.92f : 1.0f), -0.76f, 0.0f}, 0.0f, 0.0f, 0.7f},
                          {{0.046f * (female ? 0.92f : 1.0f), -0.76f, 0.0f}, length, 0.058f * slim},
                          {{0.046f * (female ? 0.92f : 1.0f), -0.738f, 0.0f}, length + 0.002f, 0.06f * slim},
                          {{0.046f * (female ? 0.92f : 1.0f), -0.738f, 0.0f}, 0.0f, 0.0f}}, 12, belt, soleTint, 2.9f);
                }
                if (part == PlayerShin || split) {
                    for (Vertex& vertex : vertices) {
                        vertex.pos.y += ThighLength;
                    }
                } else if (foot) {
                    for (Vertex& vertex : vertices) {
                        vertex.pos += glm::vec3(AnkleBack, ThighLength + ShinToAnkle, 0.0f);
                    }
                }
                break;
            }
        }
    }
    namespace {
        // A cross section of a part whose sections turn as it goes (a finger bending at its joints): its middle, the two axes
        // of its plane and the half sizes along them.
        struct Section {
            glm::vec3 center, u, v;
            float ru, rv;
        };
        // A closed part through these sections, each vertex coloured by colour(point, out from the section's middle) so the
        // creases and what the light would not reach can be darker than the rest.
        template <typename Colour>
        void addSections(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const std::vector<Section>& sections, int sides, float square, glm::vec2 uv, Colour colour) {
            const int rows = static_cast<int>(sections.size()), columns = sides + 1;
            std::vector<glm::vec3> points, colours, middles;
            std::vector<glm::vec2> uvs;
            for (int row = 0; row < rows; row++) {
                const Section& section = sections[static_cast<size_t>(row)];
                middles.push_back(section.center);
                const float along = rows > 1 ? static_cast<float>(row) / static_cast<float>(rows - 1) : 0.0f;
                for (int column = 0; column < columns; column++) {
                    const float round = static_cast<float>(column) / static_cast<float>(sides);
                    const float angle = 6.2831853f * round;
                    const glm::vec3 out = section.u * bend(std::cos(angle), square) + section.v * bend(std::sin(angle), square);
                    const glm::vec3 point = section.center + section.u * (section.ru * bend(std::cos(angle), square)) + section.v * (section.rv * bend(std::sin(angle), square));
                    points.push_back(point);
                    colours.push_back(colour(point, out));
                    uvs.push_back(uv + glm::vec2(std::fabs(round * 2.0f - 1.0f) * 2.0f - 1.0f, along * 2.0f - 1.0f) * 0.06f);
                }
            }
            addSheet(vertices, indices, points, colours, uvs, middles, rows, columns, true);
        }
        // A rounded rod from a to b, ra thick at a and rb at b (flat times that across `across`), its ends half balls: a bone of a
        // finger, which overlaps the next one at the joint and so shows a knuckle there however far it bends.
        template <typename Colour>
        void addCapsule(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 a, glm::vec3 b, float ra, float rb, glm::vec3 across, float flat, int sides, glm::vec2 uv, Colour colour) {
            const glm::vec3 t = glm::normalize(b - a);
            const glm::vec3 u = glm::normalize(across - t * glm::dot(across, t));
            const glm::vec3 v = glm::cross(t, u);
            std::vector<Section> sections;
            const float angles[5] = {1.5707963f, 1.25f, 0.9f, 0.5f, 0.0f};
            for (int i = 0; i < 5; i++) {
                const float r = ra * std::cos(angles[i]) * (i == 0 ? 0.0f : 1.0f);
                sections.push_back({a - t * (ra * std::sin(angles[i])), u, v, r, r * flat});
            }
            for (int i = 4; i >= 0; i--) {
                const float r = rb * std::cos(angles[i]) * (i == 0 ? 0.0f : 1.0f);
                sections.push_back({b + t * (rb * std::sin(angles[i])), u, v, r, r * flat});
            }
            addSections(vertices, indices, sections, sides, 2.0f, uv, colour);
        }
    }
    void Primitives::firstPersonArm(const Tomulo::Appearance::Look& look, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // The same atlas cells and tints as playerPart.
        auto cell = [](int column, int row) { return glm::vec2((static_cast<float>(column) + 0.5f) / 4.0f, (static_cast<float>(row) + 0.5f) / 4.0f); };
        const glm::vec3 skinTint = Tomulo::Appearance::skinColor(look.skin);
        const glm::vec3 sleeveTint = Tomulo::Appearance::shirtColor(look.shirt) * 0.92f;
        const glm::vec2 skin = cell(1, 0);
        auto loft = [&](const std::vector<Ring>& rings, int sides, glm::vec2 uv, const glm::vec3& tint, float square = 2.2f) {
            LoftStyle style{};
            style.sides = sides;
            style.uv = uv;
            style.tint = tint;
            style.square = square;
            addLoft(vertices, indices, rings, style);
        };
        // The sleeve reaches far back past the shoulder (to +1.6): the view only ever shows the forearm, and its far end
        // must stay off the edge of the screen in every pose and field of view. It narrows toward the wrist and ends in a
        // turned back cuff, rounded at its edges, a hand's length short of the fist (0.6), so the whole hand shows.
        loft({{{0.0f, 1.6f, 0.0f}, 0.082f, 0.082f},
              {{0.0f, -0.12f, 0.0f}, 0.082f, 0.082f},
              {{0.0f, -0.3f, 0.0f}, 0.076f, 0.075f},
              {{0.0f, -0.39f, 0.0f}, 0.068f, 0.066f},
              {{0.0f, -0.42f, 0.0f}, 0.064f, 0.062f, 0.9f}}, 16, ClothCell, sleeveTint);
        loft({{{0.0f, -0.392f, 0.0f}, 0.064f, 0.062f, 0.72f},
              {{0.0f, -0.398f, 0.0f}, 0.073f, 0.071f, 0.86f},
              {{0.0f, -0.41f, 0.0f}, 0.077f, 0.075f},
              {{0.0f, -0.445f, 0.0f}, 0.076f, 0.074f},
              {{0.0f, -0.457f, 0.0f}, 0.071f, 0.069f, 0.86f},
              {{0.0f, -0.462f, 0.0f}, 0.06f, 0.058f, 0.62f},
              {{0.0f, -0.462f, 0.0f}, 0.0f, 0.0f, 0.5f}}, 16, ClothCell, sleeveTint * 0.84f);
        // The wrist, out of the cuff and into the fist (Primitives::firstPersonFist), which turns about the grip: a ball at its
        // end, for whichever way that is.
        std::vector<Ring> wrist = {{{0.0f, -0.42f, 0.0f}, 0.05f, 0.04f, 0.8f}, {{0.0f, -0.47f, 0.0f}, 0.052f, 0.04f}};
        addJointEnd(wrist, glm::vec3(0.0f, -0.495f, 0.0f), 0.052f, 0.04f, -1.0f, true);
        loft(wrist, 12, skin, skinTint);
    }
    void Primitives::firstPersonFist(const Tomulo::Appearance::Look& look, bool left, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 skin(0.375f, 0.125f);
        const glm::vec3 skinTint = Tomulo::Appearance::skinColor(look.skin);
        // Laid out as the right hand: the handle along x through the origin (the index finger and thumb toward +x), the wrist
        // toward +y, the back of the hand toward +z and the fingers curled round the handle on -z. The left hand is its mirror.
        // Where the light would not reach, in the curl of the fingers and against the handle, it is darker.
        const auto shade = [&](const glm::vec3& point) {
            const float fromHandle = std::sqrt(point.y * point.y + point.z * point.z);
            return skinTint * (0.62f + 0.38f * glm::smoothstep(0.024f, 0.062f, fromHandle));
        };
        const auto plain = [&](const glm::vec3& point, const glm::vec3&) { return shade(point); };
        // The back of the hand and the palm, from the wrist to the knuckles: domed across the back, the heel of the hand wider
        // than the wrist, the wrist bent back a little so the knuckles stand over the handle.
        {
            struct Palm { float y, z, rx, rz, shade; };
            const Palm rings[] = {
                {0.192f, 0.010f, 0.0f, 0.0f, 0.8f},
                {0.188f, 0.010f, 0.044f, 0.030f, 0.82f},
                {0.172f, 0.010f, 0.058f, 0.039f, 0.9f},
                {0.135f, 0.016f, 0.066f, 0.044f, 1.0f},
                {0.085f, 0.028f, 0.081f, 0.047f, 1.0f},
                {0.035f, 0.040f, 0.089f, 0.045f, 1.0f},
                {0.000f, 0.048f, 0.088f, 0.037f, 1.0f},
                {-0.018f, 0.052f, 0.080f, 0.027f, 0.96f},
                {-0.027f, 0.054f, 0.060f, 0.015f, 0.92f},
                {-0.030f, 0.054f, 0.0f, 0.0f, 0.9f},
            };
            std::vector<Section> sections;
            for (const Palm& ring : rings) {
                sections.push_back({glm::vec3(0.0f, ring.y, ring.z), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), ring.rx, ring.rz});
            }
            addSections(vertices, indices, sections, 20, 2.6f, skin, plain);
        }
        // The fingers, index (+x) to little: three bones each, from the knuckle over the front of the handle, back along its
        // far side, the tip tucked in toward the palm. The middle finger's knuckle stands furthest forward, the little finger's
        // furthest back, and its bones are shorter. Each finger is darker on the sides it shares with the next.
        struct Finger { float x, r, forward, size; };
        const Finger fingers[4] = {{0.064f, 0.0235f, 0.0f, 1.0f}, {0.0215f, 0.0245f, 0.006f, 1.04f}, {-0.0215f, 0.0235f, 0.003f, 0.98f}, {-0.0615f, 0.021f, -0.008f, 0.86f}};
        for (int index = 0; index < 4; index++) {
            const Finger& finger = fingers[index];
            const auto between = [&, index](const glm::vec3& point, const glm::vec3& out) {
                const float side = out.x * (index == 0 ? (out.x < 0.0f ? 1.0f : 0.0f) : index == 3 ? (out.x > 0.0f ? 1.0f : 0.0f) : 1.0f);
                return shade(point) * (1.0f - 0.22f * std::fabs(side));
            };
            const float s = finger.size;
            const glm::vec3 knuckle(finger.x, -0.034f - finger.forward, 0.06f);
            const glm::vec3 middle(finger.x, -0.07f * s - finger.forward, -0.04f * s);
            const glm::vec3 last(finger.x, -0.005f * s - finger.forward * 0.5f, -0.05f * s);
            const glm::vec3 tip(finger.x, 0.024f * s, -0.026f * s);
            const glm::vec3 across(1.0f, 0.0f, 0.0f);
            addCapsule(vertices, indices, knuckle, middle, finger.r, finger.r * 0.96f, across, 0.84f, 12, skin, between);
            addCapsule(vertices, indices, middle, last, finger.r * 0.96f, finger.r * 0.9f, across, 0.8f, 12, skin, between);
            addCapsule(vertices, indices, last, tip, finger.r * 0.88f, finger.r * 0.76f, across, 0.78f, 10, skin, between);
        }
        // The thumb: the ball of it from the heel of the hand, then over the top of the fist and across the index finger, its
        // tip on the front of it.
        {
            const glm::vec3 base(0.044f, 0.13f, 0.008f), joint(0.088f, 0.05f, -0.016f), knuckle(0.096f, 0.006f, -0.058f), tip(0.078f, -0.032f, -0.076f);
            const glm::vec3 across(0.0f, 0.0f, 1.0f);
            addCapsule(vertices, indices, base, joint, 0.044f, 0.026f, glm::vec3(1.0f, 0.0f, 0.0f), 0.78f, 14, skin, plain);
            addCapsule(vertices, indices, joint, knuckle, 0.024f, 0.021f, across, 0.9f, 12, skin, plain);
            addCapsule(vertices, indices, knuckle, tip, 0.0205f, 0.0165f, across, 0.86f, 12, skin, plain);
        }
        // Inside the curl, where a handle goes (and within it): the fist still looks closed with nothing in it.
        addCapsule(vertices, indices, glm::vec3(-0.07f, 0.0f, 0.0f), glm::vec3(0.075f, 0.0f, 0.0f), 0.024f, 0.024f, glm::vec3(0.0f, 1.0f, 0.0f), 1.0f, 10, skin, plain);
        // Built round a handle square to the hand, then slanted (FistDiagonal): the grip and the fingers moved along y by how far
        // toward the index finger they are, the palm less and less toward the wrist, which stays where it was.
        const float slant = std::tan(FistDiagonal);
        for (Vertex& vertex : vertices) {
            const glm::vec3 p = vertex.pos;
            const float w = 1.0f - glm::smoothstep(0.03f, 0.15f, p.y);
            const float dw = p.y > 0.03f && p.y < 0.15f ? -6.0f * (p.y - 0.03f) * (0.15f - p.y) / (0.12f * 0.12f * 0.12f) : 0.0f;
            vertex.pos.y = p.y - p.x * slant * w;
            // (A normal goes by the inverse transpose of the shear's derivative.)
            const glm::mat3 shear(glm::vec3(1.0f, -slant * w, 0.0f), glm::vec3(0.0f, 1.0f - p.x * slant * dw, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
            vertex.normal = glm::normalize(glm::transpose(glm::inverse(shear)) * vertex.normal);
        }
        if (left) {
            for (Vertex& vertex : vertices) {
                vertex.pos.z = -vertex.pos.z;
                vertex.normal.z = -vertex.normal.z;
            }
            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                std::swap(indices[i + 1], indices[i + 2]);
            }
        }
    }
    void Primitives::flatQuad(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        glm::vec3 white(1.0f);
        glm::vec3 noNormal(0.0f);
        vertices = {
            {{-0.5f, -0.5f, 0.0f}, white, {0.0f, 1.0f}, noNormal},
            {{ 0.5f, -0.5f, 0.0f}, white, {1.0f, 1.0f}, noNormal},
            {{ 0.5f,  0.5f, 0.0f}, white, {1.0f, 0.0f}, noNormal},
            {{-0.5f,  0.5f, 0.0f}, white, {0.0f, 0.0f}, noNormal}
        };
        indices = {0, 1, 2, 0, 2, 3};
    }
    void Primitives::flatQuadCell(int cell, int cells, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        flatQuad(vertices, indices);
        float u0 = static_cast<float>(cell) / static_cast<float>(cells);
        float u1 = static_cast<float>(cell + 1) / static_cast<float>(cells);
        for (Vertex& vertex : vertices) {
            vertex.texCoord.x = vertex.texCoord.x < 0.5f ? u0 : u1;
        }
    }
    void Primitives::skyDome(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        const int slices = 48;
        const int stacks = 24;
        const float pi = 3.14159265358979f;
        // A vertex colour above 1 tells shader.frag to paint the sky from the time of day.
        glm::vec3 white(2.0f);
        glm::vec3 noNormal(0.0f);
        vertices.clear();
        indices.clear();
        for (int i = 0; i <= stacks; i++) {
            float v = static_cast<float>(i) / stacks;
            float phi = pi * 0.5f - pi * v;
            for (int j = 0; j <= slices; j++) {
                float u = static_cast<float>(j) / slices;
                float theta = 2.0f * pi * u;
                glm::vec3 position(std::cos(phi) * std::cos(theta), std::sin(phi), std::cos(phi) * std::sin(theta));
                vertices.push_back({position, white, {u, v}, noNormal});
            }
        }
        // Wound to face inwards.
        for (int i = 0; i < stacks; i++) {
            for (int j = 0; j < slices; j++) {
                uint32_t a = static_cast<uint32_t>(i * (slices + 1) + j);
                uint32_t b = a + static_cast<uint32_t>(slices + 1);
                indices.insert(indices.end(), {a, b, b + 1, a, b + 1, a + 1});
            }
        }
    }
    void Primitives::rainDrops(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        const int drops = 4500;
        vertices.clear();
        indices.clear();
        uint32_t state = 12345u;
        auto random = [&state]() {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>((state >> 8) & 0xFFFFFF) / 16777216.0f;
        };
        for (int i = 0; i < drops; i++) {
            // The position is where the drop is in the box around the camera (0 to 1 each way, see shader.vert); the
            // colour holds two random numbers and the marker (blue above 2.5); the texture coordinate the corner.
            glm::vec3 where(random(), random(), random());
            glm::vec3 marker(random(), random(), 3.0f);
            uint32_t base = static_cast<uint32_t>(vertices.size());
            vertices.push_back({where, marker, {0.0f, 0.0f}, glm::vec3(0.0f)});
            vertices.push_back({where, marker, {1.0f, 0.0f}, glm::vec3(0.0f)});
            vertices.push_back({where, marker, {1.0f, 1.0f}, glm::vec3(0.0f)});
            vertices.push_back({where, marker, {0.0f, 1.0f}, glm::vec3(0.0f)});
            indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3, base, base + 2, base + 1, base, base + 3, base + 2});
        }
    }
    void Primitives::lightningBolt(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int shape) {
        vertices.clear();
        indices.clear();
        uint32_t state = 40503u + static_cast<uint32_t>(shape) * 2654435761u;
        auto random = [&state]() {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>((state >> 8) & 0xFFFFFF) / 16777216.0f;
        };
        // From one end to the other in 2^depth steps: each middle is pushed aside, by less the shorter the piece, so it is
        // jagged at every size.
        auto jagged = [&](const glm::vec3& from, const glm::vec3& to, int depth, float rough) {
            std::vector<glm::vec3> line(static_cast<size_t>(1 << depth) + 1);
            line.front() = from;
            line.back() = to;
            for (size_t step = line.size() - 1; step > 1; step /= 2) {
                for (size_t i = step / 2; i < line.size(); i += step) {
                    const glm::vec3& a = line[i - step / 2];
                    const glm::vec3& b = line[i + step / 2];
                    const float length = glm::distance(a, b);
                    const glm::vec3 aside(random() - 0.5f, (random() - 0.5f) * 0.3f, random() - 0.5f);
                    line[i] = (a + b) * 0.5f + aside * (length * rough);
                }
            }
            return line;
        };
        // Two vertices at each point of the line, side by side.
        auto ribbon = [&](const std::vector<glm::vec3>& line, float bright, float thick, float brightEnd, float thickEnd) {
            const uint32_t first = static_cast<uint32_t>(vertices.size());
            for (size_t i = 0; i < line.size(); i++) {
                const glm::vec3 way = line[std::min(i + 1, line.size() - 1)] - line[i == 0 ? 0 : i - 1];
                const float along = static_cast<float>(i) / static_cast<float>(line.size() - 1);
                const glm::vec3 colour(bright + (brightEnd - bright) * along, thick + (thickEnd - thick) * along, -1.0f);
                // It goes into the cloud at the top.
                const float top = 1.0f - glm::smoothstep(0.86f, 1.0f, line[i].y);
                vertices.push_back({line[i], colour, {0.0f, top}, way});
                vertices.push_back({line[i], colour, {1.0f, top}, way});
            }
            for (uint32_t i = 0; i + 1 < static_cast<uint32_t>(line.size()); i++) {
                const uint32_t at = first + i * 2;
                indices.insert(indices.end(), {at, at + 1, at + 2, at + 1, at + 3, at + 2});
            }
        };
        const glm::vec3 cloud((random() - 0.5f) * 0.3f, 1.0f, (random() - 0.5f) * 0.3f);
        const std::vector<glm::vec3> trunk = jagged(glm::vec3(0.0f), cloud, 8, 0.42f);
        ribbon(trunk, 1.0f, 1.0f, 1.0f, 1.0f);
        // The branches leave it downwards and outwards, and thin out to nothing.
        const int branches = 9 + static_cast<int>(random() * 7.0f);
        for (int i = 0; i < branches; i++) {
            const size_t from = static_cast<size_t>((0.05f + 0.85f * random()) * static_cast<float>(trunk.size() - 1));
            const float length = 0.05f + 0.2f * random();
            const float angle = 6.2831853f * random();
            const glm::vec3 to = trunk[from] + glm::vec3(std::cos(angle) * length * 0.8f, -length * (0.5f + 0.5f * random()), std::sin(angle) * length * 0.8f);
            ribbon(jagged(trunk[from], glm::vec3(to.x, std::max(to.y, 0.01f), to.z), 5, 0.5f), 0.62f, 0.5f, 0.3f, 0.12f);
        }
    }
    // Quadrant middles of textures/items.png (u right, v down).
    static const glm::vec2 SkinUV(0.25f, 0.25f);
    static const glm::vec2 WoodUV(0.75f, 0.25f);
    static const glm::vec2 MetalUV(0.25f, 0.75f);
    static const glm::vec2 SleeveUV(0.75f, 0.75f);
    namespace {
        // A metal's tint over the plain metal texture (0 copper, 1 iron, 2 gold, 3 bronze, 4 steel, 5 silver, 6 mithril, 7 tungstenite, 8 astralite, 9 stone): Primitives::weapon and the armour
        // use it on their own metal boxes, and a tiered tool's head above stone uses it the same way.
        glm::vec3 metalTint(int metal) {
            switch (metal) {
                case 0: return glm::vec3(0.82f, 0.48f, 0.28f);
                case 2: return glm::vec3(1.0f, 0.82f, 0.26f);
                case 3: return glm::vec3(0.72f, 0.46f, 0.20f);
                case 4: return glm::vec3(0.52f, 0.55f, 0.60f);
                case 5: return glm::vec3(0.88f, 0.90f, 0.96f);
                case 6: return glm::vec3(0.34f, 0.42f, 0.84f);
                case 7: return glm::vec3(0.30f, 0.68f, 0.38f);
                case 8: return glm::vec3(0.34f, 0.84f, 0.88f);
                // Stone (Combat::StoneWeapon: arms only, no armour is made of it).
                case 9: return glm::vec3(0.6f, 0.6f, 0.62f);
                // The boss metals: wyrmsteel a deep bronzed red, dreadforged near black with a violet sheen, starforged pale gold-white.
                case 10: return glm::vec3(0.72f, 0.22f, 0.16f);
                case 11: return glm::vec3(0.28f, 0.2f, 0.36f);
                case 12: return glm::vec3(1.05f, 0.98f, 0.78f);
                // The archer's (leathers: tan, studded darker, mithril-studded blue-grey, wyrmhide red-brown, stormstalker
                // storm grey-teal) and the mage's (wool off-white, silverweave silver-lilac, sapphire-woven blue, voidweave
                // deep purple, starfall midnight with gold).
                case 13: return glm::vec3(0.62f, 0.42f, 0.24f);
                case 14: return glm::vec3(0.44f, 0.30f, 0.18f);
                case 15: return glm::vec3(0.40f, 0.44f, 0.62f);
                case 16: return glm::vec3(0.55f, 0.20f, 0.14f);
                case 17: return glm::vec3(0.32f, 0.52f, 0.56f);
                case 18: return glm::vec3(0.88f, 0.85f, 0.76f);
                case 19: return glm::vec3(0.78f, 0.74f, 0.90f);
                case 20: return glm::vec3(0.18f, 0.32f, 0.85f);
                case 21: return glm::vec3(0.30f, 0.10f, 0.42f);
                case 22: return glm::vec3(0.16f, 0.16f, 0.40f);
                default: return glm::vec3(0.74f, 0.76f, 0.8f);
            }
        }
        // A tool head's tint at a tier above wood (Terrain::ToolTier), which keeps the plain metal texture
        // untinted: stone is a plain grey, copper/iron/gold match the ingot (metal = tier - Terrain::TierCopper).
        glm::vec3 toolTierTint(int tier) {
            return tier <= 1 ? glm::vec3(0.62f, 0.62f, 0.64f) : metalTint(tier - 2);
        }
        // A wood's tint over the plain wood texture (Terrain::Trees::Kind order): oak, pine, birch, maple, cherry, willow,
        // mahogany, yew, aetherwood (a green sheen) and giant cedar. Bows and fishing rods.
        glm::vec3 woodTint(int wood) {
            static const glm::vec3 woods[] = {{0.78f, 0.58f, 0.36f}, {0.85f, 0.62f, 0.42f}, {0.95f, 0.85f, 0.68f}, {0.95f, 0.74f, 0.5f},  {0.86f, 0.46f, 0.36f},
                                              {0.9f, 0.82f, 0.56f},  {0.58f, 0.3f, 0.22f},  {0.78f, 0.5f, 0.26f},  {0.48f, 0.82f, 0.68f}, {0.92f, 0.38f, 0.28f}};
            return woods[std::clamp(wood, 0, static_cast<int>(std::size(woods)) - 1)];
        }

        // Building for a body far off (Primitives::FarItems).
        bool farItems = false;
        // Every other entry of a list (the first and the last always), for a far item; keep(i) keeps one more.
        template <typename T, typename Keep>
        std::vector<T> everyOtherOf(const std::vector<T>& list, Keep keep) {
            std::vector<T> fewer;
            for (size_t i = 0; i < list.size(); i++) {
                if (i % 2 == 0 || i + 1 == list.size() || keep(i)) {
                    fewer.push_back(list[i]);
                }
            }
            return fewer;
        }
        // What the held items are made of beyond boxes: round tubes (handles, wraps, guards, faceted heads) and flat plates
        // (blades, an axe's head, a spade), on one quadrant of the item atlas (a small square round uv, as addBox samples it)
        // with a tint.
        //
        // One flat face p0..p3 (a triangle where two corners meet), counter clockwise round its normal unless out says
        // otherwise, when it is turned to face that way. Nothing for a face with no area.
        void addFace(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3 (&p)[4], const glm::vec2 (&uv)[4], glm::vec3 tint, const glm::vec3* out = nullptr) {
            glm::vec3 normal = glm::cross(p[2] - p[0], p[3] - p[1]);
            const float size = glm::length(normal);
            if (size < 1.0e-10f) {
                return;
            }
            normal /= size;
            const bool flip = out != nullptr && glm::dot(normal, *out) < 0.0f;
            if (flip) {
                normal = -normal;
            }
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            for (int i = 0; i < 4; i++) {
                vertices.push_back({p[i], tint, uv[i], normal});
            }
            if (flip) {
                indices.insert(indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
            } else {
                indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
            }
        }
        // A point of a tube's path: where, its half sizes across it (along the frame's first and second axes) and a shade.
        struct TubeRing {
            glm::vec3 at;
            glm::vec2 radius;
            float shade = 1.0f;
        };
        // How a tube is drawn. The first axis of each section is `up` made square to the path; square is the outline's exponent
        // (2 round, higher toward a rounded box); turn starts the corners that far round (pi / sides puts a flat, not a
        // corner, toward up). flat: each face its own normal, a faceted head; else smooth. loop: the path closes on itself.
        struct TubeStyle {
            int sides = 8;
            glm::vec2 uv = WoodUV;
            glm::vec3 tint = glm::vec3(1.0f);
            float square = 2.0f;
            float spread = 0.08f;
            bool flat = false;
            glm::vec3 up = glm::vec3(1.0f, 0.0f, 0.0f);
            float turn = 0.0f;
            bool loop = false;
        };
        void addTube(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, std::vector<TubeRing> rings, TubeStyle style) {
            if (farItems) {
                // Half the sides (an even number, four at least), and half the sections of a long one, keeping the ends and
                // what closes them.
                style.sides = std::max(4, (style.sides / 2 + 1) / 2 * 2);
                if (rings.size() >= 6) {
                    const auto closed = [&](size_t i) { return glm::length(rings[i].radius) < 1.0e-6f; };
                    rings = everyOtherOf(rings, [&](size_t i) {
                        return !style.loop && (closed(i) || (i > 0 && closed(i - 1)) || (i + 1 < rings.size() && closed(i + 1)));
                    });
                }
            }
            const int count = static_cast<int>(rings.size());
            if (count < 2) {
                return;
            }
            std::vector<glm::vec3> us, vs;
            glm::vec3 tangent(0.0f, 1.0f, 0.0f), lastU = style.up;
            for (int row = 0; row < count; row++) {
                int before = row - 1, after = row + 1;
                if (style.loop) {
                    before = (row + count - 1) % count;
                    after = (row + 1) % count;
                } else {
                    before = std::max(before, 0);
                    after = std::min(after, count - 1);
                }
                const glm::vec3 way = rings[static_cast<size_t>(after)].at - rings[static_cast<size_t>(before)].at;
                if (glm::length(way) > 1.0e-7f) {
                    tangent = glm::normalize(way);
                }
                glm::vec3 u = style.up - tangent * glm::dot(style.up, tangent);
                if (glm::length(u) < 1.0e-4f) {
                    u = lastU - tangent * glm::dot(lastU, tangent);
                }
                u = glm::normalize(u);
                lastU = u;
                us.push_back(u);
                vs.push_back(glm::cross(tangent, u));
            }
            if (style.loop) {
                rings.push_back(rings.front());
                us.push_back(us.front());
                vs.push_back(vs.front());
            }
            const int rows = static_cast<int>(rings.size()), columns = style.sides + 1;
            std::vector<glm::vec3> points, colours, middles;
            std::vector<glm::vec2> uvs;
            for (int row = 0; row < rows; row++) {
                const TubeRing& ring = rings[static_cast<size_t>(row)];
                middles.push_back(ring.at);
                const float along = static_cast<float>(row) / static_cast<float>(rows - 1);
                for (int column = 0; column < columns; column++) {
                    const float round = static_cast<float>(column) / static_cast<float>(style.sides);
                    const float angle = style.turn + 6.2831853f * round;
                    points.push_back(ring.at + us[static_cast<size_t>(row)] * (ring.radius.x * bend(std::cos(angle), style.square)) +
                                     vs[static_cast<size_t>(row)] * (ring.radius.y * bend(std::sin(angle), style.square)));
                    colours.push_back(style.tint * ring.shade);
                    uvs.push_back(style.uv + glm::vec2(std::fabs(round * 2.0f - 1.0f) * 2.0f - 1.0f, along * 2.0f - 1.0f) * style.spread);
                }
            }
            if (!style.flat) {
                addSheet(vertices, indices, points, colours, uvs, middles, rows, columns, true);
                return;
            }
            // Round each section counter clockwise about the path, and on along it: each face is counter clockwise seen
            // from outside, a flat end's too.
            for (int row = 0; row + 1 < rows; row++) {
                for (int column = 0; column < style.sides; column++) {
                    const size_t a = static_cast<size_t>(row * columns + column), b = a + 1, d = a + static_cast<size_t>(columns), c = d + 1;
                    const glm::vec3 quad[4] = {points[a], points[b], points[c], points[d]};
                    const glm::vec2 texture[4] = {uvs[a], uvs[b], uvs[c], uvs[d]};
                    addFace(vertices, indices, quad, texture, (colours[a] + colours[d]) * 0.5f);
                }
            }
        }
        // Closes a tube's end (its last ring, or its first): a dome `rise` times its radius high, or flat for 0.
        void capTube(std::vector<TubeRing>& rings, bool atEnd, float rise, int steps = 2) {
            const TubeRing edge = atEnd ? rings.back() : rings.front();
            const glm::vec3 out = glm::normalize(edge.at - (atEnd ? rings[rings.size() - 2] : rings[1]).at);
            std::vector<TubeRing> dome;
            if (rise <= 0.0f) {
                dome.push_back({edge.at, glm::vec2(0.0f), edge.shade});
            } else {
                const float reach = std::max(edge.radius.x, edge.radius.y) * rise;
                for (int i = 1; i <= steps; i++) {
                    const float angle = 1.5707963f * static_cast<float>(i) / static_cast<float>(steps);
                    dome.push_back({edge.at + out * (reach * std::sin(angle)), edge.radius * (i == steps ? 0.0f : std::cos(angle)), edge.shade});
                }
            }
            if (atEnd) {
                rings.insert(rings.end(), dome.begin(), dome.end());
            } else {
                rings.insert(rings.begin(), dome.rbegin(), dome.rend());
            }
        }
        // A tube closed at both ends (rises as capTube's).
        void addClosedTube(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, std::vector<TubeRing> rings, const TubeStyle& style, float startRise, float endRise) {
            capTube(rings, false, startRise);
            capTube(rings, true, endRise);
            addTube(vertices, indices, std::move(rings), style);
        }
        // A flat piece (a blade, an axe's head, a spade): rows of points at ss along it and rs across it (each 0 to 1), each
        // place(s, r) = (x, y, the middle's z, half thickness), the faces that far out to both sides along z, and the rim round
        // its sides. Flat shaded, so a bevel down to an edge shows as its own face; colour(s, r) tints a face by its middle.
        template <typename Place, typename Colour>
        void addPlate(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, std::vector<float> ss, std::vector<float> rs, Place place, glm::vec2 uv,
                      float spread, Colour colour) {
            if (farItems) {
                const auto none = [](size_t) { return false; };
                if (ss.size() >= 5) ss = everyOtherOf(ss, none);
                if (rs.size() >= 5) rs = everyOtherOf(rs, none);
            }
            const int rows = static_cast<int>(ss.size()), columns = static_cast<int>(rs.size());
            std::vector<glm::vec4> grid;
            for (int i = 0; i < rows; i++) {
                for (int j = 0; j < columns; j++) {
                    grid.push_back(place(ss[static_cast<size_t>(i)], rs[static_cast<size_t>(j)]));
                }
            }
            const auto at = [&](int i, int j) -> const glm::vec4& { return grid[static_cast<size_t>(i * columns + j)]; };
            const auto side = [&](int i, int j, float sign) {
                const glm::vec4& g = at(i, j);
                return glm::vec3(g.x, g.y, g.z + g.w * sign);
            };
            const auto texture = [&](int i, int j) { return uv + glm::vec2(rs[static_cast<size_t>(j)] * 2.0f - 1.0f, ss[static_cast<size_t>(i)] * 2.0f - 1.0f) * spread; };
            const glm::vec3 front(0.0f, 0.0f, 1.0f), back(0.0f, 0.0f, -1.0f);
            for (int i = 0; i + 1 < rows; i++) {
                for (int j = 0; j + 1 < columns; j++) {
                    const glm::vec3 tint = colour((ss[static_cast<size_t>(i)] + ss[static_cast<size_t>(i + 1)]) * 0.5f, (rs[static_cast<size_t>(j)] + rs[static_cast<size_t>(j + 1)]) * 0.5f);
                    const glm::vec2 t[4] = {texture(i, j), texture(i, j + 1), texture(i + 1, j + 1), texture(i + 1, j)};
                    const glm::vec3 f[4] = {side(i, j, 1.0f), side(i, j + 1, 1.0f), side(i + 1, j + 1, 1.0f), side(i + 1, j, 1.0f)};
                    const glm::vec3 b[4] = {side(i, j, -1.0f), side(i, j + 1, -1.0f), side(i + 1, j + 1, -1.0f), side(i + 1, j, -1.0f)};
                    addFace(vertices, indices, f, t, tint, &front);
                    addFace(vertices, indices, b, t, tint, &back);
                }
            }
            // The rim from one point of the outline to the next, facing away from the points a step inside.
            const auto rim = [&](int i0, int j0, int i1, int j1, int di, int dj) {
                const glm::vec3 edge = (glm::vec3(at(i0, j0)) + glm::vec3(at(i1, j1))) * 0.5f;
                const glm::vec3 inside = (glm::vec3(at(i0 + di, j0 + dj)) + glm::vec3(at(i1 + di, j1 + dj))) * 0.5f;
                glm::vec3 out = edge - inside;
                out.z = 0.0f;
                const glm::vec3 p[4] = {side(i0, j0, 1.0f), side(i1, j1, 1.0f), side(i1, j1, -1.0f), side(i0, j0, -1.0f)};
                const glm::vec2 t[4] = {texture(i0, j0), texture(i1, j1), texture(i1, j1), texture(i0, j0)};
                addFace(vertices, indices, p, t, colour(ss[static_cast<size_t>(i0)], rs[static_cast<size_t>(j0)]), &out);
            };
            for (int i = 0; i + 1 < rows; i++) {
                rim(i, 0, i + 1, 0, 0, 1);
                rim(i, columns - 1, i + 1, columns - 1, 0, -1);
            }
            for (int j = 0; j + 1 < columns; j++) {
                rim(0, j, 0, j + 1, 1, 0);
                rim(rows - 1, j, rows - 1, j + 1, -1, 0);
            }
        }
        // Turns the vertices from first on by turn, then moves them by shift.
        void placeVertices(std::vector<Vertex>& vertices, size_t first, const glm::mat3& turn, const glm::vec3& shift) {
            for (size_t i = first; i < vertices.size(); i++) {
                vertices[i].pos = turn * vertices[i].pos + shift;
                vertices[i].normal = turn * vertices[i].normal;
            }
        }
        // A value from a table at x (xs rising), straight between its points.
        float fromTable(std::initializer_list<float> xs, std::initializer_list<float> ys, float x) {
            const float* px = xs.begin();
            const float* py = ys.begin();
            const size_t n = std::min(xs.size(), ys.size());
            if (x <= px[0]) {
                return py[0];
            }
            for (size_t i = 0; i + 1 < n; i++) {
                if (x <= px[i + 1]) {
                    return glm::mix(py[i], py[i + 1], (x - px[i]) / (px[i + 1] - px[i]));
                }
            }
            return py[n - 1];
        }
        // A wooden handle up the y axis from bottom to top (radius along x and z: an axe's is oval), swelling to a knob at its
        // foot, a little thinner toward the top, both ends rounded; bow bends it toward x (its middle that far out).
        void addHandle(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, float bottom, float top, glm::vec2 radius, float knob = 1.2f, float bow = 0.0f,
                       glm::vec3 tint = glm::vec3(1.0f), int sides = 8) {
            std::vector<TubeRing> rings;
            for (float f : {0.0f, 0.025f, 0.07f, 0.14f, 0.3f, 0.5f, 0.7f, 0.86f, 1.0f}) {
                const float swell = f < 0.01f ? knob : f < 0.05f ? glm::mix(1.0f, knob, 0.8f) : f < 0.1f ? 0.96f : 1.0f - 0.07f * f;
                rings.push_back({glm::vec3(bow * std::sin(3.14159265f * f), glm::mix(bottom, top, f), 0.0f), radius * swell, f < 0.05f ? 0.9f : 1.0f});
            }
            TubeStyle style;
            style.sides = sides;
            style.tint = tint;
            addClosedTube(vertices, indices, std::move(rings), style, 0.45f, 0.5f);
        }
        // A grip wound with leather (the sleeve's cell, as the old boxes had it), up the y axis from base for length: bands
        // with dark grooves between them, swelling in the middle by swell.
        void addWrap(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 base, float length, glm::vec2 radius, int bands, glm::vec3 tint = glm::vec3(1.0f),
                     float swell = 0.0f, int sides = 8) {
            std::vector<TubeRing> rings;
            for (int i = 0; i <= bands * 2; i++) {
                const float f = static_cast<float>(i) / static_cast<float>(bands * 2);
                const bool groove = i % 2 == 0;
                const float size = (groove ? 0.9f : 1.0f) * (1.0f + swell * std::sin(3.14159265f * f));
                rings.push_back({base + glm::vec3(0.0f, length * f, 0.0f), radius * size, groove ? 0.62f : 1.0f});
            }
            TubeStyle style;
            style.sides = sides;
            style.uv = SleeveUV;
            style.tint = tint;
            addClosedTube(vertices, indices, std::move(rings), style, 0.0f, 0.0f);
        }
        // A quadratic curve from a to c bent toward b, at f (0 to 1).
        glm::vec3 curve(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float f) {
            return a * ((1.0f - f) * (1.0f - f)) + b * (2.0f * f * (1.0f - f)) + c * (f * f);
        }
    }
    Primitives::FarItems::FarItems(bool far) : was(farItems) {
        farItems = far;
    }
    Primitives::FarItems::~FarItems() {
        farItems = was;
    }
    void Primitives::hand(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // Open hand, palm towards +Z: sleeve, palm, four fingers and a thumb.
        addBox(vertices, indices, {0.0f, -0.13f, 0.0f}, {0.14f, 0.1f, 0.08f}, SleeveUV);
        addBox(vertices, indices, {0.0f, -0.02f, 0.0f}, {0.13f, 0.13f, 0.055f}, SkinUV);
        const float lengths[4] = {0.085f, 0.11f, 0.12f, 0.1f};
        for (int i = 0; i < 4; i++) {
            float x = -0.048f + 0.032f * static_cast<float>(i);
            addBox(vertices, indices, {x, 0.045f + lengths[i] * 0.5f, 0.0f}, {0.027f, lengths[i], 0.045f}, SkinUV);
        }
        addBox(vertices, indices, {0.085f, -0.005f, 0.008f}, {0.06f, 0.032f, 0.04f}, SkinUV);
    }
    void Primitives::hammer(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // Wooden handle with a grip, metal head with a face and a claw side.
        addBox(vertices, indices, {0.0f, -0.02f, 0.0f}, {0.035f, 0.32f, 0.035f}, WoodUV);
        addBox(vertices, indices, {0.0f, -0.14f, 0.0f}, {0.045f, 0.08f, 0.045f}, SleeveUV);
        addBox(vertices, indices, {0.0f, 0.15f, 0.0f}, {0.16f, 0.06f, 0.06f}, MetalUV);
        addBox(vertices, indices, {0.095f, 0.15f, 0.0f}, {0.03f, 0.075f, 0.075f}, MetalUV);
        addBox(vertices, indices, {-0.1f, 0.135f, 0.0f}, {0.05f, 0.03f, 0.045f}, MetalUV);
    }
    void Primitives::shovel(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // A round wooden shaft with a T grip on top, a metal socket and a cupped spade rounding to a point, its top edge rolled
        // over and a rib down its back.
        addHandle(vertices, indices, -0.118f, 0.17f, glm::vec2(0.014f), 1.0f);
        TubeStyle wood;
        wood.up = glm::vec3(0.0f, 1.0f, 0.0f);
        addClosedTube(vertices, indices, {{{-0.046f, 0.172f, 0.0f}, glm::vec2(0.0135f)}, {{-0.03f, 0.172f, 0.0f}, glm::vec2(0.0118f)}, {{0.0f, 0.172f, 0.0f}, glm::vec2(0.0128f)},
                                          {{0.03f, 0.172f, 0.0f}, glm::vec2(0.0118f)}, {{0.046f, 0.172f, 0.0f}, glm::vec2(0.0135f)}},
                      wood, 0.6f, 0.6f);
        const float cup = 0.012f;
        const auto middle = [cup](float x) { return 0.006f - cup * (x / 0.056f) * (x / 0.056f); };
        TubeStyle metal;
        metal.uv = MetalUV;
        metal.flat = true;
        metal.turn = 3.14159265f / 8.0f;
        addClosedTube(vertices, indices, {{{0.0f, -0.142f, 0.002f}, {0.012f, 0.008f}}, {{0.0f, -0.124f, 0.0f}, glm::vec2(0.0195f)}, {{0.0f, -0.092f, 0.0f}, glm::vec2(0.017f)},
                                          {{0.0f, -0.086f, 0.0f}, glm::vec2(0.0158f)}},
                      metal, 0.0f, 0.0f);
        addPlate(vertices, indices, {0.0f, 0.06f, 0.2f, 0.35f, 0.5f, 0.62f, 0.74f, 0.84f, 0.92f, 0.97f, 1.0f}, {0.0f, 0.1f, 0.25f, 0.4f, 0.5f, 0.6f, 0.75f, 0.9f, 1.0f},
                 [&](float s, float r) {
                     const float t = std::max(s - 0.45f, 0.0f) / 0.55f;
                     const float half = std::max(0.056f * std::sqrt(std::max(1.0f - t * t, 0.0f)), 0.005f) * (s < 0.03f ? 0.97f : 1.0f);
                     const float x = (r * 2.0f - 1.0f) * half;
                     return glm::vec4(x, glm::mix(-0.122f, -0.238f, s), middle(x), std::min(0.0036f, (1.0f - s) * 0.04f + 0.0008f));
                 },
                 MetalUV, 0.1f, [](float s, float) { return glm::vec3(s > 0.9f ? 1.12f : 1.0f); });
        metal.flat = false;
        metal.sides = 6;
        metal.up = glm::vec3(0.0f, 1.0f, 0.0f);
        std::vector<TubeRing> roll;
        for (int i = 0; i <= 6; i++) {
            const float x = -0.056f + 0.112f * static_cast<float>(i) / 6.0f;
            roll.push_back({{x, -0.122f, middle(x)}, glm::vec2(0.0055f)});
        }
        addClosedTube(vertices, indices, std::move(roll), metal, 0.6f, 0.6f);
        metal.up = glm::vec3(1.0f, 0.0f, 0.0f);
        addClosedTube(vertices, indices, {{{0.0f, -0.124f, 0.0005f}, {0.008f, 0.0045f}}, {{0.0f, -0.16f, 0.0008f}, {0.0062f, 0.0038f}}, {{0.0f, -0.205f, 0.0018f}, {0.0025f, 0.002f}}},
                      metal, 0.0f, 0.8f);
    }
    void Primitives::leveller(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // A round handle with a knob on top, a board with rounded corners, a bevelled metal edge under it and two braces from
        // the handle out to the board.
        addHandle(vertices, indices, -0.115f, 0.178f, glm::vec2(0.0138f), 1.0f);
        TubeStyle wood;
        wood.sides = 10;
        addClosedTube(vertices, indices, {{{0.0f, 0.168f, 0.0f}, glm::vec2(0.0145f)}, {{0.0f, 0.18f, 0.0f}, glm::vec2(0.019f)}, {{0.0f, 0.192f, 0.0f}, glm::vec2(0.0175f)}},
                      wood, 0.0f, 0.6f);
        wood.up = glm::vec3(0.0f, 1.0f, 0.0f);
        wood.square = 4.0f;
        wood.sides = 12;
        addClosedTube(vertices, indices, {{{-0.15f, -0.13f, 0.0f}, {0.0175f, 0.025f}}, {{0.15f, -0.13f, 0.0f}, {0.0175f, 0.025f}}}, wood, 0.18f, 0.18f);
        TubeStyle metal;
        metal.uv = MetalUV;
        metal.flat = true;
        metal.up = glm::vec3(0.0f, 1.0f, 0.0f);
        metal.square = 3.0f;
        metal.turn = 3.14159265f / 8.0f;
        addClosedTube(vertices, indices, {{{-0.16f, -0.16f, 0.0f}, {0.0155f, 0.0075f}}, {{0.16f, -0.16f, 0.0f}, {0.0155f, 0.0075f}}}, metal, 0.0f, 0.0f);
        TubeStyle brace;
        brace.sides = 6;
        for (float side : {-1.0f, 1.0f}) {
            addClosedTube(vertices, indices, {{{0.0f, -0.035f, 0.0f}, glm::vec2(0.0068f), 0.9f}, {{side * 0.1f, -0.118f, 0.0f}, glm::vec2(0.0068f), 0.9f}}, brace, 0.0f, 0.0f);
        }
    }
    void Primitives::bucket(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int contents, bool iron) {
        vertices.clear();
        indices.clear();
        // Twelve staves around, a little wider at the top, standing on a bottom; two metal bands; a handle that arches
        // from the two ears over the middle. The iron one is the same shape in thin iron sheet (the panels a little wider,
        // so the sides close), with a rolled rim at the top, a darker seam band near the bottom and a bare wire bail.
        const glm::vec3 metal = metalTint(1);
        const glm::vec2 sideUV = iron ? MetalUV : WoodUV;
        const float pi = 3.14159265f;
        const int staves = 12;
        const float bottom = -0.19f;
        const float top = 0.0f;
        for (int i = 0; i < staves; i++) {
            const float angle = 2.0f * pi * (static_cast<float>(i) + 0.5f) / static_cast<float>(staves);
            for (int part = 0; part < 2; part++) {
                // Two pieces per stave, the upper one further out: the bucket widens towards the top.
                const float y0 = part == 0 ? bottom : (bottom + top) * 0.5f;
                const float y1 = part == 0 ? (bottom + top) * 0.5f : top;
                const float radius = part == 0 ? 0.085f : 0.095f;
                const glm::vec3 center(std::cos(angle) * radius, (y0 + y1) * 0.5f, std::sin(angle) * radius);
                const size_t first = vertices.size();
                if (iron) {
                    addBox(vertices, indices, center, {0.008f, y1 - y0, 0.05f}, sideUV, nullptr, 0.1f, metal * (i % 2 == 0 ? 1.0f : 0.94f));
                } else {
                    addBox(vertices, indices, center, {0.014f, y1 - y0, 0.047f}, sideUV, nullptr, 0.1f, glm::vec3(i % 2 == 0 ? 1.0f : 0.86f));
                }
                // Turn the stave to face out.
                const float c = std::cos(angle), s = std::sin(angle);
                for (size_t v = first; v < vertices.size(); v++) {
                    glm::vec3 p = vertices[v].pos - center;
                    vertices[v].pos = center + glm::vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c);
                    glm::vec3 n = vertices[v].normal;
                    vertices[v].normal = glm::vec3(n.x * c - n.z * s, n.y, n.x * s + n.z * c);
                }
            }
        }
        addBox(vertices, indices, {0.0f, bottom + 0.008f, 0.0f}, {0.15f, 0.016f, 0.15f}, sideUV, nullptr, 0.1f, iron ? metal * 0.75f : glm::vec3(0.8f));
        for (float y : {bottom + 0.035f, top - 0.03f}) {
            const bool low = y < (bottom + top) * 0.5f;
            const float radius = low ? 0.093f : 0.103f;
            for (int i = 0; i < staves; i++) {
                const float angle = 2.0f * pi * (static_cast<float>(i) + 0.5f) / static_cast<float>(staves);
                // The iron pail's rim is rolled over at the very top and stands out further; its low band is a dark seam.
                const glm::vec3 center(std::cos(angle) * (iron && !low ? radius + 0.002f : radius), iron && !low ? top - 0.008f : y, std::sin(angle) * (iron && !low ? radius + 0.002f : radius));
                const size_t first = vertices.size();
                if (iron) {
                    addBox(vertices, indices, center, low ? glm::vec3(0.006f, 0.012f, 0.058f) : glm::vec3(0.012f, 0.016f, 0.058f), MetalUV, nullptr, 0.1f,
                           low ? metal * 0.6f : metal * 1.12f);
                } else {
                    addBox(vertices, indices, center, {0.006f, 0.018f, 0.056f}, MetalUV);
                }
                const float c = std::cos(angle), s = std::sin(angle);
                for (size_t v = first; v < vertices.size(); v++) {
                    glm::vec3 p = vertices[v].pos - center;
                    vertices[v].pos = center + glm::vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c);
                    glm::vec3 n = vertices[v].normal;
                    vertices[v].normal = glm::vec3(n.x * c - n.z * s, n.y, n.x * s + n.z * c);
                }
            }
        }
        // Ears and the handle: up from each side, then across the top. The iron pail's ears are riveted on (a dark rivet
        // on each), and its bail is bare wire with no wooden grip.
        const glm::vec3 fitting = iron ? metal * 0.85f : glm::vec3(1.0f);
        for (float side : {-1.0f, 1.0f}) {
            addBox(vertices, indices, {0.104f * side, top - 0.02f, 0.0f}, {0.012f, 0.03f, 0.02f}, MetalUV, nullptr, 0.1f, fitting);
            addBox(vertices, indices, {0.1f * side, top + 0.06f, 0.0f}, {0.008f, 0.13f, 0.008f}, MetalUV, nullptr, 0.1f, fitting);
            addBox(vertices, indices, {0.07f * side, top + 0.14f, 0.0f}, {0.06f, 0.008f, 0.008f}, MetalUV, nullptr, 0.1f, fitting);
            addBox(vertices, indices, {0.085f * side, top + 0.127f, 0.0f}, {0.012f, 0.03f, 0.008f}, MetalUV, nullptr, 0.1f, fitting);
            if (iron) {
                addBox(vertices, indices, {0.111f * side, top - 0.02f, 0.0f}, {0.004f, 0.008f, 0.008f}, MetalUV, nullptr, 0.1f, metal * 0.45f);
            }
        }
        if (iron) {
            addBox(vertices, indices, {0.0f, top + 0.145f, 0.0f}, {0.09f, 0.008f, 0.008f}, MetalUV, nullptr, 0.1f, fitting);
        } else {
            addBox(vertices, indices, {0.0f, top + 0.15f, 0.0f}, {0.09f, 0.022f, 0.022f}, WoodUV);
        }
        if (contents == 1) {
            // The water a little under the rim (the items texture's metal, tinted blue).
            addBox(vertices, indices, {0.0f, top - 0.035f, 0.0f}, {0.17f, 0.01f, 0.17f}, MetalUV, nullptr, 0.1f, glm::vec3(0.25f, 0.5f, 0.95f));
        } else if (contents == 2) {
            // Lava: red in (1.42, 1.5) makes shader.frag light it like a flame, so it glows.
            addBox(vertices, indices, {0.0f, top - 0.035f, 0.0f}, {0.17f, 0.01f, 0.17f}, MetalUV, nullptr, 0.1f, glm::vec3(1.46f, 0.42f, 0.06f));
        }
    }
    void Primitives::drumstick(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool cooked) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        // Cooked: the skin roasted golden brown, the meat under it browned.
        const glm::vec3 meat = cooked ? glm::vec3(0.66f, 0.38f, 0.18f) : glm::vec3(0.93f, 0.60f, 0.52f);
        const glm::vec3 meatDark = cooked ? glm::vec3(0.52f, 0.27f, 0.12f) : glm::vec3(0.86f, 0.50f, 0.44f);
        const glm::vec3 skin = cooked ? glm::vec3(0.78f, 0.50f, 0.22f) : glm::vec3(0.97f, 0.80f, 0.66f);
        const glm::vec3 bone(0.95f, 0.92f, 0.84f);
        // The meat: a rounded bulb of stacked blocks, narrowing to the bone.
        addBox(vertices, indices, {0.0f, 0.145f, 0.0f}, {0.10f, 0.04f, 0.09f}, white, nullptr, spread, skin);
        addBox(vertices, indices, {0.0f, 0.095f, 0.0f}, {0.15f, 0.07f, 0.13f}, white, nullptr, spread, meat);
        addBox(vertices, indices, {0.01f, 0.04f, 0.0f}, {0.14f, 0.05f, 0.12f}, white, nullptr, spread, meatDark);
        addBox(vertices, indices, {0.0f, -0.005f, 0.0f}, {0.10f, 0.045f, 0.09f}, white, nullptr, spread, meat);
        addBox(vertices, indices, {0.0f, -0.04f, 0.0f}, {0.06f, 0.03f, 0.055f}, white, nullptr, spread, skin);
        // The bone with a knob at the end.
        addBox(vertices, indices, {0.0f, -0.10f, 0.0f}, {0.028f, 0.1f, 0.028f}, white, nullptr, spread, bone);
        addBox(vertices, indices, {-0.014f, -0.17f, 0.0f}, {0.032f, 0.04f, 0.034f}, white, nullptr, spread, bone);
        addBox(vertices, indices, {0.014f, -0.17f, 0.0f}, {0.032f, 0.04f, 0.034f}, white, nullptr, spread, bone);
    }
    void Primitives::feather(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        // The quill, and a vane of slices that widens and then narrows to a tip, leaning a little to one side.
        addBox(vertices, indices, {0.0f, -0.02f, 0.0f}, {0.012f, 0.34f, 0.012f}, white, nullptr, spread, glm::vec3(0.92f, 0.88f, 0.76f));
        const float widths[8] = {0.045f, 0.07f, 0.09f, 0.10f, 0.095f, 0.08f, 0.055f, 0.025f};
        for (int i = 0; i < 8; i++) {
            const float t = static_cast<float>(i) / 7.0f;
            const float y = -0.06f + 0.22f * t;
            const float lean = 0.02f * t * t;
            const glm::vec3 tint = i % 2 == 0 ? glm::vec3(0.97f, 0.97f, 0.96f) : glm::vec3(0.86f, 0.89f, 0.94f);
            addBox(vertices, indices, {lean, y, 0.0f}, {widths[i], 0.03f, 0.008f}, white, nullptr, spread, tint);
        }
    }
    void Primitives::steak(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool cooked) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        // Cooked: browned all over, the fat crisp and golden.
        const glm::vec3 red = cooked ? glm::vec3(0.50f, 0.28f, 0.15f) : glm::vec3(0.80f, 0.20f, 0.22f);
        const glm::vec3 redDark = cooked ? glm::vec3(0.36f, 0.19f, 0.10f) : glm::vec3(0.68f, 0.14f, 0.18f);
        const glm::vec3 fat = cooked ? glm::vec3(0.86f, 0.66f, 0.36f) : glm::vec3(0.97f, 0.92f, 0.84f);
        const glm::vec3 bone(0.95f, 0.92f, 0.84f);
        // A thick slab seen from above (lying in the XZ plane, the item turns it), a stripe of fat round the edge and a T bone.
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.24f, 0.05f, 0.17f}, white, nullptr, spread, red);
        addBox(vertices, indices, {-0.03f, 0.028f, 0.01f}, {0.15f, 0.014f, 0.10f}, white, nullptr, spread, redDark);
        addBox(vertices, indices, {0.0f, 0.0f, 0.095f}, {0.25f, 0.052f, 0.026f}, white, nullptr, spread, fat);
        addBox(vertices, indices, {0.125f, 0.0f, 0.0f}, {0.026f, 0.052f, 0.17f}, white, nullptr, spread, fat);
        addBox(vertices, indices, {-0.09f, 0.03f, -0.02f}, {0.03f, 0.016f, 0.10f}, white, nullptr, spread, bone);
        addBox(vertices, indices, {-0.06f, 0.03f, -0.05f}, {0.08f, 0.016f, 0.025f}, white, nullptr, spread, bone);
    }
    void Primitives::wool(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& tint) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 light = glm::vec3(0.97f, 0.96f, 0.92f) * tint, shade = glm::vec3(0.88f, 0.86f, 0.80f) * tint;
        // A fluffy ball: a core and tufts bulging out of it all round, and a loose strand.
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.22f, 0.20f, 0.20f}, white, nullptr, spread, light);
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.27f, 0.13f, 0.14f}, white, nullptr, spread, shade);
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.14f, 0.25f, 0.13f}, white, nullptr, spread, shade);
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.13f, 0.12f, 0.26f}, white, nullptr, spread, light);
        addBox(vertices, indices, {0.07f, 0.08f, 0.05f}, {0.1f, 0.09f, 0.1f}, white, nullptr, spread, light);
        addBox(vertices, indices, {-0.08f, -0.06f, -0.04f}, {0.1f, 0.09f, 0.1f}, white, nullptr, spread, shade);
        addBox(vertices, indices, {0.15f, -0.08f, 0.0f}, {0.1f, 0.025f, 0.025f}, white, nullptr, spread, light);
    }
    void Primitives::bone(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 bone(0.95f, 0.92f, 0.84f), worn(0.86f, 0.82f, 0.72f);
        // A shaft standing up with two knobs at each end.
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.05f, 0.26f, 0.05f}, white, nullptr, spread, bone);
        for (float end : {-1.0f, 1.0f}) {
            addBox(vertices, indices, {-0.03f, 0.14f * end, 0.0f}, {0.06f, 0.06f, 0.065f}, white, nullptr, spread, end > 0.0f ? bone : worn);
            addBox(vertices, indices, {0.03f, 0.14f * end, 0.0f}, {0.06f, 0.06f, 0.065f}, white, nullptr, spread, end > 0.0f ? worn : bone);
        }
    }
    void Primitives::meat(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool cooked) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        // Cooked: a brown crust.
        const glm::vec3 red = cooked ? glm::vec3(0.55f, 0.31f, 0.15f) : glm::vec3(0.78f, 0.24f, 0.24f);
        const glm::vec3 redDark = cooked ? glm::vec3(0.40f, 0.21f, 0.10f) : glm::vec3(0.62f, 0.16f, 0.18f);
        const glm::vec3 fat = cooked ? glm::vec3(0.84f, 0.62f, 0.34f) : glm::vec3(0.96f, 0.88f, 0.80f);
        const glm::vec3 bone(0.95f, 0.92f, 0.84f);
        // A round chunk (a leg roast) with a cap of fat, and the bone sticking out of one end.
        addBox(vertices, indices, {-0.03f, 0.0f, 0.0f}, {0.22f, 0.15f, 0.15f}, white, nullptr, spread, red);
        addBox(vertices, indices, {-0.03f, 0.0f, 0.0f}, {0.18f, 0.19f, 0.12f}, white, nullptr, spread, redDark);
        addBox(vertices, indices, {-0.03f, 0.0f, 0.0f}, {0.17f, 0.12f, 0.19f}, white, nullptr, spread, red);
        addBox(vertices, indices, {-0.05f, 0.085f, 0.0f}, {0.14f, 0.03f, 0.11f}, white, nullptr, spread, fat);
        addBox(vertices, indices, {0.13f, 0.0f, 0.0f}, {0.12f, 0.035f, 0.035f}, white, nullptr, spread, bone);
        addBox(vertices, indices, {0.19f, 0.0f, 0.0f}, {0.04f, 0.06f, 0.07f}, white, nullptr, spread, bone);
    }
    void Primitives::unicornHorn(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 gold(0.96f, 0.80f, 0.40f), groove(0.80f, 0.62f, 0.28f), pearl(0.98f, 0.95f, 0.88f);
        // A pearly base where it grew, then stacked slices, each a little narrower and turned a little more (the spiral),
        // the grooves between them darker.
        addBox(vertices, indices, {0.0f, -0.16f, 0.0f}, {0.085f, 0.03f, 0.085f}, white, nullptr, spread, pearl);
        const int slices = 9;
        for (int i = 0; i < slices; i++) {
            const float t = static_cast<float>(i) / static_cast<float>(slices - 1);
            const float width = 0.075f * (1.0f - 0.8f * t);
            const glm::vec3 center(0.012f * t, -0.13f + 0.034f * static_cast<float>(i), 0.0f);
            const size_t first = vertices.size();
            addBox(vertices, indices, center, {width, 0.03f, width}, white, nullptr, spread, i % 2 == 0 ? gold : groove);
            const float angle = 0.45f * static_cast<float>(i);
            const float c = std::cos(angle), s = std::sin(angle);
            for (size_t v = first; v < vertices.size(); v++) {
                const glm::vec3 p = vertices[v].pos - center;
                vertices[v].pos = center + glm::vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c);
                const glm::vec3 n = vertices[v].normal;
                vertices[v].normal = glm::vec3(n.x * c - n.z * s, n.y, n.x * s + n.z * c);
            }
        }
        addBox(vertices, indices, {0.014f, 0.16f, 0.0f}, {0.012f, 0.03f, 0.012f}, white, nullptr, spread, pearl);
    }
    void Primitives::leather(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 light(0.66f, 0.42f, 0.24f), mid(0.56f, 0.34f, 0.19f), dark(0.44f, 0.26f, 0.14f);
        // A hide folded twice: stacked flaps, each a little smaller and shifted, with a rolled edge.
        addBox(vertices, indices, {0.0f, -0.06f, 0.0f}, {0.24f, 0.03f, 0.19f}, white, nullptr, spread, mid);
        addBox(vertices, indices, {0.012f, -0.032f, -0.008f}, {0.22f, 0.03f, 0.17f}, white, nullptr, spread, light);
        addBox(vertices, indices, {-0.01f, -0.004f, 0.01f}, {0.20f, 0.03f, 0.16f}, white, nullptr, spread, mid);
        addBox(vertices, indices, {0.008f, 0.024f, 0.0f}, {0.18f, 0.03f, 0.14f}, white, nullptr, spread, light);
        addBox(vertices, indices, {0.0f, 0.052f, 0.0f}, {0.15f, 0.026f, 0.11f}, white, nullptr, spread, mid);
        addBox(vertices, indices, {0.0f, -0.02f, 0.105f}, {0.2f, 0.12f, 0.016f}, white, nullptr, spread, dark);
    }
    void Primitives::brick(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 red(0.70f, 0.30f, 0.20f), redDark(0.60f, 0.24f, 0.16f);
        // Three fired bricks stacked like a wall: two side by side below, one across the middle on top.
        addBox(vertices, indices, {-0.065f, -0.06f, 0.0f}, {0.12f, 0.07f, 0.2f}, white, nullptr, spread, red);
        addBox(vertices, indices, {0.065f, -0.06f, 0.0f}, {0.12f, 0.07f, 0.2f}, white, nullptr, spread, redDark);
        addBox(vertices, indices, {0.0f, 0.012f, 0.0f}, {0.25f, 0.07f, 0.12f}, white, nullptr, spread, red);
        // The holes on top.
        addBox(vertices, indices, {-0.05f, 0.05f, 0.0f}, {0.06f, 0.008f, 0.05f}, white, nullptr, spread, redDark);
        addBox(vertices, indices, {0.05f, 0.05f, 0.0f}, {0.06f, 0.008f, 0.05f}, white, nullptr, spread, redDark);
    }
    void Primitives::glass(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 pane(0.70f, 0.88f, 0.94f), edge(0.50f, 0.74f, 0.80f), shine(0.95f, 0.99f, 1.0f);
        // A pane standing upright with a greener edge, and two bright streaks across it.
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.26f, 0.32f, 0.026f}, white, nullptr, spread, edge);
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.23f, 0.29f, 0.03f}, white, nullptr, spread, pane);
        addBox(vertices, indices, {-0.04f, 0.04f, 0.0f}, {0.025f, 0.15f, 0.032f}, white, nullptr, spread, shine);
        addBox(vertices, indices, {0.01f, -0.02f, 0.0f}, {0.015f, 0.10f, 0.032f}, white, nullptr, spread, shine);
    }
    void Primitives::ingot(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int metal) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        // Iron, copper, gold, bronze, steel, silver, mithril, tungstenite, astralite.
        const glm::vec3 tints[9] = {glm::vec3(0.68f, 0.70f, 0.74f), glm::vec3(0.86f, 0.50f, 0.32f), glm::vec3(0.96f, 0.80f, 0.28f),
                                    glm::vec3(0.72f, 0.46f, 0.20f), glm::vec3(0.52f, 0.55f, 0.60f), glm::vec3(0.84f, 0.86f, 0.92f),
                                    glm::vec3(0.30f, 0.38f, 0.78f), glm::vec3(0.26f, 0.62f, 0.34f), glm::vec3(0.30f, 0.80f, 0.84f)};
        const glm::vec3 base = tints[metal < 0 ? 0 : metal > 8 ? 8 : metal];
        const glm::vec3 top = base * 1.12f;
        // Two bars, one on the other and turned a little: a wide foot, a narrower, brighter top.
        for (int i = 0; i < 2; i++) {
            const float y = -0.04f + 0.09f * static_cast<float>(i);
            const float shift = i == 0 ? 0.0f : 0.03f;
            addBox(vertices, indices, {shift, y, 0.0f}, {0.30f, 0.05f, 0.13f}, white, nullptr, spread, base);
            addBox(vertices, indices, {shift, y + 0.04f, 0.0f}, {0.24f, 0.03f, 0.09f}, white, nullptr, spread, top);
        }
    }
    namespace {
        // A cut gem's colour (Primitives::gem's kinds).
        glm::vec3 gemTint(int kind) {
            static const glm::vec3 tints[10] = {
                glm::vec3(0.86f, 0.90f, 0.94f), glm::vec3(0.22f, 0.68f, 0.38f), glm::vec3(0.84f, 0.26f, 0.20f), glm::vec3(0.16f, 0.32f, 0.86f),
                glm::vec3(0.10f, 0.74f, 0.30f), glm::vec3(0.84f, 0.10f, 0.16f), glm::vec3(0.88f, 0.96f, 1.00f), glm::vec3(0.60f, 0.26f, 0.76f),
                glm::vec3(0.12f, 0.12f, 0.15f), glm::vec3(0.94f, 0.58f, 0.16f)};
            return tints[kind < 0 ? 0 : kind > 9 ? 9 : kind];
        }
    }
    void Primitives::gem(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 base = gemTint(kind);
        // A cut stone seen on its side: a narrow girdle in the middle, a table above and a point below, each step a little
        // narrower and in a darker or lighter shade of the stone, then a glint on the upper left.
        addBox(vertices, indices, {0.0f, -0.12f, 0.0f}, {0.06f, 0.05f, 0.06f}, white, nullptr, spread, base * 0.7f);
        addBox(vertices, indices, {0.0f, -0.075f, 0.0f}, {0.14f, 0.05f, 0.14f}, white, nullptr, spread, base * 0.85f);
        addBox(vertices, indices, {0.0f, -0.02f, 0.0f}, {0.22f, 0.06f, 0.22f}, white, nullptr, spread, base);
        addBox(vertices, indices, {0.0f, 0.04f, 0.0f}, {0.18f, 0.06f, 0.18f}, white, nullptr, spread, base * 1.1f);
        addBox(vertices, indices, {0.0f, 0.095f, 0.0f}, {0.11f, 0.05f, 0.11f}, white, nullptr, spread, base * 1.2f);
        addBox(vertices, indices, {-0.05f, 0.05f, 0.1f}, {0.03f, 0.08f, 0.03f}, white, nullptr, spread, glm::vec3(1.0f));
    }
    void Primitives::staff(int gem, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // The gem on the plain metal texture, brighter than its colour (the metal is grey); the prongs and the collar gold.
        const glm::vec3 stone = glm::min(gemTint(gem) * 1.35f, glm::vec3(1.0f));
        const glm::vec3 gold = metalTint(2);
        // A long wooden shaft, a little crooked and knotted, with a leather wrap where the hand holds it (model y 0) and an
        // iron foot; longer than a sword or a bow.
        std::vector<TubeRing> shaft;
        for (int i = 0; i <= 14; i++) {
            const float f = static_cast<float>(i) / 14.0f;
            const float y = glm::mix(-0.372f, 0.604f, f);
            const float knot = 1.0f + 0.12f * std::exp(-std::pow((f - 0.36f) * 22.0f, 2.0f)) + 0.1f * std::exp(-std::pow((f - 0.78f) * 22.0f, 2.0f));
            shaft.push_back({{0.0035f * std::sin(f * 9.0f), y, 0.003f * std::sin(f * 6.0f + 1.0f)}, glm::vec2(glm::mix(0.0152f, 0.0138f, f) * knot)});
        }
        TubeStyle wood;
        addClosedTube(vertices, indices, std::move(shaft), wood, 0.0f, 0.4f);
        addWrap(vertices, indices, {0.0f, -0.062f, 0.0f}, 0.124f, glm::vec2(0.0178f), 6, glm::vec3(0.75f, 0.5f, 0.32f));
        TubeStyle metal;
        metal.uv = MetalUV;
        metal.tint = metalTint(1) * 0.8f;
        metal.sides = 10;
        addClosedTube(vertices, indices, {{{0.0f, -0.36f, 0.0f}, glm::vec2(0.0168f)}, {{0.0f, -0.372f, 0.0f}, glm::vec2(0.0178f)}, {{0.0f, -0.388f, 0.0f}, glm::vec2(0.0158f)}},
                      metal, 0.0f, 0.5f);
        // A gold cup at the top, four prongs rising from its rim and curling in over the stone.
        metal.tint = gold * 0.85f;
        metal.sides = 12;
        addClosedTube(vertices, indices, {{{0.0f, 0.592f, 0.0f}, glm::vec2(0.0145f)}, {{0.0f, 0.604f, 0.0f}, glm::vec2(0.019f)}, {{0.0f, 0.618f, 0.0f}, glm::vec2(0.028f)},
                                          {{0.0f, 0.628f, 0.0f}, glm::vec2(0.031f)}, {{0.0f, 0.632f, 0.0f}, glm::vec2(0.026f)}},
                      metal, 0.0f, 0.0f);
        metal.tint = gold;
        metal.sides = 6;
        for (int side = 0; side < 4; side++) {
            const float angle = 1.5707963f * static_cast<float>(side) + 0.785398f;
            const glm::vec3 out(std::cos(angle), 0.0f, std::sin(angle));
            std::vector<TubeRing> prong;
            for (int i = 0; i <= 5; i++) {
                const float f = static_cast<float>(i) / 5.0f;
                const glm::vec3 at = curve(out * 0.026f + glm::vec3(0.0f, 0.626f, 0.0f), out * 0.056f + glm::vec3(0.0f, 0.69f, 0.0f), out * 0.02f + glm::vec3(0.0f, 0.714f, 0.0f), f);
                prong.push_back({at, glm::vec2(glm::mix(0.0052f, 0.0028f, f))});
            }
            addClosedTube(vertices, indices, std::move(prong), metal, 0.0f, 0.8f);
        }
        // The stone, cut as Primitives::gem's (a point below, the girdle, a crown up to the table), its facets a little
        // lighter and darker by turns, and a glint.
        TubeStyle cut;
        cut.uv = MetalUV;
        cut.tint = stone;
        cut.sides = 8;
        cut.flat = true;
        cut.spread = 0.06f;
        const size_t gemFirst = vertices.size();
        addTube(vertices, indices, {{{0.0f, 0.634f, 0.0f}, glm::vec2(0.0f), 0.7f}, {{0.0f, 0.68f, 0.0f}, glm::vec2(0.037f), 0.85f}, {{0.0f, 0.688f, 0.0f}, glm::vec2(0.037f)},
                                    {{0.0f, 0.712f, 0.0f}, glm::vec2(0.021f), 1.15f}, {{0.0f, 0.712f, 0.0f}, glm::vec2(0.0f), 1.2f}},
                cut);
        for (size_t i = gemFirst; i < vertices.size(); i += 4) {
            const float shade = (i / 4) % 2 == 0 ? 1.08f : 0.9f;
            for (size_t k = i; k < i + 4 && k < vertices.size(); k++) {
                vertices[k].color = glm::min(vertices[k].color * shade, glm::vec3(1.25f));
            }
        }
        addBox(vertices, indices, {-0.012f, 0.698f, 0.024f}, {0.008f, 0.012f, 0.008f}, MetalUV, nullptr, 0.06f, glm::vec3(1.0f));
    }
    void Primitives::herb(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        if (kind == 5) {
            // The poultice: a white pad of wool, a green smear of herbs on it, tied with a darker band.
            addBox(vertices, indices, {0.0f, -0.03f, 0.0f}, {0.24f, 0.07f, 0.18f}, white, nullptr, spread, glm::vec3(0.90f, 0.88f, 0.82f));
            addBox(vertices, indices, {0.0f, 0.012f, 0.0f}, {0.16f, 0.02f, 0.12f}, white, nullptr, spread, glm::vec3(0.30f, 0.55f, 0.22f));
            addBox(vertices, indices, {0.0f, -0.02f, 0.0f}, {0.03f, 0.09f, 0.20f}, white, nullptr, spread, glm::vec3(0.55f, 0.42f, 0.28f));
            return;
        }
        // Leaf colour and the colour of its flowers or berries: yarrow, chamomile, mugwort, comfrey, snapdragon, then (6 to 9)
        // sunpetal, heartroot, skyreed, emberleaf.
        const glm::vec3 leaves[19] = {glm::vec3(0.36f, 0.62f, 0.22f), glm::vec3(0.26f, 0.52f, 0.30f), glm::vec3(0.46f, 0.56f, 0.20f),
                                     glm::vec3(0.20f, 0.46f, 0.18f), glm::vec3(0.30f, 0.58f, 0.26f), glm::vec3(0.50f, 0.66f, 0.24f),
                                     glm::vec3(0.30f, 0.40f, 0.20f), glm::vec3(0.52f, 0.66f, 0.62f), glm::vec3(0.44f, 0.30f, 0.16f), glm::vec3(0.40f, 0.60f, 0.46f), glm::vec3(0.34f, 0.64f, 0.28f), glm::vec3(0.46f, 0.58f, 0.40f), glm::vec3(0.46f, 0.50f, 0.42f), glm::vec3(0.22f, 0.42f, 0.30f), glm::vec3(0.40f, 0.36f, 0.20f), glm::vec3(0.62f, 0.74f, 0.80f), glm::vec3(0.36f, 0.16f, 0.10f), glm::vec3(0.20f, 0.18f, 0.30f), glm::vec3(0.30f, 0.50f, 0.56f)};
        const glm::vec3 blooms[19] = {glm::vec3(0.62f, 0.78f, 0.34f), glm::vec3(0.86f, 0.84f, 0.36f), glm::vec3(0.76f, 0.56f, 0.30f),
                                     glm::vec3(0.82f, 0.22f, 0.20f), glm::vec3(0.92f, 0.44f, 0.70f), glm::vec3(1.00f, 0.84f, 0.16f),
                                     glm::vec3(0.70f, 0.08f, 0.16f), glm::vec3(0.72f, 0.86f, 1.00f), glm::vec3(1.00f, 0.40f, 0.08f), glm::vec3(0.80f, 0.70f, 0.96f), glm::vec3(0.60f, 0.90f, 0.40f), glm::vec3(0.86f, 0.92f, 0.98f), glm::vec3(0.62f, 0.60f, 0.58f), glm::vec3(0.30f, 0.62f, 0.66f), glm::vec3(0.72f, 0.54f, 0.30f), glm::vec3(0.86f, 0.96f, 1.00f), glm::vec3(1.00f, 0.24f, 0.04f), glm::vec3(0.46f, 0.20f, 0.66f), glm::vec3(0.70f, 1.00f, 0.90f)};
        const int k = kind < 0 ? 0 : kind > 5 ? std::min(kind - 1, 18) : std::min(kind, 4);
        const glm::vec3 leaf = leaves[k], bloom = blooms[k];
        // A pale stem, leaves fanning out from it at three heights, and a head of flowers on top.
        addBox(vertices, indices, {0.0f, -0.04f, 0.0f}, {0.025f, 0.24f, 0.025f}, white, nullptr, spread, glm::vec3(0.56f, 0.66f, 0.36f));
        for (int i = 0; i < 3; i++) {
            const float y = -0.10f + 0.07f * static_cast<float>(i);
            const float width = 0.20f - 0.04f * static_cast<float>(i);
            addBox(vertices, indices, {(i % 2 == 0 ? 0.04f : -0.04f), y, 0.0f}, {width, 0.025f, 0.07f}, white, nullptr, spread, leaf * (0.9f + 0.08f * static_cast<float>(i)));
        }
        addBox(vertices, indices, {0.0f, 0.10f, 0.0f}, {0.07f, 0.05f, 0.07f}, white, nullptr, spread, bloom);
    }
    void Primitives::herbPlant(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 leaves[19] = {glm::vec3(0.36f, 0.62f, 0.22f), glm::vec3(0.26f, 0.52f, 0.30f), glm::vec3(0.46f, 0.56f, 0.20f),
                                     glm::vec3(0.20f, 0.46f, 0.18f), glm::vec3(0.30f, 0.58f, 0.26f), glm::vec3(0.50f, 0.66f, 0.24f),
                                     glm::vec3(0.30f, 0.40f, 0.20f), glm::vec3(0.52f, 0.66f, 0.62f), glm::vec3(0.44f, 0.30f, 0.16f), glm::vec3(0.40f, 0.60f, 0.46f), glm::vec3(0.34f, 0.64f, 0.28f), glm::vec3(0.46f, 0.58f, 0.40f), glm::vec3(0.46f, 0.50f, 0.42f), glm::vec3(0.22f, 0.42f, 0.30f), glm::vec3(0.40f, 0.36f, 0.20f), glm::vec3(0.62f, 0.74f, 0.80f), glm::vec3(0.36f, 0.16f, 0.10f), glm::vec3(0.20f, 0.18f, 0.30f), glm::vec3(0.30f, 0.50f, 0.56f)};
        const glm::vec3 blooms[19] = {glm::vec3(0.70f, 0.86f, 0.36f), glm::vec3(0.96f, 0.90f, 0.36f), glm::vec3(0.86f, 0.60f, 0.30f),
                                     glm::vec3(0.92f, 0.20f, 0.18f), glm::vec3(1.00f, 0.46f, 0.78f), glm::vec3(1.00f, 0.86f, 0.16f),
                                     glm::vec3(0.74f, 0.06f, 0.16f), glm::vec3(0.74f, 0.88f, 1.00f), glm::vec3(1.00f, 0.42f, 0.06f), glm::vec3(0.80f, 0.70f, 0.96f), glm::vec3(0.60f, 0.90f, 0.40f), glm::vec3(0.86f, 0.92f, 0.98f), glm::vec3(0.62f, 0.60f, 0.58f), glm::vec3(0.30f, 0.62f, 0.66f), glm::vec3(0.72f, 0.54f, 0.30f), glm::vec3(0.86f, 0.96f, 1.00f), glm::vec3(1.00f, 0.24f, 0.04f), glm::vec3(0.46f, 0.20f, 0.66f), glm::vec3(0.70f, 1.00f, 0.90f)};
        if (kind < 0 || kind >= 19) {
            // Cut back: a few short shoots.
            for (int i = 0; i < 4; i++) {
                const float a = 1.5708f * static_cast<float>(i) + 0.4f;
                addBox(vertices, indices, {std::cos(a) * 0.05f, 0.03f, std::sin(a) * 0.05f}, {0.03f, 0.06f, 0.03f}, white, nullptr, spread, glm::vec3(0.34f, 0.50f, 0.22f));
            }
            return;
        }
        const glm::vec3 leaf = leaves[kind < 0 ? 0 : kind], bloom = blooms[kind < 0 ? 0 : kind];
        // A dark clump at the foot, then seven sprigs leaning out round it, each with a leaf pair and a flower head.
        addBox(vertices, indices, {0.0f, 0.04f, 0.0f}, {0.22f, 0.08f, 0.22f}, white, nullptr, spread, leaf * 0.7f);
        for (int i = 0; i < 7; i++) {
            const float a = 0.8976f * static_cast<float>(i);
            const float r = 0.06f + 0.03f * static_cast<float>(i % 3);
            const float h = 0.26f + 0.05f * static_cast<float>((i * 5) % 3);
            const glm::vec3 foot(std::cos(a) * r, 0.0f, std::sin(a) * r);
            addBox(vertices, indices, foot + glm::vec3(0.0f, h * 0.5f, 0.0f), {0.022f, h, 0.022f}, white, nullptr, spread, glm::vec3(0.52f, 0.64f, 0.32f));
            addBox(vertices, indices, foot + glm::vec3(0.0f, h * 0.55f, 0.0f), {0.14f, 0.02f, 0.05f}, white, nullptr, spread, leaf * (0.9f + 0.03f * static_cast<float>(i)));
            addBox(vertices, indices, foot + glm::vec3(0.0f, h * 0.8f, 0.0f), {0.05f, 0.02f, 0.11f}, white, nullptr, spread, leaf);
            addBox(vertices, indices, foot + glm::vec3(0.0f, h + 0.02f, 0.0f), {0.06f, 0.05f, 0.06f}, white, nullptr, spread, bloom);
        }
    }
    void Primitives::vial(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        // The potion's colour: attack, swimming, strength, defence, fire resistance, healing, regeneration, archery, featherfall.
        const glm::vec3 liquids[29] = {glm::vec3(0.30f, 0.62f, 0.86f), glm::vec3(0.30f, 0.82f, 0.78f), glm::vec3(0.86f, 0.34f, 0.24f),
                                      glm::vec3(0.40f, 0.78f, 0.30f), glm::vec3(0.96f, 0.56f, 0.14f), glm::vec3(0.96f, 0.22f, 0.36f),
                                      glm::vec3(0.98f, 0.62f, 0.78f), glm::vec3(0.62f, 0.46f, 0.20f), glm::vec3(0.90f, 0.94f, 1.00f), glm::vec3(0.86f, 0.80f, 1.00f), glm::vec3(0.50f, 0.96f, 0.40f), glm::vec3(0.96f, 0.96f, 0.60f), glm::vec3(0.56f, 0.54f, 0.52f), glm::vec3(0.10f, 0.36f, 0.70f), glm::vec3(0.52f, 0.36f, 0.16f), glm::vec3(1.00f, 0.10f, 0.30f), glm::vec3(0.60f, 0.10f, 0.10f), glm::vec3(0.80f, 0.70f, 0.20f), glm::vec3(0.06f, 0.20f, 0.50f), glm::vec3(1.00f, 0.30f, 0.50f), glm::vec3(1.00f, 0.50f, 0.86f), glm::vec3(0.40f, 0.40f, 0.44f), glm::vec3(0.92f, 0.86f, 1.00f), glm::vec3(0.40f, 1.00f, 0.30f), glm::vec3(0.86f, 1.00f, 1.00f), glm::vec3(0.80f, 0.06f, 0.06f), glm::vec3(1.00f, 0.86f, 0.30f), glm::vec3(0.30f, 0.04f, 0.20f), glm::vec3(0.20f, 0.70f, 0.80f)};
        const glm::vec3 glassTint(0.74f, 0.88f, 0.92f);
        // A round-bellied vial: the body, a narrow neck, a cork; the liquid in the belly (a little wider so it shows).
        addBox(vertices, indices, {0.0f, -0.07f, 0.0f}, {0.15f, 0.14f, 0.15f}, white, nullptr, spread, glassTint);
        addBox(vertices, indices, {0.0f, 0.04f, 0.0f}, {0.06f, 0.08f, 0.06f}, white, nullptr, spread, glassTint * 1.05f);
        addBox(vertices, indices, {0.0f, 0.095f, 0.0f}, {0.05f, 0.04f, 0.05f}, white, nullptr, spread, glm::vec3(0.62f, 0.46f, 0.30f));
        if (kind >= 1 && kind <= 29) {
            addBox(vertices, indices, {0.0f, -0.085f, 0.0f}, {0.16f, 0.10f, 0.16f}, white, nullptr, spread, liquids[kind - 1]);
        }
        // A glint.
        addBox(vertices, indices, {-0.045f, -0.04f, 0.081f}, {0.02f, 0.06f, 0.005f}, white, nullptr, spread, glm::vec3(1.0f));
    }
    void Primitives::dyeVial(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& dye) {
        vial(vertices, indices, 0);
        // The same vial, its belly filled with the dye (a little wider than the glass so it shows) and a drop in the neck.
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        addBox(vertices, indices, {0.0f, -0.085f, 0.0f}, {0.16f, 0.10f, 0.16f}, white, nullptr, spread, dye);
        addBox(vertices, indices, {0.0f, 0.04f, 0.0f}, {0.04f, 0.05f, 0.04f}, white, nullptr, spread, dye);
    }
    void Primitives::cannonItem(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.05f;
        const glm::vec3 iron(0.24f, 0.25f, 0.28f), ring(0.34f, 0.35f, 0.38f), wood(0.55f, 0.38f, 0.22f), dark(0.08f);
        // The carriage (two cheeks on a bed) on four iron wheels, the barrel on it along +X, banded, its muzzle dark.
        addBox(vertices, indices, {0.0f, -0.07f, 0.0f}, {0.22f, 0.04f, 0.12f}, white, nullptr, spread, wood);
        for (float side : {-1.0f, 1.0f}) {
            addBox(vertices, indices, {-0.02f, -0.02f, side * 0.05f}, {0.18f, 0.07f, 0.02f}, white, nullptr, spread, wood);
            for (float end : {-0.07f, 0.07f}) {
                addBox(vertices, indices, {end, -0.09f, side * 0.07f}, {0.05f, 0.05f, 0.02f}, white, nullptr, spread, iron);
            }
        }
        addBox(vertices, indices, {0.03f, 0.03f, 0.0f}, {0.3f, 0.065f, 0.065f}, white, nullptr, spread, iron);
        addBox(vertices, indices, {-0.1f, 0.03f, 0.0f}, {0.05f, 0.08f, 0.08f}, white, nullptr, spread, ring);
        addBox(vertices, indices, {0.16f, 0.03f, 0.0f}, {0.04f, 0.075f, 0.075f}, white, nullptr, spread, ring);
        addBox(vertices, indices, {0.181f, 0.03f, 0.0f}, {0.005f, 0.035f, 0.035f}, white, nullptr, spread, dark);
    }
    void Primitives::cannonShot(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        // A little heap of iron balls: three below, one on them, each a ball of boxes.
        const glm::vec3 iron(0.2f, 0.21f, 0.24f);
        const glm::vec3 spots[4] = {{-0.045f, -0.04f, -0.03f}, {0.045f, -0.04f, -0.03f}, {0.0f, -0.04f, 0.045f}, {0.0f, 0.03f, 0.0f}};
        for (const glm::vec3& at : spots) {
            addBox(vertices, indices, at, {0.075f, 0.05f, 0.075f}, white, nullptr, 0.05f, iron);
            addBox(vertices, indices, at, {0.05f, 0.075f, 0.05f}, white, nullptr, 0.05f, iron * 1.1f);
        }
    }
    void Primitives::cannonBall(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        // A ball 15 cm across (three crossed boxes make it round enough in flight).
        const glm::vec3 iron(0.16f, 0.16f, 0.18f);
        addBox(vertices, indices, glm::vec3(0.0f), {0.15f, 0.1f, 0.1f}, white, nullptr, 0.0f, iron);
        addBox(vertices, indices, glm::vec3(0.0f), {0.1f, 0.15f, 0.1f}, white, nullptr, 0.0f, iron);
        addBox(vertices, indices, glm::vec3(0.0f), {0.1f, 0.1f, 0.15f}, white, nullptr, 0.0f, iron);
    }
    void Primitives::woodenTag(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 wood(0.74f, 0.56f, 0.34f), grain(0.62f, 0.45f, 0.26f), wool(0.92f, 0.90f, 0.84f);
        // The board, its top corners cut (a narrower piece over it), two darker streaks of grain and the hole (dark).
        addBox(vertices, indices, {0.0f, -0.03f, 0.0f}, {0.16f, 0.16f, 0.025f}, white, nullptr, spread, wood);
        addBox(vertices, indices, {0.0f, 0.065f, 0.0f}, {0.10f, 0.04f, 0.025f}, white, nullptr, spread, wood);
        addBox(vertices, indices, {-0.03f, -0.05f, 0.0f}, {0.012f, 0.10f, 0.028f}, white, nullptr, spread, grain);
        addBox(vertices, indices, {0.035f, -0.04f, 0.0f}, {0.010f, 0.08f, 0.028f}, white, nullptr, spread, grain);
        addBox(vertices, indices, {0.0f, 0.06f, 0.0f}, {0.025f, 0.025f, 0.03f}, white, nullptr, spread, glm::vec3(0.22f, 0.16f, 0.10f));
        // The cord through the hole, in a loop over the top.
        addBox(vertices, indices, {-0.03f, 0.11f, 0.0f}, {0.012f, 0.07f, 0.012f}, white, nullptr, spread, wool);
        addBox(vertices, indices, {0.03f, 0.11f, 0.0f}, {0.012f, 0.07f, 0.012f}, white, nullptr, spread, wool);
        addBox(vertices, indices, {0.0f, 0.145f, 0.0f}, {0.072f, 0.012f, 0.012f}, white, nullptr, spread, wool);
    }
    void Primitives::uncutGem(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 tints[10] = {
            glm::vec3(0.86f, 0.90f, 0.94f), glm::vec3(0.22f, 0.68f, 0.38f), glm::vec3(0.84f, 0.26f, 0.20f), glm::vec3(0.16f, 0.32f, 0.86f),
            glm::vec3(0.10f, 0.74f, 0.30f), glm::vec3(0.84f, 0.10f, 0.16f), glm::vec3(0.88f, 0.96f, 1.00f), glm::vec3(0.60f, 0.26f, 0.76f),
            glm::vec3(0.12f, 0.12f, 0.15f), glm::vec3(0.94f, 0.58f, 0.16f)};
        // Dull: the colour of the stone half way to the grey of the rock round it.
        const glm::vec3 base = glm::mix(tints[kind < 0 ? 0 : kind > 9 ? 9 : kind], glm::vec3(0.45f), 0.35f) * 0.85f;
        const glm::vec3 rock(0.42f, 0.40f, 0.38f);
        // A rough lump: a few boxes of the stone set off each other at odd places, and crusts of rock on two sides.
        addBox(vertices, indices, {0.0f, -0.02f, 0.0f}, {0.20f, 0.14f, 0.17f}, white, nullptr, spread, base);
        addBox(vertices, indices, {0.04f, 0.06f, -0.02f}, {0.13f, 0.08f, 0.12f}, white, nullptr, spread, base * 1.08f);
        addBox(vertices, indices, {-0.06f, -0.08f, 0.03f}, {0.12f, 0.06f, 0.11f}, white, nullptr, spread, base * 0.9f);
        addBox(vertices, indices, {-0.09f, 0.03f, -0.05f}, {0.06f, 0.10f, 0.08f}, white, nullptr, spread, rock);
        addBox(vertices, indices, {0.08f, -0.07f, 0.06f}, {0.08f, 0.05f, 0.07f}, white, nullptr, spread, rock * 0.9f);
    }
    void Primitives::flame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int shape) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        // Up it, from the foot to the point. Red in (1.42, 1.5) marks the flame for shader.frag, as in the torch; green and
        // blue are the colour, which it glows in: pale yellow in the body, deepening to orange-red at the tip.
        struct Ring { float y, radius, green, blue; };
        const Ring rings[] = {
            {-0.5f, 0.12f, 0.46f, 0.05f}, {-0.36f, 0.42f, 0.62f, 0.12f}, {-0.14f, 0.5f, 0.74f, 0.2f},
            {0.08f, 0.38f, 0.58f, 0.08f}, {0.27f, 0.23f, 0.4f, 0.03f}, {0.43f, 0.11f, 0.27f, 0.015f}, {0.55f, 0.0f, 0.17f, 0.01f},
        };
        const int ringCount = static_cast<int>(sizeof(rings) / sizeof(rings[0]));
        const int sides = 7;
        const float pi = 3.14159265f;
        const float seed = static_cast<float>(shape) * 2.1f + 0.4f;
        const glm::vec2 leanTo(std::cos(seed), std::sin(seed));
        // A point of a ring: it bulges unevenly, and leans more the higher it is.
        const auto point = [&](int r, int side) {
            const Ring& ring = rings[r];
            const float along = (ring.y + 0.5f) / 1.05f;
            const float round = 2.0f * pi * static_cast<float>(side) / static_cast<float>(sides) + static_cast<float>(r) * 0.45f;
            const float bulge = 1.0f + 0.16f * std::sin(round * 2.0f + seed) * (1.0f - along);
            const glm::vec2 lean = leanTo * (0.2f * along * along);
            return glm::vec3(std::cos(round) * ring.radius * bulge + lean.x, ring.y, std::sin(round) * ring.radius * bulge + lean.y);
        };
        const auto colour = [&](int r) { return glm::vec3(1.46f, rings[r].green, rings[r].blue); };
        for (int r = 0; r + 1 < ringCount; r++) {
            for (int side = 0; side < sides; side++) {
                const glm::vec3 a = point(r, side), b = point(r, side + 1), c = point(r + 1, side + 1), d = point(r + 1, side);
                glm::vec3 normal = glm::cross(d - a, c - a);
                const float length = glm::length(normal);
                normal = length > 1.0e-6f ? normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
                const uint32_t base = static_cast<uint32_t>(vertices.size());
                // (Counter clockwise seen from outside, as addBox's.)
                vertices.push_back({a, colour(r), white, normal});
                vertices.push_back({d, colour(r + 1), white, normal});
                vertices.push_back({c, colour(r + 1), white, normal});
                vertices.push_back({b, colour(r), white, normal});
                for (uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u}) {
                    indices.push_back(base + index);
                }
            }
        }
    }
    void Primitives::torch(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        // A wooden stick, a head of coal at the top and a flame of three blocks, narrowing upwards.
        addBox(vertices, indices, {0.0f, -0.05f, 0.0f}, {0.04f, 0.26f, 0.04f}, white, nullptr, spread, glm::vec3(0.62f, 0.44f, 0.24f));
        addBox(vertices, indices, {0.0f, 0.095f, 0.0f}, {0.07f, 0.06f, 0.07f}, white, nullptr, spread, glm::vec3(0.16f, 0.15f, 0.15f));
        // Red in (1.42, 1.5) marks the flame for shader.frag (leaves stay at or under 1.4). Green and blue are the colour.
        addBox(vertices, indices, {0.0f, 0.15f, 0.0f}, {0.07f, 0.05f, 0.07f}, white, nullptr, spread, glm::vec3(1.46f, 0.55f, 0.12f));
        addBox(vertices, indices, {0.0f, 0.19f, 0.0f}, {0.05f, 0.05f, 0.05f}, white, nullptr, spread, glm::vec3(1.46f, 0.78f, 0.20f));
        addBox(vertices, indices, {0.0f, 0.225f, 0.0f}, {0.025f, 0.04f, 0.025f}, white, nullptr, spread, glm::vec3(1.46f, 0.95f, 0.60f));
    }
    void Primitives::campfire(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const float pi = 3.14159265f;
        // A ring of grey stones round the edge, each a little different.
        const int stones = 10;
        for (int i = 0; i < stones; i++) {
            const float angle = 2.0f * pi * static_cast<float>(i) / static_cast<float>(stones);
            const float size = 0.17f + 0.03f * static_cast<float>(i % 3);
            const glm::vec3 center(std::cos(angle) * 0.39f, -0.5f + size * 0.45f, std::sin(angle) * 0.39f);
            const glm::vec3 grey(0.50f + 0.06f * static_cast<float>(i % 4));
            addBox(vertices, indices, center, {size, size * 0.9f, size}, white, nullptr, spread, grey);
        }
        // Ashes in the middle, and four logs leaning in over them, their inner ends charred.
        addBox(vertices, indices, {0.0f, -0.49f, 0.0f}, {0.56f, 0.02f, 0.56f}, white, nullptr, spread, glm::vec3(0.22f, 0.20f, 0.19f));
        const float tilt = glm::radians(28.0f);
        const float ct = std::cos(tilt), st = std::sin(tilt);
        for (int i = 0; i < 4; i++) {
            const float angle = pi * 0.25f + pi * 0.5f * static_cast<float>(i);
            const float c = std::cos(angle), s = std::sin(angle);
            const glm::vec3 center(c * 0.17f, -0.35f, s * 0.17f);
            const size_t first = vertices.size();
            // Built along +X from the center (its inner end at -X), then tilted so that end rises and turned to point inward.
            addBox(vertices, indices, center, {0.42f, 0.11f, 0.11f}, white, nullptr, spread, glm::vec3(0.50f, 0.33f, 0.18f));
            addBox(vertices, indices, center - glm::vec3(0.18f, 0.0f, 0.0f), {0.08f, 0.115f, 0.115f}, white, nullptr, spread, glm::vec3(0.14f, 0.12f, 0.11f));
            for (size_t v = first; v < vertices.size(); v++) {
                glm::vec3 p = vertices[v].pos - center;
                glm::vec3 n = vertices[v].normal;
                p = glm::vec3(p.x * ct + p.y * st, -p.x * st + p.y * ct, p.z);
                n = glm::vec3(n.x * ct + n.y * st, -n.x * st + n.y * ct, n.z);
                // -X (the inner end) ends up pointing from the log toward the middle: -(c, s).
                p = glm::vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c);
                n = glm::vec3(n.x * c - n.z * s, n.y, n.x * s + n.z * c);
                vertices[v].pos = center + p;
                vertices[v].normal = n;
            }
        }
        // Glowing embers, then the flame narrowing upwards. Red in (1.42, 1.5) marks it for shader.frag, as in the torch.
        addBox(vertices, indices, {0.0f, -0.42f, 0.0f}, {0.26f, 0.06f, 0.26f}, white, nullptr, spread, glm::vec3(1.46f, 0.35f, 0.06f));
        addBox(vertices, indices, {0.0f, -0.30f, 0.0f}, {0.24f, 0.18f, 0.24f}, white, nullptr, spread, glm::vec3(1.46f, 0.50f, 0.10f));
        addBox(vertices, indices, {0.02f, -0.14f, -0.01f}, {0.17f, 0.18f, 0.17f}, white, nullptr, spread, glm::vec3(1.46f, 0.72f, 0.18f));
        addBox(vertices, indices, {-0.01f, 0.02f, 0.02f}, {0.11f, 0.16f, 0.11f}, white, nullptr, spread, glm::vec3(1.46f, 0.88f, 0.40f));
        addBox(vertices, indices, {0.0f, 0.16f, 0.0f}, {0.05f, 0.12f, 0.05f}, white, nullptr, spread, glm::vec3(1.46f, 0.97f, 0.70f));
    }
    void Primitives::rope(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.04f;
        const glm::vec3 hemp(0.78f, 0.64f, 0.42f), shade(0.62f, 0.5f, 0.32f);
        // Its box is Building::RopeThickness across and RopeLength tall: the line is about a third of the width, its twist
        // a little turned piece every 12 cm, light and dark in turn.
        const float length = Tomulo::Building::RopeLength;
        const int twists = static_cast<int>(length / 0.12f);
        for (int i = 0; i < twists; i++) {
            const float y0 = -0.5f + (static_cast<float>(i) + 0.5f) / static_cast<float>(twists);
            const float lean = (i % 2 == 0 ? 0.06f : -0.06f);
            addBox(vertices, indices, {lean, y0, -lean}, {0.42f, 1.02f / static_cast<float>(twists), 0.42f}, white, nullptr, spread, i % 2 == 0 ? hemp : shade);
        }
        // The knot at the top (round what it hangs from) and the one at its end.
        addBox(vertices, indices, {0.0f, 0.49f - 0.06f / length, 0.0f}, {1.0f, 0.12f / length, 1.0f}, white, nullptr, spread, shade);
        addBox(vertices, indices, {0.0f, 0.49f - 0.16f / length, 0.0f}, {0.8f, 0.08f / length, 0.8f}, white, nullptr, spread, hemp);
        addBox(vertices, indices, {0.0f, -0.5f + 0.07f / length, 0.0f}, {0.75f, 0.1f / length, 0.75f}, white, nullptr, spread, shade);
    }
    void Primitives::windPennant(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int frame) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const glm::vec3 red(1.0f, 0.12f, 0.08f), cloth(0.96f, 0.95f, 0.9f), wood(0.42f, 0.3f, 0.2f);
        // The staff over the masthead, and a little gilt knob on it.
        addBox(vertices, indices, {0.0f, 0.3f, 0.0f}, {0.05f, 0.6f, 0.05f}, white, nullptr, 0.04f, wood);
        addBox(vertices, indices, {0.0f, 0.62f, 0.0f}, {0.09f, 0.08f, 0.09f}, white, nullptr, 0.04f, glm::vec3(0.95f, 0.75f, 0.25f));
        // The streamer: 2.6 m long, from 0.45 m deep at the staff to a point, waving across (z) a little more toward its end.
        constexpr int Bands = 10;
        constexpr float Length = 2.6f;
        const float phase = static_cast<float>(frame) * 0.785398f;
        for (int i = 0; i < Bands; i++) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(Bands);
            const float x = Length * t;
            const float depth = 0.45f * (1.0f - 0.85f * t);
            const float wave = 0.12f * t * std::sin(phase + t * 6.0f);
            const float droop = 0.08f * t * t;
            addBox(vertices, indices, {x, 0.56f - depth * 0.5f - droop, wave}, {Length / static_cast<float>(Bands) + 0.01f, depth, 0.02f}, white, nullptr, 0.02f,
                   (i / 2) % 2 == 0 ? red : cloth);
        }
    }
    void Primitives::ropeCoil(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const glm::vec3 hemp(0.78f, 0.64f, 0.42f), shade(0.62f, 0.5f, 0.32f);
        // Three turns of rope lying one on another, each a ring of short pieces, and a tie across them.
        const float pi = 3.14159265f;
        for (int turn = 0; turn < 3; turn++) {
            const int pieces = 14;
            for (int i = 0; i < pieces; i++) {
                const float angle = 2.0f * pi * static_cast<float>(i) / static_cast<float>(pieces);
                const float radius = 0.2f - 0.012f * static_cast<float>(turn);
                const glm::vec3 center(std::cos(angle) * radius, -0.06f + 0.05f * static_cast<float>(turn), std::sin(angle) * radius);
                const size_t first = vertices.size();
                addBox(vertices, indices, glm::vec3(0.0f), {0.06f, 0.05f, 0.1f}, white, nullptr, 0.04f, (i + turn) % 2 == 0 ? hemp : shade);
                // Each along the ring (its length round the circle).
                const float c = std::cos(angle), s = std::sin(angle);
                for (size_t v = first; v < vertices.size(); v++) {
                    const glm::vec3 p = vertices[v].pos, n = vertices[v].normal;
                    vertices[v].pos = center + glm::vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c);
                    vertices[v].normal = glm::vec3(n.x * c - n.z * s, n.y, n.x * s + n.z * c);
                }
            }
        }
        addBox(vertices, indices, {0.2f, 0.0f, 0.0f}, {0.05f, 0.2f, 0.07f}, white, nullptr, 0.04f, shade);
        addBox(vertices, indices, {-0.2f, 0.0f, 0.0f}, {0.05f, 0.2f, 0.07f}, white, nullptr, 0.04f, shade);
    }
    void Primitives::stove(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.04f;
        const glm::vec3 iron(0.20f, 0.20f, 0.22f), dark(0.10f, 0.10f, 0.11f), steel(0.45f, 0.45f, 0.48f), brass(0.72f, 0.55f, 0.25f);
        // Legs, the body (about two thirds of the height), a rim round the hob.
        for (int i = 0; i < 4; i++) {
            const float x = i % 2 == 0 ? -0.42f : 0.42f, z = i < 2 ? -0.40f : 0.40f;
            addBox(vertices, indices, {x, -0.46f, z}, {0.08f, 0.08f, 0.08f}, white, nullptr, spread, dark);
        }
        addBox(vertices, indices, {0.0f, -0.12f, 0.0f}, {1.0f, 0.60f, 0.92f}, white, nullptr, spread, iron);
        addBox(vertices, indices, {0.0f, 0.19f, 0.0f}, {1.0f, 0.04f, 0.94f}, white, nullptr, spread, steel);
        // Two hob rings.
        addBox(vertices, indices, {-0.22f, 0.22f, 0.12f}, {0.28f, 0.02f, 0.28f}, white, nullptr, spread, dark);
        addBox(vertices, indices, {0.24f, 0.22f, 0.12f}, {0.22f, 0.02f, 0.22f}, white, nullptr, spread, dark);
        // The stove pipe at the back, up to the top of the cube.
        addBox(vertices, indices, {0.30f, 0.36f, -0.34f}, {0.14f, 0.28f, 0.14f}, white, nullptr, spread, dark);
        // The fire door on the front: a frame, the glowing fire behind a grate (red in (1.42, 1.5) glows, as in the torch),
        // and a brass handle.
        addBox(vertices, indices, {0.0f, -0.18f, 0.465f}, {0.52f, 0.34f, 0.02f}, white, nullptr, spread, dark);
        addBox(vertices, indices, {0.0f, -0.20f, 0.47f}, {0.40f, 0.24f, 0.02f}, white, nullptr, spread, glm::vec3(1.46f, 0.45f, 0.08f));
        for (int i = 0; i < 4; i++) {
            addBox(vertices, indices, {-0.15f + 0.1f * static_cast<float>(i), -0.20f, 0.485f}, {0.025f, 0.26f, 0.02f}, white, nullptr, spread, dark);
        }
        addBox(vertices, indices, {0.30f, -0.18f, 0.49f}, {0.08f, 0.03f, 0.03f}, white, nullptr, spread, brass);
        // The oven door's line under the hob.
        addBox(vertices, indices, {0.0f, 0.08f, 0.465f}, {0.90f, 0.02f, 0.02f}, white, nullptr, spread, steel);
    }
    void Primitives::raidObject(const std::string& kind, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.05f;
        const glm::vec3 bone(0.86f, 0.82f, 0.7f), boneDark(0.7f, 0.66f, 0.55f), iron(0.2f, 0.2f, 0.22f), rust(0.42f, 0.25f, 0.16f), wood(0.42f, 0.28f, 0.16f),
            woodDark(0.26f, 0.17f, 0.1f), gold(0.95f, 0.72f, 0.2f), crimson(0.6f, 0.06f, 0.08f), black(0.08f, 0.07f, 0.08f);
        auto box = [&](glm::vec3 c, glm::vec3 s, glm::vec3 tint) { addBox(vertices, indices, c, s, white, nullptr, spread, tint); };
        // A skull: the cranium, the jaw, two dark eye holes (facing +Z), at c, size s (about 0.2).
        auto skull = [&](glm::vec3 c, float s) {
            box(c, glm::vec3(s, s * 0.85f, s * 0.95f), bone);
            box(c + glm::vec3(0.0f, -s * 0.5f, s * 0.12f), glm::vec3(s * 0.7f, s * 0.25f, s * 0.6f), boneDark);
            box(c + glm::vec3(-s * 0.22f, s * 0.02f, s * 0.48f), glm::vec3(s * 0.22f, s * 0.2f, 0.02f), black);
            box(c + glm::vec3(s * 0.22f, s * 0.02f, s * 0.48f), glm::vec3(s * 0.22f, s * 0.2f, 0.02f), black);
        };
        if (kind == "bones") {
            // Long bones crossed every way in a low heap, three skulls on and against it.
            box({0.0f, -0.4f, 0.0f}, {0.8f, 0.2f, 0.75f}, boneDark);
            const float bones[7][4] = {{-0.2f, -0.28f, 0.1f, 0.0f}, {0.15f, -0.27f, -0.15f, 1.0f}, {0.0f, -0.22f, 0.2f, 0.0f}, {-0.25f, -0.2f, -0.2f, 1.0f},
                                       {0.3f, -0.25f, 0.2f, 1.0f}, {0.05f, -0.15f, -0.05f, 0.0f}, {-0.05f, -0.12f, 0.05f, 1.0f}};
            for (const auto& b : bones) {
                const bool alongX = b[3] < 0.5f;
                box({b[0], b[1], b[2]}, alongX ? glm::vec3(0.6f, 0.07f, 0.07f) : glm::vec3(0.07f, 0.07f, 0.6f), bone);
                box({b[0] + (alongX ? 0.3f : 0.0f), b[1], b[2] + (alongX ? 0.0f : 0.3f)}, glm::vec3(0.11f), bone);
            }
            skull({0.05f, 0.02f, 0.05f}, 0.24f);
            skull({-0.3f, -0.18f, 0.28f}, 0.2f);
            skull({0.3f, -0.2f, -0.25f}, 0.2f);
        } else if (kind == "cage" || kind == "hanging_cage") {
            const bool hanging = kind == "hanging_cage";
            const float top = hanging ? 0.2f : 0.45f, bottom = -0.48f;
            // Floor and roof plates, bars all round, a skeleton slumped inside; a hanging one on a chain to the top.
            box({0.0f, bottom, 0.0f}, {0.9f, 0.05f, 0.9f}, rust);
            box({0.0f, top, 0.0f}, {0.9f, 0.05f, 0.9f}, rust);
            for (int i = 0; i < 6; i++) {
                const float t = -0.42f + 0.168f * static_cast<float>(i);
                for (const glm::vec2& at : {glm::vec2(t, -0.42f), glm::vec2(t, 0.42f), glm::vec2(-0.42f, t), glm::vec2(0.42f, t)}) {
                    box({at.x, (top + bottom) * 0.5f, at.y}, {0.04f, top - bottom, 0.04f}, iron);
                }
            }
            box({0.0f, (top + bottom) * 0.5f, 0.0f}, {0.88f, 0.04f, 0.88f}, iron);
            skull({0.1f, bottom + 0.35f, -0.1f}, 0.18f);
            box({0.1f, bottom + 0.16f, -0.15f}, {0.18f, 0.22f, 0.1f}, boneDark);
            box({-0.1f, bottom + 0.06f, 0.1f}, {0.06f, 0.06f, 0.4f}, bone);
            if (hanging) {
                for (int i = 0; i < 5; i++) {
                    box({0.0f, top + 0.06f + 0.06f * static_cast<float>(i), 0.0f}, i % 2 == 0 ? glm::vec3(0.06f, 0.06f, 0.02f) : glm::vec3(0.02f, 0.06f, 0.06f), iron);
                }
            }
        } else if (kind == "banner") {
            // A bar at the top, the cloth hanging from it (pointed at the foot), black borders, a gold sigil: a horned skull.
            box({0.0f, 0.46f, 0.0f}, {1.0f, 0.06f, 0.08f}, woodDark);
            box({-0.48f, 0.46f, 0.0f}, {0.06f, 0.1f, 0.1f}, gold);
            box({0.48f, 0.46f, 0.0f}, {0.06f, 0.1f, 0.1f}, gold);
            box({0.0f, 0.02f, 0.0f}, {0.8f, 0.86f, 0.03f}, crimson);
            box({0.0f, -0.44f, 0.0f}, {0.4f, 0.1f, 0.03f}, crimson);
            box({-0.38f, 0.02f, 0.01f}, {0.05f, 0.86f, 0.03f}, black);
            box({0.38f, 0.02f, 0.01f}, {0.05f, 0.86f, 0.03f}, black);
            box({0.0f, 0.05f, 0.02f}, {0.26f, 0.22f, 0.02f}, gold);
            box({0.0f, -0.1f, 0.02f}, {0.16f, 0.08f, 0.02f}, gold);
            box({-0.17f, 0.2f, 0.02f}, {0.06f, 0.16f, 0.02f}, gold);
            box({0.17f, 0.2f, 0.02f}, {0.06f, 0.16f, 0.02f}, gold);
            box({-0.06f, 0.06f, 0.035f}, {0.06f, 0.06f, 0.02f}, black);
            box({0.06f, 0.06f, 0.035f}, {0.06f, 0.06f, 0.02f}, black);
        } else if (kind == "debris") {
            // A crate stove in: two sides still standing, boards and splinters strewn about, a nail-studded lid askew.
            box({-0.2f, -0.3f, -0.25f}, {0.5f, 0.4f, 0.06f}, wood);
            box({-0.42f, -0.3f, -0.05f}, {0.06f, 0.4f, 0.45f}, wood);
            box({-0.2f, -0.48f, -0.05f}, {0.5f, 0.04f, 0.45f}, woodDark);
            const float boards[5][4] = {{0.25f, 0.1f, 0.0f, 0.5f}, {0.2f, -0.25f, 1.0f, 0.4f}, {-0.1f, 0.3f, 0.0f, 0.35f}, {0.35f, 0.3f, 1.0f, 0.3f}, {0.0f, 0.05f, 1.0f, 0.2f}};
            for (const auto& b : boards) {
                box({b[0], -0.47f, b[1]}, b[2] < 0.5f ? glm::vec3(b[3], 0.04f, 0.12f) : glm::vec3(0.12f, 0.04f, b[3]), wood * (b[3] < 0.3f ? 0.8f : 1.0f));
            }
            box({0.1f, -0.38f, -0.1f}, {0.55f, 0.05f, 0.45f}, woodDark);
            box({0.3f, -0.34f, 0.05f}, {0.03f, 0.04f, 0.03f}, iron);
        } else {
            // The raid chest: a dark wooden body on gold feet, a domed lid, gold bands and corners, a great lock, red gems.
            for (int i = 0; i < 4; i++) {
                box({i % 2 == 0 ? -0.45f : 0.45f, -0.46f, i < 2 ? -0.42f : 0.42f}, {0.1f, 0.08f, 0.1f}, gold);
            }
            box({0.0f, -0.18f, 0.0f}, {1.0f, 0.5f, 0.9f}, woodDark);
            box({0.0f, 0.15f, 0.0f}, {1.0f, 0.16f, 0.9f}, wood);
            box({0.0f, 0.3f, 0.0f}, {1.0f, 0.14f, 0.7f}, wood);
            box({0.0f, 0.4f, 0.0f}, {1.0f, 0.08f, 0.4f}, wood);
            for (float x : {-0.42f, 0.0f, 0.42f}) {
                box({x, -0.05f, 0.0f}, {0.07f, 0.95f, 0.94f}, gold);
            }
            box({0.0f, 0.06f, 0.46f}, {1.02f, 0.05f, 0.02f}, gold);
            box({0.0f, 0.02f, 0.47f}, {0.18f, 0.2f, 0.04f}, gold);
            box({0.0f, 0.0f, 0.495f}, {0.05f, 0.08f, 0.02f}, black);
            box({-0.22f, -0.2f, 0.46f}, {0.08f, 0.08f, 0.03f}, glm::vec3(0.8f, 0.05f, 0.1f));
            box({0.22f, -0.2f, 0.46f}, {0.08f, 0.08f, 0.03f}, glm::vec3(0.8f, 0.05f, 0.1f));
            box({0.0f, 0.46f, 0.0f}, {0.2f, 0.06f, 0.2f}, gold);
        }
    }
    void Primitives::axe(int tier, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 headUV = tier <= 0 ? WoodUV : MetalUV;
        const glm::vec3 tint = tier <= 0 ? glm::vec3(1.0f) : toolTierTint(tier);
        // An oval handle bent a little, a knob at its foot and a wrapped grip, and the head in one piece: a short poll behind,
        // thick round the eye, thin at the neck and flaring to a bearded blade, bevelled down to its curved edge.
        addHandle(vertices, indices, -0.19f, 0.178f, {0.0172f, 0.0136f}, 1.28f, -0.006f);
        addWrap(vertices, indices, {-0.0015f, -0.184f, 0.0f}, 0.07f, {0.0205f, 0.0172f}, 4);
        const auto place = [](float s, float r) {
            const float edge = 0.126f + 0.014f * std::sin(3.14159265f * r);
            const float x = glm::mix(-0.044f, edge, s);
            const float top = fromTable({-0.044f, -0.03f, 0.022f, 0.042f, 0.072f, 0.1f, 0.14f}, {0.157f, 0.166f, 0.171f, 0.163f, 0.172f, 0.198f, 0.232f}, x);
            const float bottom = fromTable({-0.044f, -0.03f, 0.022f, 0.042f, 0.072f, 0.1f, 0.14f}, {0.103f, 0.094f, 0.089f, 0.104f, 0.096f, 0.066f, 0.028f}, x);
            float half = fromTable({-0.044f, -0.03f, 0.022f, 0.042f, 0.07f, 0.1f, 0.14f}, {0.015f, 0.021f, 0.021f, 0.009f, 0.0055f, 0.0035f, 0.002f}, x);
            half = std::min(half, (1.0f - s) * 0.034f + 0.0003f) * (0.8f + 0.2f * std::sin(3.14159265f * r));
            return glm::vec4(x, glm::mix(bottom, top, r), 0.0f, half);
        };
        addPlate(vertices, indices, {0.0f, 0.07f, 0.13f, 0.24f, 0.33f, 0.42f, 0.52f, 0.62f, 0.72f, 0.8f, 0.87f, 0.93f, 1.0f}, {0.0f, 0.16f, 0.33f, 0.5f, 0.67f, 0.84f, 1.0f},
                 place, headUV, 0.1f, [&](float s, float) { return tint * (s > 0.87f ? 1.14f : s < 0.07f ? 0.85f : 1.0f); });
    }
    void Primitives::chisel(int tier, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 headUV = tier <= 0 ? WoodUV : MetalUV;
        const glm::vec3 tint = tier <= 0 ? glm::vec3(1.0f) : toolTierTint(tier);
        // A turned wooden handle, a cap on top to strike, a ferrule below, and the blade widening down to its edge.
        TubeStyle wood;
        wood.sides = 10;
        addClosedTube(vertices, indices, {{{0.0f, -0.02f, 0.0f}, glm::vec2(0.021f)}, {{0.0f, 0.0f, 0.0f}, glm::vec2(0.0235f)}, {{0.0f, 0.06f, 0.0f}, glm::vec2(0.027f)},
                                          {{0.0f, 0.12f, 0.0f}, glm::vec2(0.026f)}, {{0.0f, 0.165f, 0.0f}, glm::vec2(0.022f)}, {{0.0f, 0.18f, 0.0f}, glm::vec2(0.0205f)}},
                      wood, 0.0f, 0.0f);
        TubeStyle metal;
        metal.uv = headUV;
        metal.tint = tint;
        metal.sides = 10;
        addClosedTube(vertices, indices, {{{0.0f, 0.176f, 0.0f}, glm::vec2(0.0225f)}, {{0.0f, 0.19f, 0.0f}, glm::vec2(0.0245f)}, {{0.0f, 0.196f, 0.0f}, glm::vec2(0.021f)}},
                      metal, 0.0f, 0.35f);
        addClosedTube(vertices, indices, {{{0.0f, -0.05f, 0.0f}, glm::vec2(0.014f)}, {{0.0f, -0.043f, 0.0f}, glm::vec2(0.0245f)}, {{0.0f, -0.014f, 0.0f}, glm::vec2(0.0255f)},
                                          {{0.0f, -0.008f, 0.0f}, glm::vec2(0.0225f)}},
                      metal, 0.0f, 0.0f);
        addPlate(vertices, indices, {0.0f, 0.25f, 0.5f, 0.7f, 0.84f, 0.93f, 1.0f}, {0.0f, 0.2f, 0.5f, 0.8f, 1.0f},
                 [](float s, float r) {
                     const float half = glm::mix(0.0085f, 0.025f, glm::smoothstep(0.2f, 0.95f, s));
                     const float thick = std::min(0.0075f * (1.0f - 0.35f * s), (1.0f - s) * 0.07f + 0.0003f) * (0.72f + 0.28f * std::sin(3.14159265f * r));
                     return glm::vec4((r * 2.0f - 1.0f) * half, glm::mix(-0.044f, -0.19f, s), 0.0f, thick);
                 },
                 headUV, 0.1f, [&](float s, float) { return tint * (s > 0.84f ? 1.14f : 1.0f); });
    }
    void Primitives::fishingRod(int wood, int metal, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec3 rod = wood < 0 ? glm::vec3(1.0f) : woodTint(wood);
        const glm::vec3 fittings = metal < 0 ? glm::vec3(1.0f) : metalTint(metal);
        // The handle (a rear grip, a narrow reel seat and a fore grip) with a metal butt cap, a reel on its side with line on
        // its spool and a crank, then the rod tapering to its tip, with ring guides for the line.
        TubeStyle grip;
        grip.uv = SleeveUV;
        grip.sides = 10;
        addClosedTube(vertices, indices, {{{0.0f, -0.138f, 0.0f}, glm::vec2(0.0155f)}, {{0.0f, -0.128f, 0.0f}, glm::vec2(0.0172f)}, {{0.0f, -0.092f, 0.0f}, glm::vec2(0.0175f)},
                                          {{0.0f, -0.078f, 0.0f}, glm::vec2(0.0152f), 0.85f}, {{0.0f, -0.03f, 0.0f}, glm::vec2(0.0152f), 0.85f}, {{0.0f, -0.02f, 0.0f}, glm::vec2(0.0172f)},
                                          {{0.0f, -0.002f, 0.0f}, glm::vec2(0.0142f)}},
                      grip, 0.0f, 0.0f);
        TubeStyle brass;
        brass.uv = MetalUV;
        brass.tint = fittings;
        brass.sides = 10;
        addClosedTube(vertices, indices, {{{0.0f, -0.136f, 0.0f}, glm::vec2(0.016f)}, {{0.0f, -0.142f, 0.0f}, glm::vec2(0.0155f)}}, brass, 0.0f, 0.5f);
        for (float y : {-0.08f, -0.03f, 0.0f}) {
            addClosedTube(vertices, indices, {{{0.0f, y - 0.003f, 0.0f}, glm::vec2(y == 0.0f ? 0.0115f : 0.0168f)}, {{0.0f, y + 0.004f, 0.0f}, glm::vec2(y == 0.0f ? 0.0105f : 0.0168f)}}, brass, 0.0f, 0.0f);
        }
        // The reel: a spool turning about z, its flanges, and the crank on its +z side.
        brass.up = glm::vec3(1.0f, 0.0f, 0.0f);
        brass.sides = 12;
        const glm::vec3 reel(0.031f, -0.054f, 0.0f);
        addClosedTube(vertices, indices, {{reel + glm::vec3(0.0f, 0.0f, -0.0155f), glm::vec2(0.0195f)}, {reel + glm::vec3(0.0f, 0.0f, -0.0128f), glm::vec2(0.021f)},
                                          {reel + glm::vec3(0.0f, 0.0f, -0.0112f), glm::vec2(0.0125f), 0.8f}, {reel + glm::vec3(0.0f, 0.0f, 0.0112f), glm::vec2(0.0125f), 0.8f},
                                          {reel + glm::vec3(0.0f, 0.0f, 0.0128f), glm::vec2(0.021f)}, {reel + glm::vec3(0.0f, 0.0f, 0.0155f), glm::vec2(0.0195f)}},
                      brass, 0.0f, 0.0f);
        TubeStyle line;
        line.uv = SleeveUV;
        line.tint = glm::vec3(1.1f, 1.05f, 0.95f);
        line.sides = 12;
        addClosedTube(vertices, indices, {{reel + glm::vec3(0.0f, 0.0f, -0.0112f), glm::vec2(0.0165f)}, {reel + glm::vec3(0.0f, 0.0f, 0.0112f), glm::vec2(0.0165f)}}, line, 0.0f, 0.0f);
        brass.sides = 6;
        addClosedTube(vertices, indices, {{reel + glm::vec3(0.0f, 0.0f, 0.016f), glm::vec2(0.003f)}, {reel + glm::vec3(0.0f, -0.019f, 0.017f), glm::vec2(0.003f)}}, brass, 0.6f, 0.6f);
        addClosedTube(vertices, indices, {{reel + glm::vec3(0.0f, -0.019f, 0.016f), glm::vec2(0.0042f)}, {reel + glm::vec3(0.0f, -0.019f, 0.027f), glm::vec2(0.0042f)}}, brass, 0.0f, 0.6f);
        // The rod.
        std::vector<TubeRing> blank;
        for (int i = 0; i <= 6; i++) {
            const float f = static_cast<float>(i) / 6.0f;
            blank.push_back({{0.0f, 0.42f * f, 0.0f}, glm::vec2(glm::mix(0.0088f, 0.0028f, f))});
        }
        TubeStyle blankStyle;
        blankStyle.tint = rod;
        blankStyle.sides = 6;
        addClosedTube(vertices, indices, std::move(blank), blankStyle, 0.0f, 0.8f);
        // The guides: a little foot and a ring standing out from the rod, the line running up through it.
        brass.sides = 4;
        brass.up = glm::vec3(0.0f, 1.0f, 0.0f);
        for (float y : {0.12f, 0.26f, 0.38f}) {
            const float thick = glm::mix(0.0088f, 0.0028f, y / 0.42f);
            const float ring = 0.0062f - 0.0025f * y / 0.42f;
            const glm::vec3 middle(thick + ring + 0.0035f, y, 0.0f);
            std::vector<TubeRing> loop;
            for (int i = 0; i < 8; i++) {
                const float angle = 6.2831853f * static_cast<float>(i) / 8.0f;
                loop.push_back({middle + glm::vec3(std::cos(angle) * ring, 0.0f, std::sin(angle) * ring), glm::vec2(0.0014f)});
            }
            TubeStyle hoop = brass;
            hoop.loop = true;
            addTube(vertices, indices, std::move(loop), hoop);
            brass.up = glm::vec3(0.0f, 1.0f, 0.0f);
            addClosedTube(vertices, indices, {{{0.0f, y - 0.004f, 0.0f}, glm::vec2(0.0018f)}, {middle - glm::vec3(ring, 0.0f, 0.0f), glm::vec2(0.0016f)}}, brass, 0.0f, 0.0f);
        }
    }
    namespace {
        // Christmas's (Game/christmas.hpp), round the head's origin (the neck, the face toward +x) as a helmet is.
        constexpr int SantaHatMetal = 23;
        LoftStyle christmasStyle(int sides, const glm::vec3& tint, float square = 2.0f, glm::vec3 a = glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3 b = glm::vec3(0.0f, 0.0f, 1.0f)) {
            LoftStyle style{};
            style.sides = sides;
            style.uv = glm::vec2(0.375f, 0.125f);
            style.tint = tint;
            style.square = square;
            style.spread = 0.05f;
            style.a = a;
            style.b = b;
            return style;
        }
        // A soft ball (a pompom, a bell) of this radius.
        void addBall(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& at, float radius, const glm::vec3& tint) {
            std::vector<Ring> rings;
            constexpr int Rows = 7;
            for (int i = 0; i <= Rows; i++) {
                const float angle = 3.14159265f * static_cast<float>(i) / Rows;
                const float across = i == 0 || i == Rows ? 0.0f : std::sin(angle) * radius;
                rings.push_back({at + glm::vec3(0.0f, -std::cos(angle) * radius, 0.0f), across, across, i < Rows / 2 ? 0.85f : 1.0f});
            }
            addLoft(vertices, indices, rings, christmasStyle(10, tint));
        }
        // The Santa hat: a white fur brim round the brow, a red cap rising from it and flopping over to the back, a white pompom
        // at its end.
        void addSantaHat(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
            const glm::vec3 red(0.72f, 0.05f, 0.06f), fur(0.95f, 0.95f, 0.92f);
            addLoft(vertices, indices,
                    {{{-0.006f, 0.214f, 0.0f}, 0.17f, 0.155f, 0.75f}, {{-0.006f, 0.222f, 0.0f}, 0.198f, 0.183f, 0.9f}, {{-0.006f, 0.255f, 0.0f}, 0.206f, 0.19f},
                     {{-0.006f, 0.288f, 0.0f}, 0.2f, 0.185f}, {{-0.006f, 0.298f, 0.0f}, 0.176f, 0.162f, 0.9f}},
                    christmasStyle(22, fur, 2.3f));
            addLoft(vertices, indices,
                    {{{-0.01f, 0.284f, 0.0f}, 0.182f, 0.168f, 0.8f}, {{-0.02f, 0.345f, 0.0f}, 0.166f, 0.152f}, {{-0.04f, 0.405f, 0.0f}, 0.132f, 0.122f},
                     {{-0.07f, 0.455f, 0.0f}, 0.096f, 0.089f}, {{-0.105f, 0.488f, 0.0f}, 0.066f, 0.062f}, {{-0.14f, 0.5f, 0.0f}, 0.048f, 0.045f}},
                    christmasStyle(18, red, 2.1f));
            // (Over the top the cap's tail hangs down the back: its sections across the way it goes.)
            addLoft(vertices, indices,
                    {{{-0.13f, 0.502f, 0.0f}, 0.052f, 0.047f}, {{-0.175f, 0.495f, 0.0f}, 0.042f, 0.039f, 0.95f}, {{-0.215f, 0.47f, 0.0f}, 0.032f, 0.03f, 0.9f},
                     {{-0.24f, 0.435f, 0.0f}, 0.022f, 0.021f, 0.85f}, {{-0.25f, 0.41f, 0.0f}, 0.0f, 0.0f, 0.85f}},
                    christmasStyle(12, red, 2.0f, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)));
            addBall(vertices, indices, glm::vec3(-0.252f, 0.4f, 0.0f), 0.046f, fur);
        }
    }
    void Primitives::elfHat(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // A tall green cone that bends back at its point, on a red band, a little gold bell at the tip.
        const glm::vec3 green(0.1f, 0.46f, 0.16f), band(0.7f, 0.08f, 0.08f), gold(1.0f, 0.8f, 0.26f);
        addLoft(vertices, indices,
                {{{-0.006f, 0.236f, 0.0f}, 0.172f, 0.158f, 0.75f}, {{-0.006f, 0.243f, 0.0f}, 0.19f, 0.176f, 0.9f}, {{-0.006f, 0.284f, 0.0f}, 0.19f, 0.176f},
                 {{-0.006f, 0.292f, 0.0f}, 0.174f, 0.16f, 0.9f}},
                christmasStyle(20, band, 2.3f));
        addLoft(vertices, indices,
                {{{-0.01f, 0.286f, 0.0f}, 0.178f, 0.164f, 0.85f}, {{-0.02f, 0.36f, 0.0f}, 0.142f, 0.13f}, {{-0.035f, 0.44f, 0.0f}, 0.1f, 0.092f},
                 {{-0.055f, 0.52f, 0.0f}, 0.064f, 0.058f}, {{-0.085f, 0.59f, 0.0f}, 0.034f, 0.031f}, {{-0.12f, 0.635f, 0.0f}, 0.014f, 0.013f},
                 {{-0.138f, 0.648f, 0.0f}, 0.0f, 0.0f}},
                christmasStyle(16, green, 2.0f));
        addBall(vertices, indices, glm::vec3(-0.142f, 0.646f, 0.0f), 0.022f, gold);
    }
    void Primitives::santaBeard(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // A full white beard from the cheeks to a point below the chin, round the front of the face only, and a moustache over
        // the mouth.
        const glm::vec3 white(0.93f, 0.93f, 0.9f);
        LoftStyle beard = christmasStyle(16, white, 2.2f);
        beard.from = -1.75f;
        beard.to = 1.75f;
        addLoft(vertices, indices,
                {{{0.01f, 0.15f, 0.0f}, 0.174f, 0.16f}, {{0.02f, 0.1f, 0.0f}, 0.172f, 0.156f}, {{0.03f, 0.05f, 0.0f}, 0.156f, 0.136f},
                 {{0.04f, 0.0f, 0.0f}, 0.134f, 0.11f, 0.95f}, {{0.05f, -0.06f, 0.0f}, 0.106f, 0.082f, 0.9f}, {{0.056f, -0.115f, 0.0f}, 0.066f, 0.05f, 0.85f},
                 {{0.05f, -0.15f, 0.0f}, 0.0f, 0.0f, 0.85f}},
                beard);
        addLoft(vertices, indices,
                {{{0.168f, 0.118f, -0.08f}, 0.0f, 0.0f}, {{0.18f, 0.13f, -0.055f}, 0.018f, 0.02f}, {{0.192f, 0.142f, 0.0f}, 0.021f, 0.023f},
                 {{0.18f, 0.13f, 0.055f}, 0.018f, 0.02f}, {{0.168f, 0.118f, 0.08f}, 0.0f, 0.0f}},
                christmasStyle(10, white, 2.0f, glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
    }
    namespace {
        // A straight bar from a to b, its half sizes tall (square to it, in the plane of it and y; across z for one that runs
        // across) and wide, closed at both ends: the runners, the struts, the trim and the traces.
        void addSledBar(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& a, const glm::vec3& b, float tall, float wide, const glm::vec3& tint,
                        float square = 4.0f) {
            const glm::vec3 along = b - a;
            if (glm::length(along) < 1.0e-5f) {
                return;
            }
            const glm::vec3 d = glm::normalize(along);
            const glm::vec3 side = std::fabs(d.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 up = glm::normalize(glm::cross(d, side));
            const glm::vec3 across = glm::cross(up, d);
            addLoft(vertices, indices, {{a, 0.0f, 0.0f}, {a, tall, wide}, {b, tall, wide}, {b, 0.0f, 0.0f}}, christmasStyle(12, tint, square, up, across));
        }
        // A present: a box with a ribbon round it both ways.
        void addPresent(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& at, const glm::vec3& half, const glm::vec3& paper, const glm::vec3& ribbon) {
            const glm::vec3 x(1.0f, 0.0f, 0.0f), y(0.0f, 1.0f, 0.0f), z(0.0f, 0.0f, 1.0f);
            addLoft(vertices, indices, {{at - y * half.y, 0.0f, 0.0f}, {at - y * half.y, half.x, half.z}, {at + y * half.y, half.x, half.z}, {at + y * half.y, 0.0f, 0.0f}},
                    christmasStyle(16, paper, 12.0f, x, z));
            addLoft(vertices, indices,
                    {{at - y * (half.y + 0.008f), 0.0f, 0.0f}, {at - y * (half.y + 0.008f), half.x + 0.008f, 0.03f}, {at + y * (half.y + 0.008f), half.x + 0.008f, 0.03f},
                     {at + y * (half.y + 0.008f), 0.0f, 0.0f}},
                    christmasStyle(16, ribbon, 12.0f, x, z));
            addLoft(vertices, indices,
                    {{at - y * (half.y + 0.008f), 0.0f, 0.0f}, {at - y * (half.y + 0.008f), 0.03f, half.z + 0.008f}, {at + y * (half.y + 0.008f), 0.03f, half.z + 0.008f},
                     {at + y * (half.y + 0.008f), 0.0f, 0.0f}},
                    christmasStyle(16, ribbon, 12.0f, x, z));
            addBall(vertices, indices, at + y * (half.y + 0.03f), 0.05f, ribbon);
        }
    }
    void Primitives::santaSled(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec3 red(0.7f, 0.05f, 0.06f), gold(0.98f, 0.76f, 0.24f), green(0.08f, 0.38f, 0.14f), leather(0.3f, 0.17f, 0.08f), sack(0.55f, 0.4f, 0.24f);
        // The runners: along the snow, curling up and back over themselves at the front.
        const glm::vec3 runner[] = {{-1.62f, 0.07f, 0.0f}, {-1.5f, 0.04f, 0.0f}, {1.15f, 0.04f, 0.0f}, {1.45f, 0.12f, 0.0f}, {1.66f, 0.36f, 0.0f},
                                    {1.7f, 0.62f, 0.0f}, {1.6f, 0.84f, 0.0f}, {1.42f, 0.9f, 0.0f}, {1.3f, 0.8f, 0.0f}, {1.36f, 0.68f, 0.0f}};
        constexpr size_t RunnerPoints = sizeof(runner) / sizeof(runner[0]);
        for (int side = 0; side < 2; side++) {
            const float z = side == 0 ? -0.66f : 0.66f;
            for (size_t i = 0; i + 1 < RunnerPoints; i++) {
                addSledBar(vertices, indices, runner[i] + glm::vec3(0.0f, 0.0f, z), runner[i + 1] + glm::vec3(0.0f, 0.0f, z), 0.04f, 0.045f, gold);
            }
            // The struts up to the body.
            for (float x : {-1.15f, -0.2f, 0.75f}) {
                addSledBar(vertices, indices, glm::vec3(x, 0.06f, z), glm::vec3(x, 0.52f, z * 0.96f), 0.035f, 0.035f, gold);
            }
            // The trace from the front to the team: along the side of each pair, at their chests.
            const float traceZ = side == 0 ? -SantaSledPairSide : SantaSledPairSide;
            addSledBar(vertices, indices, glm::vec3(1.32f, 0.72f, traceZ * 0.7f), glm::vec3(SantaSledFirstPair - 1.1f, 0.92f, traceZ), 0.022f, 0.022f, leather);
            addSledBar(vertices, indices, glm::vec3(SantaSledFirstPair - 1.1f, 0.92f, traceZ), glm::vec3(SantaSledTraces, 0.98f, traceZ), 0.022f, 0.022f, leather);
        }
        // A crossbar the traces start from, at the front.
        addSledBar(vertices, indices, glm::vec3(1.32f, 0.72f, -0.5f), glm::vec3(1.32f, 0.72f, 0.5f), 0.03f, 0.03f, gold);
        // The body: its sections across (y up, z across), high at the back where Santa leans, low in the middle, rising to a
        // curl at the front; nearly square.
        const glm::vec3 y(0.0f, 1.0f, 0.0f), z(0.0f, 0.0f, 1.0f);
        addLoft(vertices, indices,
                {{{-1.36f, 0.98f, 0.0f}, 0.0f, 0.0f},
                 {{-1.34f, 0.98f, 0.0f}, 0.48f, 0.7f, 0.8f},
                 {{-1.24f, 1.0f, 0.0f}, 0.5f, 0.74f},
                 {{-0.9f, 0.95f, 0.0f}, 0.45f, 0.75f},
                 {{-0.5f, 0.8f, 0.0f}, 0.3f, 0.75f},
                 {{0.3f, 0.75f, 0.0f}, 0.25f, 0.73f},
                 {{0.8f, 0.77f, 0.0f}, 0.27f, 0.68f},
                 {{1.08f, 0.86f, 0.0f}, 0.28f, 0.6f},
                 {{1.24f, 0.99f, 0.0f}, 0.21f, 0.5f, 0.9f},
                 {{1.32f, 1.1f, 0.0f}, 0.1f, 0.38f, 0.85f},
                 {{1.34f, 1.13f, 0.0f}, 0.0f, 0.0f, 0.85f}},
                christmasStyle(16, red, 5.0f, y, z));
        // Gold trim along the top of the sides, and round the back.
        for (int side = 0; side < 2; side++) {
            const float s = side == 0 ? -1.0f : 1.0f;
            const glm::vec3 trim[] = {{-1.3f, 1.47f, 0.7f}, {-0.9f, 1.39f, 0.73f}, {-0.5f, 1.09f, 0.74f}, {0.3f, 0.99f, 0.73f}, {0.8f, 1.03f, 0.68f}, {1.1f, 1.13f, 0.6f}, {1.3f, 1.2f, 0.42f}};
            for (size_t i = 0; i + 1 < sizeof(trim) / sizeof(trim[0]); i++) {
                addSledBar(vertices, indices, trim[i] * glm::vec3(1.0f, 1.0f, s), trim[i + 1] * glm::vec3(1.0f, 1.0f, s), 0.03f, 0.03f, gold);
            }
        }
        // The seat: a green cushion in the middle, a green back against the high end.
        addLoft(vertices, indices, {{{-0.8f, 1.05f, 0.0f}, 0.0f, 0.0f}, {{-0.8f, 1.05f, 0.0f}, 0.08f, 0.62f}, {{-0.05f, 1.02f, 0.0f}, 0.08f, 0.62f}, {{-0.05f, 1.02f, 0.0f}, 0.0f, 0.0f}},
                christmasStyle(10, green, 4.0f, y, z));
        // The sack of presents behind the seat, and presents round it.
        addBall(vertices, indices, glm::vec3(-1.0f, 1.55f, 0.05f), 0.42f, sack);
        addLoft(vertices, indices, {{{-1.0f, 1.9f, 0.05f}, 0.12f, 0.12f}, {{-0.98f, 2.05f, 0.05f}, 0.07f, 0.07f}, {{-0.96f, 2.12f, 0.05f}, 0.14f, 0.14f, 0.9f}, {{-0.95f, 2.14f, 0.05f}, 0.0f, 0.0f}},
                christmasStyle(10, sack, 2.0f, glm::vec3(1.0f, 0.0f, 0.0f), z));
        addPresent(vertices, indices, glm::vec3(-0.6f, 1.48f, -0.42f), glm::vec3(0.17f, 0.15f, 0.17f), glm::vec3(0.15f, 0.42f, 0.2f), gold);
        addPresent(vertices, indices, glm::vec3(-0.62f, 1.42f, 0.4f), glm::vec3(0.2f, 0.12f, 0.15f), glm::vec3(0.2f, 0.35f, 0.75f), glm::vec3(0.95f, 0.95f, 0.92f));
        addPresent(vertices, indices, glm::vec3(-0.45f, 1.36f, 0.02f), glm::vec3(0.13f, 0.1f, 0.13f), gold, red);
        addPresent(vertices, indices, glm::vec3(-1.15f, 1.98f, -0.3f), glm::vec3(0.11f, 0.11f, 0.11f), red, gold);
    }
    namespace {
        // The plates of one armour piece, around its body part's origin (as Primitives::playerPart builds the part): shells a
        // little outside the body, which fit both body shapes.
        void addArmourPiece(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int piece, int metal, glm::vec3 shift, float side) {
            (void)side;
            const glm::vec2 white(0.375f, 0.125f);
            const glm::vec3 tint = metalTint(metal);
            const glm::vec3 dark = tint * 0.68f;
            const size_t first = vertices.size();
            auto plate = [&](const std::vector<Ring>& rings, int sides, const glm::vec3& colour, float square = 2.3f, glm::vec3 a = glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3 b = glm::vec3(0.0f, 0.0f, 1.0f)) {
                LoftStyle style{};
                style.sides = sides;
                style.uv = white;
                style.tint = colour;
                style.square = square;
                style.spread = 0.05f;
                style.a = a;
                style.b = b;
                addLoft(vertices, indices, rings, style);
            };
            switch (piece) {
                case 0: {
                    // The Santa hat (Combat::SantaHat), a costume worn as a helmet.
                    if (metal == SantaHatMetal) {
                        addSantaHat(vertices, indices);
                        break;
                    }
                    // Helmet: a shell over the top, the back and the sides, open in front, cheeks and a nose guard, a band round
                    // the brow and a ridge from the front to the back.
                    const HeadShape head = headShape(false);
                    auto line = [](float degrees) {
                        const float round = std::fabs(degrees);
                        if (round < 44.0f) {
                            return 0.262f;
                        }
                        if (round < 72.0f) {
                            return glm::mix(0.262f, 0.05f, glm::smoothstep(44.0f, 72.0f, round));
                        }
                        return glm::mix(0.05f, 0.03f, glm::smoothstep(72.0f, 180.0f, round));
                    };
                    addHeadShell(vertices, indices, head, line, 0.04f, 22, 10, white, 0.05f, tint, 0.0f, 0.06f);
                    plate({{{-0.006f, 0.258f, 0.0f}, 0.2f, 0.182f, 0.8f}, {{-0.006f, 0.262f, 0.0f}, 0.21f, 0.192f}, {{-0.006f, 0.292f, 0.0f}, 0.203f, 0.185f}, {{-0.006f, 0.296f, 0.0f}, 0.19f, 0.172f, 0.8f}}, 22, dark);
                    plate({{{0.192f, 0.275f, 0.0f}, 0.008f, 0.012f}, {{0.197f, 0.235f, 0.0f}, 0.009f, 0.014f}, {{0.196f, 0.178f, 0.0f}, 0.008f, 0.015f}, {{0.188f, 0.158f, 0.0f}, 0.0f, 0.0f}}, 6, dark);
                    plate({{{-0.178f, 0.235f, 0.0f}, 0.0f, 0.0f, 0.8f},
                           {{-0.17f, 0.285f, 0.0f}, 0.016f, 0.012f},
                           {{-0.105f, 0.36f, 0.0f}, 0.018f, 0.014f},
                           {{-0.01f, 0.385f, 0.0f}, 0.02f, 0.015f},
                           {{0.09f, 0.36f, 0.0f}, 0.018f, 0.014f},
                           {{0.16f, 0.305f, 0.0f}, 0.013f, 0.012f},
                           {{0.178f, 0.28f, 0.0f}, 0.0f, 0.0f, 0.8f}}, 6, dark, 2.0f, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
                    break;
                }
                case 1:
                    // Chestplate: a breastplate over the shirt, shaped to the chest and rising to a collar, with a dark rim at the
                    // waist and a ridge down its front.
                    plate({{{0.0f, 0.125f, 0.0f}, 0.128f, 0.178f},
                           {{0.002f, 0.2f, 0.0f}, 0.124f, 0.174f},
                           {{0.008f, 0.32f, 0.0f}, 0.14f, 0.194f},
                           {{0.012f, 0.42f, 0.0f}, 0.15f, 0.216f},
                           {{0.006f, 0.48f, 0.0f}, 0.142f, 0.228f},
                           {{0.0f, 0.525f, 0.0f}, 0.122f, 0.256f},
                           {{-0.005f, 0.572f, 0.0f}, 0.1f, 0.248f},
                           {{-0.008f, 0.615f, 0.0f}, 0.074f, 0.152f, 0.94f},
                           {{-0.008f, 0.632f, 0.0f}, 0.066f, 0.096f, 0.9f}}, 16, tint, 2.4f);
                    plate({{{0.0f, -0.05f, 0.0f}, 0.122f, 0.21f, 0.8f},
                           {{0.0f, -0.045f, 0.0f}, 0.136f, 0.222f},
                           {{0.0f, 0.04f, 0.0f}, 0.136f, 0.212f},
                           {{0.0f, 0.135f, 0.0f}, 0.134f, 0.202f},
                           {{0.0f, 0.15f, 0.0f}, 0.128f, 0.195f, 0.8f}}, 16, dark, 2.4f);
                    plate({{{-0.008f, 0.615f, 0.0f}, 0.076f, 0.09f}, {{-0.006f, 0.645f, 0.0f}, 0.076f, 0.082f}, {{-0.006f, 0.648f, 0.0f}, 0.058f, 0.062f, 0.7f}}, 14, dark);
                    plate({{{0.116f, 0.16f, 0.0f}, 0.0f, 0.0f},
                           {{0.12f, 0.2f, 0.0f}, 0.008f, 0.02f},
                           {{0.141f, 0.32f, 0.0f}, 0.009f, 0.022f},
                           {{0.155f, 0.42f, 0.0f}, 0.009f, 0.022f},
                           {{0.14f, 0.5f, 0.0f}, 0.008f, 0.018f},
                           {{0.115f, 0.545f, 0.0f}, 0.0f, 0.0f}}, 6, dark, 2.6f);
                    break;
                case 7:
                    // The leggings' seat (on the torso, it does not turn with the legs): round the hips and between the legs,
                    // outside the trousers' seat of both bodies.
                    plate({{{0.0f, -0.145f, 0.0f}, 0.0f, 0.0f, 0.8f},
                           {{0.0f, -0.135f, 0.0f}, 0.084f, 0.088f, 0.86f},
                           {{0.0f, -0.075f, 0.0f}, 0.112f, 0.17f},
                           {{0.0f, -0.03f, 0.0f}, 0.136f, 0.222f},
                           {{0.0f, 0.045f, 0.0f}, 0.13f, 0.204f},
                           {{0.0f, 0.05f, 0.0f}, 0.1f, 0.16f, 0.8f}}, 14, tint, 2.5f);
                    break;
                case 4:
                    // A shoulder plate (on an arm, with the chestplate): a dome with a rim, over the top of the arm.
                    plate({{{0.0f, 0.09f, 0.0f}, 0.0f, 0.0f},
                           {{0.0f, 0.078f, 0.0f}, 0.05f, 0.05f},
                           {{0.0f, 0.05f, 0.0f}, 0.088f, 0.086f},
                           {{0.0f, 0.0f, 0.0f}, 0.1f, 0.096f},
                           {{0.0f, -0.055f, 0.0f}, 0.1f, 0.095f}}, 12, tint);
                    plate({{{0.0f, -0.072f, 0.0f}, 0.076f, 0.074f, 0.8f}, {{0.0f, -0.068f, 0.0f}, 0.104f, 0.099f}, {{0.0f, -0.04f, 0.0f}, 0.106f, 0.101f}}, 12, dark);
                    break;
                case 5:
                    // A plate round the forearm and a cap on the point of the elbow (with the chestplate).
                    plate({{{0.0f, -0.345f, 0.0f}, 0.056f, 0.052f, 0.8f},
                           {{0.0f, -0.355f, 0.0f}, 0.07f, 0.065f},
                           {{0.003f, -0.42f, 0.0f}, 0.068f, 0.062f},
                           {{0.006f, -0.462f, 0.0f}, 0.062f, 0.057f},
                           {{0.006f, -0.472f, 0.0f}, 0.046f, 0.042f, 0.8f}}, 10, dark);
                    plate({{{-0.008f, -0.262f, 0.0f}, 0.0f, 0.0f},
                           {{-0.012f, -0.278f, 0.0f}, 0.05f, 0.052f},
                           {{-0.016f, -0.31f, 0.0f}, 0.058f, 0.06f},
                           {{-0.012f, -0.342f, 0.0f}, 0.05f, 0.052f},
                           {{-0.008f, -0.358f, 0.0f}, 0.0f, 0.0f}}, 8, tint);
                    break;
                case 2:
                    // Leggings, the thigh's plate: down to the knee, round it, and a guard in front of it.
                    {
                        std::vector<Ring> rings = {{{0.003f, 0.03f, 0.0f}, 0.092f, 0.09f, 0.8f},
                                                   {{0.003f, 0.012f, 0.0f}, 0.106f, 0.102f},
                                                   {{0.005f, -0.1f, 0.0f}, 0.108f, 0.1f},
                                                   {{0.006f, -0.23f, 0.0f}, 0.092f, 0.087f},
                                                   {{0.003f, -0.31f, 0.0f}, 0.081f, 0.078f}};
                        addJointEnd(rings, glm::vec3(0.0f, -0.37f, 0.0f), 0.078f, 0.075f, -1.0f, true);
                        plate(rings, 12, tint);
                    }
                    plate({{{0.05f, -0.285f, 0.0f}, 0.0f, 0.0f},
                           {{0.054f, -0.3f, 0.0f}, 0.022f, 0.052f},
                           {{0.062f, -0.355f, 0.0f}, 0.03f, 0.066f},
                           {{0.054f, -0.41f, 0.0f}, 0.022f, 0.05f},
                           {{0.05f, -0.425f, 0.0f}, 0.0f, 0.0f}}, 8, dark);
                    break;
                case 6: {
                    // Leggings, the shin's plate: from the knee down to the boot.
                    std::vector<Ring> rings;
                    addJointEnd(rings, glm::vec3(0.0f, -0.37f, 0.0f), 0.078f, 0.075f, 1.0f, false);
                    rings.push_back({{-0.004f, -0.46f, 0.0f}, 0.08f, 0.073f});
                    rings.push_back({{-0.008f, -0.56f, 0.0f}, 0.067f, 0.064f});
                    rings.push_back({{-0.006f, -0.585f, 0.0f}, 0.068f, 0.066f});
                    rings.push_back({{-0.006f, -0.59f, 0.0f}, 0.05f, 0.05f, 0.7f});
                    plate(rings, 12, tint);
                    break;
                }
                case 9:
                    // Boots on a shin that ends in an ankle: the cuff, down to the ankle's ball.
                    plate({{{-0.008f, -0.565f, 0.0f}, 0.058f, 0.056f, 0.8f}, {{-0.008f, -0.575f, 0.0f}, 0.072f, 0.07f}, {{-0.012f, -0.66f, 0.0f}, 0.072f, 0.067f}, {{-0.012f, -0.69f, 0.0f}, 0.07f, 0.065f}, {{-0.012f, -0.70f, 0.0f}, 0.0f, 0.0f, 0.9f}}, 12, tint, 2.4f);
                    break;
                case 8: {
                    // Boots on a foot: the ball about the ankle, the foot, the sole and the toe (the foot's origin is the ankle: the
                    // caller moves it there).
                    std::vector<Ring> ball;
                    for (int step = 0; step <= 4; step++) {
                        const float angle = glm::radians(25.0f * static_cast<float>(step));
                        ball.push_back({{-Primitives::AnkleBack, -(Primitives::ThighLength + Primitives::ShinToAnkle) + 0.068f * std::cos(angle), 0.0f}, 0.068f * std::sin(angle), 0.068f * std::sin(angle)});
                    }
                    ball.push_back({{-Primitives::AnkleBack, -(Primitives::ThighLength + Primitives::ShinToAnkle) - 0.03f, 0.0f}, 0.0f, 0.0f});
                    plate(ball, 12, tint, 2.4f);
                    plate(footRings(0.012f, 1.0f), 10, tint, 2.7f, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
                    plate({{{0.052f, -0.76f, 0.0f}, 0.0f, 0.0f, 0.7f}, {{0.052f, -0.76f, 0.0f}, 0.156f, 0.07f}, {{0.052f, -0.737f, 0.0f}, 0.158f, 0.072f}, {{0.052f, -0.737f, 0.0f}, 0.0f, 0.0f}}, 12, dark, 2.9f);
                    plate({{{0.2f, -0.733f, 0.0f}, 0.0f, 0.0f}, {{0.195f, -0.733f, 0.0f}, 0.022f, 0.044f}, {{0.156f, -0.724f, 0.0f}, 0.04f, 0.073f}, {{0.125f, -0.718f, 0.0f}, 0.0f, 0.0f}}, 10, dark, 2.7f, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
                    break;
                }
                case 3: {
                    // Boots: over the foot, with a cuff round the shin and a darker toe.
                    plate({{{-0.008f, -0.565f, 0.0f}, 0.058f, 0.056f, 0.8f}, {{-0.008f, -0.575f, 0.0f}, 0.072f, 0.07f}, {{-0.012f, -0.66f, 0.0f}, 0.072f, 0.067f}, {{-0.02f, -0.715f, 0.0f}, 0.075f, 0.068f}}, 12, tint, 2.4f);
                    plate(footRings(0.012f, 1.0f), 10, tint, 2.7f, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
                    plate({{{0.052f, -0.76f, 0.0f}, 0.0f, 0.0f, 0.7f}, {{0.052f, -0.76f, 0.0f}, 0.156f, 0.07f}, {{0.052f, -0.737f, 0.0f}, 0.158f, 0.072f}, {{0.052f, -0.737f, 0.0f}, 0.0f, 0.0f}}, 12, dark, 2.9f);
                    plate({{{0.2f, -0.733f, 0.0f}, 0.0f, 0.0f}, {{0.195f, -0.733f, 0.0f}, 0.022f, 0.044f}, {{0.156f, -0.724f, 0.0f}, 0.04f, 0.073f}, {{0.125f, -0.718f, 0.0f}, 0.0f, 0.0f}}, 10, dark, 2.7f, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
                    break;
                }
            }
            for (size_t i = first; i < vertices.size(); i++) {
                vertices[i].pos += shift;
            }
        }
    }
    void Primitives::weapon(int type, int material, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec3 tint = metalTint(material);
        // Every blade's flat in the model's XY plane (the plane the hand swings it in), so it stands on edge and the edge leads
        // the cut; a cross guard across it along X, out past its edges. Blades are plates bevelled to bright edges, the fittings
        // (pommel, guard, socket) darker.
        const glm::vec3 fittings = tint * 0.8f;
        // A blade from base to tip along y: half its width at s (0 at the base, 1 at the point), its thickness across it by
        // profile(a) (a: 0 in the middle, 1 at an edge, at the as given) times thick(s); edges brighter and dark where low
        // (fuller below dark: a groove).
        const auto blade = [&](float base, float tip, std::vector<float> ss, std::initializer_list<float> as, auto half, auto profile, auto thick, float edge, float fuller) {
            std::vector<float> rs;
            for (float a : as) {
                rs.push_back(0.5f - a * 0.5f);
            }
            for (auto it = as.end(); it != as.begin();) {
                --it;
                if (*it > 0.0f) {
                    rs.push_back(0.5f + *it * 0.5f);
                }
            }
            std::sort(rs.begin(), rs.end());
            addPlate(vertices, indices, ss, rs,
                     [&](float s, float r) {
                         const float a = std::fabs(r * 2.0f - 1.0f);
                         return glm::vec4((r * 2.0f - 1.0f) * half(s), glm::mix(base, tip, s), 0.0f, thick(s) * profile(s, a));
                     },
                     MetalUV, 0.1f,
                     [&](float s, float r) {
                         const float a = std::fabs(r * 2.0f - 1.0f);
                         return tint * (a > edge ? 1.14f : a < 0.15f && profile(s, a) < fuller ? 0.82f : 1.0f);
                     });
        };
        TubeStyle metal;
        metal.uv = MetalUV;
        metal.tint = fittings;
        TubeStyle wood;
        switch (type) {
            case 1: {
                // A dagger: a ball pommel, a short wrapped grip, a small guard curving toward the blade, and a leaf-shaped
                // blade with a ridge down its middle to the point.
                metal.sides = 10;
                std::vector<TubeRing> ball;
                for (int i = 1; i < 6; i++) {
                    const float angle = 3.14159265f * static_cast<float>(i) / 6.0f;
                    ball.push_back({{0.0f, -0.117f - 0.018f * std::cos(angle), 0.0f}, glm::vec2(0.018f * std::sin(angle))});
                }
                addClosedTube(vertices, indices, std::move(ball), metal, 0.0f, 0.0f);
                addWrap(vertices, indices, {0.0f, -0.108f, 0.0f}, 0.097f, {0.0148f, 0.0135f}, 5, glm::vec3(1.0f), 0.08f);
                metal.flat = true;
                metal.up = glm::vec3(0.0f, 1.0f, 0.0f);
                metal.square = 2.4f;
                metal.turn = 3.14159265f / 8.0f;
                std::vector<TubeRing> guard;
                for (int i = 0; i <= 6; i++) {
                    const float x = -0.044f + 0.088f * static_cast<float>(i) / 6.0f;
                    const float out = std::fabs(x) / 0.044f;
                    guard.push_back({{x, -0.006f + 0.008f * out * out, 0.0f}, glm::vec2(0.0072f, 0.0095f) * (1.0f + 0.3f * std::exp(-out * out * 12.0f))});
                }
                addClosedTube(vertices, indices, std::move(guard), metal, 0.6f, 0.6f);
                blade(0.002f, 0.19f, {0.0f, 0.1f, 0.22f, 0.36f, 0.5f, 0.64f, 0.77f, 0.88f, 0.95f, 1.0f}, {1.0f, 0.62f, 0.0f},
                      [](float s) { return 0.0235f * (1.0f + 0.12f * std::sin(3.14159265f * std::min(s / 0.4f, 1.0f))) * (s < 0.25f ? 1.0f : std::pow(1.0f - (s - 0.25f) / 0.75f, 0.8f)); },
                      [](float, float a) { return a <= 0.62f ? glm::mix(1.0f, 0.5f, a / 0.62f) : glm::mix(0.5f, 0.07f, (a - 0.62f) / 0.38f); },
                      [](float s) { return 0.0068f * (1.0f - 0.4f * s); }, 0.62f, 0.0f);
                break;
            }
            case 2: {
                // A spear: a long round shaft through the hand with a wrap where it is held and a metal cap at its foot, a
                // socket narrowing up to a leaf-shaped head with a raised rib down its middle.
                metal.sides = 10;
                addClosedTube(vertices, indices, {{{0.0f, -0.2f, 0.0f}, glm::vec2(0.0158f)}, {{0.0f, -0.214f, 0.0f}, glm::vec2(0.0168f)}, {{0.0f, -0.219f, 0.0f}, glm::vec2(0.0145f)}},
                              metal, 0.0f, 0.5f);
                wood.sides = 8;
                addClosedTube(vertices, indices, {{{0.0f, -0.204f, 0.0f}, glm::vec2(0.0146f)}, {{0.0f, 0.06f, 0.0f}, glm::vec2(0.0142f)}, {{0.0f, 0.336f, 0.0f}, glm::vec2(0.0134f)}},
                              wood, 0.0f, 0.0f);
                addWrap(vertices, indices, {0.0f, -0.095f, 0.0f}, 0.07f, glm::vec2(0.0168f), 4);
                metal.flat = true;
                metal.sides = 8;
                metal.turn = 3.14159265f / 8.0f;
                addClosedTube(vertices, indices, {{{0.0f, 0.322f, 0.0f}, glm::vec2(0.0165f)}, {{0.0f, 0.33f, 0.0f}, glm::vec2(0.0178f)}, {{0.0f, 0.336f, 0.0f}, glm::vec2(0.0158f)},
                                                  {{0.0f, 0.372f, 0.0f}, glm::vec2(0.0105f)}, {{0.0f, 0.378f, 0.0f}, glm::vec2(0.009f)}},
                              metal, 0.0f, 0.0f);
                blade(0.362f, 0.5075f, {0.0f, 0.1f, 0.25f, 0.4f, 0.55f, 0.7f, 0.85f, 0.94f, 1.0f}, {1.0f, 0.5f, 0.15f, 0.0f},
                      [](float s) { return fromTable({0.0f, 0.1f, 0.25f, 0.4f, 0.55f, 0.7f, 0.85f, 1.0f}, {0.0095f, 0.022f, 0.029f, 0.0285f, 0.024f, 0.017f, 0.009f, 0.0f}, s); },
                      [](float, float a) { return a <= 0.15f ? 1.0f : a <= 0.5f ? glm::mix(0.72f, 0.42f, (a - 0.15f) / 0.35f) : glm::mix(0.42f, 0.07f, (a - 0.5f) / 0.5f); },
                      [](float s) { return 0.0085f * (1.0f - 0.5f * s); }, 0.5f, 0.0f);
                break;
            }
            case 3: {
                // A warhammer: a stout round handle with a wrapped grip and a metal butt, metal straps down from the head, and
                // a heavy octagonal head across its top: the striking face flared toward +X, a spike curving down behind it
                // and a short one on top.
                metal.sides = 8;
                metal.flat = true;
                metal.turn = 3.14159265f / 8.0f;
                addClosedTube(vertices, indices, {{{0.0f, -0.165f, 0.0f}, glm::vec2(0.019f)}, {{0.0f, -0.172f, 0.0f}, glm::vec2(0.0225f)}, {{0.0f, -0.186f, 0.0f}, glm::vec2(0.0215f)}},
                              metal, 0.0f, 0.45f);
                wood.sides = 10;
                addClosedTube(vertices, indices, {{{0.0f, -0.17f, 0.0f}, glm::vec2(0.018f)}, {{0.0f, 0.04f, 0.0f}, glm::vec2(0.0172f)}, {{0.0f, 0.255f, 0.0f}, glm::vec2(0.016f)}},
                              wood, 0.0f, 0.0f);
                addWrap(vertices, indices, {0.0f, -0.163f, 0.0f}, 0.105f, glm::vec2(0.0208f), 6);
                addClosedTube(vertices, indices, {{{0.0f, 0.196f, 0.0f}, glm::vec2(0.0205f)}, {{0.0f, 0.21f, 0.0f}, glm::vec2(0.0225f)}}, metal, 0.0f, 0.0f);
                TubeStyle strap = metal;
                strap.sides = 4;
                strap.turn = 3.14159265f / 4.0f;
                strap.square = 2.0f;
                for (float side : {-1.0f, 1.0f}) {
                    addClosedTube(vertices, indices, {{{0.0f, 0.13f, side * 0.0162f}, {0.0105f, 0.004f}}, {{0.0f, 0.205f, side * 0.0162f}, {0.0105f, 0.004f}}}, strap, 0.0f, 0.0f);
                }
                const float y = 0.25f;
                metal.tint = tint;
                metal.up = glm::vec3(0.0f, 1.0f, 0.0f);
                addClosedTube(vertices, indices, {{{-0.044f, y, 0.0f}, glm::vec2(0.041f), 0.85f}, {{-0.038f, y, 0.0f}, glm::vec2(0.048f)}, {{0.068f, y, 0.0f}, glm::vec2(0.048f)},
                                                  {{0.078f, y, 0.0f}, glm::vec2(0.042f), 0.85f}, {{0.09f, y, 0.0f}, glm::vec2(0.046f)}, {{0.116f, y, 0.0f}, glm::vec2(0.061f)},
                                                  {{0.123f, y, 0.0f}, glm::vec2(0.061f)}, {{0.128f, y, 0.0f}, glm::vec2(0.054f), 1.1f}},
                              metal, 0.0f, 0.0f);
                TubeStyle spike = metal;
                spike.sides = 4;
                spike.turn = 0.0f;
                spike.tint = tint * 0.9f;
                std::vector<TubeRing> back;
                for (int i = 0; i <= 5; i++) {
                    const float f = static_cast<float>(i) / 5.0f;
                    back.push_back({curve({-0.03f, y, 0.0f}, {-0.09f, y + 0.004f, 0.0f}, {-0.138f, y - 0.03f, 0.0f}, f), glm::vec2(0.026f, 0.021f) * (1.0f - f)});
                }
                capTube(back, false, 0.0f);
                addTube(vertices, indices, std::move(back), spike);
                spike.up = glm::vec3(1.0f, 0.0f, 0.0f);
                spike.turn = 3.14159265f / 4.0f;
                addClosedTube(vertices, indices, {{{0.0f, y + 0.035f, 0.0f}, glm::vec2(0.019f)}, {{0.0f, y + 0.083f, 0.0f}, glm::vec2(0.0f)}}, spike, 0.0f, 0.0f);
                break;
            }
            default: {
                // A sword: a wheel pommel, a wrapped grip swelling in the middle, a cross guard whose arms curve toward the
                // blade, and the blade: a fuller down its middle, flat bevels out to the edges, narrowing to the point.
                metal.sides = 12;
                metal.up = glm::vec3(1.0f, 0.0f, 0.0f);
                const glm::vec3 pommel(0.0f, -0.156f, 0.0f);
                addClosedTube(vertices, indices, {{pommel + glm::vec3(0.0f, 0.0f, -0.0095f), glm::vec2(0.0155f)}, {pommel + glm::vec3(0.0f, 0.0f, -0.0078f), glm::vec2(0.0215f)},
                                                  {pommel + glm::vec3(0.0f, 0.0f, -0.004f), glm::vec2(0.024f)}, {pommel + glm::vec3(0.0f, 0.0f, 0.004f), glm::vec2(0.024f)},
                                                  {pommel + glm::vec3(0.0f, 0.0f, 0.0078f), glm::vec2(0.0215f)}, {pommel + glm::vec3(0.0f, 0.0f, 0.0095f), glm::vec2(0.0155f)}},
                              metal, 0.0f, 0.0f);
                addWrap(vertices, indices, {0.0f, -0.141f, 0.0f}, 0.126f, {0.0166f, 0.0146f}, 6, glm::vec3(1.0f), 0.08f);
                metal.flat = true;
                metal.sides = 8;
                metal.up = glm::vec3(0.0f, 1.0f, 0.0f);
                metal.square = 2.4f;
                metal.turn = 3.14159265f / 8.0f;
                std::vector<TubeRing> guard;
                for (int i = 0; i <= 8; i++) {
                    const float x = -0.078f + 0.156f * static_cast<float>(i) / 8.0f;
                    const float out = std::fabs(x) / 0.078f;
                    guard.push_back({{x, -0.006f + 0.013f * std::pow(out, 2.2f), 0.0f}, glm::vec2(0.0092f, 0.0115f) * (1.0f + 0.4f * std::exp(-out * out * 14.0f))});
                }
                addClosedTube(vertices, indices, std::move(guard), metal, 0.7f, 0.7f);
                blade(0.004f, 0.422f, {0.0f, 0.03f, 0.12f, 0.25f, 0.4f, 0.55f, 0.66f, 0.76f, 0.84f, 0.9f, 0.95f, 1.0f}, {1.0f, 0.72f, 0.34f, 0.14f, 0.0f},
                      [](float s) {
                          if (s <= 0.8f) return glm::mix(0.0295f, 0.0225f, s / 0.8f);
                          const float t = (s - 0.8f) / 0.2f;
                          return 0.0225f * std::pow(1.0f - t, 0.85f) * (1.0f + 0.6f * t);
                      },
                      [](float s, float a) {
                          const float floor = s < 0.02f ? 1.0f : glm::mix(0.55f, 1.0f, glm::smoothstep(0.55f, 0.72f, s));
                          return a <= 0.14f ? floor : a <= 0.34f ? 1.0f : a <= 0.72f ? glm::mix(1.0f, 0.55f, (a - 0.34f) / 0.38f) : glm::mix(0.55f, 0.06f, (a - 0.72f) / 0.28f);
                      },
                      [](float s) { return 0.0078f * (1.0f - 0.45f * s); }, 0.72f, 0.9f);
                break;
            }
        }
    }
    namespace {
        // A box from a to b (its length along the line, thickness across it), for the bent and slanted parts.
        void addRod(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& a, const glm::vec3& b, glm::vec2 thickness, glm::vec2 uv,
                    const glm::vec3& tint = glm::vec3(1.0f)) {
            const float length = glm::length(b - a);
            if (length < 1e-6f) {
                return;
            }
            const glm::vec3 y = (b - a) / length;
            glm::vec3 z = std::fabs(y.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 x = glm::normalize(glm::cross(y, z));
            z = glm::cross(x, y);
            const glm::mat3 turn(x, y, z);
            const size_t first = vertices.size();
            addBox(vertices, indices, glm::vec3(0.0f), {thickness.x, length, thickness.y}, uv, nullptr, 0.1f, tint);
            for (size_t i = first; i < vertices.size(); i++) {
                vertices[i].pos = (a + b) * 0.5f + turn * vertices[i].pos;
                vertices[i].normal = turn * vertices[i].normal;
            }
        }
        // An arrow from its tip back to its nock: a stone head, a wooden shaft, white feathers in a cross at the back.
        // An arrow tier's tip (Combat::arrowItem): stone, then the metals' tints, then the gems'.
        glm::vec3 arrowTipTint(int tier) {
            switch (tier) {
                case 1: return metalTint(3);
                case 2: return metalTint(1);
                case 3: return metalTint(4);
                case 4: return metalTint(6);
                case 5: return metalTint(7);
                case 6: return metalTint(8);
                case 7: return glm::vec3(0.92f, 0.97f, 1.1f);
                case 8: return glm::vec3(0.2f, 0.16f, 0.26f);
                case 9: return glm::vec3(1.15f, 0.62f, 0.18f);
                default: return glm::vec3(0.55f, 0.55f, 0.58f);
            }
        }
        void addArrow(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& tip, const glm::vec3& nock, float thickness, int tier = 0) {
            const glm::vec3 along = glm::normalize(tip - nock);
            const float length = glm::length(tip - nock);
            const glm::vec3 stone = arrowTipTint(tier);
            const glm::vec3 side = std::fabs(along.z) < 0.9f ? glm::normalize(glm::cross(along, glm::vec3(0.0f, 0.0f, 1.0f))) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 other = glm::cross(along, side);
            // A round shaft, a dark nock at the back, a flat head bevelled to its edges and point, three feathers.
            TubeStyle wood;
            wood.sides = 6;
            wood.tint = glm::vec3(0.95f, 0.8f, 0.6f);
            wood.up = side;
            addClosedTube(vertices, indices, {{nock + along * (length * 0.01f), glm::vec2(thickness * 0.5f)}, {tip - along * (length * 0.07f), glm::vec2(thickness * 0.5f)}}, wood, 0.0f, 0.0f);
            wood.tint = glm::vec3(0.5f, 0.38f, 0.28f);
            addClosedTube(vertices, indices, {{nock, glm::vec2(thickness * 0.62f)}, {nock + along * (length * 0.025f), glm::vec2(thickness * 0.62f)}}, wood, 0.0f, 0.0f);
            TubeStyle head;
            head.uv = MetalUV;
            head.tint = stone;
            head.sides = 4;
            head.flat = true;
            head.up = side;
            addClosedTube(vertices, indices, {{tip - along * (length * 0.105f), glm::vec2(thickness * 0.7f, thickness * 0.55f)}, {tip - along * (length * 0.07f), glm::vec2(thickness * 1.35f, thickness * 0.5f)},
                                              {tip, glm::vec2(0.0f)}},
                          head, 0.0f, 0.0f);
            // Each feather a thin vane seen from both sides, rising from the shaft toward the back.
            for (int i = 0; i < 3; i++) {
                const float angle = 2.0943951f * static_cast<float>(i) + 0.5235988f;
                const glm::vec3 out = side * std::cos(angle) + other * std::sin(angle);
                const glm::vec3 across = glm::cross(along, out) * (thickness * 0.08f);
                const glm::vec3 root = out * (thickness * 0.4f);
                const glm::vec3 front = nock + along * (length * 0.21f) + root, back = nock + along * (length * 0.035f) + root;
                const glm::vec3 high = out * (thickness * 2.6f);
                const glm::vec3 vane[4] = {front, back, back + high, nock + along * (length * 0.1f) + root + high};
                const glm::vec2 uv[4] = {SleeveUV + glm::vec2(-0.08f, -0.08f), SleeveUV + glm::vec2(0.08f, -0.08f), SleeveUV + glm::vec2(0.08f, 0.08f), SleeveUV + glm::vec2(-0.08f, 0.08f)};
                for (float sign : {1.0f, -1.0f}) {
                    const glm::vec3 face[4] = {vane[0] + across * sign, vane[1] + across * sign, vane[2] + across * sign, vane[3] + across * sign};
                    const glm::vec3 facing = across * sign;
                    addFace(vertices, indices, face, uv, glm::vec3(1.25f), &facing);
                }
            }
        }
    }
    void Primitives::bow(float draw, int wood, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        draw = std::clamp(draw, 0.0f, 1.0f);
        // The limbs' colour by the wood.
        const glm::vec3 limb = woodTint(wood);
        // A leather-wrapped grip, and above and below it a round limb thinning and bending back toward the archer, the more
        // the further drawn, its tip turned a little forward again, with a dark horn nock where the string is tied.
        addWrap(vertices, indices, {0.0f, -0.04f, 0.0f}, 0.08f, {0.0172f, 0.0158f}, 4, glm::vec3(0.75f, 0.5f, 0.32f), 0.06f);
        const float half = 0.26f * (1.0f - 0.07f * draw);
        const float bend = 0.035f + 0.055f * draw;
        constexpr int Segments = 10;
        glm::vec3 tips[2];
        TubeStyle limbStyle;
        limbStyle.tint = limb;
        for (int side = -1; side <= 1; side += 2) {
            std::vector<TubeRing> rings;
            for (int i = 0; i <= Segments; i++) {
                const float f = static_cast<float>(i) / Segments;
                const float recurve = 0.012f * glm::smoothstep(0.8f, 1.0f, f);
                const glm::vec3 point(-bend * f * f + recurve, side * (0.025f + (half - 0.025f) * f), 0.0f);
                rings.push_back({point, glm::vec2(0.0135f - 0.0062f * f, 0.0112f - 0.0035f * f), 1.0f - 0.1f * f});
            }
            tips[side < 0 ? 0 : 1] = rings.back().at;
            const glm::vec3 way = glm::normalize(rings.back().at - rings[rings.size() - 2].at);
            addClosedTube(vertices, indices, std::move(rings), limbStyle, 0.0f, 0.5f);
            TubeStyle horn = limbStyle;
            horn.tint = limb * 0.53f;
            addClosedTube(vertices, indices, {{tips[side < 0 ? 0 : 1] - way * 0.016f, glm::vec2(0.0082f)}, {tips[side < 0 ? 0 : 1] + way * 0.003f, glm::vec2(0.0088f)}}, horn, 0.0f, 0.8f);
        }
        // The string, straight between the tips, or pulled back to the nock.
        const glm::vec3 nock(-bend - 0.2f * draw, 0.0f, 0.0f);
        TubeStyle cord;
        cord.uv = SleeveUV;
        cord.tint = glm::vec3(1.1f, 1.05f, 0.95f);
        cord.sides = 4;
        cord.up = glm::vec3(0.0f, 0.0f, 1.0f);
        addClosedTube(vertices, indices, {{tips[0], glm::vec2(0.0026f)}, {nock, glm::vec2(0.0026f)}}, cord, 0.0f, 0.0f);
        addClosedTube(vertices, indices, {{nock, glm::vec2(0.0026f)}, {tips[1], glm::vec2(0.0026f)}}, cord, 0.0f, 0.0f);
        if (draw > 0.0f) {
            // The arrow on the string, resting on the grip's side.
            addArrow(vertices, indices, nock + glm::vec3(0.37f, 0.0f, 0.018f), nock + glm::vec3(0.0f, 0.0f, 0.018f), 0.009f);
        }
        // Drawn bigger than built above (half again, about its grip at the origin): a longbow, not a stick, in the hand.
        for (Vertex& vertex : vertices) {
            vertex.pos *= 1.5f;
        }
    }
    void Primitives::arrow(bool icon, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int tier) {
        vertices.clear();
        indices.clear();
        if (icon) {
            addArrow(vertices, indices, glm::vec3(0.16f, 0.16f, 0.0f), glm::vec3(-0.16f, -0.16f, 0.0f), 0.022f, tier);
        } else {
            addArrow(vertices, indices, glm::vec3(0.0f), glm::vec3(-0.75f, 0.0f, 0.0f), 0.014f);
        }
    }
    void Primitives::shield(int kind, bool icon, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const bool iron = kind == 1;
        const glm::vec3 metal(0.74f, 0.76f, 0.8f);
        const glm::vec3 dark = metal * 0.62f;
        // A heater shape, full width over its upper part and its sides curving in to the point at the bottom, its face bulging
        // forward in the middle: wooden planks (alternating shades, grooves between them) or one iron plate, a rounded metal
        // rim round it, a domed boss in the middle, rivets or an iron shield's cross, and the grip behind. Built with the face
        // toward +z, across along x, then turned to face +X.
        const float top = 0.31f, bottom = -0.31f, wide = 0.25f, thick = 0.0125f;
        const auto halfWidth = [=](float y) {
            if (y >= -0.04f) return wide;
            const float t = std::min((-0.04f - y) / (-0.04f - bottom), 1.0f);
            return wide * std::pow(std::max(1.0f - std::pow(t, 1.9f), 0.0f), 0.62f);
        };
        const auto bulge = [=](float x) { return 0.035f + 0.02f * (1.0f - (x / wide) * (x / wide)); };
        const std::vector<float> rows = {0.0f, 0.18f, 0.37f, 0.56f, 0.65f, 0.73f, 0.8f, 0.86f, 0.91f, 0.95f, 0.98f, 1.0f};
        const size_t first = vertices.size();
        if (iron) {
            addPlate(vertices, indices, rows, {0.0f, 0.12f, 0.25f, 0.38f, 0.5f, 0.62f, 0.75f, 0.88f, 1.0f},
                     [&](float s, float r) {
                         const float y = glm::mix(top, bottom, s), x = (r * 2.0f - 1.0f) * halfWidth(y);
                         return glm::vec4(x, y, bulge(x), thick);
                     },
                     MetalUV, 0.1f, [&](float, float) { return metal; });
        } else {
            constexpr int Planks = 5;
            for (int plank = 0; plank < Planks; plank++) {
                const float x0 = -wide + 2.0f * wide * static_cast<float>(plank) / Planks, x1 = x0 + 2.0f * wide / Planks;
                const glm::vec3 shade = glm::vec3(plank % 2 == 0 ? 0.92f : 0.8f) * glm::vec3(1.0f, 0.86f, 0.7f);
                addPlate(vertices, indices, rows, {0.0f, 0.14f, 0.5f, 0.86f, 1.0f},
                         [&](float s, float r) {
                             const float y = glm::mix(top, bottom, s), limit = halfWidth(y);
                             const float free = glm::mix(x0, x1, r), x = std::clamp(free, -limit, limit);
                             // Thinner at its sides (the groove to the next plank), but not where the outline cuts it.
                             return glm::vec4(x, y, bulge(x), thick * ((r < 0.01f || r > 0.99f) && x == free ? 0.72f : 1.0f));
                         },
                         WoodUV, 0.1f, [&](float, float) { return shade; });
            }
        }
        // The rim: round the outline, along the face's bulge.
        std::vector<TubeRing> rim;
        const auto onRim = [&](float x, float y) { rim.push_back({{x, y, bulge(x)}, {0.017f, 0.0115f}}); };
        for (float x : {-0.2f, -0.12f, -0.04f, 0.04f, 0.12f, 0.2f}) onRim(x, top);
        for (size_t i = 0; i + 1 < rows.size(); i++) onRim(halfWidth(glm::mix(top, bottom, rows[i])), glm::mix(top, bottom, rows[i]));
        onRim(0.0f, bottom);
        for (size_t i = rows.size() - 1; i-- > 0;) onRim(-halfWidth(glm::mix(top, bottom, rows[i])), glm::mix(top, bottom, rows[i]));
        TubeStyle band;
        band.uv = MetalUV;
        band.tint = dark;
        band.up = glm::vec3(0.0f, 0.0f, 1.0f);
        band.loop = true;
        addTube(vertices, indices, std::move(rim), band);
        // The boss, and an iron shield's cross or a wooden one's rivets.
        const float front = bulge(0.0f) + thick;
        TubeStyle dome;
        dome.uv = MetalUV;
        dome.tint = iron ? dark : metal;
        dome.sides = 14;
        dome.up = glm::vec3(1.0f, 0.0f, 0.0f);
        addClosedTube(vertices, indices, {{{0.0f, 0.04f, front - 0.008f}, glm::vec2(0.058f)}, {{0.0f, 0.04f, front + 0.001f}, glm::vec2(0.06f)}, {{0.0f, 0.04f, front + 0.006f}, glm::vec2(0.055f)},
                                          {{0.0f, 0.04f, front + 0.016f}, glm::vec2(0.042f)}, {{0.0f, 0.04f, front + 0.024f}, glm::vec2(0.024f)}, {{0.0f, 0.04f, front + 0.027f}, glm::vec2(0.0f)}},
                      dome, 0.0f, 0.0f);
        dome.sides = 6;
        const auto rivet = [&](float x, float y) {
            const float z = bulge(x) + thick;
            addClosedTube(vertices, indices, {{{x, y, z - 0.003f}, glm::vec2(0.0075f)}, {{x, y, z + 0.002f}, glm::vec2(0.0065f)}, {{x, y, z + 0.0045f}, glm::vec2(0.0f)}}, dome, 0.0f, 0.0f);
        };
        if (iron) {
            TubeStyle strip;
            strip.uv = MetalUV;
            strip.tint = dark * 1.2f;
            strip.square = 4.0f;
            strip.sides = 8;
            strip.up = glm::vec3(0.0f, 0.0f, 1.0f);
            std::vector<TubeRing> across;
            for (int i = 0; i <= 8; i++) {
                const float x = -0.232f + 0.464f * static_cast<float>(i) / 8.0f;
                across.push_back({{x, 0.12f, bulge(x) + thick}, {0.005f, 0.018f}});
            }
            addClosedTube(vertices, indices, std::move(across), strip, 0.0f, 0.0f);
            addClosedTube(vertices, indices, {{{0.0f, 0.292f, front}, {0.005f, 0.018f}}, {{0.0f, -0.255f, front}, {0.005f, 0.018f}}}, strip, 0.0f, 0.0f);
            for (const glm::vec2& at : {glm::vec2(-0.215f, 0.12f), glm::vec2(0.215f, 0.12f), glm::vec2(0.0f, 0.275f), glm::vec2(0.0f, -0.235f)}) rivet(at.x, at.y);
        } else {
            for (const glm::vec2& at : {glm::vec2(-0.2f, 0.27f), glm::vec2(0.2f, 0.27f), glm::vec2(-0.215f, 0.05f), glm::vec2(0.215f, 0.05f), glm::vec2(-0.13f, -0.17f), glm::vec2(0.13f, -0.17f)}) {
                rivet(at.x, at.y);
            }
        }
        // Face toward +X: x across goes to -z, the face's z to x (a turn about y).
        placeVertices(vertices, first, glm::mat3(glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f)), glm::vec3(0.0f));
        // The grip behind, on two brackets to the back of the face.
        TubeStyle grip;
        grip.uv = SleeveUV;
        grip.tint = glm::vec3(0.55f, 0.36f, 0.22f);
        grip.up = glm::vec3(0.0f, 1.0f, 0.0f);
        addClosedTube(vertices, indices, {{{0.0f, 0.0f, -0.062f}, glm::vec2(0.0145f)}, {{0.0f, 0.0f, 0.062f}, glm::vec2(0.0145f)}}, grip, 0.4f, 0.4f);
        TubeStyle bracket;
        bracket.uv = MetalUV;
        bracket.tint = dark;
        bracket.sides = 6;
        bracket.up = glm::vec3(0.0f, 1.0f, 0.0f);
        for (float z : {-0.054f, 0.054f}) {
            addClosedTube(vertices, indices, {{{0.0f, 0.0f, z}, glm::vec2(0.0085f)}, {{bulge(z) - thick + 0.003f, 0.0f, z}, glm::vec2(0.0085f)}}, bracket, 0.0f, 0.0f);
        }
        if (icon) {
            // Facing the viewer (+Z), the size of the other pictures.
            for (Vertex& vertex : vertices) {
                vertex.pos = glm::vec3(-vertex.pos.z, vertex.pos.y, vertex.pos.x) * 0.62f;
                vertex.normal = glm::vec3(-vertex.normal.z, vertex.normal.y, vertex.normal.x);
            }
        }
    }
    void Primitives::armourOnPart(int part, int first, int second, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // Head: the helmet; torso: the chestplate and the leggings' seat; arm: its shoulder plate, forearm: its plates; thigh: the leggings (first); shin:
        // the leggings (first) and the boots (second). A far mesh's whole limb has what its two parts have.
        const glm::vec3 none(0.0f), onForearm(0.0f, UpperArmLength, 0.0f), onShin(0.0f, ThighLength, 0.0f);
        if (part == PlayerHead && first >= 0) {
            addArmourPiece(vertices, indices, 0, first, none, 0.0f);
        } else if (part == PlayerTorso) {
            // (On the torso the leggings have their seat: second.)
            if (first >= 0) {
                addArmourPiece(vertices, indices, 1, first, none, 0.0f);
            }
            if (second >= 0) {
                addArmourPiece(vertices, indices, 7, second, none, 0.0f);
            }
        } else if ((part == PlayerArm || part == ArmourWholeArm) && first >= 0) {
            addArmourPiece(vertices, indices, 4, first, none, 0.0f);
            if (part == ArmourWholeArm) {
                addArmourPiece(vertices, indices, 5, first, none, 0.0f);
            }
        } else if (part == PlayerForearm && first >= 0) {
            addArmourPiece(vertices, indices, 5, first, onForearm, 0.0f);
        } else if (part == ArmourOnAnkleShin || part == ArmourOnFoot) {
            if (part == ArmourOnAnkleShin) {
                if (first >= 0) {
                    addArmourPiece(vertices, indices, 6, first, onShin, 0.0f);
                }
                if (second >= 0) {
                    addArmourPiece(vertices, indices, 9, second, onShin, 0.0f);
                }
            } else if (second >= 0) {
                addArmourPiece(vertices, indices, 8, second, glm::vec3(AnkleBack, ThighLength + ShinToAnkle, 0.0f), 0.0f);
            }
        } else if (part == PlayerLeg || part == PlayerShin || part == ArmourWholeLeg) {
            const glm::vec3 shift = part == PlayerShin ? onShin : none;
            if (first >= 0 && part != PlayerShin) {
                addArmourPiece(vertices, indices, 2, first, none, 0.0f);
            }
            if (first >= 0 && part != PlayerLeg) {
                addArmourPiece(vertices, indices, 6, first, shift, 0.0f);
            }
            if (second >= 0 && part != PlayerLeg) {
                addArmourPiece(vertices, indices, 3, second, shift, 0.0f);
            }
        }
        if (vertices.empty()) {
            // Nothing worn: one triangle with no area (a model needs some vertices).
            vertices.assign(3, Vertex{glm::vec3(0.0f), glm::vec3(1.0f), glm::vec2(0.375f, 0.125f), glm::vec3(0.0f, 1.0f, 0.0f)});
            indices = {0, 1, 2};
        }
    }
    void Primitives::armourIcon(int metal, int piece, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // The piece as worn, moved to the middle; legs and boots as a pair.
        switch (piece) {
            case 0:
                addArmourPiece(vertices, indices, 0, metal, glm::vec3(0.0f, -0.22f, 0.0f), 0.0f);
                break;
            case 1:
                addArmourPiece(vertices, indices, 1, metal, glm::vec3(0.0f, -0.36f, 0.0f), 0.0f);
                addArmourPiece(vertices, indices, 4, metal, glm::vec3(0.0f, 0.29f, 0.26f), 1.0f);
                addArmourPiece(vertices, indices, 4, metal, glm::vec3(0.0f, 0.29f, -0.26f), -1.0f);
                break;
            case 2:
                addArmourPiece(vertices, indices, 2, metal, glm::vec3(0.0f, 0.25f, 0.11f), 0.0f);
                addArmourPiece(vertices, indices, 6, metal, glm::vec3(0.0f, 0.25f, 0.11f), 0.0f);
                addArmourPiece(vertices, indices, 2, metal, glm::vec3(0.0f, 0.25f, -0.11f), 0.0f);
                addArmourPiece(vertices, indices, 6, metal, glm::vec3(0.0f, 0.25f, -0.11f), 0.0f);
                break;
            default:
                addArmourPiece(vertices, indices, 3, metal, glm::vec3(0.0f, 0.66f, 0.13f), 0.0f);
                addArmourPiece(vertices, indices, 3, metal, glm::vec3(0.0f, 0.66f, -0.13f), 0.0f);
                break;
        }
    }
    void Primitives::coinIcon(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const glm::vec3 gold(1.0f, 0.8f, 0.26f);
        const glm::vec3 rim(0.82f, 0.58f, 0.14f);
        // Three coins piled a little askew; each a round-ish disc of two crossed slabs on a darker rim, a stamp on top.
        const glm::vec3 at[3] = {glm::vec3(-0.03f, -0.1f, 0.02f), glm::vec3(0.03f, -0.045f, -0.02f), glm::vec3(-0.01f, 0.01f, 0.01f)};
        for (const glm::vec3& centre : at) {
            addBox(vertices, indices, centre, glm::vec3(0.26f, 0.05f, 0.26f), white, nullptr, 0.1f, rim);
            addBox(vertices, indices, centre, glm::vec3(0.34f, 0.045f, 0.18f), white, nullptr, 0.1f, gold);
            addBox(vertices, indices, centre, glm::vec3(0.18f, 0.045f, 0.34f), white, nullptr, 0.1f, gold);
        }
        addBox(vertices, indices, at[2] + glm::vec3(0.0f, 0.027f, 0.0f), glm::vec3(0.1f, 0.01f, 0.1f), white, nullptr, 0.1f, rim);
    }
    void Primitives::jewellery(int metal, int type, int gem, bool worn, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.05f;
        // Silver or gold (Primitives::weapon's tints), and the stone a little brighter than the loose gem.
        const glm::vec3 tint = metalTint(metal == 1 ? 2 : 5);
        const glm::vec3 dark = tint * 0.8f;
        const glm::vec3 stone = glm::min(gemTint(gem) * 1.15f, glm::vec3(1.0f));
        auto box = [&](glm::vec3 center, glm::vec3 size, const glm::vec3& colour) { addBox(vertices, indices, center, size, white, nullptr, spread, colour); };
        auto rod = [&](glm::vec3 a, glm::vec3 b, float thick, const glm::vec3& colour) { addRod(vertices, indices, a, b, glm::vec2(thick, thick), white, colour); };
        if (worn && type == 0) {
            // A band round the second finger (Primitives::playerPart's fingers, on the forearm: its origin at the elbow), the
            // stone on its back.
            const glm::vec3 finger(-0.0098f, -0.322f, 0.0f);
            box(finger, {0.034f, 0.012f, 0.04f}, tint);
            if (gem >= 0) {
                box(finger + glm::vec3(0.0f, 0.0f, 0.0f), {0.02f, 0.02f, 0.048f}, stone);
                box(finger + glm::vec3(0.0f, 0.006f, 0.02f), {0.008f, 0.006f, 0.012f}, glm::vec3(1.0f));
                box(finger + glm::vec3(0.0f, 0.006f, -0.02f), {0.008f, 0.006f, 0.012f}, glm::vec3(1.0f));
            }
        } else if (worn) {
            // A chain round the back of the neck (the torso's neck at 0.63), down over the chest to a pendant in front of
            // the shirt and a chestplate (its front 0.16 from the middle).
            const float y = 0.635f;
            const glm::vec3 pendant(0.178f, 0.43f, 0.0f);
            for (int side = -1; side <= 1; side += 2) {
                const float z = static_cast<float>(side);
                rod({0.05f, y, 0.075f * z}, {-0.08f, y, 0.055f * z}, 0.014f, tint);
                rod({0.05f, y, 0.075f * z}, {0.135f, 0.56f, 0.08f * z}, 0.014f, tint);
                rod({0.135f, 0.56f, 0.08f * z}, pendant + glm::vec3(0.0f, 0.02f, 0.0f), 0.014f, tint);
            }
            rod({-0.08f, y, 0.055f}, {-0.08f, y, -0.055f}, 0.014f, tint);
            if (gem >= 0) {
                box(pendant, {0.03f, 0.05f, 0.05f}, stone);
                box(pendant + glm::vec3(0.0f, 0.03f, 0.0f), {0.032f, 0.015f, 0.03f}, dark);
                box(pendant + glm::vec3(0.016f, 0.012f, 0.012f), {0.006f, 0.014f, 0.014f}, glm::vec3(1.0f));
            } else {
                box(pendant, {0.02f, 0.035f, 0.035f}, dark);
            }
        } else if (type == 0) {
            // The picture of a ring: a band seen face on (in the XY plane), the stone on top of it.
            const float half = 0.11f, thick = 0.045f;
            box({0.0f, -half, 0.0f}, {2.0f * half + thick, thick, 0.06f}, tint);
            box({0.0f, half, 0.0f}, {2.0f * half + thick, thick, 0.06f}, tint);
            box({-half, 0.0f, 0.0f}, {thick, 2.0f * half, 0.06f}, dark);
            box({half, 0.0f, 0.0f}, {thick, 2.0f * half, 0.06f}, dark);
            if (gem >= 0) {
                box({0.0f, half + 0.05f, 0.0f}, {0.1f, 0.07f, 0.08f}, stone);
                box({0.0f, half + 0.095f, 0.0f}, {0.07f, 0.03f, 0.06f}, stone * 1.15f);
                box({-0.025f, half + 0.07f, 0.045f}, {0.02f, 0.03f, 0.01f}, glm::vec3(1.0f));
            }
        } else {
            // The picture of a necklace: a chain hanging in a loop from two points, the pendant at its bottom.
            const glm::vec3 points[] = {{-0.13f, 0.17f, 0.0f}, {-0.17f, 0.05f, 0.0f}, {-0.12f, -0.06f, 0.0f}, {-0.04f, -0.12f, 0.0f},
                                        {0.04f, -0.12f, 0.0f},  {0.12f, -0.06f, 0.0f}, {0.17f, 0.05f, 0.0f},  {0.13f, 0.17f, 0.0f}};
            for (size_t i = 0; i + 1 < std::size(points); i++) {
                rod(points[i], points[i + 1], 0.03f, i % 2 == 0 ? tint : dark);
            }
            rod(points[0], points[std::size(points) - 1], 0.03f, dark);
            if (gem >= 0) {
                box({0.0f, -0.17f, 0.0f}, {0.1f, 0.1f, 0.06f}, stone);
                box({-0.025f, -0.15f, 0.035f}, {0.02f, 0.03f, 0.01f}, glm::vec3(1.0f));
            } else {
                box({0.0f, -0.15f, 0.0f}, {0.05f, 0.06f, 0.04f}, dark);
            }
        }
    }
    void Primitives::slotHint(int slot, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        // The pictures of an iron piece, the iron shield and a plain silver ring and necklace.
        if (slot < 4) {
            armourIcon(1, slot, vertices, indices);
        } else if (slot == 4) {
            shield(1, true, vertices, indices);
        } else {
            jewellery(0, slot == 5 ? 0 : 1, -1, false, vertices, indices);
        }
        // One grey a little lighter than the slot, every face on the white of the player texture (the shield's are on the
        // item atlas), so only the shape shows.
        const glm::vec3 grey(0.42f, 0.46f, 0.55f);
        for (Vertex& vertex : vertices) {
            vertex.color = grey;
            vertex.texCoord = glm::vec2(0.375f, 0.125f);
        }
    }
    void Primitives::bobber(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.04f;
        addBox(vertices, indices, {0.0f, -0.018f, 0.0f}, {0.04f, 0.036f, 0.04f}, white, nullptr, spread, glm::vec3(0.95f, 0.95f, 0.92f));
        addBox(vertices, indices, {0.0f, 0.02f, 0.0f}, {0.045f, 0.04f, 0.045f}, white, nullptr, spread, glm::vec3(0.88f, 0.12f, 0.08f));
        addBox(vertices, indices, {0.0f, 0.055f, 0.0f}, {0.012f, 0.04f, 0.012f}, white, nullptr, spread, glm::vec3(0.88f, 0.12f, 0.08f));
    }
    void Primitives::fishingLine(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        addBox(vertices, indices, {0.0f, 0.5f, 0.0f}, {1.0f, 1.0f, 1.0f}, glm::vec2(0.375f, 0.125f), nullptr, 0.0f, glm::vec3(0.9f, 0.9f, 0.86f));
    }
    void Primitives::waterStrand(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        // Green 2 and blue 2: water that falls (shader.frag), the same as a waterfall's sheet; v stays 0, so no foam.
        const glm::vec3 falling(0.3f, 2.0f, 2.0f);
        const glm::vec3 facing(0.0f, 0.0f, 1.0f);
        vertices = {
            {{-0.5f, 0.0f, 0.0f}, falling, {0.0f, 0.0f}, facing},
            {{ 0.5f, 0.0f, 0.0f}, falling, {1.0f, 0.0f}, facing},
            {{ 0.5f, 1.0f, 0.0f}, falling, {1.0f, 0.0f}, facing},
            {{-0.5f, 1.0f, 0.0f}, falling, {0.0f, 0.0f}, facing}
        };
        indices = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};
    }
    void Primitives::fish(int kind, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        if (kind == 10) {
            // An old boot: a sole, the foot and the shaft, a little bent, in tired leather.
            const glm::vec3 leather(0.32f, 0.22f, 0.14f), sole(0.16f, 0.12f, 0.1f);
            addBox(vertices, indices, {0.02f, -0.1f, 0.0f}, {0.24f, 0.025f, 0.09f}, white, nullptr, spread, sole);
            addBox(vertices, indices, {0.04f, -0.06f, 0.0f}, {0.2f, 0.06f, 0.085f}, white, nullptr, spread, leather);
            addBox(vertices, indices, {-0.05f, 0.04f, 0.0f}, {0.085f, 0.18f, 0.09f}, white, nullptr, spread, leather * 1.1f);
            addBox(vertices, indices, {-0.05f, 0.135f, 0.0f}, {0.095f, 0.02f, 0.1f}, white, nullptr, spread, leather * 0.8f);
            addBox(vertices, indices, {0.12f, -0.07f, 0.0f}, {0.03f, 0.03f, 0.05f}, white, nullptr, spread, glm::vec3(0.6f, 0.62f, 0.5f));
            return;
        }
        if (kind == 11) {
            // A pearl in an opened mussel shell.
            const glm::vec3 shell(0.2f, 0.2f, 0.28f), inner(0.82f, 0.8f, 0.88f);
            addBox(vertices, indices, {0.0f, -0.03f, 0.0f}, {0.2f, 0.03f, 0.13f}, white, nullptr, spread, shell);
            addBox(vertices, indices, {0.0f, -0.012f, 0.0f}, {0.17f, 0.01f, 0.1f}, white, nullptr, spread, inner);
            addBox(vertices, indices, {-0.07f, 0.05f, 0.0f}, {0.03f, 0.16f, 0.13f}, white, nullptr, spread, shell);
            addBox(vertices, indices, {0.01f, 0.01f, 0.0f}, {0.05f, 0.05f, 0.05f}, white, nullptr, spread, glm::vec3(0.98f, 0.97f, 0.94f));
            addBox(vertices, indices, {0.01f, 0.01f, 0.0f}, {0.06f, 0.035f, 0.035f}, white, nullptr, spread, glm::vec3(0.95f, 0.93f, 0.92f));
            return;
        }
        // Per kind (Fishing's numbers): back, belly and fins; length, depth and width (meters).
        struct Look {
            glm::vec3 back, belly, fin;
            float length, depth, width;
        };
        static const Look looks[11] = {
            {{0.42f, 0.50f, 0.58f}, {0.84f, 0.86f, 0.88f}, {0.80f, 0.36f, 0.30f}, 0.2f, 0.06f, 0.045f},    // roach
            {{0.86f, 0.52f, 0.16f}, {0.96f, 0.78f, 0.38f}, {0.90f, 0.40f, 0.12f}, 0.26f, 0.09f, 0.045f},   // carp
            {{0.30f, 0.40f, 0.22f}, {0.78f, 0.80f, 0.60f}, {0.46f, 0.50f, 0.30f}, 0.36f, 0.05f, 0.04f},    // pike
            {{0.42f, 0.52f, 0.22f}, {0.88f, 0.84f, 0.62f}, {0.92f, 0.36f, 0.14f}, 0.18f, 0.065f, 0.04f},   // perch
            {{0.48f, 0.46f, 0.36f}, {0.82f, 0.78f, 0.62f}, {0.36f, 0.34f, 0.30f}, 0.24f, 0.11f, 0.03f},    // bream
            {{0.40f, 0.46f, 0.40f}, {0.92f, 0.78f, 0.74f}, {0.56f, 0.52f, 0.44f}, 0.26f, 0.06f, 0.04f},    // trout
            {{0.26f, 0.24f, 0.16f}, {0.62f, 0.60f, 0.40f}, {0.30f, 0.28f, 0.18f}, 0.42f, 0.03f, 0.03f},    // eel
            {{0.30f, 0.28f, 0.26f}, {0.70f, 0.68f, 0.62f}, {0.24f, 0.22f, 0.20f}, 0.42f, 0.08f, 0.07f},    // catfish
            {{1.0f, 0.78f, 0.14f}, {1.0f, 0.92f, 0.5f}, {1.0f, 0.62f, 0.12f}, 0.26f, 0.09f, 0.045f},      // golden carp
            {{0.36f, 0.40f, 0.44f}, {0.80f, 0.80f, 0.78f}, {0.30f, 0.32f, 0.34f}, 0.6f, 0.07f, 0.065f},    // sturgeon
            {{0.96f, 0.94f, 0.90f}, {0.98f, 0.96f, 0.92f}, {0.98f, 0.62f, 0.20f}, 0.32f, 0.085f, 0.055f},  // koi: white, with orange and red patches
        };
        const bool koi = kind == 12;
        kind = koi ? 12 : std::clamp(kind, 0, 9);
        const Look& look = looks[koi ? 10 : kind];
        const float length = look.length, depth = look.depth, width = look.width;
        // The body: a few slices narrowing to the tail (an eel stays round its whole length).
        const float slices[4] = {0.75f, 1.0f, 0.85f, kind == 6 ? 0.75f : 0.5f};
        for (int i = 0; i < 4; i++) {
            const float x = length * (0.36f - 0.22f * static_cast<float>(i));
            const float h = depth * slices[i];
            addBox(vertices, indices, {x, h * 0.18f, 0.0f}, {length * 0.24f, h * 0.62f, width * slices[i]}, white, nullptr, spread, look.back);
            addBox(vertices, indices, {x, -h * 0.3f, 0.0f}, {length * 0.22f, h * 0.42f, width * slices[i] * 0.9f}, white, nullptr, spread, look.belly);
        }
        // The tail fin, a fin on the back, and the eyes.
        addBox(vertices, indices, {-length * 0.52f, 0.0f, 0.0f}, {length * (kind == 6 ? 0.08f : 0.14f), depth * 1.1f, 0.008f}, white, nullptr, spread, look.fin);
        if (kind != 6) {
            addBox(vertices, indices, {length * 0.05f, depth * 0.62f, 0.0f}, {length * 0.22f, depth * 0.3f, 0.006f}, white, nullptr, spread, look.fin);
        }
        for (float side : {-1.0f, 1.0f}) {
            addBox(vertices, indices, {length * 0.4f, depth * 0.15f, side * width * 0.38f}, {0.012f, 0.012f, 0.01f}, white, nullptr, spread, glm::vec3(0.05f));
        }
        if (koi) {
            // Koi: big orange and red patches over the back and flanks, and a pair of whiskers by the mouth.
            addBox(vertices, indices, {length * 0.22f, depth * 0.3f, 0.0f}, {length * 0.2f, depth * 0.5f, width * 1.12f}, white, nullptr, spread, glm::vec3(0.98f, 0.5f, 0.12f));
            addBox(vertices, indices, {-length * 0.08f, depth * 0.26f, 0.0f}, {length * 0.16f, depth * 0.55f, width * 1.12f}, white, nullptr, spread, glm::vec3(0.86f, 0.18f, 0.1f));
            addBox(vertices, indices, {-length * 0.3f, depth * 0.2f, 0.0f}, {length * 0.14f, depth * 0.45f, width * 1.12f}, white, nullptr, spread, glm::vec3(0.98f, 0.5f, 0.12f));
            for (float side : {-1.0f, 1.0f}) {
                addBox(vertices, indices, {length * 0.56f, -depth * 0.15f, side * width * 0.5f}, {length * 0.1f, 0.005f, 0.005f}, white, nullptr, spread, look.fin);
            }
        } else if (kind == 3) {
            // Perch: dark bands down the sides.
            for (int i = 0; i < 4; i++) {
                addBox(vertices, indices, {length * (0.24f - 0.13f * static_cast<float>(i)), depth * 0.12f, 0.0f}, {0.012f, depth * 0.75f, width * 1.06f}, white, nullptr, spread, glm::vec3(0.16f, 0.2f, 0.1f));
            }
        } else if (kind == 5) {
            // Trout: a pink stripe along the side.
            addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {length * 0.8f, depth * 0.16f, width * 1.06f}, white, nullptr, spread, glm::vec3(0.86f, 0.46f, 0.52f));
        } else if (kind == 7) {
            // Catfish: long whiskers by the mouth.
            for (float side : {-1.0f, 1.0f}) {
                addBox(vertices, indices, {length * 0.58f, -depth * 0.2f, side * width * 0.6f}, {length * 0.22f, 0.006f, 0.006f}, white, nullptr, spread, look.fin);
            }
        } else if (kind == 9) {
            // Sturgeon: a pointed snout and a row of bony plates on the back.
            addBox(vertices, indices, {length * 0.56f, -depth * 0.1f, 0.0f}, {length * 0.12f, depth * 0.4f, width * 0.4f}, white, nullptr, spread, look.back);
            for (int i = 0; i < 5; i++) {
                addBox(vertices, indices, {length * (0.36f - 0.15f * static_cast<float>(i)), depth * 0.55f, 0.0f}, {0.025f, 0.02f, 0.02f}, white, nullptr, spread, glm::vec3(0.82f, 0.8f, 0.72f));
            }
        }
    }
    void Primitives::dragonfly(int variant, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.04f;
        // Facing +X: a slender body (blue, green or red), two pairs of glassy wings.
        const glm::vec3 colours[3] = {glm::vec3(0.2f, 0.45f, 0.9f), glm::vec3(0.25f, 0.7f, 0.35f), glm::vec3(0.85f, 0.2f, 0.12f)};
        const glm::vec3 body = colours[std::clamp(variant, 0, 2)];
        addBox(vertices, indices, {-0.02f, 0.0f, 0.0f}, {0.09f, 0.008f, 0.008f}, white, nullptr, spread, body);
        addBox(vertices, indices, {0.03f, 0.0f, 0.0f}, {0.02f, 0.012f, 0.012f}, white, nullptr, spread, body * 0.7f);
        addBox(vertices, indices, {0.045f, 0.0f, 0.0f}, {0.012f, 0.012f, 0.016f}, white, nullptr, spread, glm::vec3(0.1f));
        for (float x : {0.035f, 0.018f}) {
            addBox(vertices, indices, {x, 0.006f, 0.0f}, {0.012f, 0.002f, 0.1f}, white, nullptr, spread, glm::vec3(0.85f, 0.9f, 0.95f));
        }
    }
    void Primitives::firefly(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // A speck of light: red in (1.42, 1.5) marks it glowing like a flame (shader.frag).
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.02f, 0.02f, 0.02f}, glm::vec2(0.375f, 0.125f), nullptr, 0.0f, glm::vec3(1.46f, 0.95f, 0.35f));
    }
    void Primitives::lilyPad(bool flower, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 leaf(0.22f, 0.48f, 0.16f), light(0.30f, 0.58f, 0.20f);
        // A round leaf of crossed slabs (with its notch, a gap on one side) lying on the water.
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.4f, 0.012f, 0.26f}, white, nullptr, spread, leaf);
        addBox(vertices, indices, {0.0f, 0.002f, 0.0f}, {0.26f, 0.012f, 0.4f}, white, nullptr, spread, light);
        addBox(vertices, indices, {0.04f, 0.004f, 0.04f}, {0.34f, 0.012f, 0.34f}, white, nullptr, spread, leaf);
        if (flower) {
            // White petals round a yellow heart.
            for (float a : {0.0f, 1.57f, 3.14f, 4.71f}) {
                addBox(vertices, indices, {std::cos(a) * 0.04f, 0.03f, std::sin(a) * 0.04f}, {0.05f, 0.03f, 0.05f}, white, nullptr, spread, glm::vec3(0.97f, 0.92f, 0.94f));
            }
            addBox(vertices, indices, {0.0f, 0.05f, 0.0f}, {0.035f, 0.025f, 0.035f}, white, nullptr, spread, glm::vec3(0.98f, 0.82f, 0.22f));
        }
    }
    void Primitives::reeds(int variant, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        // A clump of stalks of different heights, some with a brown cattail head.
        const int stalks = 6 + variant % 3;
        for (int i = 0; i < stalks; i++) {
            const uint32_t h = static_cast<uint32_t>(i * 2654435761u + static_cast<uint32_t>(variant) * 40503u);
            const float x = (static_cast<float>(h % 100) / 100.0f - 0.5f) * 0.4f;
            const float z = (static_cast<float>((h >> 8) % 100) / 100.0f - 0.5f) * 0.4f;
            const float tall = 0.8f + static_cast<float>((h >> 16) % 60) / 100.0f;
            const glm::vec3 green = (h >> 4) % 2 == 0 ? glm::vec3(0.36f, 0.52f, 0.20f) : glm::vec3(0.46f, 0.56f, 0.24f);
            addBox(vertices, indices, {x, tall * 0.5f, z}, {0.022f, tall, 0.022f}, white, nullptr, spread, green);
            if ((h >> 12) % 3 == 0) {
                addBox(vertices, indices, {x, tall - 0.12f, z}, {0.045f, 0.16f, 0.045f}, white, nullptr, spread, glm::vec3(0.40f, 0.24f, 0.12f));
            }
        }
    }
    void Primitives::pickaxe(int tier, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 headUV = tier <= 0 ? WoodUV : MetalUV;
        const glm::vec3 tint = tier <= 0 ? glm::vec3(1.0f) : toolTierTint(tier);
        // A round wooden handle with a knob at its foot and a wrapped grip, and a faceted head: the eye, a rounded block round
        // the handle's top, and two arms curving out of it, drooping and narrowing to their points.
        addHandle(vertices, indices, -0.19f, 0.166f, {0.0165f, 0.0148f});
        addWrap(vertices, indices, {0.0f, -0.184f, 0.0f}, 0.07f, {0.0198f, 0.018f}, 4);
        TubeStyle metal;
        metal.uv = headUV;
        metal.tint = tint;
        metal.flat = true;
        metal.square = 3.0f;
        metal.up = glm::vec3(1.0f, 0.0f, 0.0f);
        metal.turn = 3.14159265f / 8.0f;
        addClosedTube(vertices, indices, {{{0.0f, 0.114f, 0.0f}, {0.027f, 0.022f}, 0.85f}, {{0.0f, 0.118f, 0.0f}, {0.031f, 0.026f}}, {{0.0f, 0.165f, 0.0f}, {0.031f, 0.026f}},
                                          {{0.0f, 0.17f, 0.0f}, {0.027f, 0.022f}, 1.1f}},
                      metal, 0.0f, 0.0f);
        metal.up = glm::vec3(0.0f, 1.0f, 0.0f);
        metal.square = 2.6f;
        metal.turn = 0.0f;
        for (float side : {-1.0f, 1.0f}) {
            std::vector<TubeRing> arm;
            constexpr int Steps = 8;
            for (int i = 0; i <= Steps; i++) {
                const float f = static_cast<float>(i) / Steps;
                const glm::vec3 at = curve({0.0f, 0.142f, 0.0f}, {side * 0.1f, 0.157f, 0.0f}, {side * 0.174f, 0.097f, 0.0f}, f);
                const float narrow = i == Steps ? 0.0f : 1.0f - 0.8f * std::pow(f, 1.7f);
                arm.push_back({at, glm::vec2(0.02f, 0.0175f) * narrow, 1.0f - 0.12f * f});
            }
            capTube(arm, false, 0.0f);
            addTube(vertices, indices, std::move(arm), metal);
        }
    }
    void Primitives::craftingTable(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 wood(0.32f, 0.5f);
        const glm::vec2 steel(0.88f, 0.45f);
        const float spread = 0.07f;
        const glm::vec3 topTint(1.02f, 0.98f, 0.92f);
        const glm::vec3 oak(0.90f, 0.84f, 0.76f);
        const glm::vec3 leg(0.76f, 0.66f, 0.54f);
        const glm::vec4 topUV(0.02f, 0.06f, 0.72f, 0.94f);
        auto box = [&](glm::vec3 center, glm::vec3 size, glm::vec2 uv, glm::vec3 tint, const glm::vec4* face = nullptr, int mapped = 0) {
            addBox(vertices, indices, center, size, uv, face, spread, tint, mapped);
        };
        // Thick top, flush with the top of the box. The picture of the planks covers the work surface.
        box({0.0f, 0.461f, 0.0f}, {1.0f, 0.078f, 1.0f}, wood, topTint, &topUV, 4);
        // Apron under the top, then four legs that meet it.
        box({0.0f, 0.40f, 0.0f}, {0.92f, 0.044f, 0.86f}, wood, oak);
        const float legX = 0.415f;
        const float legZ = 0.358f;
        for (float sideX : {-1.0f, 1.0f}) {
            for (float sideZ : {-1.0f, 1.0f}) {
                box({sideX * legX, -0.039f, sideZ * legZ}, {0.07f, 0.922f, 0.117f}, wood, leg);
            }
        }
        // Stretchers and a shelf that sits on them.
        box({0.0f, -0.311f, legZ}, {0.74f, 0.05f, 0.07f}, wood, oak);
        box({0.0f, -0.311f, -legZ}, {0.74f, 0.05f, 0.07f}, wood, oak);
        box({legX, -0.311f, 0.0f}, {0.05f, 0.05f, 0.55f}, wood, oak);
        box({-legX, -0.311f, 0.0f}, {0.05f, 0.05f, 0.55f}, wood, oak);
        box({0.0f, -0.274f, 0.0f}, {0.80f, 0.032f, 0.68f}, wood, topTint);
        // A rail along the back, a hammer on the left, and a vise at the front right corner.
        box({0.0f, 0.533f, -0.46f}, {0.86f, 0.067f, 0.07f}, wood, oak);
        box({-0.10f, 0.520f, -0.02f}, {0.32f, 0.030f, 0.055f}, wood, glm::vec3(0.86f, 0.72f, 0.56f));
        box({-0.28f, 0.534f, -0.02f}, {0.08f, 0.052f, 0.11f}, steel, glm::vec3(0.96f, 0.97f, 1.0f));
        box({0.36f, 0.558f, 0.22f}, {0.16f, 0.11f, 0.20f}, steel, glm::vec3(0.90f, 0.92f, 0.96f));
        box({0.46f, 0.548f, 0.22f}, {0.04f, 0.15f, 0.16f}, steel, glm::vec3(0.98f, 1.0f, 1.04f));
        box({0.22f, 0.540f, 0.22f}, {0.18f, 0.036f, 0.048f}, steel, glm::vec3(0.78f, 0.80f, 0.84f));
        box({0.11f, 0.540f, 0.22f}, {0.04f, 0.11f, 0.042f}, steel, glm::vec3(0.70f, 0.72f, 0.76f));
    }

    // A box whose every face shows the wood picture, repeating about once per unit of the mesh.
    // uvScale stretches the picture's repeat along the mesh axes (a tall piece scaled up more along one axis keeps
    // the same grain size).
    // tint multiplies the wood's picture: cloth, leather and iron are the grain tinted. Red in (1.42, 1.5) is a flame (shader.frag).
    static void addWoodBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 center, glm::vec3 size, glm::vec3 uvScale = glm::vec3(1.0f),
                           glm::vec3 tint = glm::vec3(1.0f)) {
        struct Face { glm::vec3 normal, right, up; };
        const Face faces[6] = {
            {{ 1, 0, 0}, { 0, 0, -1}, {0, 1, 0}},
            {{-1, 0, 0}, { 0, 0,  1}, {0, 1, 0}},
            {{ 0, 0, 1}, { 1, 0,  0}, {0, 1, 0}},
            {{ 0, 0,-1}, {-1, 0,  0}, {0, 1, 0}},
            {{ 0, 1, 0}, { 1, 0,  0}, {0, 0, -1}},
            {{ 0,-1, 0}, { 1, 0,  0}, {0, 0,  1}},
        };
        const glm::vec3 half = size * 0.5f;
        for (int f = 0; f < 6; f++) {
            const Face& face = faces[f];
            const glm::vec3 n = face.normal * glm::dot(glm::abs(face.normal), half);
            const glm::vec3 r = face.right * glm::dot(glm::abs(face.right), half);
            const glm::vec3 u = face.up * glm::dot(glm::abs(face.up), half);
            const float ru = std::max(0.35f, glm::dot(glm::abs(face.right), size * uvScale));
            const float uu = std::max(0.35f, glm::dot(glm::abs(face.up), size * uvScale));
            const glm::vec2 bl(0.0f, uu), br(ru, uu), tr(ru, 0.0f), tl(0.0f, 0.0f);
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            vertices.push_back({center + n - r - u, tint, bl, face.normal});
            vertices.push_back({center + n + r - u, tint, br, face.normal});
            vertices.push_back({center + n + r + u, tint, tr, face.normal});
            vertices.push_back({center + n - r + u, tint, tl, face.normal});
            for (uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u}) {
                indices.push_back(base + index);
            }
        }
    }

    // The door (Building: a wall-sized frame around a DoorOpeningHeight opening, DoorPostWidth posts, a DoorLeafThickness
    // leaf), all in its unit cube; the grain repeats once per meter across and per 2 m up, as on the other pieces.
    static glm::vec3 doorSizeMeters() {
        const Tomulo::Building::Asset* asset = Tomulo::Building::findAsset(std::string(Tomulo::Terrain::woodPieceName(Tomulo::Terrain::PieceDoor)) + "_" + Tomulo::Terrain::woodId(0));
        return asset != nullptr ? asset->size : glm::vec3(1.0f, Tomulo::Building::StoreyHeight, 0.16f);
    }
    static const glm::vec3 DoorUv(1.0f, Tomulo::Building::StoreyHeight / 2.0f, 1.0f);
    static float doorPostUnit() {
        return Tomulo::Building::doorPostWidth(doorSizeMeters()) / doorSizeMeters().x;
    }
    static float doorTopUnit() {
        const glm::vec3 size = doorSizeMeters();
        return std::min(-0.5f + Tomulo::Building::DoorOpeningHeight / size.y, 0.5f - 0.05f / size.y);
    }
    static glm::vec3 doorLeafCenterUnit() {
        return glm::vec3(0.0f, (doorTopUnit() - 0.5f) * 0.5f, 0.0f);
    }
    static glm::vec3 doorLeafSizeUnit() {
        const glm::vec3 size = doorSizeMeters();
        return glm::vec3(1.0f - 2.0f * doorPostUnit(), doorTopUnit() + 0.5f, std::min(Tomulo::Building::DoorLeafThickness, size.z) / size.z);
    }
    // The leaf's parts: a slab, stiles and rails around it, a handle through it (on the side away from the hinge, -X),
    // placed in the box center +- size / 2 of some unit cube.
    static void doorLeafParts(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 center, glm::vec3 size, glm::vec3 uv) {
        auto part = [&](glm::vec3 c, glm::vec3 s) {
            addWoodBox(vertices, indices, center + c * size, s * size, uv);
        };
        part({0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 0.6f});
        part({-0.44f, 0.0f, 0.0f}, {0.12f, 1.0f, 1.0f});
        part({0.44f, 0.0f, 0.0f}, {0.12f, 1.0f, 1.0f});
        part({0.0f, 0.475f, 0.0f}, {0.76f, 0.05f, 1.0f});
        part({0.0f, -0.475f, 0.0f}, {0.76f, 0.05f, 1.0f});
        part({0.0f, -0.05f, 0.0f}, {0.76f, 0.04f, 1.0f});
        part({0.36f, -0.1f, 0.0f}, {0.06f, 0.03f, 2.4f});
    }
    // The opening between the posts in a unit cube (Building::doorOpening): x0 to x1.
    static void openingUnit(const glm::vec3& size, uint8_t join, float& x0, float& x1) {
        Tomulo::Building::doorOpening(size, join, x0, x1);
        x0 /= size.x;
        x1 /= size.x;
    }
    void Primitives::doorFrame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, uint8_t join) {
        vertices.clear();
        indices.clear();
        const float post = doorPostUnit();
        const float top = doorTopUnit();
        float x0 = 0.0f, x1 = 0.0f;
        openingUnit(doorSizeMeters(), join, x0, x1);
        if (join != Tomulo::Building::DoorJoinMinusX) {
            addWoodBox(vertices, indices, {-0.5f + post * 0.5f, 0.0f, 0.0f}, {post, 1.0f, 1.0f}, DoorUv);
        }
        if (join != Tomulo::Building::DoorJoinPlusX) {
            addWoodBox(vertices, indices, {0.5f - post * 0.5f, 0.0f, 0.0f}, {post, 1.0f, 1.0f}, DoorUv);
        }
        // The header over the opening, boarded like a wall, with a lintel along its bottom (on to the mate's, joined).
        addWoodBox(vertices, indices, {(x0 + x1) * 0.5f, (top + 0.5f) * 0.5f, 0.0f}, {x1 - x0, 0.5f - top, 0.85f}, DoorUv);
        addWoodBox(vertices, indices, {(x0 + x1) * 0.5f, top + 0.02f, 0.0f}, {x1 - x0, 0.04f, 1.0f}, DoorUv);
    }
    // The window's opening in its unit cube: from the sill (0.9 m up) to the lintel (2.5 m), between the posts.
    static float windowSill() {
        return -0.5f + 0.9f / Tomulo::Building::StoreyHeight;
    }
    static float windowLintel() {
        return -0.5f + 2.5f / Tomulo::Building::StoreyHeight;
    }
    static constexpr float WindowOpeningHalf = 0.38f;
    void Primitives::windowGlass(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // One sheet in the middle of the window's depth, behind the glazing bars. u - 5000 and v run 0 to 1 across it (the
        // streaks of light on it in shader.frag); it is seen from both sides, so one face is enough.
        const float sill = windowSill();
        const float lintel = windowLintel();
        const glm::vec3 tint(0.80f, 0.92f, 0.94f);
        const glm::vec3 normal(0.0f, 0.0f, 1.0f);
        vertices.push_back({{-WindowOpeningHalf, sill, 0.0f}, tint, {5000.0f, 0.0f}, normal});
        vertices.push_back({{WindowOpeningHalf, sill, 0.0f}, tint, {5001.0f, 0.0f}, normal});
        vertices.push_back({{WindowOpeningHalf, lintel, 0.0f}, tint, {5001.0f, 1.0f}, normal});
        vertices.push_back({{-WindowOpeningHalf, lintel, 0.0f}, tint, {5000.0f, 1.0f}, normal});
        for (uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u}) {
            indices.push_back(index);
        }
    }
    void Primitives::doorLeaf(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec3 leaf = doorLeafSize(doorSizeMeters());
        doorLeafParts(vertices, indices, glm::vec3(0.0f), glm::vec3(1.0f), leaf / glm::vec3(1.0f, 2.0f, 0.16f));
    }
    glm::vec3 Primitives::doorLeafSize(const glm::vec3& doorSize, uint8_t join) {
        float x0 = 0.0f, x1 = 0.0f;
        Tomulo::Building::doorOpening(doorSize, join, x0, x1);
        const float top = std::min(-doorSize.y * 0.5f + Tomulo::Building::DoorOpeningHeight, doorSize.y * 0.5f - 0.05f);
        return glm::vec3(x1 - x0, top + doorSize.y * 0.5f, std::min(Tomulo::Building::DoorLeafThickness, doorSize.z));
    }
    glm::vec3 Primitives::doorHinge(const glm::vec3& doorSize, uint8_t join) {
        float x0 = 0.0f, x1 = 0.0f;
        Tomulo::Building::doorOpening(doorSize, join, x0, x1);
        const glm::vec3 leaf = doorLeafSize(doorSize, join);
        return glm::vec3(join == Tomulo::Building::DoorJoinMinusX ? x1 : x0, -doorSize.y * 0.5f + leaf.y * 0.5f, 0.0f);
    }

    // The fence gate: like the door (Building::isDoor), but fence-sized and with no header - the frame is just the
    // two posts, full height, and the leaf (two rails, like the fence's) fills the whole opening between them.
    static glm::vec3 gateSizeMeters() {
        const Tomulo::Building::Asset* asset = Tomulo::Building::findAsset(std::string(Tomulo::Terrain::woodPieceName(Tomulo::Terrain::PieceFenceGate)) + "_" + Tomulo::Terrain::woodId(0));
        return asset != nullptr ? asset->size : glm::vec3(1.0f, 1.15f, 0.18f);
    }
    static const glm::vec3 GateUv(1.0f, 1.0f, 1.0f);
    static float gatePostUnit() {
        return Tomulo::Building::doorPostWidth(gateSizeMeters()) / gateSizeMeters().x;
    }
    static glm::vec3 gateLeafCenterUnit() {
        return glm::vec3(0.0f);
    }
    static glm::vec3 gateLeafSizeUnit() {
        const glm::vec3 size = gateSizeMeters();
        return glm::vec3(1.0f - 2.0f * gatePostUnit(), 1.0f, std::min(Tomulo::Building::DoorLeafThickness, size.z) / size.z);
    }
    // The leaf's parts in a box center +- size / 2 of some unit cube: two end stiles and two rails, like the fence.
    static void gateLeafParts(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 center, glm::vec3 size, glm::vec3 uv) {
        auto part = [&](glm::vec3 c, glm::vec3 s) {
            addWoodBox(vertices, indices, center + c * size, s * size, uv);
        };
        part({-0.44f, 0.0f, 0.0f}, {0.1f, 1.0f, 0.7f});
        part({0.44f, 0.0f, 0.0f}, {0.1f, 1.0f, 0.7f});
        part({0.0f, 0.28f, 0.0f}, {0.82f, 0.14f, 0.42f});
        part({0.0f, -0.28f, 0.0f}, {0.82f, 0.14f, 0.42f});
    }
    void Primitives::gateFrame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, uint8_t join) {
        vertices.clear();
        indices.clear();
        const float post = gatePostUnit();
        if (join != Tomulo::Building::DoorJoinMinusX) {
            addWoodBox(vertices, indices, {-0.5f + post * 0.5f, 0.0f, 0.0f}, {post, 1.0f, 1.0f}, GateUv);
        }
        if (join != Tomulo::Building::DoorJoinPlusX) {
            addWoodBox(vertices, indices, {0.5f - post * 0.5f, 0.0f, 0.0f}, {post, 1.0f, 1.0f}, GateUv);
        }
    }
    void Primitives::gateLeaf(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec3 leaf = gateLeafSize(gateSizeMeters());
        gateLeafParts(vertices, indices, glm::vec3(0.0f), glm::vec3(1.0f), leaf / glm::vec3(1.0f, 1.0f, 0.18f));
    }
    glm::vec3 Primitives::gateLeafSize(const glm::vec3& gateSize, uint8_t join) {
        float x0 = 0.0f, x1 = 0.0f;
        Tomulo::Building::doorOpening(gateSize, join, x0, x1);
        return glm::vec3(x1 - x0, gateSize.y, std::min(Tomulo::Building::DoorLeafThickness, gateSize.z));
    }
    glm::vec3 Primitives::gateHinge(const glm::vec3& gateSize, uint8_t join) {
        float x0 = 0.0f, x1 = 0.0f;
        Tomulo::Building::doorOpening(gateSize, join, x0, x1);
        return glm::vec3(join == Tomulo::Building::DoorJoinMinusX ? x1 : x0, 0.0f, 0.0f);
    }

    // A rowing boat along X in the unit cube (the boat asset scales it): a thick bottom whose top is over the waterline
    // (World::BoatDraft), two sides, ends narrowing to the bow (+X) and the stern, and a seat across the middle.
    static void addBoatHull(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        auto box = [&](glm::vec3 center, glm::vec3 size) {
            addWoodBox(vertices, indices, center, size);
        };
        box({0.0f, -0.32f, 0.0f}, {0.74f, 0.36f, 0.8f});
        for (float side : {-1.0f, 1.0f}) {
            box({0.0f, 0.0f, side * 0.44f}, {0.74f, 1.0f, 0.12f});
            // The ends: the sides close in, step by step.
            box({side * 0.4f, -0.05f, 0.0f}, {0.08f, 0.9f, 0.8f});
            box({side * 0.45f, 0.0f, 0.0f}, {0.06f, 0.95f, 0.5f});
            box({side * 0.49f, 0.05f, 0.0f}, {0.03f, 0.9f, 0.22f});
            // The oarlocks on the sides, by the seat.
            box({0.0f, 0.55f, side * 0.44f}, {0.04f, 0.1f, 0.1f});
        }
        // The seats: the rower's behind the middle (World::BoatSeatBack, 0.35 m of the boat's 2.2 m), and the passenger's
        // toward the bow (World::BoatPassengerAhead, 0.6 m).
        box({-0.16f, 0.12f, 0.0f}, {0.1f, 0.12f, 0.8f});
        box({0.27f, 0.12f, 0.0f}, {0.1f, 0.12f, 0.74f});
    }
    // A boat piece's placed box (Building's shapeSize), in meters.
    static glm::vec3 boatSizeMeters(int piece) {
        const Tomulo::Building::Asset* asset = Tomulo::Building::findAsset(std::string(Tomulo::Terrain::woodPieceName(piece)) + "_" + Tomulo::Terrain::woodId(0));
        return asset != nullptr ? asset->size : glm::vec3(2.2f, 0.5f, 0.9f);
    }
    // The fishing skiff: a rowing boat's hull (its seats fall where the skiff's are: World::boatSeat), a live well between the
    // seats with water in it, two rod holders at the stern and a lantern on a post at the bow.
    static void addSkiffHull(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        addBoatHull(vertices, indices);
        auto tinted = [&](glm::vec3 center, glm::vec3 size, glm::vec3 tint) {
            addWoodBox(vertices, indices, center, size, glm::vec3(1.0f), tint);
        };
        const glm::vec3 plain(1.0f);
        // The well: four low walls round a pool of water.
        tinted({0.055f, -0.02f, 0.0f}, {0.27f, 0.05f, 0.52f}, glm::vec3(0.22f, 0.42f, 0.55f));
        for (float side : {-1.0f, 1.0f}) {
            tinted({0.055f + side * 0.13f, 0.0f, 0.0f}, {0.03f, 0.16f, 0.56f}, plain);
            tinted({0.055f, 0.0f, side * 0.27f}, {0.27f, 0.16f, 0.03f}, plain);
        }
        // The rod holders: a post at each side of the stern with a cross piece the rods rest in, dark with use.
        for (float side : {-1.0f, 1.0f}) {
            tinted({-0.4f, 0.38f, side * 0.36f}, {0.03f, 0.26f, 0.08f}, glm::vec3(0.75f));
            tinted({-0.4f, 0.49f, side * 0.36f}, {0.05f, 0.03f, 0.16f}, glm::vec3(0.6f));
        }
        // The lantern on its post at the bow: a little iron cap over warm glass.
        tinted({0.43f, 0.3f, 0.0f}, {0.025f, 0.32f, 0.06f}, plain);
        tinted({0.43f, 0.43f, 0.0f}, {0.05f, 0.1f, 0.12f}, glm::vec3(1.25f, 0.95f, 0.45f));
        tinted({0.43f, 0.49f, 0.0f}, {0.055f, 0.025f, 0.13f}, glm::vec3(0.42f, 0.43f, 0.46f));
    }
    // A box given in meters in a boat's own frame (x along it from the middle, y up from its bottom, z across), into the
    // unit cube its placed box (size) is drawn from.
    static void addBoatPart(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& size, glm::vec3 center, glm::vec3 extent,
                            glm::vec3 tint = glm::vec3(1.0f)) {
        center.y -= size.y * 0.5f;
        addWoodBox(vertices, indices, center / size, extent / size, size, tint);
    }
    // The sloop, 3.8 m: a deeper hull with a transom stern, a rudder and tiller at it (where the helmsman sits: World::boatSpec's
    // seatBack), seats before and behind the mast (World::boatSeat), the mast stepped at 0.55 m ahead of the middle, and a
    // pair of sweeps' oarlocks before the helm.
    static void addSloopHull(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        const glm::vec3 size = boatSizeMeters(Tomulo::Terrain::PieceSloop);
        const float h = Tomulo::Building::SloopHullHeight;
        auto part = [&](glm::vec3 center, glm::vec3 extent, glm::vec3 tint = glm::vec3(1.0f)) {
            addBoatPart(vertices, indices, size, center, extent, tint);
        };
        part({0.0f, 0.11f, 0.0f}, {2.9f, 0.22f, 1.2f});
        for (float side : {-1.0f, 1.0f}) {
            part({0.0f, h * 0.5f, side * 0.63f}, {2.9f, h, 0.14f});
            // A darker strake along the top of each side.
            part({0.0f, h - 0.06f, side * 0.705f}, {2.9f, 0.08f, 0.02f}, glm::vec3(0.62f));
            // The sweeps' oarlocks before the helm.
            part({-0.9f, h + 0.04f, side * 0.63f}, {0.06f, 0.08f, 0.08f});
        }
        // The bow closing in, step by step, to a stem a little higher than the sides.
        part({1.5f, h * 0.47f, 0.0f}, {0.2f, h * 0.94f, 1.2f});
        part({1.67f, h * 0.52f, 0.0f}, {0.16f, h * 0.98f, 0.8f});
        part({1.82f, h * 0.56f, 0.0f}, {0.14f, h * 1.06f, 0.4f});
        part({1.88f, h * 0.6f, 0.0f}, {0.04f, h * 1.2f, 0.12f});
        // A square transom, the rudder hung on it and the tiller over the helm seat.
        part({-1.5f, h * 0.5f, 0.0f}, {0.14f, h, 1.26f});
        part({-1.62f, h * 0.5f, 0.0f}, {0.1f, h + 0.1f, 0.06f});
        part({-1.38f, h + 0.06f, 0.0f}, {0.5f, 0.05f, 0.05f});
        // The seats: the helmsman's at the stern and the two passengers', their tops at World::BoatSeat over the waterline.
        for (float along : {-1.25f, -0.2f, 1.2f}) {
            part({along, 0.25f, 0.0f}, {0.26f, 0.08f, 1.16f});
        }
        // The mast through its thwart, up to the top of the box, with a cap.
        part({0.55f, 0.42f, 0.0f}, {0.2f, 0.08f, 1.2f});
        part({0.55f, (size.y + 0.1f) * 0.5f, 0.0f}, {0.12f, size.y - 0.14f, 0.12f});
        part({0.55f, size.y - 0.04f, 0.0f}, {0.18f, 0.08f, 0.18f});
    }
    // The longship, 7.5 m: a long low hull of overlapping strakes with painted shields along its sides, the stem and stern
    // posts rising high, three benches of two oars (World::boatSeat) and the helmsman's seat at the stern by its steering oar.
    static void addLongshipHull(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        const glm::vec3 size = boatSizeMeters(Tomulo::Terrain::PieceLongship);
        const float h = Tomulo::Building::LongshipHullHeight;
        auto part = [&](glm::vec3 center, glm::vec3 extent, glm::vec3 tint = glm::vec3(1.0f)) {
            addBoatPart(vertices, indices, size, center, extent, tint);
        };
        part({0.0f, 0.12f, 0.0f}, {6.2f, 0.24f, 1.4f});
        // The keel under it, a little darker.
        part({0.0f, 0.02f, 0.0f}, {7.0f, 0.04f, 0.14f}, glm::vec3(0.7f));
        // (Tints on the wood: red, a pale yellow and a blue strong enough to show through its brown. No part over 1.4: the
        // shader takes a vertex colour above that for a torch flame, the sky or the water, shader.frag.)
        const glm::vec3 shields[3] = {glm::vec3(1.1f, 0.22f, 0.16f), glm::vec3(1.4f, 1.25f, 0.45f), glm::vec3(0.3f, 0.55f, 1.4f)};
        for (float side : {-1.0f, 1.0f}) {
            part({0.0f, h * 0.5f, side * 0.78f}, {6.2f, h, 0.14f});
            // The strakes: darker bands along the side.
            for (float band : {0.3f, 0.55f}) {
                part({0.0f, band, side * 0.855f}, {6.0f, 0.05f, 0.02f}, glm::vec3(0.6f));
            }
            // The shields hung along the top strake, every colour in turn, and the oar ports at the benches.
            for (int i = 0; i < 6; i++) {
                const float along = -2.5f + static_cast<float>(i);
                part({along, h - 0.22f, side * 0.88f}, {0.42f, 0.42f, 0.04f}, shields[(i + (side > 0.0f ? 0 : 1)) % 3]);
                part({along, h - 0.22f, side * 0.905f}, {0.1f, 0.1f, 0.03f}, glm::vec3(0.42f, 0.43f, 0.46f));
            }
            for (int bench = 0; bench < 3; bench++) {
                part({1.3f - 1.4f * static_cast<float>(bench), h + 0.04f, side * 0.78f}, {0.08f, 0.08f, 0.16f});
            }
        }
        // Both ends close in, and the posts rise from them, curling over at the top.
        for (float end : {-1.0f, 1.0f}) {
            part({end * 3.2f, h * 0.5f, 0.0f}, {0.3f, h, 1.25f});
            part({end * 3.42f, h * 0.55f, 0.0f}, {0.22f, h * 1.05f, 0.75f});
            part({end * 3.58f, h * 0.65f, 0.0f}, {0.16f, h * 1.2f, 0.34f});
            part({end * 3.68f, size.y * 0.5f, 0.0f}, {0.12f, size.y, 0.14f});
            part({end * 3.6f, size.y - 0.08f, 0.0f}, {0.22f, 0.12f, 0.14f});
        }
        // The benches (their tops at World::BoatSeat over the waterline), the helmsman's seat and the steering oar on the right.
        for (int bench = 0; bench < 3; bench++) {
            part({1.3f - 1.4f * static_cast<float>(bench), 0.25f, 0.0f}, {0.3f, 0.08f, 1.46f});
        }
        part({-3.0f, 0.25f, 0.0f}, {0.3f, 0.08f, 1.3f});
        part({-3.25f, h * 0.55f, -0.86f}, {0.1f, h * 1.1f, 0.06f});
        part({-3.25f, 0.12f, -0.86f}, {0.4f, 0.24f, 0.04f});
    }
    // A ship (the brigantine, 13.6 m, or the galleon, 23 m; Building::boatBoxes is what of it is solid): a hull in layers
    // narrowing to the keel, tarred below the waterline, a wale along each side (a galleon's gilded, with a row of painted ports
    // under it), its bow drawn in step by step to a bowsprit, its deck inside a bulwark open amidships, the cannons on their
    // carriages run out through the ports (World::boatSeat's gunners sit behind them), the masts with their tops
    // (Building::shipMasts), the wheel before the helmsman, the black flag at the mainmast head; a brigantine's cabin at the stern,
    // a galleon's stern castle and forecastle, lanterns at the stern; under the deck its hold (Building::shipHold), planked
    // inside, down the stairs under a hatch, with its cargo and two lanterns. Furled: the yards across the masts with the sails
    // rolled on them (lying moored); not, the bare masts (sailing, the client hangs Primitives::shipSail on them).
    // A flying ship's wings (Building::FlyingShipWing out of either side, under the wale): pale membranes on gilded spars, a
    // metre-wide strip at a time, each further out a little higher (they lift toward the tips), shorter and swept back, with a
    // dark rib across every strip; and under the keel the sunstones that lift it, glowing.
    static void addShipWings(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int piece, const Tomulo::Building::ShipShape& shape) {
        const glm::vec3 size = boatSizeMeters(piece);
        auto slab = [&](float x0, float x1, float y0, float y1, float z0, float z1, glm::vec3 tint) {
            if (x1 - x0 > 1e-3f && y1 - y0 > 1e-3f && z1 - z0 > 1e-3f) {
                addBoatPart(vertices, indices, size, {(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f}, {x1 - x0, y1 - y0, z1 - z0}, tint);
            }
        };
        const glm::vec3 membrane(1.25f, 1.3f, 1.4f), gilt(1.4f, 1.15f, 0.4f), rib(0.42f);
        // (The sunstones' gold marks itself as a flame's light, shader.frag: red in 1.42 to 1.5.)
        const glm::vec3 glow(1.46f, 1.1f, 0.45f);
        const float beam = shape.beam;
        const float root = shape.deck - 0.95f;
        const int strips = static_cast<int>(std::lround(Tomulo::Building::FlyingShipWing));
        for (float side : {-1.0f, 1.0f}) {
            // The root along the hull: a gilded beam the wing hangs from.
            slab(-4.6f, 5.4f, root - 0.08f, root + 0.18f, side > 0.0f ? beam - 0.1f : -beam - 0.2f, side > 0.0f ? beam + 0.2f : -beam + 0.1f, gilt);
            for (int i = 0; i < strips; i++) {
                const float t = static_cast<float>(i) / static_cast<float>(strips);
                const float lead = 5.2f - 4.6f * t * t - 1.2f * t;
                const float trail = -4.4f + 2.0f * t;
                const float y = root + 0.42f * static_cast<float>(i);
                const float z0 = beam + static_cast<float>(i), z1 = z0 + 1.02f;
                const float a = side * z0, b = side * z1;
                slab(trail, lead, y, y + 0.06f, std::min(a, b), std::max(a, b), membrane);
                // The spar along its leading edge, and a rib across it.
                slab(lead - 0.16f, lead + 0.06f, y - 0.04f, y + 0.14f, std::min(a, b), std::max(a, b), gilt);
                const float across = trail + (lead - trail) * 0.45f;
                slab(across - 0.05f, across + 0.05f, y - 0.03f, y + 0.09f, std::min(a, b), std::max(a, b), rib);
                // (A strip's step up from the one inside it, closed: no gap to see through.)
                if (i > 0) {
                    slab(trail, lead, y - 0.42f, y, std::min(a, a + side * 0.04f), std::max(a, a + side * 0.04f), membrane);
                }
            }
            // The tip: a feather-like point swept back past the last strip.
            const float tipZ = beam + static_cast<float>(strips);
            const float tipY = root + 0.42f * static_cast<float>(strips - 1);
            slab(-3.6f, -1.2f, tipY, tipY + 0.06f, std::min(side * tipZ, side * (tipZ + 0.7f)), std::max(side * tipZ, side * (tipZ + 0.7f)), membrane);
            slab(-1.36f, -1.14f, tipY - 0.04f, tipY + 0.14f, std::min(side * tipZ, side * (tipZ + 0.7f)), std::max(side * tipZ, side * (tipZ + 0.7f)), gilt);
        }
        // The sunstones, set in the keel in gilded mounts.
        for (float along : {-6.5f, 0.0f, 6.5f}) {
            slab(along - 0.45f, along + 0.45f, -0.12f, 0.06f, -0.45f, 0.45f, gilt);
            slab(along - 0.3f, along + 0.3f, -0.62f, -0.12f, -0.3f, 0.3f, glow);
            slab(along - 0.16f, along + 0.16f, -0.86f, -0.62f, -0.16f, 0.16f, glow);
        }
    }
    static void addShipHull(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int piece, bool furled) {
        const Tomulo::Building::ShipShape& shape = *Tomulo::Building::shipShape(piece);
        const glm::vec3 size = boatSizeMeters(piece);
        auto part = [&](glm::vec3 center, glm::vec3 extent, glm::vec3 tint = glm::vec3(1.0f)) {
            addBoatPart(vertices, indices, size, center, extent, tint);
        };
        const float deck = shape.deck;
        const float beam = shape.beam;
        const float stern = shape.stern;
        const float bow = shape.hullBow;
        const float rail = Tomulo::Building::ShipBulwark;
        Tomulo::World::BoatKind kind = Tomulo::World::BoatKind::Brigantine;
        Tomulo::World::boatKindOf(piece, kind);
        const float draft = Tomulo::World::boatSpec(kind).draft;
        const glm::vec3 iron(0.3f, 0.31f, 0.34f), dark(0.42f), tar(0.5f, 0.42f, 0.38f), canvas(1.4f, 1.38f, 1.25f), black(0.12f);
        // A box from x0 to x1 along, y0 to y1 over the keel, z0 to z1 across (none where it has no size).
        auto slab = [&](float x0, float x1, float y0, float y1, float z0, float z1, glm::vec3 tint) {
            if (x1 - x0 > 1e-3f && y1 - y0 > 1e-3f && z1 - z0 > 1e-3f) {
                part({(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f}, {x1 - x0, y1 - y0, z1 - z0}, tint);
            }
        };
        // The hold under the deck. The hull's layers are cut round it a little outside its walls, floor and ends, which are
        // planks of their own (two faces in one plane would fight for the depth buffer).
        const Tomulo::Building::ShipHold hold = Tomulo::Building::shipHold(piece);
        const float under = deck - Tomulo::Building::ShipDeckPlanks;
        constexpr float lining = 0.03f;
        const float holdAft = hold.aft - lining, holdFore = hold.fore + lining, holdHalf = hold.half + lining, holdFloor = hold.floor - lining;
        // The hull: layers half a meter high, narrower and shorter toward the keel, each with its bow drawn in; whole under
        // the hold, round it above its floor.
        const int layers = static_cast<int>(std::lround(deck / 0.5f));
        for (int i = 0; i < layers; i++) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(layers);
            const float width = beam * (0.42f + 0.58f * std::pow(t, 0.55f));
            const float front = bow * (0.86f + 0.14f * t);
            const float back = stern * (0.9f + 0.1f * t);
            const float y = 0.25f + 0.5f * static_cast<float>(i);
            const glm::vec3 tint = y < draft ? tar : glm::vec3(1.0f);
            // (The top layer stops short of the deck: its top face level with the deck's planks would fight them for the
            // depth buffer, the deck flickering as the view turns.)
            const float short_ = i == layers - 1 ? 0.06f : 0.0f;
            const float y0 = y - 0.25f, y1 = y + 0.25f - short_;
            slab(back, front, y0, std::min(y1, holdFloor), -width, width, tint);
            if (y1 > holdFloor) {
                const float cut = std::max(y0, holdFloor);
                slab(back, holdAft, cut, y1, -width, width, tint);
                slab(holdFore, front, cut, y1, -width, width, tint);
                slab(holdAft, holdFore, cut, y1, holdHalf, width, tint);
                slab(holdAft, holdFore, cut, y1, -width, -holdHalf, tint);
            }
            for (int step = 1; step <= 3; step++) {
                const float x0 = front + 0.35f * static_cast<float>(step - 1);
                part({x0 + 0.175f, y + 0.04f * static_cast<float>(step), 0.0f}, {0.35f, 0.5f + 0.08f * static_cast<float>(step), width * 2.0f * (1.0f - 0.27f * static_cast<float>(step))}, tint);
            }
        }
        // The wale (gilded on a galleon and a man-of-war, with rows of painted ports below), the deck's planks and the bulwark.
        for (float side : {-1.0f, 1.0f}) {
            const float wale = deck - 0.55f;
            part({(bow + stern) * 0.5f, wale, side * (beam + 0.03f)}, {bow - stern - 0.3f, 0.14f, 0.06f}, shape.gilded ? glm::vec3(1.4f, 1.15f, 0.4f) : dark);
            const int ports = static_cast<int>((bow - stern - 6.0f) / 3.2f) + 1;
            for (int row = 0; row < shape.portRows; row++) {
                for (int port = 0; port < ports; port++) {
                    part({3.2f * (static_cast<float>(port) - static_cast<float>(ports - 1) * 0.5f), wale - 0.45f - 0.62f * static_cast<float>(row), side * (beam - 0.2f)},
                         {0.45f, 0.4f, 0.42f}, black);
                }
            }
        }
        // The deck's planks, open at the hatch, a low dark coaming round it but at its fore edge (the stairs come up there).
        const float plank = beam - 0.05f;
        const glm::vec3 deckTint(1.15f);
        slab(stern, hold.hatchAft, under, deck, -plank, plank, deckTint);
        slab(hold.hatchFore, bow, under, deck, -plank, plank, deckTint);
        slab(hold.hatchAft, hold.hatchFore, under, deck, hold.hatchHalf, plank, deckTint);
        slab(hold.hatchAft, hold.hatchFore, under, deck, -plank, -hold.hatchHalf, deckTint);
        slab(hold.hatchAft - 0.08f, hold.hatchAft, deck, deck + 0.06f, -hold.hatchHalf - 0.08f, hold.hatchHalf + 0.08f, dark);
        slab(hold.hatchAft, hold.hatchFore, deck, deck + 0.06f, hold.hatchHalf, hold.hatchHalf + 0.08f, dark);
        slab(hold.hatchAft, hold.hatchFore, deck, deck + 0.06f, -hold.hatchHalf - 0.08f, -hold.hatchHalf, dark);
        // In the hold: its floor, sides and ends planked (a little darker), the stairs, the masts down through it to the floor,
        // the cargo (crates, and barrels with iron hoops) and a lantern hung under the deck at either end.
        const glm::vec3 inside(0.85f), floorTint(0.95f);
        slab(holdAft, holdFore, holdFloor, hold.floor, -holdHalf, holdHalf, floorTint);
        slab(holdAft, holdFore, hold.floor, under, hold.half, holdHalf, inside);
        slab(holdAft, holdFore, hold.floor, under, -holdHalf, -hold.half, inside);
        slab(holdAft, hold.aft, hold.floor, under, -hold.half, hold.half, inside);
        slab(hold.fore, holdFore, hold.floor, under, -hold.half, hold.half, inside);
        const float rise = (deck - hold.floor) / static_cast<float>(hold.steps);
        for (int step = 1; step < hold.steps; step++) {
            const float x1 = hold.hatchFore - hold.tread * static_cast<float>(hold.steps - 1 - step);
            slab(x1 - hold.tread, x1, hold.floor, hold.floor + rise * static_cast<float>(step), -hold.stairHalf, hold.stairHalf, floorTint);
            // (A dark nosing along its front edge, toward the foot of the stairs.)
            slab(x1 - hold.tread, x1 - hold.tread + 0.04f, hold.floor + rise * static_cast<float>(step) - 0.01f, hold.floor + rise * static_cast<float>(step) + 0.01f,
                 -hold.stairHalf - 0.01f, hold.stairHalf + 0.01f, dark);
        }
        {
            const float pillar = shape.mast;
            for (const Tomulo::Building::ShipMast& mast : Tomulo::Building::shipMasts(piece)) {
                if (mast.along > hold.aft && mast.along < hold.fore) {
                    slab(mast.along - pillar, mast.along + pillar, hold.floor, under, -pillar, pillar, glm::vec3(1.0f));
                }
            }
        }
        // The ship's chest (Building::shipChest: the galleon's in its stern castle, the brigantine's in its hold), banded with
        // iron, a lid a little proud of it and a lock at its front.
        if (Tomulo::Building::ShipChest chest; Tomulo::Building::shipChest(piece, chest)) {
            const float top = chest.bottom + chest.height;
            slab(chest.x0, chest.x1, chest.bottom, top - 0.12f, chest.z0, chest.z1, glm::vec3(0.7f, 0.5f, 0.36f));
            slab(chest.x0 - 0.02f, chest.x1 + 0.02f, top - 0.12f, top, chest.z0 - 0.02f, chest.z1 + 0.02f, glm::vec3(0.62f, 0.44f, 0.32f));
            for (float band : {0.25f, 0.75f}) {
                const float z = chest.z0 + (chest.z1 - chest.z0) * band;
                slab(chest.x0 - 0.03f, chest.x1 + 0.03f, chest.bottom, top + 0.01f, z - 0.03f, z + 0.03f, iron);
            }
            const float z = (chest.z0 + chest.z1) * 0.5f;
            slab(chest.x1 + 0.02f, chest.x1 + 0.05f, top - 0.2f, top - 0.08f, z - 0.05f, z + 0.05f, iron);
        }
        for (const Tomulo::Building::ShipCargo& cargo : Tomulo::Building::shipCargo(piece)) {
            const float top = hold.floor + cargo.height;
            if (cargo.barrel) {
                slab(cargo.x0, cargo.x1, hold.floor, top, cargo.z0, cargo.z1, glm::vec3(0.75f, 0.62f, 0.5f));
                for (float hoop : {0.2f, 0.8f}) {
                    const float at = hold.floor + cargo.height * hoop;
                    slab(cargo.x0 - 0.01f, cargo.x1 + 0.01f, at - 0.03f, at + 0.03f, cargo.z0 - 0.01f, cargo.z1 + 0.01f, iron);
                }
            } else {
                slab(cargo.x0, cargo.x1, hold.floor, top, cargo.z0, cargo.z1, glm::vec3(1.0f));
                slab(cargo.x0 - 0.01f, cargo.x1 + 0.01f, top - 0.06f, top + 0.005f, cargo.z0 - 0.01f, cargo.z1 + 0.01f, dark);
                slab(cargo.x0 - 0.01f, cargo.x1 + 0.01f, hold.floor, hold.floor + 0.06f, cargo.z0 - 0.01f, cargo.z1 + 0.01f, dark);
            }
        }
        // (By the sides, out of the way of a head.)
        for (const glm::vec2& lantern : {glm::vec2(hold.aft + 1.6f, hold.half - 0.2f), glm::vec2(hold.fore - 1.6f, -hold.half + 0.2f)}) {
            const float x = lantern.x, z = lantern.y;
            slab(x - 0.02f, x + 0.02f, under - 0.12f, under, z - 0.02f, z + 0.02f, iron);
            slab(x - 0.1f, x + 0.1f, under - 0.37f, under - 0.12f, z - 0.1f, z + 0.1f, iron);
            slab(x - 0.07f, x + 0.07f, under - 0.34f, under - 0.15f, z - 0.07f, z + 0.07f, glm::vec3(1.46f, 0.78f, 0.2f));
        }
        const float gap0 = shape.gap0, gap1 = shape.gap1;
        for (float side : {-1.0f, 1.0f}) {
            for (const glm::vec2& run : {glm::vec2(stern, gap0), glm::vec2(gap1, bow + 0.4f)}) {
                part({(run.x + run.y) * 0.5f, deck + rail * 0.5f, side * (beam - 0.075f)}, {run.y - run.x, rail, 0.15f});
                part({(run.x + run.y) * 0.5f, deck + rail + 0.03f, side * (beam - 0.075f)}, {run.y - run.x, 0.06f, 0.22f}, dark);
            }
        }
        // The bow: its rail closing the bulwark in front, the stem rising over it, and the bowsprit out over the water.
        part({bow + 0.6f, deck + rail * 0.6f, 0.0f}, {0.3f, rail * 1.2f, beam * 1.0f});
        part({bow + 1.0f, deck + 0.4f, 0.0f}, {0.3f, 1.4f, 0.3f});
        {
            const float thickness = shape.bowsprit > 3.0f ? 0.26f : 0.2f;
            part({bow + 1.0f + shape.bowsprit * 0.5f - 0.1f, deck + 0.9f, 0.0f}, {shape.bowsprit, thickness, thickness});
        }
        // The stern: a brigantine's cabin with its windows, a stern castle over the helm with its rail and windows (a galleon's
        // and a man-of-war's), and their forecastle; the lanterns.
        const float cabinEnd = shape.cabinFront;
        const float cabinTop = deck + shape.cabinHeight;
        if (const Tomulo::Building::ShipCabin* castle = Tomulo::Building::shipCabin(piece)) {
            // The stern castle is a cabin (Building::shipCabin): its stern, sides (a hair inside the bulwark's face, not in
            // its plane), roof and front wall round the doorway, planked a little darker inside; the stern windows lit from
            // within too, a dark frame round the doorway, the table and the chest, a lantern under the roof.
            const Tomulo::Building::ShipCabin& cabin = *castle;
            const glm::vec3 wood(1.0f);
            slab(stern, stern + cabin.back, deck, cabinTop, -beam, beam, wood);
            slab(stern + cabin.back, cabinEnd - cabin.wall, deck, cabinTop - cabin.roof, beam - cabin.wall - 0.01f, beam - 0.01f, wood);
            slab(stern + cabin.back, cabinEnd - cabin.wall, deck, cabinTop - cabin.roof, -beam + 0.01f, -beam + cabin.wall + 0.01f, wood);
            slab(stern, cabinEnd, cabinTop - cabin.roof, cabinTop, -beam, beam, wood);
            slab(cabinEnd - cabin.wall, cabinEnd, deck, cabinTop - cabin.roof, -beam + 0.01f, cabin.door0, wood);
            slab(cabinEnd - cabin.wall, cabinEnd, deck, cabinTop - cabin.roof, cabin.door1, beam - 0.01f, wood);
            slab(cabinEnd - cabin.wall, cabinEnd, deck + cabin.doorHeight, cabinTop - cabin.roof, cabin.door0, cabin.door1, wood);
            slab(cabinEnd - 0.02f, cabinEnd + 0.03f, deck, deck + cabin.doorHeight + 0.08f, cabin.door0 - 0.08f, cabin.door0, dark);
            slab(cabinEnd - 0.02f, cabinEnd + 0.03f, deck, deck + cabin.doorHeight + 0.08f, cabin.door1, cabin.door1 + 0.08f, dark);
            slab(cabinEnd - 0.02f, cabinEnd + 0.03f, deck + cabin.doorHeight, deck + cabin.doorHeight + 0.08f, cabin.door0, cabin.door1, dark);
            for (int window = -1; window <= 1; window++) {
                part({stern + cabin.back + 0.02f, (deck + cabinTop) * 0.5f, static_cast<float>(window) * beam * 0.55f}, {0.04f, 0.5f, 0.55f}, glm::vec3(1.4f, 1.2f, 0.6f));
            }
            const float* table = cabin.table;
            slab(table[0], table[1], deck + table[4] - 0.06f, deck + table[4], table[2], table[3], glm::vec3(0.8f));
            slab((table[0] + table[1]) * 0.5f - 0.12f, (table[0] + table[1]) * 0.5f + 0.12f, deck, deck + table[4] - 0.06f, (table[2] + table[3]) * 0.5f - 0.12f,
                 (table[2] + table[3]) * 0.5f + 0.12f, dark);
            // (Its chest: Building::shipChest, drawn below.)
            const float lanternX = (stern + cabinEnd) * 0.5f, lanternZ = -1.8f, ceiling = cabinTop - cabin.roof;
            slab(lanternX - 0.02f, lanternX + 0.02f, ceiling - 0.12f, ceiling, lanternZ - 0.02f, lanternZ + 0.02f, iron);
            slab(lanternX - 0.1f, lanternX + 0.1f, ceiling - 0.37f, ceiling - 0.12f, lanternZ - 0.1f, lanternZ + 0.1f, iron);
            slab(lanternX - 0.07f, lanternX + 0.07f, ceiling - 0.34f, ceiling - 0.15f, lanternZ - 0.07f, lanternZ + 0.07f, glm::vec3(1.46f, 0.78f, 0.2f));
        } else {
            part({(stern + cabinEnd) * 0.5f, (deck + cabinTop) * 0.5f, 0.0f}, {cabinEnd - stern, cabinTop - deck, beam * 2.0f});
        }
        part({(stern + cabinEnd) * 0.5f, cabinTop + 0.03f, 0.0f}, {cabinEnd - stern + 0.1f, 0.06f, beam * 2.0f + 0.1f}, dark);
        for (int window = -1; window <= 1; window++) {
            part({stern - 0.02f, (deck + cabinTop) * 0.5f, static_cast<float>(window) * beam * 0.55f}, {0.04f, 0.5f, 0.55f}, glm::vec3(1.4f, 1.2f, 0.6f));
            part({cabinEnd + 0.02f, deck + (cabinTop - deck) * 0.6f, static_cast<float>(window) * beam * 0.6f}, {0.04f, 0.4f, 0.5f}, glm::vec3(0.25f, 0.3f, 0.35f));
        }
        if (Tomulo::Building::shipCabin(piece) != nullptr) {
            for (float side : {-1.0f, 1.0f}) {
                part({(stern + cabinEnd) * 0.5f, cabinTop + 0.45f, side * (beam - 0.06f)}, {cabinEnd - stern, 0.9f, 0.12f});
            }
            part({stern + 0.06f, cabinTop + 0.45f, 0.0f}, {0.12f, 0.9f, beam * 2.0f});
        }
        if (shape.forecastle > 0.0f) {
            part({(shape.forecastle + bow) * 0.5f, deck + shape.forecastleHeight * 0.5f, 0.0f}, {bow - shape.forecastle + 0.4f, shape.forecastleHeight, beam * 1.9f});
        }
        for (float side : {-1.0f, 1.0f}) {
            part({stern - 0.15f, cabinTop + 0.35f, side * (beam - 0.4f)}, {0.12f, 0.7f, 0.06f}, dark);
            part({stern - 0.2f, cabinTop + 0.55f, side * (beam - 0.4f)}, {0.22f, 0.3f, 0.22f}, glm::vec3(1.4f, 1.15f, 0.5f));
        }
        // The cannons: a carriage on the deck, the barrel run out through its port in the bulwark (dark round it).
        for (int seat = 0; seat < 2 * Tomulo::World::boatSpec(kind).cannons; seat++) {
            const float along = Tomulo::World::boatSeat(kind, seat).x;
            const float side = static_cast<float>(Tomulo::World::boatCannon(kind, seat));
            part({along, deck + 0.27f, side * (beam - 0.6f)}, {0.7f, 0.55f, 0.8f}, glm::vec3(0.7f));
            for (float wheel : {-0.3f, 0.3f}) {
                part({along + wheel, deck + 0.12f, side * (beam - 0.6f)}, {0.08f, 0.24f, 0.24f}, iron);
            }
            part({along, deck + 0.6f, side * (beam - 0.325f)}, {0.26f, 0.26f, 1.35f}, iron);
            part({along, deck + 0.6f, side * (beam + 0.005f)}, {0.5f, 0.45f, 0.02f}, black);
        }
        // The masts, each with its top two thirds of the way up and, lying moored, its yards with the sails furled on them.
        const float thick = shape.mast * 2.0f;
        bool main = true;
        float tallest = 0.0f;
        for (const Tomulo::Building::ShipMast& mast : Tomulo::Building::shipMasts(piece)) {
            tallest = std::max(tallest, mast.height);
        }
        for (const Tomulo::Building::ShipMast& mast : Tomulo::Building::shipMasts(piece)) {
            part({mast.along, deck + mast.height * 0.5f, 0.0f}, {thick, mast.height, thick});
            {
                // Its top, as Building::boatBoxes has it: open aft of the mast over the ladder, a rail round it but there.
                const float x = mast.along, h = Tomulo::Building::ShipTopHalf, notch = Tomulo::Building::ShipTopNotch, m = shape.mast;
                const float topY = deck + mast.height * Tomulo::Building::ShipTopShare + Tomulo::Building::ShipTopThickness * 0.5f;
                const float floorY = topY - Tomulo::Building::ShipTopThickness, railY = topY + Tomulo::Building::ShipTopRail;
                constexpr float rail = 0.06f;
                slab(x - m, x + h, floorY, topY, -h, h, dark);
                for (float side : {-1.0f, 1.0f}) {
                    const float n = side * notch, e = side * h, r = side * (h - rail);
                    slab(x - h, x - m, floorY, topY, std::min(n, e), std::max(n, e), dark);
                    // The rail along either side and aft beside the notch, on posts.
                    slab(x - h, x + h, railY - 0.06f, railY, std::min(r, e), std::max(r, e), dark);
                    slab(x - h, x - h + rail, railY - 0.06f, railY, std::min(n, r), std::max(n, r), dark);
                    for (float post : {-1.0f, 0.0f, 1.0f}) {
                        slab(x + post * (h - rail) - rail * 0.5f, x + post * (h - rail) + rail * 0.5f, topY, railY, std::min(r, e), std::max(r, e), dark);
                    }
                }
                slab(x + h - rail, x + h, railY - 0.06f, railY, -h + rail, h - rail, dark);
                slab(x + h - rail, x + h, topY, railY, -rail * 0.5f, rail * 0.5f, dark);
            }
            const float scale = mast.height / Tomulo::Building::ShipSailMast;
            if (furled) {
                for (const glm::vec2& yard : {glm::vec2(5.0f, 7.2f), glm::vec2(8.6f, 5.6f), glm::vec2(11.1f, 3.8f)}) {
                    part({mast.along, deck + yard.x * scale, 0.0f}, {0.16f, 0.16f, yard.y * scale}, dark);
                    part({mast.along + 0.02f, deck + yard.x * scale + 0.17f, 0.0f}, {0.26f, 0.22f, yard.y * scale * 0.9f}, canvas);
                }
            }
            if (main && mast.height == tallest) {
                // The black flag at the head of the mainmast, flying aft, a pale skull on either face.
                main = false;
                part({mast.along - 0.75f, deck + mast.height - 0.5f, 0.0f}, {1.3f, 0.85f, 0.04f}, black);
                for (float face : {-1.0f, 1.0f}) {
                    part({mast.along - 0.75f, deck + mast.height - 0.45f, face * 0.025f}, {0.3f, 0.28f, 0.01f}, glm::vec3(1.4f, 1.4f, 1.3f));
                    part({mast.along - 0.75f, deck + mast.height - 0.7f, face * 0.025f}, {0.42f, 0.07f, 0.01f}, glm::vec3(1.4f, 1.4f, 1.3f));
                }
            }
        }
        // The ladders (Building::shipLadders): two stiles and rungs a hair off the face each stands against, up the hull's
        // sides at the gangways (from under the water to handholds over the deck), the masts to their tops, the cabin and the
        // forecastle to their roofs.
        for (const Tomulo::Building::ShipLadder& ladder : Tomulo::Building::shipLadders(piece)) {
            const bool hull = ladder.facing >= 2;
            // Across the ladder (u) and out from its face (w), as ranges in the ship's frame.
            const float u0 = hull ? ladder.x0 : ladder.z0, u1 = hull ? ladder.x1 : ladder.z1;
            const float off = hull ? 0.07f : 0.0f, depth = 0.09f;
            float w0 = 0.0f, w1 = 0.0f;
            switch (ladder.facing) {
                case 0: w0 = ladder.x0 + off; w1 = w0 + depth; break;
                case 1: w1 = ladder.x1 - off; w0 = w1 - depth; break;
                case 2: w0 = ladder.z0 + off; w1 = w0 + depth; break;
                default: w1 = ladder.z1 - off; w0 = w1 - depth; break;
            }
            const float bottom = hull ? std::max(ladder.y0, draft - 0.9f) : ladder.y0;
            const float top = hull ? deck + rail + 0.1f : ladder.y1 - 0.05f;
            auto piece_ = [&](float a0, float a1, float y0, float y1, float b0, float b1) {
                if (hull) {
                    slab(a0, a1, y0, y1, b0, b1, glm::vec3(0.85f));
                } else {
                    slab(b0, b1, y0, y1, a0, a1, glm::vec3(0.85f));
                }
            };
            constexpr float stile = 0.07f;
            piece_(u0, u0 + stile, bottom, top, w0, w1);
            piece_(u1 - stile, u1, bottom, top, w0, w1);
            const float rungTop = hull ? deck - 0.1f : ladder.y1 - 0.15f;
            for (float y = bottom + 0.25f; y <= rungTop; y += Tomulo::Building::LadderRungs) {
                piece_(u0 + stile, u1 - stile, y - 0.025f, y + 0.025f, w0 + 0.02f, w1 - 0.02f);
            }
        }
        // The wheel before the helmsman (World::BoatSpec::seatBack behind the middle): its post, the wheel and two spokes.
        const float helm = -Tomulo::World::boatSpec(kind).seatBack + 0.65f;
        part({helm, deck + 0.55f, 0.0f}, {0.14f, 1.1f, 0.14f}, dark);
        part({helm + 0.09f, deck + 1.2f, 0.0f}, {0.05f, 0.95f, 0.08f}, dark);
        part({helm + 0.09f, deck + 1.2f, 0.0f}, {0.05f, 0.08f, 0.95f}, dark);
        for (float edge : {-1.0f, 1.0f}) {
            part({helm + 0.09f, deck + 1.2f + edge * 0.45f, 0.0f}, {0.06f, 0.06f, 0.7f});
            part({helm + 0.09f, deck + 1.2f, edge * 0.45f}, {0.06f, 0.7f, 0.06f});
        }
        if (piece == Tomulo::Terrain::PieceFlyingShip) {
            addShipWings(vertices, indices, piece, shape);
        }
    }
    void Primitives::boatHull(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        boatHullOf(Tomulo::Terrain::PieceBoat, vertices, indices);
    }
    void Primitives::boatHullOf(int piece, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        switch (piece) {
            case Tomulo::Terrain::PieceSkiff: addSkiffHull(vertices, indices); break;
            case Tomulo::Terrain::PieceSloop: addSloopHull(vertices, indices); break;
            case Tomulo::Terrain::PieceLongship: addLongshipHull(vertices, indices); break;
            case Tomulo::Terrain::PieceBrigantine:
            case Tomulo::Terrain::PieceGalleon:
            case Tomulo::Terrain::PieceManOfWar:
            case Tomulo::Terrain::PieceFlyingShip: addShipHull(vertices, indices, piece, false); break;
            default: addBoatHull(vertices, indices); break;
        }
    }
    void Primitives::shipSail(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const glm::vec3 wood(0.45f, 0.3f, 0.18f);
        const glm::vec3 canvas(0.93f, 0.9f, 0.8f);
        // Three square sails, one over another on their yards (for a mast Building::ShipSailMast high: the client scales it),
        // each in bands that belly forward (+X) a little, more in the middle.
        struct Sail {
            float yard, width, bottom, bottomWidth;
        };
        const Sail sails[3] = {{5.0f, 7.2f, 1.9f, 7.0f}, {8.6f, 5.6f, 5.4f, 6.4f}, {11.1f, 3.8f, 8.95f, 4.6f}};
        for (const Sail& sail : sails) {
            addBox(vertices, indices, {0.15f, sail.yard, 0.0f}, {0.16f, 0.16f, sail.width}, white, nullptr, 0.0f, wood);
            const int bands = 4;
            const float band = (sail.yard - 0.1f - sail.bottom) / static_cast<float>(bands);
            for (int i = 0; i < bands; i++) {
                const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(bands);
                const float width = sail.bottomWidth + (sail.width * 0.95f - sail.bottomWidth) * t;
                const float belly = 0.12f + 0.16f * std::sin(3.14159265f * t);
                addBox(vertices, indices, {belly, sail.bottom + band * (static_cast<float>(i) + 0.5f), 0.0f}, {0.04f, band * 1.03f, width}, white, nullptr, 0.0f,
                       canvas * (i % 2 == 0 ? 1.0f : 0.96f));
            }
        }
    }
    void Primitives::boatSail(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const glm::vec3 wood(0.55f, 0.38f, 0.22f);
        const glm::vec3 canvas(0.93f, 0.9f, 0.8f);
        const float gunwale = Tomulo::Building::SloopHullHeight;
        // The boom, aft from the mast over the head of the helmsman sitting under it (1.35 m over the bottom).
        const float boom = gunwale + 0.75f;
        addBox(vertices, indices, {-0.95f, boom, 0.0f}, {1.9f, 0.08f, 0.08f}, white, nullptr, 0.0f, wood);
        // The sail from the boom up the mast, narrowing to its head: bands of canvas, each a little fuller in the middle.
        const int bands = 6;
        const float top = Tomulo::Building::SloopHeight - 0.4f;
        const float bottom = boom + 0.04f;
        const float band = (top - bottom) / static_cast<float>(bands);
        for (int i = 0; i < bands; i++) {
            const float width = 1.85f - 0.27f * static_cast<float>(i);
            const float belly = 0.07f * std::sin(3.14159265f * (static_cast<float>(i) + 0.5f) / static_cast<float>(bands));
            addBox(vertices, indices, {-0.06f - width * 0.5f, bottom + band * (static_cast<float>(i) + 0.5f), belly}, {width, band * 1.02f, 0.03f}, white, nullptr, 0.0f,
                   canvas * (i % 2 == 0 ? 1.0f : 0.96f));
        }
    }
    void Primitives::boatOar(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // In meters, from the oarlock at the origin out along +Z: the handle inboard, the shaft, and the flat blade at the end.
        addWoodBox(vertices, indices, {0.0f, 0.0f, -0.25f}, {0.045f, 0.045f, 0.5f});
        addWoodBox(vertices, indices, {0.0f, 0.0f, 0.55f}, {0.04f, 0.04f, 1.1f});
        addWoodBox(vertices, indices, {0.0f, 0.0f, 1.25f}, {0.16f, 0.025f, 0.4f});
    }
    // a, b, c, d go round the face. The first triangle is counter-clockwise from the outside.
    // uv is four coordinates, one per corner, or null to span the two edges.
    static void addWoodQuad(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec3& tint, const glm::vec2* uv = nullptr) {
        const glm::vec3 edge = glm::cross(b - a, c - a);
        const float length = glm::length(edge);
        if (length < 1.0e-6f) {
            return;
        }
        const glm::vec3 n = edge / length;
        glm::vec2 corner[4];
        if (uv == nullptr) {
            const float u = std::max(0.35f, glm::length(b - a));
            const float v = std::max(0.35f, glm::length(d - a));
            corner[0] = {0.0f, v};
            corner[1] = {u, v};
            corner[2] = {u, 0.0f};
            corner[3] = {0.0f, 0.0f};
        } else {
            corner[0] = uv[0];
            corner[1] = uv[1];
            corner[2] = uv[2];
            corner[3] = uv[3];
        }
        const uint32_t base = static_cast<uint32_t>(vertices.size());
        const glm::vec3 point[4] = {a, b, c, d};
        for (int i = 0; i < 4; i++) {
            vertices.push_back({point[i], tint, corner[i], n});
        }
        for (uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u}) {
            indices.push_back(base + index);
        }
    }
    // A wedge in the unit cube. The sharp edge is the eave (local -Z, the bottom of the box) and the thick end is the
    // ridge (local +Z). shift pushes a copy out along the slope so the boards sit proud of the one under them.
    static void addRoofWedge(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, float x0, float x1, const glm::vec3& shift, const glm::vec3& tint) {
        auto p = [&](float x, float y, float z) { return glm::vec3(x, y, z) + shift; };
        const glm::vec3 e0 = p(x0, -0.5f, -0.5f);
        const glm::vec3 e1 = p(x1, -0.5f, -0.5f);
        const glm::vec3 r0 = p(x0, 0.52f, 0.52f);
        const glm::vec3 r1 = p(x1, 0.52f, 0.52f);
        const glm::vec3 b0 = p(x0, -0.5f, 0.52f);
        const glm::vec3 b1 = p(x1, -0.5f, 0.52f);
        addWoodQuad(vertices, indices, e0, r0, r1, e1, tint);
        addWoodQuad(vertices, indices, e0, e1, b1, b0, tint);
        addWoodQuad(vertices, indices, b0, b1, r1, r0, tint);
        addWoodQuad(vertices, indices, e0, b0, r0, e0, tint);
        addWoodQuad(vertices, indices, e1, r1, b1, e1, tint);
    }
    void Primitives::roof(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec3 shadow(0.72f, 0.72f, 0.72f);
        addRoofWedge(vertices, indices, -0.5f, 0.5f, glm::vec3(0.0f), shadow);
        // Out along the slope (up, and back toward the eave). About two centimetres once the box is scaled.
        const glm::vec3 proud = glm::normalize(glm::vec3(0.0f, 1.0f, -1.0f)) * 0.03f;
        for (int i = 0; i < 4; i++) {
            const float x0 = -0.5f + static_cast<float>(i) * 0.25f + 0.012f;
            const float x1 = x0 + 0.25f - 0.024f;
            addRoofWedge(vertices, indices, x0, x1, proud, glm::vec3(1.0f));
        }
    }
    void Primitives::gable(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // The box is StairRise + 0.12 tall. The slope uses the rise; the extra 0.12 reaches down to the wall top.
        const float rise = Tomulo::Building::StairRise;
        const float extra = 0.12f;
        const float lowTop = -0.5f + extra / (rise + extra);
        auto topAt = [&](float z) {
            const float t = z + 0.5f;
            return lowTop + (0.5f - lowTop) * t;
        };
        constexpr int boards = 4;
        for (int i = 0; i < boards; i++) {
            const float z0 = -0.5f + static_cast<float>(i) / static_cast<float>(boards);
            const float z1 = -0.5f + static_cast<float>(i + 1) / static_cast<float>(boards);
            const float y0 = topAt(z0);
            const float y1 = topAt(z1);
            const glm::vec3 tint = (i % 2) == 0 ? glm::vec3(1.0f) : glm::vec3(0.86f, 0.86f, 0.86f);
            const glm::vec3 a(-0.5f, -0.5f, z0);
            const glm::vec3 b(0.5f, -0.5f, z0);
            const glm::vec3 c(0.5f, -0.5f, z1);
            const glm::vec3 d(-0.5f, -0.5f, z1);
            const glm::vec3 e(-0.5f, y0, z0);
            const glm::vec3 f(0.5f, y0, z0);
            const glm::vec3 g(0.5f, y1, z1);
            const glm::vec3 h(-0.5f, y1, z1);
            addWoodQuad(vertices, indices, a, d, c, b, tint);
            addWoodQuad(vertices, indices, e, h, g, f, tint);
            if (i == 0) {
                addWoodQuad(vertices, indices, a, e, f, b, tint);
            }
            if (i + 1 == boards) {
                addWoodQuad(vertices, indices, d, c, g, h, tint);
            }
            addWoodQuad(vertices, indices, a, d, h, e, tint);
            addWoodQuad(vertices, indices, b, f, g, c, tint);
        }
    }
    void Primitives::gableEnd(int width, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // One closed board. The box runs from the wall top to the peak. The roof line goes from each eave to the
        // peak; under the wall the board reaches the top of the logs, and under the overhang it stops at the eave.
        const int courses = (width + 1) / 2;
        const float span = static_cast<float>(courses * 2);
        const float height = static_cast<float>(courses) * Tomulo::Building::StairRise + 0.12f;
        const float eave = -0.5f + 0.12f / height;
        const float wall = (static_cast<float>(width) * 0.5f) / span;
        auto halfAt = [&](float y) {
            return 0.5f * (0.5f - y) / (0.5f - eave);
        };
        auto band = [&](float xL0, float xR0, float y0, float xL1, float xR1, float y1, const glm::vec3& tint, bool capBottom) {
            const glm::vec3 af(xL0, y0, 0.5f);
            const glm::vec3 bf(xR0, y0, 0.5f);
            const glm::vec3 cf(xR1, y1, 0.5f);
            const glm::vec3 df(xL1, y1, 0.5f);
            const glm::vec3 ab(xL0, y0, -0.5f);
            const glm::vec3 bb(xR0, y0, -0.5f);
            const glm::vec3 cb(xR1, y1, -0.5f);
            const glm::vec3 db(xL1, y1, -0.5f);
            addWoodQuad(vertices, indices, af, bf, cf, df, tint);
            addWoodQuad(vertices, indices, ab, db, cb, bb, tint);
            addWoodQuad(vertices, indices, af, df, db, ab, tint);
            addWoodQuad(vertices, indices, bf, bb, cb, cf, tint);
            if (capBottom) {
                addWoodQuad(vertices, indices, af, ab, bb, bf, tint);
            }
        };
        band(-wall, wall, -0.5f, -wall, wall, eave, glm::vec3(0.92f, 0.90f, 0.84f), true);
        constexpr int bands = 8;
        for (int i = 0; i < bands; i++) {
            const float y0 = eave + (0.5f - eave) * (static_cast<float>(i) / static_cast<float>(bands));
            const float y1 = eave + (0.5f - eave) * (static_cast<float>(i + 1) / static_cast<float>(bands));
            const glm::vec3 tint = (i % 2) == 0 ? glm::vec3(1.0f) : glm::vec3(0.86f, 0.82f, 0.74f);
            band(-halfAt(y0), halfAt(y0), y0, -halfAt(y1), halfAt(y1), y1, tint, false);
        }
        // The underside of the overhang, from the wall out to the eave. The slope above it is already closed.
        const glm::vec3 lip(0.90f, 0.88f, 0.80f);
        addWoodQuad(vertices, indices, glm::vec3(-0.5f, eave, 0.5f), glm::vec3(-0.5f, eave, -0.5f), glm::vec3(-wall, eave, -0.5f), glm::vec3(-wall, eave, 0.5f), lip);
        addWoodQuad(vertices, indices, glm::vec3(wall, eave, 0.5f), glm::vec3(wall, eave, -0.5f), glm::vec3(0.5f, eave, -0.5f), glm::vec3(0.5f, eave, 0.5f), lip);
    }
    // A solid roof board in the unit cube. The eave is the sharp edge at local -Z, on the bottom of the box, and
    // the board thickens toward local +Z, where it meets the next course. Bands lie flush, so the slope has no
    // gaps and the ends of a stack of courses close the gable. A copy pitched 180 degrees is the other half of
    // the square under an upper course.
    static void addSolidRoof(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool turned) {
        // Turned upside down, a local point (y, z) on an end lands where an upright board has (-y, -z) (a 180 degree
        // roll also moves the end to the other side, which is the across-flip again), so both axes of the map flip.
        const float flip = turned ? -1.0f : 1.0f;
        constexpr int bands = 4;
        const float x0 = -0.5f;
        const float x1 = 0.5f;
        for (int i = 0; i < bands; i++) {
            const float z0 = -0.5f + static_cast<float>(i) / static_cast<float>(bands);
            const float z1 = -0.5f + static_cast<float>(i + 1) / static_cast<float>(bands);
            const float y0 = z0;
            const float y1 = z1;
            const glm::vec3 tint = (i % 2) == 0 ? glm::vec3(1.0f) : glm::vec3(0.88f, 0.84f, 0.76f);
            const glm::vec3 s0(x0, y0, z0);
            const glm::vec3 s1(x1, y0, z0);
            const glm::vec3 s2(x1, y1, z1);
            const glm::vec3 s3(x0, y1, z1);
            const glm::vec3 u0(x0, -0.5f, z0);
            const glm::vec3 u1(x1, -0.5f, z0);
            const glm::vec3 u2(x1, -0.5f, z1);
            const glm::vec3 u3(x0, -0.5f, z1);
            addWoodQuad(vertices, indices, s0, s3, s2, s1, tint);
            addWoodQuad(vertices, indices, u0, u1, u2, u3, tint);
            addWoodQuad(vertices, indices, u0, s0, s1, u1, tint);
            addWoodQuad(vertices, indices, u3, u2, s2, s3, tint);
            // The ends are the gable. Grain matches a wall: across with the run of the slope, up the same way on
            // both ends. The +X end is seen from the other side, so its across-axis is flipped or the two slopes
            // of one gable would show the picture turned. The first band is a triangle (the eave is sharp).
            // The wood pictures are four planks with the gaps at v = 0, 0.25, 0.5, 0.75. A board's end is two
            // planks tall, centred on a gap: stacked courses carry the plank lines on, and the pitch-180 copy that
            // fills the other half of a square (its end turned upside down) puts its gaps on the same lines.
            // Untinted, so the gable is one even wall and not the stripes of the slope's bands.
            auto cap = [&](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, float alongZ) {
                const glm::vec2 uv[4] = {
                    {flip * alongZ * p0.z + 0.5f, -0.5f * flip * p0.y},
                    {flip * alongZ * p1.z + 0.5f, -0.5f * flip * p1.y},
                    {flip * alongZ * p2.z + 0.5f, -0.5f * flip * p2.y},
                    {flip * alongZ * p3.z + 0.5f, -0.5f * flip * p3.y},
                };
                addWoodQuad(vertices, indices, p0, p1, p2, p3, glm::vec3(1.0f), uv);
            };
            cap(u0, u3, s3, s0, 1.0f);
            if (i == 0) {
                cap(u2, u1, s2, u1, -1.0f);
            } else {
                cap(u1, s1, s2, u2, -1.0f);
            }
        }
    }
    void Primitives::woodForm(int form, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool turned) {
        vertices.clear();
        indices.clear();
        auto box = [&](glm::vec3 center, glm::vec3 size) {
            addWoodBox(vertices, indices, center, size);
        };
        auto tinted = [&](glm::vec3 center, glm::vec3 size, glm::vec3 tint) {
            addWoodBox(vertices, indices, center, size, glm::vec3(1.0f), tint);
        };
        const glm::vec3 iron(0.42f, 0.43f, 0.46f);
        switch (form) {
            case Tomulo::Terrain::PiecePlank:
                for (int i = 0; i < 3; i++) {
                    box({-0.33f + 0.33f * static_cast<float>(i), 0.0f, 0.0f}, {0.30f, 0.9f, 1.0f});
                }
                break;
            case Tomulo::Terrain::PieceBeam:
                box({0.0f, 0.0f, 0.0f}, {1.0f, 0.7f, 0.7f});
                box({-0.38f, 0.0f, 0.0f}, {0.08f, 0.86f, 0.86f});
                box({0.38f, 0.0f, 0.0f}, {0.08f, 0.86f, 0.86f});
                break;
            case Tomulo::Terrain::PieceWall:
                // Four upright boards. The wall is a storey tall (Building::StoreyHeight, 3.25 m, where it once was 2 m):
                // the grain repeats that much more up the boards so it looks as fine as on the other pieces.
                for (int i = 0; i < 4; i++) {
                    addWoodBox(vertices, indices, {-0.375f + 0.25f * static_cast<float>(i), 0.0f, 0.0f}, {0.22f, 1.0f, 0.85f}, {1.0f, Tomulo::Building::StoreyHeight / 2.0f, 1.0f});
                }
                break;
            case Tomulo::Terrain::PieceStairs:
                // Building::StairSteps steps rising toward +Z, the same boxes players walk on (World::stairBoxes).
                for (int i = 0; i < Tomulo::Building::StairSteps; i++) {
                    const float n = static_cast<float>(Tomulo::Building::StairSteps);
                    const float z0 = -0.5f + static_cast<float>(i) / n;
                    const float top = -0.5f + static_cast<float>(i + 1) / n;
                    box({0.0f, (top - 0.5f) * 0.5f, z0 + 0.5f / n}, {1.0f, top + 0.5f, 1.0f / n});
                }
                break;
            case Tomulo::Terrain::PieceLadder: {
                // Two stiles the whole height and the rungs between them every Building::LadderRungs, in the unit cube the
                // asset (LadderWidth x StoreyHeight x LadderDepth) scales: so many centimetres of each, measured in it.
                const glm::vec3 size(Tomulo::Building::LadderWidth, Tomulo::Building::StoreyHeight, Tomulo::Building::LadderDepth);
                const float stile = 0.07f / size.x;
                for (float side : {-1.0f, 1.0f}) {
                    addWoodBox(vertices, indices, {side * (0.5f - stile * 0.5f), 0.0f, 0.0f}, {stile, 1.0f, 1.0f}, {1.0f, size.y / 2.0f, 1.0f});
                }
                const int rungs = static_cast<int>(std::lround(size.y / Tomulo::Building::LadderRungs));
                for (int i = 0; i < rungs; i++) {
                    const float y = (static_cast<float>(i) + 0.5f) / static_cast<float>(rungs) - 0.5f;
                    box({0.0f, y, 0.0f}, {1.0f - 2.0f * stile, 0.05f / size.y, 0.05f / size.z});
                }
                break;
            }
            case Tomulo::Terrain::PieceFence:
                for (float side : {-1.0f, 1.0f}) {
                    box({side * 0.38f, 0.0f, 0.0f}, {0.16f, 1.0f, 0.7f});
                }
                box({0.0f, 0.22f, 0.0f}, {0.76f, 0.12f, 0.42f});
                box({0.0f, -0.22f, 0.0f}, {0.76f, 0.12f, 0.42f});
                break;
            case Tomulo::Terrain::PieceDoor:
                doorFrame(vertices, indices);
                {
                    // The leaf, closed, in the door's unit cube.
                    std::vector<Vertex> leafVertices;
                    std::vector<uint32_t> leafIndices;
                    doorLeafParts(leafVertices, leafIndices, doorLeafCenterUnit(), doorLeafSizeUnit(), DoorUv);
                    const uint32_t base = static_cast<uint32_t>(vertices.size());
                    vertices.insert(vertices.end(), leafVertices.begin(), leafVertices.end());
                    for (uint32_t index : leafIndices) {
                        indices.push_back(base + index);
                    }
                }
                break;
            case Tomulo::Terrain::PieceFenceGate:
                gateFrame(vertices, indices);
                {
                    // The leaf, closed, in the gate's unit cube.
                    std::vector<Vertex> leafVertices;
                    std::vector<uint32_t> leafIndices;
                    gateLeafParts(leafVertices, leafIndices, gateLeafCenterUnit(), gateLeafSizeUnit(), GateUv);
                    const uint32_t base = static_cast<uint32_t>(vertices.size());
                    vertices.insert(vertices.end(), leafVertices.begin(), leafVertices.end());
                    for (uint32_t index : leafIndices) {
                        indices.push_back(base + index);
                    }
                }
                break;
            case Tomulo::Terrain::PieceShelf:
                box({0.0f, 0.36f, 0.05f}, {1.0f, 0.08f, 0.9f});
                box({0.0f, -0.12f, 0.0f}, {0.92f, 0.08f, 0.75f});
                box({-0.42f, 0.05f, 0.0f}, {0.08f, 0.85f, 0.7f});
                box({0.42f, 0.05f, 0.0f}, {0.08f, 0.85f, 0.7f});
                break;
            case Tomulo::Terrain::PieceStool:
                box({0.0f, 0.32f, 0.0f}, {0.9f, 0.14f, 0.9f});
                for (float sideX : {-1.0f, 1.0f}) {
                    for (float sideZ : {-1.0f, 1.0f}) {
                        box({sideX * 0.32f, -0.12f, sideZ * 0.32f}, {0.12f, 0.74f, 0.12f});
                    }
                }
                break;
            case Tomulo::Terrain::PieceCrate:
                box({0.0f, -0.42f, 0.0f}, {0.92f, 0.1f, 0.92f});
                box({0.0f, 0.4f, 0.0f}, {0.96f, 0.12f, 0.96f});
                for (float side : {-1.0f, 1.0f}) {
                    box({side * 0.4f, 0.0f, 0.0f}, {0.08f, 0.72f, 0.84f});
                    box({0.0f, 0.0f, side * 0.4f}, {0.84f, 0.72f, 0.08f});
                    box({side * 0.42f, 0.0f, 0.42f}, {0.12f, 0.9f, 0.12f});
                    box({side * 0.42f, 0.0f, -0.42f}, {0.12f, 0.9f, 0.12f});
                }
                break;
            case Tomulo::Terrain::PieceChest:
                // A body, a lid that sticks out a little over it, corner posts, and a latch at the front (+z).
                box({0.0f, -0.12f, 0.0f}, {0.94f, 0.74f, 0.92f});
                box({0.0f, 0.36f, 0.0f}, {1.0f, 0.26f, 1.0f});
                box({0.0f, 0.22f, 0.0f}, {0.96f, 0.035f, 0.95f});
                for (float sideX : {-1.0f, 1.0f}) {
                    for (float sideZ : {-1.0f, 1.0f}) {
                        box({sideX * 0.46f, -0.08f, sideZ * 0.45f}, {0.09f, 0.84f, 0.11f});
                    }
                }
                box({0.0f, 0.18f, 0.51f}, {0.14f, 0.22f, 0.04f});
                box({0.0f, -0.44f, 0.0f}, {0.98f, 0.1f, 0.98f});
                break;
            case Tomulo::Terrain::PiecePillar:
                box({0.0f, -0.42f, 0.0f}, {0.95f, 0.16f, 0.95f});
                box({0.0f, 0.42f, 0.0f}, {0.85f, 0.16f, 0.85f});
                box({0.0f, 0.0f, 0.0f}, {0.42f, 0.7f, 0.42f});
                break;
            case Tomulo::Terrain::PieceTable:
                // A top on four legs, with a rail under the top all round.
                box({0.0f, 0.45f, 0.0f}, {1.0f, 0.1f, 1.0f});
                for (float sideX : {-1.0f, 1.0f}) {
                    for (float sideZ : {-1.0f, 1.0f}) {
                        box({sideX * 0.44f, -0.05f, sideZ * 0.42f}, {0.07f, 0.9f, 0.1f});
                    }
                    box({sideX * 0.44f, 0.33f, 0.0f}, {0.04f, 0.14f, 0.74f});
                }
                for (float sideZ : {-1.0f, 1.0f}) {
                    box({0.0f, 0.33f, sideZ * 0.42f}, {0.82f, 0.14f, 0.06f});
                }
                break;
            case Tomulo::Terrain::PieceBench:
                // A thick seat on two trestle ends joined by a stretcher.
                box({0.0f, 0.39f, 0.0f}, {1.0f, 0.22f, 1.0f});
                for (float side : {-1.0f, 1.0f}) {
                    box({side * 0.38f, -0.11f, 0.0f}, {0.06f, 0.78f, 0.8f});
                    box({side * 0.38f, -0.46f, 0.0f}, {0.1f, 0.08f, 1.0f});
                }
                box({0.0f, -0.1f, 0.0f}, {0.76f, 0.12f, 0.25f});
                break;
            case Tomulo::Terrain::PieceBed:
                // A wooden frame (a tall headboard at -z, a low footboard), a mattress, a leather cover and a feather pillow.
                box({0.0f, 0.0f, -0.48f}, {1.0f, 1.0f, 0.04f});
                box({0.0f, -0.2f, 0.48f}, {1.0f, 0.6f, 0.04f});
                for (float side : {-1.0f, 1.0f}) {
                    box({side * 0.46f, -0.14f, 0.0f}, {0.08f, 0.36f, 0.92f});
                }
                box({0.0f, -0.2f, 0.0f}, {0.84f, 0.1f, 0.92f});
                tinted({0.0f, 0.02f, 0.0f}, {0.86f, 0.34f, 0.9f}, glm::vec3(0.95f, 0.93f, 0.88f));
                tinted({0.0f, 0.04f, 0.15f}, {0.9f, 0.32f, 0.6f}, glm::vec3(0.72f, 0.45f, 0.27f));
                tinted({0.0f, 0.24f, -0.35f}, {0.66f, 0.12f, 0.16f}, glm::vec3(1.0f, 1.0f, 0.98f));
                break;
            case Tomulo::Terrain::PieceWindow: {
                // Wall-sized (Building::StoreyHeight): boards under a sill at 0.9 m and over the opening from 2.5 m, posts at the
                // sides, and a cross of glazing bars in the opening. The glass is see-through, so it is its own object
                // (windowGlass); the box still stops you.
                const glm::vec3 uv(1.0f, Tomulo::Building::StoreyHeight / 2.0f, 1.0f);
                const float sill = windowSill();
                const float lintel = windowLintel();
                for (float side : {-1.0f, 1.0f}) {
                    addWoodBox(vertices, indices, {side * 0.44f, 0.0f, 0.0f}, {0.12f, 1.0f, 1.0f}, uv);
                }
                addWoodBox(vertices, indices, {0.0f, (sill - 0.5f) * 0.5f, 0.0f}, {0.76f, sill + 0.5f, 0.85f}, uv);
                addWoodBox(vertices, indices, {0.0f, (lintel + 0.5f) * 0.5f, 0.0f}, {0.76f, 0.5f - lintel, 0.85f}, uv);
                addWoodBox(vertices, indices, {0.0f, sill + 0.006f, 0.15f}, {0.86f, 0.012f, 1.3f}, uv);
                addWoodBox(vertices, indices, {0.0f, lintel - 0.006f, 0.0f}, {0.8f, 0.012f, 1.0f}, uv);
                addWoodBox(vertices, indices, {0.0f, (sill + lintel) * 0.5f, 0.0f}, {0.05f, lintel - sill, 0.3f}, uv);
                addWoodBox(vertices, indices, {0.0f, (sill + lintel) * 0.5f, 0.0f}, {0.76f, 0.012f, 0.3f}, uv);
                break;
            }
            case Tomulo::Terrain::PieceBarrel:
                // Staves bulging in the middle (three boxes crossed make it round), a lid, and two iron hoops.
                box({0.0f, 0.0f, 0.0f}, {0.86f, 1.0f, 0.86f});
                box({0.0f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.68f});
                box({0.0f, 0.0f, 0.0f}, {0.68f, 0.8f, 1.0f});
                box({0.0f, 0.49f, 0.0f}, {0.74f, 0.03f, 0.74f});
                for (float y : {-0.3f, 0.3f}) {
                    tinted({0.0f, y, 0.0f}, {0.9f, 0.07f, 0.9f}, iron);
                    tinted({0.0f, y, 0.0f}, {1.0f, 0.07f, 0.72f}, iron);
                    tinted({0.0f, y, 0.0f}, {0.72f, 0.07f, 1.0f}, iron);
                }
                break;
            case Tomulo::Terrain::PieceSculptTable:
                // A thick top, four square legs and a shelf low down between them.
                box({0.0f, 0.42f, 0.0f}, {1.0f, 0.16f, 1.0f});
                for (float sideX : {-1.0f, 1.0f}) {
                    for (float sideZ : {-1.0f, 1.0f}) {
                        box({sideX * 0.43f, -0.08f, sideZ * 0.43f}, {0.1f, 0.84f, 0.1f});
                    }
                }
                box({0.0f, -0.32f, 0.0f}, {0.9f, 0.06f, 0.9f});
                break;
            case Tomulo::Terrain::PieceNoticeBoard:
                // Two posts, a board between them under a little roof, and three notices pinned to its front (+Z).
                for (float side : {-1.0f, 1.0f}) {
                    box({side * 0.45f, 0.0f, 0.0f}, {0.1f, 1.0f, 0.5f});
                }
                box({0.0f, 0.18f, 0.0f}, {0.82f, 0.5f, 0.35f});
                box({0.0f, 0.47f, 0.0f}, {1.0f, 0.06f, 1.0f});
                tinted({-0.22f, 0.26f, 0.19f}, {0.2f, 0.16f, 0.02f}, glm::vec3(0.96f, 0.93f, 0.84f));
                tinted({0.04f, 0.12f, 0.19f}, {0.18f, 0.14f, 0.02f}, glm::vec3(0.93f, 0.9f, 0.8f));
                tinted({0.25f, 0.27f, 0.19f}, {0.16f, 0.18f, 0.02f}, glm::vec3(0.97f, 0.95f, 0.88f));
                break;
            case Tomulo::Terrain::PieceBoat:
                // The hull (boatHull), and its two oars lying inside along the bottom, blades to the bow.
                addBoatHull(vertices, indices);
                for (float side : {-1.0f, 1.0f}) {
                    box({-0.05f, -0.08f, side * 0.22f}, {0.8f, 0.06f, 0.07f});
                    box({0.38f, -0.08f, side * 0.22f}, {0.14f, 0.05f, 0.2f});
                }
                break;
            case Tomulo::Terrain::PieceSkiff:
                // Its hull (boatHullOf), and the oars shipped along the sides past the well, blades to the bow.
                addSkiffHull(vertices, indices);
                for (float side : {-1.0f, 1.0f}) {
                    box({-0.05f, -0.1f, side * 0.34f}, {0.8f, 0.05f, 0.06f});
                    box({0.36f, -0.1f, side * 0.34f}, {0.13f, 0.04f, 0.16f});
                }
                break;
            case Tomulo::Terrain::PieceSloop: {
                // Its hull and mast, the boom lowered on the thwarts with the sail furled along it, and the sweeps in the bottom.
                addSloopHull(vertices, indices);
                const glm::vec3 size = boatSizeMeters(Tomulo::Terrain::PieceSloop);
                const float h = Tomulo::Building::SloopHullHeight;
                addBoatPart(vertices, indices, size, {-0.4f, h + 0.28f, 0.0f}, {1.9f, 0.08f, 0.08f});
                addBoatPart(vertices, indices, size, {-0.45f, h + 0.37f, 0.0f}, {1.75f, 0.12f, 0.15f}, glm::vec3(1.35f, 1.3f, 1.15f));
                for (float side : {-1.0f, 1.0f}) {
                    addBoatPart(vertices, indices, size, {-0.3f, 0.26f, side * 0.4f}, {1.8f, 0.05f, 0.07f});
                }
                break;
            }
            case Tomulo::Terrain::PieceBrigantine:
            case Tomulo::Terrain::PieceGalleon:
            case Tomulo::Terrain::PieceManOfWar:
            case Tomulo::Terrain::PieceFlyingShip:
                // Lying moored: the sails furled on their yards.
                addShipHull(vertices, indices, form, true);
                break;
            case Tomulo::Terrain::PieceLongship: {
                // Its hull, and the six oars shipped inboard along the benches.
                addLongshipHull(vertices, indices);
                const glm::vec3 size = boatSizeMeters(Tomulo::Terrain::PieceLongship);
                for (float side : {-1.0f, 1.0f}) {
                    for (float along : {-1.2f, 1.0f}) {
                        addBoatPart(vertices, indices, size, {along, 0.33f + (along > 0.0f ? 0.05f : 0.0f), side * 0.45f}, {2.4f, 0.05f, 0.07f});
                    }
                }
                break;
            }
            case Tomulo::Terrain::PieceRoof:
                addSolidRoof(vertices, indices, turned);
                break;
            case Tomulo::Terrain::PieceCloner: {
                // A wooden cabinet with an iron band and a front plate, under a clear chamber of glassy posts and a
                // lid, and a small sculpture-like block inside it.
                const glm::vec3 metal(0.55f, 0.57f, 0.62f);
                const glm::vec3 glass(0.62f, 0.85f, 0.95f);
                box({0.0f, -0.2f, 0.0f}, {1.0f, 0.6f, 1.0f});
                tinted({0.0f, 0.06f, 0.0f}, {1.02f, 0.06f, 1.02f}, metal);
                tinted({0.0f, -0.22f, 0.505f}, {0.5f, 0.3f, 0.02f}, metal);
                tinted({0.16f, -0.12f, 0.52f}, {0.08f, 0.08f, 0.02f}, glm::vec3(0.3f, 0.9f, 0.4f));
                for (float sideX : {-1.0f, 1.0f}) {
                    for (float sideZ : {-1.0f, 1.0f}) {
                        tinted({sideX * 0.44f, 0.27f, sideZ * 0.44f}, {0.08f, 0.38f, 0.08f}, glass);
                    }
                }
                tinted({0.0f, 0.22f, 0.0f}, {0.3f, 0.26f, 0.3f}, glm::vec3(0.8f, 0.7f, 0.55f));
                box({0.0f, 0.48f, 0.0f}, {1.0f, 0.06f, 1.0f});
                break;
            }
            case Tomulo::Terrain::PieceDismantler: {
                // A workbench on four legs, an iron hopper on top, a round saw blade at its front and two iron jaws.
                const glm::vec3 metal(0.5f, 0.52f, 0.56f);
                box({0.0f, -0.02f, 0.0f}, {1.0f, 0.14f, 1.0f});
                for (float sideX : {-1.0f, 1.0f}) {
                    for (float sideZ : {-1.0f, 1.0f}) {
                        box({sideX * 0.44f, -0.28f, sideZ * 0.42f}, {0.1f, 0.44f, 0.12f});
                    }
                }
                tinted({-0.18f, 0.22f, -0.05f}, {0.42f, 0.32f, 0.6f}, metal);
                tinted({-0.18f, 0.4f, -0.05f}, {0.52f, 0.05f, 0.72f}, metal);
                tinted({0.28f, 0.2f, 0.1f}, {0.36f, 0.3f, 0.03f}, glm::vec3(0.78f, 0.8f, 0.84f));
                tinted({0.28f, 0.2f, 0.1f}, {0.26f, 0.38f, 0.035f}, glm::vec3(0.78f, 0.8f, 0.84f));
                for (float side : {-1.0f, 1.0f}) {
                    tinted({0.28f + side * 0.2f, 0.1f, -0.3f}, {0.06f, 0.12f, 0.2f}, glm::vec3(0.35f, 0.36f, 0.4f));
                }
                break;
            }
            case Tomulo::Terrain::PieceLantern:
                // A wooden base and roof on four corner posts, an iron cap with a ring, and a flame inside (the glass is clear).
                box({0.0f, -0.44f, 0.0f}, {1.0f, 0.12f, 1.0f});
                box({0.0f, 0.32f, 0.0f}, {1.0f, 0.1f, 1.0f});
                for (float sideX : {-1.0f, 1.0f}) {
                    for (float sideZ : {-1.0f, 1.0f}) {
                        box({sideX * 0.43f, -0.06f, sideZ * 0.43f}, {0.14f, 0.66f, 0.14f});
                    }
                }
                tinted({0.0f, 0.41f, 0.0f}, {0.56f, 0.08f, 0.56f}, iron);
                tinted({0.0f, 0.475f, 0.0f}, {0.34f, 0.05f, 0.1f}, iron);
                tinted({0.0f, -0.31f, 0.0f}, {0.22f, 0.14f, 0.22f}, glm::vec3(0.16f, 0.15f, 0.15f));
                tinted({0.0f, -0.17f, 0.0f}, {0.24f, 0.16f, 0.24f}, glm::vec3(1.46f, 0.55f, 0.12f));
                tinted({0.0f, -0.04f, 0.0f}, {0.16f, 0.14f, 0.16f}, glm::vec3(1.46f, 0.78f, 0.20f));
                tinted({0.0f, 0.06f, 0.0f}, {0.08f, 0.1f, 0.08f}, glm::vec3(1.46f, 0.95f, 0.60f));
                break;
            case Tomulo::Terrain::PiecePlanterBox:
                // A shallow open box of soil: a base, four low sides, corner posts and a tinted soil fill.
                box({0.0f, -0.38f, 0.0f}, {0.92f, 0.14f, 0.92f});
                box({0.0f, -0.1f, 0.44f}, {0.92f, 0.5f, 0.08f});
                box({0.0f, -0.1f, -0.44f}, {0.92f, 0.5f, 0.08f});
                box({0.44f, -0.1f, 0.0f}, {0.08f, 0.5f, 0.92f});
                box({-0.44f, -0.1f, 0.0f}, {0.08f, 0.5f, 0.92f});
                tinted({0.0f, 0.02f, 0.0f}, {0.76f, 0.2f, 0.76f}, glm::vec3(0.34f, 0.24f, 0.16f));
                break;
            case Tomulo::Terrain::PieceBookshelf:
                // Two side panels and a back around three shelves, with books tinted on two of them.
                for (float side : {-1.0f, 1.0f}) {
                    box({side * 0.46f, 0.0f, 0.0f}, {0.08f, 1.0f, 0.3f});
                }
                box({0.0f, 0.0f, -0.14f}, {0.84f, 1.0f, 0.04f});
                for (float level : {-0.3f, 0.1f, 0.5f}) {
                    box({0.0f, level, 0.0f}, {0.84f, 0.05f, 0.28f});
                }
                tinted({-0.15f, -0.12f, 0.0f}, {0.5f, 0.3f, 0.22f}, glm::vec3(0.6f, 0.2f, 0.2f));
                tinted({0.18f, 0.28f, 0.0f}, {0.4f, 0.3f, 0.22f}, glm::vec3(0.2f, 0.35f, 0.5f));
                break;
            case Tomulo::Terrain::PieceSign:
                // A post rising from the ground and a board near the top; the board's front face (local +Z) is
                // where the text goes (Application::updateSigns draws it there, just in front of this mesh).
                box({0.0f, -0.18f, 0.0f}, {0.18f, 0.82f, 0.18f});
                box({0.0f, 0.35f, 0.0f}, {1.0f, 0.42f, 1.0f});
                break;
            case Tomulo::Terrain::PieceStall: {
                // A counter at the front (+z) on four posts, wares on it, and a striped awning that steps down toward the
                // buyer and hangs a little over the edge.
                box({0.0f, -0.31f, 0.14f}, {0.96f, 0.38f, 0.62f});
                box({0.0f, -0.115f, 0.16f}, {1.0f, 0.03f, 0.68f});
                for (float side : {-1.0f, 1.0f}) {
                    box({side * 0.47f, -0.04f, 0.42f}, {0.05f, 0.92f, 0.08f});
                    box({side * 0.47f, 0.0f, -0.42f}, {0.05f, 1.0f, 0.08f});
                }
                box({0.0f, 0.1f, -0.44f}, {0.9f, 0.03f, 0.05f});
                const glm::vec3 cloth(0.86f, 0.22f, 0.18f);
                const glm::vec3 cream(0.95f, 0.91f, 0.78f);
                constexpr int Stripes = 8;
                for (int i = 0; i < Stripes; i++) {
                    const float x = (static_cast<float>(i) + 0.5f) / Stripes - 0.5f;
                    const glm::vec3 color = i % 2 == 0 ? cloth : cream;
                    tinted({x * 1.04f, 0.485f, -0.3f}, {1.04f / Stripes, 0.03f, 0.5f}, color);
                    tinted({x * 1.04f, 0.45f, 0.2f}, {1.04f / Stripes, 0.03f, 0.56f}, color);
                    tinted({x * 1.04f, 0.405f, 0.5f}, {1.04f / Stripes, 0.06f, 0.05f}, color);
                }
                tinted({-0.26f, -0.07f, 0.16f}, {0.13f, 0.06f, 0.26f}, glm::vec3(0.78f, 0.56f, 0.28f));
                tinted({0.02f, -0.06f, 0.1f}, {0.09f, 0.08f, 0.18f}, glm::vec3(0.52f, 0.6f, 0.72f));
                tinted({0.26f, -0.075f, 0.2f}, {0.16f, 0.05f, 0.2f}, glm::vec3(0.44f, 0.62f, 0.3f));
                break;
            }
            default:
                box({0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f});
                break;
        }
    }
}
