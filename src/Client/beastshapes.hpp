#pragma once
// The shapes an animal's (and the boss's) parts are drawn with instead of a plain cube: low-poly but shaped. Each fills the
// unit cube (-0.5 to 0.5), as models/cube.obj does, so a part's size still scales it; faces wind counter-clockwise seen from
// outside, as in cube.obj. The vertex colour shades it (darker below; an eye's glint brighter), kept under 1.4 (the shader
// reads colours above that as marks: flames, the sky, water). No Vulkan here: ChickenView makes the models of these.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace Tomulo {
    namespace BeastShapes {
        struct Mesh {
            std::vector<glm::vec3> positions;
            std::vector<glm::vec3> normals;
            std::vector<glm::vec3> colors;
            std::vector<glm::vec2> uvs;
            std::vector<uint32_t> indices;
            size_t triangles() const { return indices.size() / 3; }
        };
        enum Shape : int {
            // A plain box (the smallest parts: not worth more).
            Box = 0,
            // A box with its edges and corners cut off: bodies, heads, snouts, ears.
            Rounded,
            // A leg: eight-sided, narrowing a little to the foot (never thinner than the box it replaces).
            Limb,
            // A horn, a tail, a tusk, a spine (long and thin): six-sided, swelling then narrowing to a point. One for each axis
            // it may lie along (SpindleX, SpindleY, SpindleZ).
            SpindleX,
            SpindleY,
            SpindleZ,
            // An eye: a little ball with a glint up and forward.
            Eye,
            // A leg in two (one that bends at the knee as it walks, gait.hpp): the thigh, tapering to the knee, and the shin
            // from the knee to the foot, its top tucked up inside the thigh so the knee shows no gap as it bends.
            LimbUpper,
            LimbLower,
            ShapeCount
        };
        inline const char* modelName(int shape) {
            static const char* names[ShapeCount] = {"beastshape:box", "beastshape:rounded", "beastshape:limb", "beastshape:spindle_x", "beastshape:spindle_y",
                                                    "beastshape:spindle_z", "beastshape:eye",
                                                    "beastshape:limb_upper", "beastshape:limb_lower"};
            return names[std::clamp(shape, 0, ShapeCount - 1)];
        }
        // What shape a part of this size (meters), leg or not, with this texture is drawn with.
        inline int shapeFor(const glm::vec3& size, bool leg, const std::string& texture, int segment = 0) {
            if (segment == 1) return LimbUpper;
            if (segment == 2) return LimbLower;
            if (texture.find("_eye") != std::string::npos || texture.find("eye.png") != std::string::npos) return Eye;
            const float big = std::max({size.x, size.y, size.z});
            const float small = std::min({size.x, size.y, size.z});
            const float middle = size.x + size.y + size.z - big - small;
            // (Small parts stay boxes: at their size the shape does not show, and the triangles add up.)
            // (A leg's long parts all tapered alike, so an upper and a lower part meet flush; its short ones, hooves and
            // paws, boxes.)
            if (leg) return size.y >= 1.5f * std::max(size.x, size.z) ? Limb : Box;
            if (big < 0.12f) return Box;
            if (big >= 2.5f * middle && middle <= 0.14f) return size.x == big ? SpindleX : size.y == big ? SpindleY : SpindleZ;
            (void)small;
            return big >= 0.25f ? Rounded : Box;
        }

        namespace Detail {
            inline float shade(float y) { return 0.84f + 0.22f * (std::clamp(y, -0.5f, 0.5f) + 0.5f); }
            inline glm::vec2 planar(const glm::vec3& p, const glm::vec3& n) {
                const glm::vec3 a = glm::abs(n);
                if (a.x >= a.y && a.x >= a.z) return {p.z + 0.5f, p.y + 0.5f};
                if (a.y >= a.z) return {p.x + 0.5f, p.z + 0.5f};
                return {p.x + 0.5f, p.y + 0.5f};
            }
            // A flat polygon (convex, its points in order either way round): turned to face away from the middle.
            inline void polygon(Mesh& mesh, std::vector<glm::vec3> points, float glint = 0.0f, const glm::vec3& glintTo = glm::vec3(0.0f)) {
                glm::vec3 centre(0.0f);
                for (const glm::vec3& p : points) centre += p;
                centre /= static_cast<float>(points.size());
                glm::vec3 normal = glm::cross(points[1] - points[0], points[2] - points[0]);
                if (glm::length(normal) < 1e-9f) normal = centre;
                if (glm::dot(normal, centre) < 0.0f) {
                    std::reverse(points.begin(), points.end());
                    normal = -normal;
                }
                normal = glm::length(normal) > 1e-9f ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f);
                const uint32_t first = static_cast<uint32_t>(mesh.positions.size());
                for (const glm::vec3& p : points) {
                    mesh.positions.push_back(p);
                    mesh.normals.push_back(normal);
                    float c = shade(p.y);
                    if (glint > 0.0f && glm::dot(normal, glintTo) > 0.6f) c = glint;
                    mesh.colors.push_back(glm::vec3(c));
                    mesh.uvs.push_back(planar(p, normal));
                }
                for (uint32_t i = 1; i + 1 < points.size(); i++) {
                    mesh.indices.push_back(first);
                    mesh.indices.push_back(first + i);
                    mesh.indices.push_back(first + i + 1);
                }
            }
            // Rings of points around an axis (0 x, 1 y, 2 z), at these heights (-0.5 to 0.5) and radii (of 0.5), joined side
            // by side, the ends closed.
            inline void lathe(Mesh& mesh, int axis, int sides, const std::vector<float>& at, const std::vector<float>& radius) {
                auto point = [&](size_t ring, int side) {
                    const float angle = 6.2831853f * (static_cast<float>(side) + 0.5f) / static_cast<float>(sides);
                    const float u = 0.5f * radius[ring] * std::cos(angle), v = 0.5f * radius[ring] * std::sin(angle);
                    return axis == 0 ? glm::vec3(at[ring], u, v) : axis == 1 ? glm::vec3(u, at[ring], v) : glm::vec3(u, v, at[ring]);
                };
                for (size_t ring = 0; ring + 1 < at.size(); ring++) {
                    for (int side = 0; side < sides; side++) {
                        polygon(mesh, {point(ring, side), point(ring, (side + 1) % sides), point(ring + 1, (side + 1) % sides), point(ring + 1, side)});
                    }
                }
                for (size_t ring : {static_cast<size_t>(0), at.size() - 1}) {
                    std::vector<glm::vec3> cap;
                    for (int side = 0; side < sides; side++) cap.push_back(point(ring, side));
                    polygon(mesh, cap);
                }
            }
        }

        inline Mesh build(int shape) {
            using namespace Detail;
            Mesh mesh;
            switch (shape) {
                case Rounded: {
                    // The six faces shrunk by the bevel, a strip along each of the twelve edges, a triangle at each corner.
                    const float b = 0.16f, h = 0.5f, in = h - b;
                    auto at = [&](int axis, glm::vec3 s) {
                        glm::vec3 p = s * in;
                        p[axis] = s[axis] * h;
                        return p;
                    };
                    for (int axis = 0; axis < 3; axis++) {
                        for (float sign : {-1.0f, 1.0f}) {
                            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                            std::vector<glm::vec3> face;
                            for (glm::vec2 c : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1)}) {
                                glm::vec3 s(0.0f);
                                s[axis] = sign;
                                s[u] = c.x;
                                s[v] = c.y;
                                face.push_back(at(axis, s));
                            }
                            polygon(mesh, face);
                        }
                    }
                    for (int axis = 0; axis < 3; axis++) {
                        // The edges along this axis: between the faces of the other two.
                        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                        for (float su : {-1.0f, 1.0f}) {
                            for (float sv : {-1.0f, 1.0f}) {
                                glm::vec3 lo(0.0f), hi(0.0f);
                                lo[axis] = -1.0f;
                                hi[axis] = 1.0f;
                                lo[u] = hi[u] = su;
                                lo[v] = hi[v] = sv;
                                polygon(mesh, {at(u, lo), at(u, hi), at(v, hi), at(v, lo)});
                            }
                        }
                    }
                    for (float sx : {-1.0f, 1.0f}) {
                        for (float sy : {-1.0f, 1.0f}) {
                            for (float sz : {-1.0f, 1.0f}) {
                                const glm::vec3 s(sx, sy, sz);
                                polygon(mesh, {at(0, s), at(1, s), at(2, s)});
                            }
                        }
                    }
                    break;
                }
                // (Eight sides, flat to flat never narrower than the box it replaces (0.5 / cos 22.5 degrees the corner radius):
                // 95 % at the foot, 106 % at the top.)
                case Limb: lathe(mesh, 1, 8, {-0.5f, 0.5f}, {0.95f / 0.9238795f, 1.06f / 0.9238795f}); break;
                // (The two halves of a leg meet flush at 100.5 %; the shin's top, above the knee (the top 12 % of it), narrows
                // to 86 % inside the thigh.)
                case LimbUpper: lathe(mesh, 1, 8, {-0.5f, 0.5f}, {1.005f / 0.9238795f, 1.06f / 0.9238795f}); break;
                case LimbLower: lathe(mesh, 1, 8, {-0.5f, 0.38f, 0.5f}, {0.95f / 0.9238795f, 1.005f / 0.9238795f, 0.86f / 0.9238795f}); break;
                case SpindleX: lathe(mesh, 0, 5, {-0.5f, -0.1f, 0.5f}, {0.6f, 1.0f, 0.3f}); break;
                case SpindleY: lathe(mesh, 1, 5, {-0.5f, -0.1f, 0.5f}, {0.6f, 1.0f, 0.3f}); break;
                case SpindleZ: lathe(mesh, 2, 5, {-0.5f, -0.1f, 0.5f}, {0.6f, 1.0f, 0.3f}); break;
                case Eye: {
                    // An octahedron (8 triangles): a faceted bead; the face looking up and forward glints.
                    const glm::vec3 glintTo = glm::normalize(glm::vec3(0.7f, 0.7f, 0.0f));
                    const glm::vec3 axes[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
                    for (int x : {0, 1}) {
                        for (int y : {2, 3}) {
                            for (int z : {4, 5}) {
                                const glm::vec3 a = axes[x], b = axes[y], c = axes[z];
                                polygon(mesh, {a * 0.5f, b * 0.5f, c * 0.5f}, 1.35f, glintTo);
                            }
                        }
                    }
                    break;
                }
                default: {
                    for (int axis = 0; axis < 3; axis++) {
                        for (float sign : {-1.0f, 1.0f}) {
                            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                            std::vector<glm::vec3> face;
                            for (glm::vec2 c : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1)}) {
                                glm::vec3 p(0.0f);
                                p[axis] = 0.5f * sign;
                                p[u] = 0.5f * c.x;
                                p[v] = 0.5f * c.y;
                                face.push_back(p);
                            }
                            polygon(mesh, face);
                        }
                    }
                    break;
                }
            }
            return mesh;
        }

        // The details added to an animal's own parts (appended after them, so the rig's parts keep their places): a foot on
        // every leg reaching the ground (a dark hoof, or from level 40 two claws; none where it has hooves of its own), fangs under the snout (a
        // level 40 or higher), a ridge of three spines along the back (level 120 or higher), a curved tip on each horn or antler and
        // a tuft at the end of a long tail. P is ChickenView's Part (offset, size, texture, head, leg).
        template <class P>
        std::vector<P> withDetails(const P* parts, size_t count, int level) {
            std::vector<P> all(parts, parts + count);
            if (count == 0) return all;
            auto has = [](const P& part, const char* word) { return part.texture != nullptr && std::string(part.texture).find(word) != std::string::npos; };
            bool hoofed = false;
            size_t body = 0;
            float bodyVolume = -1.0f;
            for (size_t i = 0; i < count; i++) {
                hoofed = hoofed || has(parts[i], "hoof");
                const float volume = parts[i].size.x * parts[i].size.y * parts[i].size.z;
                if (!parts[i].head && parts[i].leg == 0 && volume > bodyVolume) {
                    bodyVolume = volume;
                    body = i;
                }
            }
            const P& torso = parts[body];
            auto part = [&](const P& like, glm::vec3 offset, glm::vec3 size, const char* texture) {
                P made = like;
                made.offset = offset;
                made.size = size;
                if (texture != nullptr) made.texture = texture;
                made.saddle = false;
                all.push_back(made);
            };
            const char* bone = "textures/beast_ivory.png";
            for (size_t i = 0; i < count; i++) {
                const P& leg = parts[i];
                if (leg.leg == 0 || leg.size.y <= 0.12f || has(leg, "hoof") || hoofed) continue;
                // Only a leg's lowest part (one reaching the ground) gets a foot.
                if (leg.offset.y - 0.5f * leg.size.y > 0.05f) continue;
                // Nor one that has a foot of its own already (a short part at its bottom: a hoof or a paw).
                bool shod = false;
                for (size_t j = 0; j < count; j++) {
                    const P& foot = parts[j];
                    shod = shod || (j != i && foot.leg != 0 && std::fabs(foot.offset.x - leg.offset.x) < 0.02f && std::fabs(foot.offset.z - leg.offset.z) < 0.02f
                                    && foot.size.y < 0.3f * leg.size.y && foot.offset.y - 0.5f * foot.size.y <= leg.offset.y - 0.5f * leg.size.y + 0.02f);
                }
                if (shod) continue;
                // The foot, flush with the leg's tapered end and the same swing: a beast's (level 40 or higher) two
                // claws in front, a grazer's dark hoof.
                const float footWidthX = leg.size.x * 0.96f, footWidthZ = leg.size.z * 0.96f;
                if (level >= 40) {
                    const glm::vec3 claw(0.3f * leg.size.x + 0.01f, 0.2f * leg.size.x + 0.005f, 0.2f * leg.size.z + 0.004f);
                    for (float side : {-1.0f, 1.0f}) {
                        part(leg, leg.offset + glm::vec3(0.5f * footWidthX + 0.3f * claw.x, -0.5f * leg.size.y + 0.5f * claw.y, side * 0.22f * footWidthZ), claw, bone);
                    }
                } else {
                    const float tall = std::min(0.1f * leg.size.y, 0.06f);
                    part(leg, leg.offset + glm::vec3(0.0f, -0.5f * leg.size.y + 0.5f * tall - 0.002f, 0.0f), glm::vec3(footWidthX + 0.006f, tall, footWidthZ + 0.006f),
                         "textures/beast_hoof.png");
                }
            }
            if (level >= 40) {
                // The snout: the head part reaching farthest forward (not an eye, not a sliver).
                int snout = -1;
                float front = -1e9f;
                for (size_t i = 0; i < count; i++) {
                    const P& p = parts[i];
                    if (!p.head || has(p, "eye") || p.size.y < 0.05f || p.size.z < 0.05f) continue;
                    if (p.offset.x + 0.5f * p.size.x > front) {
                        front = p.offset.x + 0.5f * p.size.x;
                        snout = static_cast<int>(i);
                    }
                }
                if (snout >= 0) {
                    const P& s = parts[static_cast<size_t>(snout)];
                    const glm::vec3 fang(0.12f * s.size.y + 0.01f, 0.4f * s.size.y + 0.01f, 0.12f * s.size.y + 0.01f);
                    for (float side : {-1.0f, 1.0f}) {
                        part(s, s.offset + glm::vec3(0.5f * s.size.x - 0.6f * fang.x, -0.5f * s.size.y - 0.3f * fang.y, side * 0.28f * s.size.z), fang, bone);
                    }
                }
            }
            if (level >= 120) {
                const float width = std::min(torso.size.z, torso.size.y);
                const glm::vec3 spine(0.1f * width + 0.01f, 0.2f * width + 0.02f, 0.06f * width + 0.01f);
                for (int i = 0; i < 3; i++) {
                    const float along = -0.25f + 0.25f * static_cast<float>(i);
                    part(torso, torso.offset + glm::vec3(along * torso.size.x, 0.5f * torso.size.y + 0.3f * spine.y, 0.0f), spine * (i == 1 ? 1.0f : 0.75f), nullptr);
                }
            }
            for (size_t i = 0; i < count; i++) {
                const P& p = parts[i];
                if (p.saddle) continue;
                const int shape = shapeFor(p.size, p.leg != 0, p.texture != nullptr ? p.texture : "", p.segment);
                if (p.head && shape == SpindleY && (has(p, "horn") || has(p, "antler"))) {
                    // A horn's tip, bent out and back.
                    const float out = p.offset.z >= 0.0f ? 1.0f : -1.0f;
                    part(p, p.offset + glm::vec3(-0.25f * p.size.y, 0.42f * p.size.y, out * 0.18f * p.size.y), glm::vec3(p.size.x * 0.65f, p.size.y * 0.5f, p.size.z * 0.65f), nullptr);
                } else if (!p.head && p.leg == 0 && shape == SpindleX && p.offset.x + 0.5f * p.size.x < torso.offset.x - 0.35f * torso.size.x) {
                    // A tail's tuft (or a sting's bulb) at its end.
                    const glm::vec3 tuft(0.22f * p.size.x, 1.5f * p.size.y, 1.5f * p.size.z);
                    part(p, p.offset - glm::vec3(0.5f * p.size.x + 0.35f * tuft.x, 0.0f, 0.0f), tuft, nullptr);
                }
            }
            // A long leg standing on the ground, all one part, in two: a thigh and a shin that bends at the knee as it walks
            // (gait.hpp). The knee a little under halfway up; the shin's top tucked up inside the thigh.
            for (size_t i = 0; i < count; i++) {
                const P leg = all[i];
                const float bottom = leg.offset.y - 0.5f * leg.size.y, length = leg.size.y;
                if (leg.leg == 0 || leg.saddle || bottom > 0.05f || length < 0.3f || shapeFor(leg.size, true, "") != Limb) continue;
                bool alone = true;
                for (size_t j = 0; j < count; j++) {
                    const P& other = parts[j];
                    alone = alone && (j == i || other.leg == 0 || std::fabs(other.offset.x - leg.offset.x) >= 0.02f || std::fabs(other.offset.z - leg.offset.z) >= 0.02f
                                      || other.offset.y < leg.offset.y);
                }
                if (!alone) continue;
                const float knee = bottom + 0.48f * length;
                const float shin = (knee - bottom) / 0.88f;
                all[i].offset.y = 0.5f * (knee + bottom + length);
                all[i].size.y = bottom + length - knee;
                all[i].segment = 1;
                P lower = leg;
                lower.offset.y = bottom + 0.5f * shin;
                lower.size.y = shin;
                lower.segment = 2;
                all.push_back(lower);
            }
            return all;
        }
    }
}
