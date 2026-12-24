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
            // A body: deep in the chest, slimmer at the flank, round in the haunch, its ends closed in, smooth to look at. Its
            // length along X, its head end at +X.
            Torso,
            // A skull: broad behind, narrowing to the front (X), blunt there, so the eyes and snout set on it still sit on it.
            Skull,
            // A neck, thick at the shoulder and thinner at the head: laid along X (the rod the looks add) or standing up along Y
            // (a neck of the look's own).
            NeckAlong,
            NeckUp,
            // Other builds of body: a horse's (a croup behind, a dip in the back, withers before it, the belly tucked up toward the
            // rear), a hunter's (a deep chest, the waist drawn up), a heavy one's (a full barrel) and a round one's (an egg: a
            // bird, a sheep, a rabbit).
            TorsoEquine,
            TorsoLean,
            TorsoHeavy,
            TorsoRound,
            // A muzzle, closing in to a soft nose (along X); an ear, a leaf coming to a point (along Y or Z); a hoof, wider at the
            // ground; a paw, a soft lump.
            Muzzle,
            EarUp,
            EarOut,
            Hoof,
            // A hind leg: the ham, broad up inside the rump, fuller in front at the stifle, tapering to the hock; the cannon, the
            // point of the hock at its top, slim, thickening at the fetlock.
            LimbHam,
            LimbCannon,
            // A tooth hanging from the jaw: broad at the root, its point down.
            Fang,
            // A wing: a blade from a broad root to a narrow rounded tip, its trailing edge scalloped. Folded against the flank (root at
            // +X, tip at -X, leading edge up, thin across), or spread out to one side or the other (thin up and down, leading edge +X).
            WingFolded,
            WingOutLeft,
            WingOutRight,
            // A sting: a spike coming to a point at +Y.
            Sting,
            // A wing of feathers, the same three ways: an arm along the leading edge, flight feathers fanned from it, overlapping, and
            // short coverts over their roots on both faces. (Reaches a little past the thin axis's size: its layers need the room.)
            FeatherFolded,
            FeatherLeft,
            FeatherRight,
            // A piece of a long tail, narrowing from the rump (+X) out.
            TailPieceShape,
            // The monsters' own (animallooks.hpp's dressMonster). A hunter's body, high in the withers, deep in the chest, its waist
            // drawn up; and a brute's, a barrel with a heavy neck.
            BeastTorso,
            BruteTorso,
            // A row of spikes along the back, swept back, the tallest in front of the middle: all one part.
            Ridge,
            // A horn that rises, bends out and sweeps back to its point (left: out to +Z); a ram's, curled round; one on the nose.
            HornLeft,
            HornRight,
            RamLeft,
            RamRight,
            NoseHorn,
            // A foot's three hooked claws. A mane, rings of locks swept back. A lower jaw hanging a little open, a row of teeth down
            // each side (the front ones long), and a frown over an eye.
            Claws,
            Mane,
            Jaw,
            Teeth,
            BrowLeft,
            BrowRight,
            // A bat's wing half raised: an arm, and a skin stretched between its fingers. Its root at the inner edge.
            BatLeft,
            BatRight,
            // A shell on the back: a dome of bands, each lying over the next.
            Shell,
            // A crab's arm and pincer, open, reaching forward; a spider's leg, up and out from the flank and down to the ground (left: to
            // +Z); a snake rearing up, its head forward.
            PincerLeft,
            PincerRight,
            SpiderLegLeft,
            SpiderLegRight,
            Serpent,
            // A hydra's neck, a mammoth's trunk and tusk, a mantis's arm with its blade.
            HydraNeck,
            Trunk,
            Tusk,
            ScytheLeft,
            ScytheRight,
            // An antler: a beam that rises, bends out and forward, with its tines (left: out to +Z). A piece of a tentacle or a strand of
            // hair, along y, narrowing upward, its ends round so the next bends from it.
            AntlerLeft,
            AntlerRight,
            TentaclePiece,
            // A moose's antler: a broad palm held out and up, points along its edge.
            PalmLeft,
            PalmRight,
            ShapeCount
        };
        inline const char* modelName(int shape) {
            static const char* names[] = {"beastshape:box", "beastshape:rounded", "beastshape:limb", "beastshape:spindle_x", "beastshape:spindle_y",
                                                    "beastshape:spindle_z", "beastshape:eye",
                                                    "beastshape:limb_upper", "beastshape:limb_lower", "beastshape:torso", "beastshape:skull",
                                                    "beastshape:neck_along", "beastshape:neck_up", "beastshape:torso_equine", "beastshape:torso_lean",
                                                    "beastshape:torso_heavy", "beastshape:torso_round", "beastshape:muzzle", "beastshape:ear_up",
                                                    "beastshape:ear_out", "beastshape:hoof", "beastshape:limb_ham", "beastshape:limb_cannon", "beastshape:fang",
                                                    "beastshape:wing_folded", "beastshape:wing_left", "beastshape:wing_right", "beastshape:sting",
                                                    "beastshape:feather_folded", "beastshape:feather_left", "beastshape:feather_right",
                                                    "beastshape:tail_piece",
                                                    "beastshape:beast_torso", "beastshape:brute_torso", "beastshape:ridge", "beastshape:horn_left", "beastshape:horn_right",
                                                    "beastshape:ram_left", "beastshape:ram_right", "beastshape:nose_horn", "beastshape:claws", "beastshape:mane",
                                                    "beastshape:jaw", "beastshape:teeth", "beastshape:brow_left", "beastshape:brow_right", "beastshape:bat_left",
                                                    "beastshape:bat_right", "beastshape:shell", "beastshape:pincer_left", "beastshape:pincer_right", "beastshape:spider_left",
                                                    "beastshape:spider_right", "beastshape:serpent",
                                                    "beastshape:hydra_neck", "beastshape:trunk", "beastshape:tusk", "beastshape:scythe_left", "beastshape:scythe_right", "beastshape:antler_left", "beastshape:antler_right", "beastshape:tentacle_piece", "beastshape:palm_left", "beastshape:palm_right"};
            static_assert(sizeof(names) / sizeof(names[0]) == ShapeCount, "a name for each shape");
            return names[std::clamp(shape, 0, ShapeCount - 1)];
        }
        // The segment that asks for one of the monsters' shapes.
        constexpr int MonsterSegment = 70;
        constexpr unsigned char segmentOf(Shape shape) { return static_cast<unsigned char>(MonsterSegment + (shape - BeastTorso)); }
        // What shape a part of this size (meters), leg or not, with this texture is drawn with.
        inline int shapeFor(const glm::vec3& size, bool leg, const std::string& texture, int segment = 0) {
            if (segment >= MonsterSegment && segment < MonsterSegment + (ShapeCount - BeastTorso)) return BeastTorso + (segment - MonsterSegment);
            if (segment == 1) return LimbUpper;
            if (segment == 2) return LimbLower;
            // (The neck rod, Gait::RodSegment; and what animallooks.hpp's shapeBody marks.)
            if (segment == 3) return NeckAlong;
            if (segment == 4) return Torso;
            if (segment == 5) return Skull;
            if (segment == 6) return NeckUp;
            if (segment == 7 || segment == 16) return Rounded;
            if (segment == 8) return TorsoEquine;
            if (segment == 9) return TorsoLean;
            if (segment == 10) return TorsoHeavy;
            if (segment == 11) return TorsoRound;
            if (segment == 12) return Muzzle;
            if (segment == 17) return LimbCannon;
            if (segment == 19) return LimbHam;
            if (segment == 24) return Fang;
            if (segment == 40) return WingFolded;
            if (segment == 41) return WingOutLeft;
            if (segment == 42) return WingOutRight;
            if (segment == 43) return Sting;
            if (segment == 44) return FeatherFolded;
            if (segment == 45) return FeatherLeft;
            if (segment == 46) return FeatherRight;
            if (segment >= 50 && segment <= 55) return TailPieceShape;
            if (segment >= 30 && segment <= 35) return TailPieceShape;
            if (segment >= 60 && segment <= 65) return TailPieceShape;
            if (segment == 13) return EarUp;
            if (segment == 14) return EarOut;
            if (leg && texture.find("hoof") != std::string::npos && size.y < 1.5f * std::max(size.x, size.z)) return Hoof;
            if (texture.find("_eye") != std::string::npos || texture.find("eye.png") != std::string::npos) return Eye;
            const float big = std::max({size.x, size.y, size.z});
            const float small = std::min({size.x, size.y, size.z});
            const float middle = size.x + size.y + size.z - big - small;
            // (Small parts stay boxes: at their size the shape does not show, and the triangles add up.)
            // (A leg's long parts all tapered alike, so an upper and a lower part meet flush; its short ones, hooves and
            // paws, boxes.)
            if (leg) return size.y >= 1.5f * std::max(size.x, size.z) ? Limb : big >= 0.1f ? Rounded : Box;
            if (big < 0.12f) return Box;
            if (big >= 2.5f * middle && middle <= 0.14f) return size.x == big ? SpindleX : size.y == big ? SpindleY : SpindleZ;
            (void)small;
            return big >= 0.14f ? Rounded : Box;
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
            // A ring of a loft: where along the axis (-0.5 to 0.5), and how far of 0.5 it reaches up, down and to the sides.
            struct Ring {
                float at, up, down, wide;
            };
            // A smooth body round an axis (0 x: up is y; 1 y: up is x; 2 z: up is y, wide is x), its rings of a squared-off ellipse (the higher the power
            // the more square), its ends closed. The texture wraps once along it and from the underside up each flank, the two
            // flanks alike, as a box's sides have it.
            inline void loft(Mesh& mesh, int axis, int sides, float power, std::vector<Ring> rings, bool domed = false) {
                if (domed) {
                    // (Each end closes in, so it shows no flat disc.)
                    const auto closing = [](Ring end) {
                        end.up *= 0.45f;
                        end.down *= 0.45f;
                        end.wide *= 0.45f;
                        return end;
                    };
                    const Ring first = closing(rings.front()), last = closing(rings.back());
                    rings.front().at += 0.035f;
                    rings.back().at -= 0.035f;
                    rings.insert(rings.begin(), first);
                    rings.push_back(last);
                }
                const size_t rows = rings.size(), columns = static_cast<size_t>(sides);
                const auto place = [&](size_t row, size_t column) {
                    const float angle = 6.2831853f * static_cast<float>(column % columns) / static_cast<float>(columns);
                    const float co = std::cos(angle), si = std::sin(angle);
                    const float wide = (co < 0.0f ? -1.0f : 1.0f) * std::pow(std::fabs(co), 2.0f / power);
                    const float up = (si < 0.0f ? -1.0f : 1.0f) * std::pow(std::fabs(si), 2.0f / power);
                    const Ring& r = rings[row];
                    const float high = 0.5f * up * (up > 0.0f ? r.up : r.down), side = 0.5f * wide * r.wide;
                    return axis == 0 ? glm::vec3(r.at, high, side) : axis == 1 ? glm::vec3(high, r.at, side) : glm::vec3(side, high, r.at);
                };
                const uint32_t first = static_cast<uint32_t>(mesh.positions.size());
                for (size_t row = 0; row < rows; row++) {
                    for (size_t column = 0; column <= columns; column++) {
                        const glm::vec3 p = place(row, column);
                        const glm::vec3 along = place(std::min(row + 1, rows - 1), column) - place(row > 0 ? row - 1 : 0, column);
                        const glm::vec3 round = place(row, column + 1) - place(row, column + columns - 1);
                        glm::vec3 normal = glm::cross(along, round);
                        if (glm::length(normal) < 1e-9f) normal = p;
                        normal = glm::normalize(normal);
                        glm::vec3 middle(0.0f);
                        middle[axis] = rings[row].at;
                        if (glm::dot(normal, p - middle) < 0.0f) normal = -normal;
                        mesh.positions.push_back(p);
                        mesh.normals.push_back(normal);
                        const float c = shade(p.y);
                        mesh.colors.push_back(glm::vec3(c));
                        const float angle = 6.2831853f * static_cast<float>(column) / static_cast<float>(columns);
                        mesh.uvs.push_back(glm::vec2(rings[row].at + 0.5f, 0.5f + 0.5f * std::sin(angle)));
                    }
                }
                const uint32_t stride = static_cast<uint32_t>(columns) + 1;
                // Counter clockwise from outside, as polygon has them: every face the same way round, told by which way the tube as a
                // whole faces. (Not face by face from its normals: they are smoothed over the rings, and at a steep step or a ring
                // that folds back a little they point the other way from the face, which left a hole there.)
                float outward = 0.0f;
                const auto corner = [&](uint32_t row, uint32_t column) { return first + row * stride + column; };
                for (uint32_t row = 0; row + 1 < rows; row++) {
                    for (uint32_t column = 0; column < columns; column++) {
                        const glm::vec3 &pa = mesh.positions[corner(row, column)], &pb = mesh.positions[corner(row, column + 1)], &pc = mesh.positions[corner(row + 1, column)],
                                        &pd = mesh.positions[corner(row + 1, column + 1)];
                        glm::vec3 out = pa + pb + pc + pd;
                        out[axis] = 0.0f;
                        outward += glm::dot(glm::cross(pd - pa, pc - pb), out);
                    }
                }
                for (uint32_t row = 0; row + 1 < rows; row++) {
                    for (uint32_t column = 0; column < columns; column++) {
                        const uint32_t a = corner(row, column), b = a + 1, c = a + stride, d = c + 1;
                        if (outward > 0.0f) {
                            for (uint32_t index : {a, b, d, a, d, c}) mesh.indices.push_back(index);
                        } else {
                            for (uint32_t index : {a, d, b, a, c, d}) mesh.indices.push_back(index);
                        }
                    }
                }
                for (size_t row : {static_cast<size_t>(0), rows - 1}) {
                    std::vector<glm::vec3> cap;
                    for (size_t column = 0; column < columns; column++) cap.push_back(place(row, column));
                    polygon(mesh, cap);
                }
            }
            // A wing's blade: along span (from the root at -0.5 * sign to the tip), across chord (the leading edge positive) and thin
            // across the third axis: two faces and the edge between them.
            inline void blade(Mesh& mesh, int span, float sign, int chord, int thin) {
                constexpr int Stations = 9;
                const auto point = [&](int station, bool front, float face) {
                    const float s = static_cast<float>(station) / static_cast<float>(Stations - 1);
                    // (Narrowing and rounding off to the tip; the trailing edge deepest a third of the way out, with a scallop to each feather.)
                    const float close = std::sqrt(std::max(0.0f, 1.0f - std::pow(s, 4.0f)));
                    const float lead = 0.5f * (1.0f - 0.3f * s * s) * close;
                    const float trail = -0.5f * (0.45f + 0.55f * std::sin(3.14159265f * std::pow(s, 0.7f) * 0.92f + 0.12f)) * close + 0.07f * std::fabs(std::sin(s * 3.14159265f * 3.5f)) * close;
                    glm::vec3 at(0.0f);
                    at[span] = sign * (s - 0.5f);
                    at[chord] = front ? lead : trail;
                    at[thin] = 0.5f * face;
                    return at;
                };
                for (int station = 0; station + 1 < Stations; station++) {
                    for (const float face : {1.0f, -1.0f}) {
                        const glm::vec3 a = point(station, true, face), b = point(station + 1, true, face), c = point(station + 1, false, face), d = point(station, false, face);
                        // (Wound to face out, whichever way this station runs.)
                        const uint32_t first = static_cast<uint32_t>(mesh.positions.size());
                        glm::vec3 normal(0.0f);
                        normal[thin] = face;
                        for (const glm::vec3& v : {a, b, c, d}) {
                            mesh.positions.push_back(v);
                            mesh.normals.push_back(normal);
                            mesh.colors.push_back(glm::vec3(shade(v.y)));
                            mesh.uvs.push_back(planar(v, normal));
                        }
                        const glm::vec3 faceNormal = glm::cross(b - a, c - a);
                        if (glm::dot(faceNormal, normal) >= 0.0f) {
                            for (const uint32_t index : {first, first + 1, first + 2, first, first + 2, first + 3}) mesh.indices.push_back(index);
                        } else {
                            for (const uint32_t index : {first, first + 2, first + 1, first, first + 3, first + 2}) mesh.indices.push_back(index);
                        }
                    }
                    // The edges, so it is closed all round.
                    for (const bool front : {true, false}) {
                        polygon(mesh, {point(station, front, 1.0f), point(station + 1, front, 1.0f), point(station + 1, front, -1.0f), point(station, front, -1.0f)});
                    }
                }
                polygon(mesh, {point(0, true, 1.0f), point(0, false, 1.0f), point(0, false, -1.0f), point(0, true, -1.0f)});
            }
            // A wing of feathers: span runs from the root at -0.5 * sign to the tip, chord across it with the leading edge positive,
            // thin across the third axis. Folded, the feathers sweep back along the span; spread, they fan from straight behind the arm
            // at the root out toward the tip.
            inline void featherWing(Mesh& mesh, int span, float sign, int chord, int thin, bool folded) {
                const auto at = [&](float s, float c, float h) {
                    glm::vec3 v(0.0f);
                    v[span] = sign * s;
                    v[chord] = c;
                    v[thin] = h;
                    return v;
                };
                glm::vec3 thinWay(0.0f);
                thinWay[thin] = 1.0f;
                glm::vec2 uvs[4] = {};
                bool ownUvs = false;
                const auto quad = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec3& na, const glm::vec3& nb, const glm::vec3& nc, const glm::vec3& nd, float tint) {
                    const uint32_t first = static_cast<uint32_t>(mesh.positions.size());
                    const glm::vec3 corners[4] = {a, b, c, d}, normals[4] = {na, nb, nc, nd};
                    for (int i = 0; i < 4; i++) {
                        mesh.positions.push_back(corners[i]);
                        mesh.normals.push_back(normals[i]);
                        mesh.colors.push_back(glm::vec3(shade(corners[i].y) * tint));
                        mesh.uvs.push_back(ownUvs ? uvs[i] : glm::vec2(corners[i][span] * sign + 0.5f, corners[i][chord] + 0.5f));
                    }
                    const glm::vec3 faceNormal = glm::cross(b - a, c - a);
                    if (glm::dot(faceNormal, na + nb + nc + nd) >= 0.0f) {
                        for (const uint32_t index : {first, first + 1, first + 2, first, first + 2, first + 3}) mesh.indices.push_back(index);
                    } else {
                        for (const uint32_t index : {first, first + 2, first + 1, first, first + 3, first + 2}) mesh.indices.push_back(index);
                    }
                };
                // One feather from (s, c) along this way (a unit in span and chord), this long and wide: a rounded blade, a little curved,
                // thick at its layer h, its tip darker.
                const auto feather = [&](float s, float c, float waySpan, float wayChord, float length, float wide, float h, float depth, float tint, int stations) {
                    static const float along[6] = {0.0f, 0.25f, 0.55f, 0.8f, 0.93f, 1.0f};
                    static const float width[6] = {0.45f, 0.85f, 1.0f, 0.92f, 0.62f, 0.05f};
                    const int from = stations == 6 ? 0 : 1;
                    const glm::vec2 way(waySpan, wayChord), across(-wayChord, waySpan);
                    const auto middle = [&](int i) {
                        const float u = along[i];
                        return glm::vec2(s, c) + way * (length * u) + across * (0.05f * length * u * u);
                    };
                    for (int i = from; i + 1 < 6; i++) {
                        const glm::vec2 m0 = middle(i), m1 = middle(i + 1);
                        const float w0 = 0.5f * wide * width[i], w1 = 0.5f * wide * width[i + 1];
                        const float dark0 = tint * (1.0f - 0.2f * along[i]), dark1 = tint * (1.0f - 0.2f * along[i + 1]);
                        const glm::vec2 a0 = m0 + across * w0, b0 = m0 - across * w0, a1 = m1 + across * w1, b1 = m1 - across * w1;
                        const glm::vec3 side = at(across.x, across.y, 0.0f) * 0.3f;
                        for (const float face : {1.0f, -1.0f}) {
                            const glm::vec3 up = thinWay * face, nA = glm::normalize(up + side), nB = glm::normalize(up - side);
                            const float top = h + face * depth;
                            // (Its texture along it: across the feather a small part of the picture, down it most of it.)
                            uvs[0] = glm::vec2(0.5f + 0.5f * width[i], along[i]);
                            uvs[1] = glm::vec2(0.5f + 0.5f * width[i + 1], along[i + 1]);
                            uvs[2] = glm::vec2(0.5f - 0.5f * width[i + 1], along[i + 1]);
                            uvs[3] = glm::vec2(0.5f - 0.5f * width[i], along[i]);
                            ownUvs = true;
                            quad(at(a0.x, a0.y, top), at(a1.x, a1.y, top), at(b1.x, b1.y, top), at(b0.x, b0.y, top), nA, nA, nB, nB, 0.5f * (dark0 + dark1));
                            ownUvs = false;
                        }
                    }
                };
                // The arm: a tapered bone along the leading edge, root to wrist to hand.
                const float armTip = folded ? 0.1f : 0.5f;
                constexpr int ArmSteps = 5;
                const auto armPoint = [&](int i) {
                    const float u = static_cast<float>(i) / static_cast<float>(ArmSteps);
                    return glm::vec2(-0.5f + (armTip + 0.5f) * u, 0.46f - 0.1f * u + 0.06f * std::sin(u * 3.14159265f));
                };
                for (int i = 0; i < ArmSteps; i++) {
                    const glm::vec2 a = armPoint(i), b = armPoint(i + 1);
                    const float r0 = 0.5f * (1.0f - 0.5f * static_cast<float>(i) / ArmSteps), r1 = 0.5f * (1.0f - 0.5f * static_cast<float>(i + 1) / ArmSteps);
                    const float thick0 = 0.11f * r0 / 0.5f, thick1 = 0.11f * r1 / 0.5f;
                    constexpr int Sides = 6;
                    for (int k = 0; k < Sides; k++) {
                        const float an0 = 6.2831853f * static_cast<float>(k) / Sides, an1 = 6.2831853f * static_cast<float>(k + 1) / Sides;
                        const auto rim = [&](const glm::vec2& m, float th, float big, float an) {
                            return at(m.x, m.y + th * std::cos(an), big * std::sin(an));
                        };
                        const auto out = [&](float an) { return glm::normalize(at(0.0f, std::cos(an), std::sin(an))); };
                        quad(rim(a, thick0, 2.0f * r0, an0), rim(b, thick1, 2.0f * r1, an0), rim(b, thick1, 2.0f * r1, an1), rim(a, thick0, 2.0f * r0, an1), out(an0), out(an0), out(an1), out(an1), 1.0f);
                    }
                }
                // The flight feathers, inner ones lying over outer ones; and the coverts over their roots, on both faces.
                const auto toEdge = [](float s, float c, float waySpan, float wayChord) {
                    const float toTip = waySpan > 0.001f ? (0.5f - s) / waySpan : 10.0f, toBack = wayChord < -0.001f ? (c + 0.5f) / -wayChord : 10.0f;
                    return std::min(toTip, toBack);
                };
                constexpr int Flight = 8, Coverts = 5;
                for (int i = 0; i < Flight; i++) {
                    const float u = static_cast<float>(i) / static_cast<float>(Flight - 1);
                    const float s = -0.46f + (folded ? 0.52f : 0.82f) * u;
                    const float c = (folded ? 0.34f : 0.4f) - 0.06f * u;
                    // (How far round from straight back toward the tip it lies. Folded, each is aimed at its place on a teardrop: deepest
                    // near the shoulder, the outermost running out to the point.)
                    const float swing = glm::radians(4.0f + 66.0f * u * u);
                    float waySpan = std::sin(swing), wayChord = -std::cos(swing);
                    float length = 0.98f * toEdge(s, c, waySpan, wayChord);
                    if (folded) {
                        const glm::vec2 tip(-0.24f + 0.73f * u, -0.48f + 0.46f * u * u);
                        const glm::vec2 way = tip - glm::vec2(s, c);
                        length = glm::length(way);
                        waySpan = way.x / length;
                        wayChord = way.y / length;
                    }
                    const float layer = 0.5f - 1.0f * u;
                    feather(s, c, waySpan, wayChord, length, folded ? 0.3f : 0.32f, layer, 0.14f, (i % 2 == 0 ? 1.0f : 0.93f) * (1.0f - 0.18f * u), 6);
                }
                for (const float faceSide : {1.0f, -1.0f}) {
                    for (int i = 0; i < Coverts; i++) {
                        const float u = static_cast<float>(i) / static_cast<float>(Coverts - 1);
                        const float s = -0.48f + (folded ? 0.6f : 0.86f) * u;
                        const float c = (folded ? 0.36f : 0.42f) - 0.06f * u;
                        const float swing = glm::radians(folded ? 40.0f + 40.0f * u : 12.0f + 50.0f * u);
                        const float waySpan = std::sin(swing), wayChord = -std::cos(swing);
                        const float length = std::min(0.42f, 0.98f * toEdge(s, c, waySpan, wayChord));
                        feather(s, c, waySpan, wayChord, length, 0.3f, faceSide * 0.85f, 0.12f, i % 2 == 0 ? 1.08f : 1.0f, 5);
                    }
                }
            }
            // Rings of points around an axis (0 x, 1 y, 2 z), at these heights (-0.5 to 0.5) and radii (of 0.5), joined side
            // by side, the ends closed. Its sides look round: each corner's normal points out from the axis, not off its face.
            inline void lathe(Mesh& mesh, int axis, int sides, const std::vector<float>& at, const std::vector<float>& radius) {
                auto point = [&](size_t ring, int side) {
                    const float angle = 6.2831853f * (static_cast<float>(side) + 0.5f) / static_cast<float>(sides);
                    const float u = 0.5f * radius[ring] * std::cos(angle), v = 0.5f * radius[ring] * std::sin(angle);
                    return axis == 0 ? glm::vec3(at[ring], u, v) : axis == 1 ? glm::vec3(u, at[ring], v) : glm::vec3(u, v, at[ring]);
                };
                for (size_t ring = 0; ring + 1 < at.size(); ring++) {
                    for (int side = 0; side < sides; side++) {
                        const size_t from = mesh.positions.size();
                        polygon(mesh, {point(ring, side), point(ring, (side + 1) % sides), point(ring + 1, (side + 1) % sides), point(ring + 1, side)});
                        for (size_t i = from; i < mesh.positions.size(); i++) {
                            glm::vec3 out = mesh.positions[i];
                            out[axis] = 0.0f;
                            if (glm::length(out) > 1e-6f) mesh.normals[i] = glm::normalize(glm::normalize(out) + 0.35f * mesh.normals[i]);
                        }
                    }
                }
                for (size_t ring : {static_cast<size_t>(0), at.size() - 1}) {
                    std::vector<glm::vec3> cap;
                    for (int side = 0; side < sides; side++) cap.push_back(point(ring, side));
                    polygon(mesh, cap);
                }
            }
            // A tube along a curve, this thick at each of its points, shaded from `dark` at its root to 1 at its tip: horns, claws, locks.
            inline void sweep(Mesh& mesh, const std::vector<glm::vec3>& along, const std::vector<float>& radius, int sides, float dark = 0.8f, float flat = 1.0f) {
                const uint32_t first = static_cast<uint32_t>(mesh.positions.size());
                const size_t rows = along.size();
                glm::vec3 across(0.0f);
                for (size_t row = 0; row < rows; row++) {
                    const glm::vec3 way = glm::normalize(along[std::min(row + 1, rows - 1)] - along[row > 0 ? row - 1 : 0]);
                    // (Carried on from the ring before, so the tube does not twist.)
                    if (row == 0) across = std::fabs(way.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
                    across = glm::normalize(across - way * glm::dot(across, way));
                    const glm::vec3 other = glm::cross(way, across);
                    const float u = static_cast<float>(row) / static_cast<float>(rows - 1);
                    for (int k = 0; k <= sides; k++) {
                        const float angle = 6.2831853f * static_cast<float>(k) / static_cast<float>(sides);
                        const glm::vec3 out = across * (std::cos(angle) * flat) + other * std::sin(angle);
                        mesh.positions.push_back(along[row] + out * radius[row]);
                        mesh.normals.push_back(glm::normalize(across * std::cos(angle) + other * (std::sin(angle) * flat)));
                        mesh.colors.push_back(glm::vec3(dark + (1.05f - dark) * u));
                        mesh.uvs.push_back(glm::vec2(static_cast<float>(k) / static_cast<float>(sides), u));
                    }
                }
                const uint32_t stride = static_cast<uint32_t>(sides) + 1;
                for (uint32_t row = 0; row + 1 < rows; row++) {
                    for (uint32_t k = 0; k < static_cast<uint32_t>(sides); k++) {
                        const uint32_t a = first + row * stride + k, b = a + 1, c = a + stride, d = c + 1;
                        const glm::vec3 face = glm::cross(mesh.positions[b] - mesh.positions[a], mesh.positions[d] - mesh.positions[a]);
                        if (glm::dot(face, mesh.normals[a] + mesh.normals[b]) >= 0.0f) {
                            for (const uint32_t index : {a, b, d, a, d, c}) mesh.indices.push_back(index);
                        } else {
                            for (const uint32_t index : {a, d, b, a, c, d}) mesh.indices.push_back(index);
                        }
                    }
                }
            }
            // One flat triangle seen from both sides (a wing's skin).
            inline void skin(Mesh& mesh, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float tintA, float tintB, float tintC) {
                glm::vec3 normal = glm::cross(b - a, c - a);
                if (glm::length(normal) < 1e-9f) return;
                normal = glm::normalize(normal);
                for (const float face : {1.0f, -1.0f}) {
                    const uint32_t first = static_cast<uint32_t>(mesh.positions.size());
                    for (const glm::vec3& p : {a, b, c}) {
                        mesh.positions.push_back(p);
                        mesh.normals.push_back(normal * face);
                        mesh.uvs.push_back(glm::vec2(p.x + 0.5f, p.z + 0.5f));
                    }
                    for (const float tint : {tintA, tintB, tintC}) mesh.colors.push_back(glm::vec3(tint));
                    for (const uint32_t index : {0u, face > 0.0f ? 1u : 2u, face > 0.0f ? 2u : 1u}) mesh.indices.push_back(first + index);
                }
            }
            inline void batWing(Mesh& mesh, float side) {
                const auto at = [&](float x, float y, float out) { return glm::vec3(x, y, side * out); };
                const glm::vec3 root = at(0.22f, -0.24f, -0.5f), elbow = at(0.02f, 0.16f, -0.2f), wrist = at(0.32f, 0.44f, 0.12f), hip = at(-0.34f, -0.3f, -0.5f);
                const glm::vec3 tips[4] = {at(0.06f, 0.42f, 0.5f), at(-0.3f, 0.12f, 0.44f), at(-0.48f, -0.18f, 0.12f), at(-0.46f, -0.34f, -0.22f)};
                sweep(mesh, {root, elbow, wrist}, {0.055f, 0.042f, 0.03f}, 6, 0.75f);
                // (The thumb's claw over the wrist.)
                sweep(mesh, {wrist, at(0.4f, 0.49f, 0.13f), at(0.46f, 0.45f, 0.13f)}, {0.026f, 0.018f, 0.002f}, 4, 0.7f);
                // The fingers bow back; the skin between two of them hangs in a scallop.
                const auto finger = [&](int i, float u) {
                    const glm::vec3 bow = i == 3 ? glm::vec3(0.0f) : glm::vec3(0.0f, 0.07f, 0.0f);
                    return glm::mix(i == 3 ? elbow : wrist, tips[i], u) + bow * (4.0f * u * (1.0f - u));
                };
                for (int i = 0; i < 4; i++) {
                    sweep(mesh, {finger(i, 0.0f), finger(i, 0.33f), finger(i, 0.66f), finger(i, 1.0f)}, {0.022f, 0.018f, 0.014f, 0.004f}, 4, 0.7f);
                }
                const auto web = [&](const std::vector<glm::vec3>& a, const std::vector<glm::vec3>& b) {
                    const glm::vec3 low = 0.5f * (a.back() + b.back());
                    const glm::vec3 valley = glm::mix(low, 0.5f * (a.front() + b.front()), 0.3f);
                    for (size_t k = 0; k + 1 < a.size(); k++) {
                        const bool last = k + 2 == a.size();
                        const float near = 0.72f + 0.1f * static_cast<float>(k), far = near + 0.1f;
                        if (!last) {
                            skin(mesh, a[k], a[k + 1], b[k + 1], near, far, far);
                            skin(mesh, a[k], b[k + 1], b[k], near, far, near);
                        } else {
                            skin(mesh, a[k], a[k + 1], valley, near, 1.05f, far);
                            skin(mesh, a[k], valley, b[k], near, far, near);
                            skin(mesh, b[k], valley, b[k + 1], near, far, 1.05f);
                        }
                    }
                };
                const auto line = [&](int i) { return std::vector<glm::vec3>{finger(i, 0.0f), finger(i, 0.33f), finger(i, 0.66f), finger(i, 1.0f)}; };
                web(line(0), line(1));
                web(line(1), line(2));
                web(line(2), {elbow, glm::mix(elbow, tips[3], 0.33f), glm::mix(elbow, tips[3], 0.66f), tips[3]});
                web(line(3), {root, glm::mix(root, hip, 0.33f), glm::mix(root, hip, 0.66f), hip});
                skin(mesh, root, elbow, glm::mix(root, elbow, 0.5f) + glm::vec3(0.06f, 0.0f, 0.0f), 0.8f, 0.8f, 0.8f);
            }
        }

        inline Mesh build(int shape) {
            using namespace Detail;
            Mesh mesh;
            switch (shape) {
                case Rounded: {
                    // The six faces shrunk by the bevel, a strip along each of the twelve edges, a triangle at each corner.
                    const float b = 0.2f, h = 0.5f, in = h - b;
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
                    // (Looks round: the faces' normals lean out from the middle, so the bevels do not show as hard edges.)
                    for (size_t i = 0; i < mesh.normals.size(); i++) {
                        mesh.normals[i] = glm::normalize(0.45f * mesh.normals[i] + glm::normalize(mesh.positions[i]));
                    }
                    break;
                }
                // (Muscle at the top, where it goes into the body, narrowing down it. Radii of a box's half width; the corner radius
                // is that over cos 22.5 degrees.)
                case Limb:
                    loft(mesh, 1, 10, 2.0f, {{-0.5f, 0.92f, 0.92f, 0.92f}, {-0.1f, 1.08f, 1.08f, 1.02f}, {0.5f, 1.7f, 1.8f, 1.2f}});
                    break;
                // (The thigh swells toward the hip; the two halves of a leg meet flush at the knee, 100 %. The shin narrows a little
                // below the knee over a fetlock, and its top, above the knee (the top 12 % of it), to 84 % inside the thigh.)
                // (Up is forward. The upper leg fills its part at the top, up inside the body, fuller behind, and tapers to the knee.)
                case LimbUpper:
                    loft(mesh, 1, 12, 2.1f, {{-0.5f, 0.46f, 0.5f, 0.72f}, {-0.3f, 0.52f, 0.6f, 0.78f}, {-0.08f, 0.76f, 0.88f, 0.92f}, {0.12f, 0.94f, 1.0f, 1.0f}, {0.5f, 1.0f, 1.0f, 1.0f}}, true);
                    break;
                // (The shin is a slim part, narrower than the leg (withDetails): a knobbly knee at the top, the cannon bone, a fetlock
                // over the foot. Its top, above the knee (the top 12 % of it), closes in inside the upper leg.)
                case LimbLower:
                    loft(mesh, 1, 10, 2.0f, {{-0.5f, 0.92f, 0.92f, 0.92f}, {-0.38f, 1.2f, 1.26f, 1.14f}, {-0.24f, 0.92f, 0.96f, 0.94f}, {0.22f, 0.96f, 1.0f, 0.96f}, {0.38f, 1.34f, 1.3f, 1.22f}, {0.5f, 1.08f, 1.08f, 1.04f}});
                    break;
                // (Fills its part fore and aft at the top: the part is that wide. Up is forward.)
                case LimbHam:
                    loft(mesh, 1, 12, 2.1f, {{-0.5f, 0.26f, 0.28f, 0.6f}, {-0.3f, 0.34f, 0.34f, 0.7f}, {-0.1f, 0.58f, 0.5f, 0.86f}, {0.06f, 0.84f, 0.72f, 0.96f}, {0.26f, 1.0f, 0.92f, 1.0f}, {0.5f, 1.0f, 0.94f, 1.0f}}, true);
                    break;
                // (As a shin, the point of the hock standing out behind at its top.)
                case LimbCannon:
                    loft(mesh, 1, 10, 2.0f, {{-0.5f, 0.92f, 0.92f, 0.92f}, {-0.38f, 1.2f, 1.28f, 1.14f}, {-0.24f, 0.92f, 0.96f, 0.94f}, {0.2f, 0.96f, 1.02f, 0.96f}, {0.38f, 1.2f, 1.5f, 1.16f}, {0.5f, 1.02f, 1.12f, 1.0f}});
                    break;
                case TailPieceShape:
                    loft(mesh, 0, 8, 2.0f, {{-0.5f, 0.78f, 0.78f, 0.78f}, {0.0f, 0.92f, 0.92f, 0.92f}, {0.5f, 1.0f, 1.0f, 1.0f}}, true);
                    break;
                case WingFolded: blade(mesh, 0, -1.0f, 1, 2); break;
                case WingOutLeft: blade(mesh, 2, 1.0f, 0, 1); break;
                case WingOutRight: blade(mesh, 2, -1.0f, 0, 1); break;
                case FeatherFolded: featherWing(mesh, 0, -1.0f, 1, 2, true); break;
                case FeatherLeft: featherWing(mesh, 2, 1.0f, 0, 1, false); break;
                case FeatherRight: featherWing(mesh, 2, -1.0f, 0, 1, false); break;
                case Sting: lathe(mesh, 1, 6, {-0.5f, -0.1f, 0.5f}, {0.8f, 1.0f, 0.06f}); break;
                case Fang: lathe(mesh, 1, 5, {-0.5f, 0.1f, 0.5f}, {0.08f, 0.8f, 1.0f}); break;
                case Hoof: lathe(mesh, 1, 8, {-0.5f, 0.4f, 0.5f}, {1.06f / 0.9238795f, 0.92f / 0.9238795f, 0.7f / 0.9238795f}); break;
                case TorsoEquine:
                    loft(mesh, 0, 14, 2.4f, {{-0.5f, 0.55f, 0.5f, 0.55f}, {-0.44f, 0.84f, 0.72f, 0.82f}, {-0.3f, 1.0f, 0.84f, 0.96f}, {-0.08f, 0.94f, 0.92f, 0.94f}, {0.18f, 0.97f, 1.0f, 0.98f},
                                             {0.36f, 1.0f, 0.95f, 0.9f}, {0.46f, 0.86f, 0.8f, 0.72f}, {0.5f, 0.6f, 0.56f, 0.52f}}, true);
                    break;
                case TorsoLean:
                    loft(mesh, 0, 14, 2.3f, {{-0.5f, 0.55f, 0.45f, 0.5f}, {-0.42f, 0.82f, 0.62f, 0.78f}, {-0.25f, 0.94f, 0.64f, 0.84f}, {0.0f, 0.96f, 0.74f, 0.84f}, {0.22f, 1.0f, 0.98f, 0.98f},
                                             {0.38f, 0.96f, 1.0f, 0.92f}, {0.47f, 0.82f, 0.84f, 0.74f}, {0.5f, 0.6f, 0.6f, 0.52f}}, true);
                    break;
                case TorsoHeavy:
                    loft(mesh, 0, 14, 2.5f, {{-0.5f, 0.6f, 0.55f, 0.58f}, {-0.44f, 0.86f, 0.82f, 0.84f}, {-0.28f, 1.0f, 0.96f, 0.98f}, {-0.02f, 1.0f, 1.0f, 1.0f}, {0.24f, 1.0f, 0.96f, 1.0f},
                                             {0.4f, 0.94f, 0.86f, 0.9f}, {0.5f, 0.64f, 0.58f, 0.6f}}, true);
                    break;
                case TorsoRound:
                    loft(mesh, 0, 14, 2.2f, {{-0.5f, 0.4f, 0.4f, 0.4f}, {-0.4f, 0.76f, 0.74f, 0.74f}, {-0.2f, 0.96f, 0.94f, 0.96f}, {0.08f, 1.0f, 1.0f, 1.0f}, {0.3f, 0.92f, 0.92f, 0.92f},
                                             {0.44f, 0.68f, 0.68f, 0.68f}, {0.5f, 0.4f, 0.4f, 0.4f}}, true);
                    break;
                case Muzzle:
                    loft(mesh, 0, 10, 2.3f, {{-0.5f, 0.92f, 0.9f, 0.92f}, {-0.1f, 0.96f, 1.0f, 1.0f}, {0.3f, 0.9f, 0.96f, 0.94f}, {0.46f, 0.72f, 0.82f, 0.78f}, {0.5f, 0.46f, 0.56f, 0.54f}}, true);
                    break;
                case EarUp:
                    loft(mesh, 1, 6, 2.0f, {{-0.5f, 0.55f, 0.55f, 0.6f}, {-0.15f, 1.0f, 1.0f, 1.0f}, {0.25f, 0.8f, 0.8f, 0.82f}, {0.5f, 0.08f, 0.08f, 0.08f}});
                    break;
                case EarOut:
                    loft(mesh, 2, 6, 2.0f, {{-0.5f, 0.08f, 0.08f, 0.08f}, {-0.25f, 0.8f, 0.8f, 0.82f}, {0.15f, 1.0f, 1.0f, 1.0f}, {0.5f, 0.55f, 0.55f, 0.6f}});
                    break;
                case Torso:
                    loft(mesh, 0, 14, 2.5f, {{-0.5f, 0.6f, 0.56f, 0.56f}, {-0.45f, 0.82f, 0.76f, 0.8f}, {-0.3f, 0.97f, 0.88f, 0.97f}, {-0.05f, 1.0f, 0.9f, 0.94f},
                                             {0.22f, 1.0f, 1.0f, 1.0f}, {0.4f, 0.92f, 0.94f, 0.88f}, {0.5f, 0.62f, 0.64f, 0.58f}}, true);
                    break;
                case Skull:
                    loft(mesh, 0, 10, 2.4f, {{-0.5f, 0.6f, 0.6f, 0.6f}, {-0.36f, 0.92f, 0.9f, 0.92f}, {-0.08f, 1.0f, 1.0f, 1.0f}, {0.24f, 0.94f, 0.94f, 0.92f}, {0.42f, 0.86f, 0.86f, 0.82f}, {0.5f, 0.74f, 0.74f, 0.74f}});
                    break;
                case NeckAlong:
                    // (Deep where it leaves the shoulder, narrowing to the throat.)
                    loft(mesh, 0, 10, 2.2f, {{-0.5f, 1.0f, 1.0f, 1.0f}, {-0.2f, 0.98f, 0.96f, 0.94f}, {0.2f, 0.78f, 0.76f, 0.82f}, {0.5f, 0.64f, 0.62f, 0.72f}}, true);
                    break;
                case NeckUp:
                    loft(mesh, 1, 10, 2.2f, {{-0.5f, 1.0f, 1.0f, 1.0f}, {-0.2f, 0.98f, 0.96f, 0.96f}, {0.2f, 0.82f, 0.8f, 0.86f}, {0.5f, 0.72f, 0.7f, 0.76f}});
                    break;
                case BeastTorso:
                    loft(mesh, 0, 18, 2.15f, {{-0.5f, 0.2f, 0.12f, 0.18f}, {-0.485f, 0.5f, 0.34f, 0.44f}, {-0.45f, 0.74f, 0.54f, 0.68f}, {-0.38f, 0.92f, 0.68f, 0.88f}, {-0.27f, 0.98f, 0.7f, 0.92f}, {-0.1f, 0.94f, 0.7f, 0.82f},
                                              {0.06f, 0.95f, 0.82f, 0.86f}, {0.2f, 1.02f, 0.98f, 1.0f}, {0.32f, 1.06f, 1.02f, 1.04f}, {0.41f, 0.96f, 0.92f, 0.9f}, {0.465f, 0.74f, 0.72f, 0.66f}, {0.49f, 0.48f, 0.48f, 0.42f},
                                              {0.5f, 0.2f, 0.2f, 0.18f}});
                    break;
                case BruteTorso:
                    loft(mesh, 0, 18, 2.25f, {{-0.5f, 0.2f, 0.14f, 0.18f}, {-0.485f, 0.5f, 0.42f, 0.46f}, {-0.45f, 0.74f, 0.66f, 0.7f}, {-0.38f, 0.92f, 0.84f, 0.9f}, {-0.22f, 0.97f, 0.93f, 0.97f}, {-0.02f, 0.97f, 0.98f, 0.98f},
                                              {0.18f, 1.03f, 1.02f, 1.04f}, {0.32f, 1.06f, 0.99f, 1.02f}, {0.41f, 0.95f, 0.86f, 0.88f}, {0.465f, 0.74f, 0.68f, 0.66f}, {0.49f, 0.48f, 0.46f, 0.42f}, {0.5f, 0.2f, 0.2f, 0.18f}});
                    break;
                case Ridge: {
                    constexpr int Spikes = 8;
                    for (int i = 0; i < Spikes; i++) {
                        const float u = static_cast<float>(i) / static_cast<float>(Spikes - 1);
                        const float x = 0.45f - 0.86f * u;
                        const float tall = 0.5f + 0.5f * std::sin(3.14159265f * std::clamp(0.2f + 0.8f * std::pow(u, 0.8f), 0.0f, 1.0f));
                        // (The part is much longer than it is tall and thick: thin along it, or the spikes come out as slabs.)
                        const float thick = 0.038f * (0.6f + 0.4f * tall);
                        const glm::vec3 tip(x - 0.075f * tall, -0.5f + tall, 0.0f), waist(x - 0.018f, -0.5f + 0.5f * tall, 0.0f), foot(x, -0.5f, 0.0f);
                        const glm::vec3 lead(thick, 0.0f, 0.0f), wide(0.0f, 0.0f, 0.5f);
                        for (const float z : {1.0f, -1.0f}) {
                            // (Each spike a blade: a leading and a trailing edge, broad at the root.)
                            const auto facet = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float ta, float tb, float tc) {
                                const uint32_t first = static_cast<uint32_t>(mesh.positions.size());
                                glm::vec3 n = glm::cross(b - a, c - a);
                                const bool turned = n.z * z < 0.0f;
                                n = glm::normalize(turned ? -n : n);
                                for (const glm::vec3& v : {a, b, c}) {
                                    mesh.positions.push_back(v);
                                    mesh.normals.push_back(n);
                                    mesh.uvs.push_back(glm::vec2(v.x + 0.5f, v.y + 0.5f));
                                }
                                for (const float t : {ta, tb, tc}) mesh.colors.push_back(glm::vec3(t));
                                for (const uint32_t index : {0u, turned ? 2u : 1u, turned ? 1u : 2u}) mesh.indices.push_back(first + index);
                            };
                            const glm::vec3 side = foot + wide * z, mid = waist + wide * (0.55f * z);
                            facet(foot + lead, waist + lead * 0.62f, mid, 0.55f, 0.72f, 0.72f);
                            facet(foot + lead, mid, side, 0.55f, 0.72f, 0.55f);
                            facet(side, mid, waist - lead * 0.62f, 0.55f, 0.72f, 0.72f);
                            facet(side, waist - lead * 0.62f, foot - lead, 0.55f, 0.72f, 0.55f);
                            facet(waist + lead * 0.62f, tip, mid, 0.72f, 1.1f, 0.72f);
                            facet(mid, tip, waist - lead * 0.62f, 0.72f, 1.1f, 0.72f);
                        }
                    }
                    break;
                }
                case HornLeft:
                case HornRight: {
                    const float z = shape == HornLeft ? 1.0f : -1.0f;
                    sweep(mesh, {{0.26f, -0.5f, -0.3f * z}, {0.32f, -0.26f, -0.08f * z}, {0.28f, 0.02f, 0.16f * z}, {0.1f, 0.26f, 0.32f * z}, {-0.16f, 0.42f, 0.42f * z}, {-0.48f, 0.5f, 0.44f * z}},
                          {0.17f, 0.15f, 0.125f, 0.095f, 0.06f, 0.006f}, 8, 0.62f);
                    break;
                }
                case RamLeft:
                case RamRight: {
                    const float z = shape == RamLeft ? 1.0f : -1.0f;
                    std::vector<glm::vec3> along;
                    std::vector<float> radius;
                    constexpr int Steps = 13;
                    for (int i = 0; i < Steps; i++) {
                        // (Up and back from the brow, down behind the ear and forward again under it, drawing in and out to the side.)
                        const float u = static_cast<float>(i) / static_cast<float>(Steps - 1);
                        const float angle = 0.9f + 5.6f * u, r = 0.36f - 0.2f * u;
                        along.push_back({r * std::cos(angle), r * std::sin(angle), z * (-0.34f + 0.74f * u)});
                        radius.push_back((0.135f * (1.0f - 0.9f * u) + 0.004f) * (i % 2 == 0 ? 1.06f : 0.94f));
                    }
                    sweep(mesh, along, radius, 8, 0.62f);
                    break;
                }
                case NoseHorn:
                    sweep(mesh, {{0.02f, -0.5f, 0.0f}, {0.1f, -0.22f, 0.0f}, {0.1f, 0.06f, 0.0f}, {0.02f, 0.3f, 0.0f}, {-0.14f, 0.5f, 0.0f}}, {0.4f, 0.31f, 0.21f, 0.11f, 0.006f}, 9, 0.62f);
                    break;
                case Claws:
                    for (const float z : {-0.34f, 0.0f, 0.34f}) {
                        const float on = z == 0.0f ? 0.08f : 0.0f;
                        sweep(mesh, {{-0.5f + on, 0.02f, z}, {-0.12f + on, 0.3f, z}, {0.2f + on, 0.08f, z}, {0.42f + on, -0.48f, z * 1.05f}}, {0.2f, 0.17f, 0.12f, 0.006f}, 5, 0.75f, 0.72f);
                    }
                    break;
                case Mane: {
                    // (Three rings of locks, each from round the neck out and back, the front ring standing up most, the last the longest.)
                    for (int ringAt = 0; ringAt < 3; ringAt++) {
                        constexpr int Locks = 13;
                        const float x = 0.42f - 0.3f * static_cast<float>(ringAt);
                        const float reach = 0.4f + 0.05f * static_cast<float>(ringAt);
                        for (int k = 0; k < Locks; k++) {
                            const float angle = 6.2831853f * (static_cast<float>(k) + 0.5f * static_cast<float>(ringAt % 2)) / static_cast<float>(Locks);
                            const float vary = 0.9f + 0.1f * std::sin(static_cast<float>(k * 5 + ringAt * 3));
                            const glm::vec3 out(0.0f, std::sin(angle), std::cos(angle));
                            const glm::vec3 foot = glm::vec3(x, 0.0f, 0.0f) + out * 0.24f;
                            const glm::vec3 bend = glm::vec3(x - 0.02f, 0.0f, 0.0f) + out * (reach * vary);
                            // (Down at the throat they hang, a beard.)
                            const glm::vec3 tip = glm::vec3(x - 0.36f + 0.1f * static_cast<float>(ringAt), 0.0f, 0.0f) + out * (std::min(0.5f, reach + 0.06f) * vary) - glm::vec3(0.0f, out.y < -0.5f ? 0.02f : 0.0f, 0.0f);
                            sweep(mesh, {foot, bend, tip}, {0.12f, 0.1f, 0.006f}, 5, 0.66f);
                        }
                    }
                    loft(mesh, 0, 12, 2.0f, {{-0.46f, 0.5f, 0.5f, 0.5f}, {-0.2f, 0.78f, 0.78f, 0.78f}, {0.2f, 0.8f, 0.8f, 0.8f}, {0.46f, 0.52f, 0.52f, 0.52f}});
                    break;
                }
                case Jaw:
                    // (Hinged at the back, its front a little down: the mouth stands open.)
                    sweep(mesh, {{-0.5f, 0.28f, 0.0f}, {-0.2f, 0.12f, 0.0f}, {0.16f, -0.06f, 0.0f}, {0.4f, -0.14f, 0.0f}, {0.5f, -0.1f, 0.0f}}, {0.24f, 0.28f, 0.27f, 0.2f, 0.04f}, 10, 0.72f, 1.75f);
                    break;
                case Teeth:
                    for (const float z : {-1.0f, 1.0f}) {
                        constexpr int Row = 5;
                        for (int i = 0; i < Row; i++) {
                            // (Long at the front, one in from the end: the fangs.)
                            const float u = static_cast<float>(i) / static_cast<float>(Row - 1);
                            const float x = -0.42f + 0.86f * u, tall = i == Row - 2 ? 1.0f : i == Row - 1 ? 0.5f : 0.45f + 0.08f * static_cast<float>(i % 2);
                            const float in = i == Row - 1 ? 0.26f : 0.42f;
                            sweep(mesh, {{x, 0.5f, z * in}, {x + 0.01f, 0.5f - 0.55f * tall, z * in}, {x - 0.02f, 0.5f - tall, z * in * 0.95f}}, {0.065f, 0.045f, 0.004f}, 4, 0.9f);
                        }
                    }
                    break;
                case BrowLeft:
                case BrowRight: {
                    // (Low at the nose, rising outward and back.)
                    const float z = shape == BrowLeft ? 1.0f : -1.0f;
                    sweep(mesh, {{0.5f, -0.3f, -0.36f * z}, {0.24f, -0.12f, 0.0f}, {-0.1f, 0.1f, 0.22f * z}, {-0.5f, 0.38f, 0.2f * z}}, {0.05f, 0.24f, 0.26f, 0.03f}, 6, 0.7f);
                    break;
                }
                case BatLeft: batWing(mesh, 1.0f); break;
                case BatRight: batWing(mesh, -1.0f); break;
                case Shell: {
                    // (Bands from the front to the back, the edge of each standing out over the one behind.)
                    constexpr int Bands = 6;
                    std::vector<Ring> rings;
                    for (int i = 0; i < Bands; i++) {
                        const float a = -0.5f + static_cast<float>(i) / Bands, b = -0.5f + static_cast<float>(i + 1) / Bands;
                        const auto dome = [](float x) { return std::sqrt(std::max(0.05f, 1.0f - std::pow(std::fabs(x) * 1.98f, 2.4f))); };
                        const float low = dome(a) * 0.9f, high = std::min(1.0f, dome(b - 0.02f) * 0.9f + 0.09f);
                        rings.push_back({a + 0.002f, low, low, low});
                        rings.push_back({b - 0.03f, high, high, high});
                    }
                    loft(mesh, 0, 16, 2.2f, rings);
                    break;
                }
                case PincerLeft:
                case PincerRight: {
                    const float z = shape == PincerLeft ? 1.0f : -1.0f;
                    // The arm out from the chest, the hand, and its two fingers closing on nothing.
                    sweep(mesh, {{-0.5f, 0.0f, -0.3f * z}, {-0.34f, 0.12f, 0.12f * z}, {-0.16f, 0.04f, 0.28f * z}}, {0.13f, 0.11f, 0.09f}, 7, 0.72f);
                    sweep(mesh, {{-0.2f, 0.02f, 0.28f * z}, {-0.06f, 0.02f, 0.26f * z}, {0.08f, 0.02f, 0.2f * z}, {0.18f, 0.02f, 0.16f * z}}, {0.08f, 0.22f, 0.25f, 0.14f}, 8, 0.8f, 0.7f);
                    sweep(mesh, {{0.06f, 0.1f, 0.2f * z}, {0.24f, 0.32f, 0.18f * z}, {0.4f, 0.3f, 0.08f * z}, {0.5f, 0.12f, 0.0f}}, {0.13f, 0.12f, 0.08f, 0.006f}, 6, 0.8f, 0.7f);
                    sweep(mesh, {{0.06f, -0.08f, 0.2f * z}, {0.24f, -0.24f, 0.18f * z}, {0.38f, -0.2f, 0.08f * z}, {0.46f, -0.02f, 0.0f}}, {0.1f, 0.09f, 0.06f, 0.006f}, 6, 0.75f, 0.7f);
                    break;
                }
                case SpiderLegLeft:
                case SpiderLegRight: {
                    const float z = shape == SpiderLegLeft ? 1.0f : -1.0f;
                    sweep(mesh, {{0.0f, 0.1f, -0.5f * z}, {0.0f, 0.34f, -0.24f * z}, {0.0f, 0.46f, 0.02f * z}, {0.0f, 0.36f, 0.16f * z}}, {0.06f, 0.055f, 0.045f, 0.05f}, 6, 0.7f);
                    sweep(mesh, {{0.0f, 0.4f, 0.12f * z}, {0.0f, 0.24f, 0.26f * z}, {0.0f, -0.1f, 0.36f * z}, {0.0f, -0.5f, 0.47f * z}}, {0.045f, 0.042f, 0.03f, 0.006f}, 6, 0.8f);
                    break;
                }
                case Serpent:
                    sweep(mesh, {{-0.1f, -0.5f, 0.0f}, {-0.3f, -0.26f, 0.0f}, {-0.28f, 0.0f, 0.0f}, {-0.04f, 0.16f, 0.0f}, {-0.02f, 0.34f, 0.0f}, {0.14f, 0.42f, 0.0f}, {0.32f, 0.37f, 0.0f}, {0.5f, 0.3f, 0.0f}},
                          {0.13f, 0.13f, 0.12f, 0.105f, 0.09f, 0.13f, 0.12f, 0.03f}, 8, 0.7f, 1.2f);
                    break;
                case HydraNeck:
                    sweep(mesh, {{0.0f, -0.5f, 0.0f}, {-0.24f, -0.28f, 0.0f}, {-0.34f, -0.04f, 0.0f}, {-0.2f, 0.18f, 0.0f}, {-0.02f, 0.34f, 0.0f}, {0.2f, 0.42f, 0.0f}, {0.42f, 0.42f, 0.0f}},
                          {0.2f, 0.16f, 0.135f, 0.12f, 0.11f, 0.11f, 0.09f}, 9, 0.7f, 1.9f);
                    break;
                case Trunk:
                    sweep(mesh, {{-0.5f, 0.42f, 0.0f}, {-0.2f, 0.36f, 0.0f}, {0.04f, 0.18f, 0.0f}, {0.12f, -0.06f, 0.0f}, {0.08f, -0.28f, 0.0f}, {0.14f, -0.42f, 0.0f}, {0.32f, -0.43f, 0.0f}, {0.46f, -0.32f, 0.0f}},
                          {0.17f, 0.17f, 0.145f, 0.12f, 0.1f, 0.085f, 0.07f, 0.05f}, 9, 0.78f, 2.0f);
                    break;
                case Tusk:
                    sweep(mesh, {{-0.5f, 0.3f, 0.0f}, {-0.24f, 0.0f, 0.0f}, {0.06f, -0.22f, 0.0f}, {0.32f, -0.14f, 0.0f}, {0.46f, 0.14f, 0.0f}, {0.5f, 0.5f, 0.0f}}, {0.085f, 0.085f, 0.075f, 0.06f, 0.04f, 0.004f}, 7, 0.8f, 2.4f);
                    break;
                case ScytheLeft:
                case ScytheRight: {
                    const float z = shape == ScytheLeft ? 1.0f : -1.0f;
                    // The arm up and out from the chest, then the blade down from its elbow, hooked back, with a barbed edge.
                    sweep(mesh, {{-0.5f, -0.1f, -0.4f * z}, {-0.24f, 0.16f, 0.0f}, {0.1f, 0.42f, 0.24f * z}, {0.24f, 0.4f, 0.26f * z}}, {0.075f, 0.075f, 0.06f, 0.06f}, 7, 0.75f, 1.5f);
                    sweep(mesh, {{0.18f, 0.44f, 0.26f * z}, {0.4f, 0.22f, 0.26f * z}, {0.42f, -0.08f, 0.24f * z}, {0.26f, -0.34f, 0.2f * z}, {0.04f, -0.5f, 0.16f * z}}, {0.05f, 0.085f, 0.075f, 0.05f, 0.004f}, 6, 0.85f, 0.8f);
                    for (const float y : {0.12f, -0.04f, -0.2f}) {
                        sweep(mesh, {{0.36f + 0.1f * std::min(y, 0.0f), y, 0.24f * z}, {0.27f + 0.1f * std::min(y, 0.0f), y - 0.02f, 0.24f * z}, {0.2f + 0.1f * std::min(y, 0.0f), y - 0.07f, 0.24f * z}}, {0.03f, 0.02f, 0.003f}, 4, 0.9f);
                    }
                    break;
                }
                case AntlerLeft:
                case AntlerRight: {
                    const float z = shape == AntlerLeft ? 1.0f : -1.0f;
                    sweep(mesh, {{0.02f, -0.5f, -0.46f * z}, {-0.14f, -0.28f, -0.3f * z}, {-0.26f, -0.04f, -0.04f * z}, {-0.24f, 0.18f, 0.2f * z}, {-0.12f, 0.36f, 0.34f * z}, {0.06f, 0.5f, 0.4f * z}}, {0.06f, 0.052f, 0.046f, 0.038f, 0.027f, 0.004f}, 7, 0.72f);
                    sweep(mesh, {{-0.04f, -0.42f, -0.4f * z}, {0.16f, -0.34f, -0.36f * z}, {0.36f, -0.2f, -0.34f * z}, {0.46f, -0.02f, -0.32f * z}}, {0.036f, 0.034f, 0.024f, 0.003f}, 6, 0.75f);
                    sweep(mesh, {{-0.2f, -0.18f, -0.2f * z}, {0.02f, -0.1f, -0.14f * z}, {0.2f, 0.04f, -0.1f * z}, {0.28f, 0.22f, -0.06f * z}}, {0.034f, 0.032f, 0.022f, 0.003f}, 6, 0.75f);
                    sweep(mesh, {{-0.26f, 0.08f, 0.1f * z}, {-0.4f, 0.22f, 0.14f * z}, {-0.46f, 0.44f, 0.12f * z}}, {0.032f, 0.026f, 0.003f}, 6, 0.75f);
                    sweep(mesh, {{-0.2f, 0.26f, 0.27f * z}, {-0.04f, 0.3f, 0.4f * z}, {0.12f, 0.28f, 0.5f * z}}, {0.028f, 0.022f, 0.003f}, 6, 0.75f);
                    break;
                }
                case PalmLeft:
                case PalmRight: {
                    const float z = shape == PalmLeft ? 1.0f : -1.0f;
                    sweep(mesh, {{0.0f, -0.5f, -0.5f * z}, {0.0f, -0.42f, -0.3f * z}, {-0.02f, -0.28f, -0.1f * z}}, {0.07f, 0.065f, 0.07f}, 7, 0.75f);
                    // (Flat: wide along x, thin the other way.)
                    const std::vector<glm::vec3> palm = {{0.0f, -0.34f, -0.16f * z}, {-0.02f, -0.2f, 0.04f * z}, {-0.04f, -0.02f, 0.2f * z}, {-0.06f, 0.14f, 0.28f * z}};
                    const std::vector<float> wide = {0.07f, 0.24f, 0.33f, 0.24f};
                    const uint32_t first = static_cast<uint32_t>(mesh.positions.size());
                    sweep(mesh, palm, {0.05f, 0.05f, 0.045f, 0.03f}, 8, 0.8f);
                    for (size_t i = first; i < mesh.positions.size(); i++) {
                        const size_t row = std::min<size_t>((i - first) / 9, 3);
                        const float r = row == 0 || row == 1 ? 0.05f : row == 2 ? 0.045f : 0.03f;
                        mesh.positions[i].x = palm[row].x + (mesh.positions[i].x - palm[row].x) * wide[row] / r;
                    }
                    const float at[5][3] = {{0.27f, -0.06f, 0.12f}, {0.2f, 0.1f, 0.24f}, {0.02f, 0.14f, 0.28f}, {-0.16f, 0.12f, 0.26f}, {-0.3f, 0.0f, 0.18f}};
                    const float to[5][3] = {{0.48f, 0.14f, 0.14f}, {0.32f, 0.36f, 0.34f}, {0.05f, 0.48f, 0.42f}, {-0.24f, 0.42f, 0.44f}, {-0.48f, 0.24f, 0.4f}};
                    for (int i = 0; i < 5; i++) {
                        const glm::vec3 a(at[i][0], at[i][1], at[i][2] * z), b(to[i][0], to[i][1], to[i][2] * z);
                        sweep(mesh, {a - 0.25f * (b - a), 0.5f * (a + b) + glm::vec3(0.0f, -0.03f, 0.0f), b}, {0.05f, 0.036f, 0.003f}, 6, 0.9f);
                    }
                    break;
                }
                case TentaclePiece:
                    sweep(mesh, {{0.0f, -0.5f, 0.0f}, {0.0f, -0.46f, 0.0f}, {0.0f, -0.38f, 0.0f}, {0.0f, 0.38f, 0.0f}, {0.0f, 0.46f, 0.0f}, {0.0f, 0.5f, 0.0f}}, {0.16f, 0.38f, 0.5f, 0.39f, 0.3f, 0.1f}, 9, 0.86f);
                    break;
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
        // every leg reaching the ground (a dark hoof, or on one that hunts two claws; none where it has hooves of its own), fangs under
        // the snout (one that hunts; a monster gets its teeth and the rest from animallooks.hpp's dressMonster), a curved tip on each horn or antler and
        // a tuft at the end of a long tail. P is ChickenView's Part (offset, size, texture, head, leg).
        template <class P>
        std::vector<P> withDetails(const P* parts, size_t count, bool hunts, bool monster) {
            std::vector<P> all(parts, parts + count);
            if (count == 0) return all;
            auto has = [](const P& part, const char* word) { return part.texture != nullptr && std::string(part.texture).find(word) != std::string::npos; };
            bool hoofed = false;
            size_t body = 0;
            float bodyVolume = -1.0f;
            for (size_t i = 0; i < count; i++) {
                hoofed = hoofed || (!parts[i].saddle && has(parts[i], "hoof"));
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
            // How much of a leg's width its lower part has: long legs slim, a heavy one's stout. Of what shows under the body.
            const bool pillars = torso.size.x > 2.0f && torso.size.y > 0.9f;
            const auto slimOf = [&](const P& leg) {
                // (The heaviest stand on pillars, all one part.)
                if (pillars) return 0.94f;
                const float below = std::min(leg.offset.y + 0.5f * leg.size.y, torso.offset.y - 0.5f * torso.size.y) - (leg.offset.y - 0.5f * leg.size.y);
                return std::clamp(0.6f + 0.1f * (4.2f - below / std::max({leg.size.x, leg.size.z, 0.01f})), 0.6f, 0.8f);
            };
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
                // The foot, round the leg's slim end and the same swing: a hunter's two claws in front, a grazer's dark hoof.
                const float footScale = std::min(0.96f, 1.25f * slimOf(leg));
                const float footWidthX = leg.size.x * footScale, footWidthZ = leg.size.z * footScale;
                if (hunts) {
                    const float tall = std::min(0.16f * leg.size.y, 0.9f * leg.size.x);
                    part(leg, leg.offset + glm::vec3(0.08f * leg.size.x, -0.5f * leg.size.y + 0.5f * tall, 0.0f), glm::vec3(leg.size.x * 1.25f * footScale, tall, leg.size.z * 1.2f * footScale), nullptr);
                    all.back().segment = 16;
                    const glm::vec3 claw(0.3f * leg.size.x + 0.01f, 0.2f * leg.size.x + 0.005f, 0.2f * leg.size.z + 0.004f);
                    if (monster) {
                        // (Three hooked ones, all one part.)
                        const glm::vec3 hooks(0.55f * leg.size.x + 0.015f, 0.38f * leg.size.x + 0.008f, 1.05f * footWidthZ);
                        part(leg, leg.offset + glm::vec3(0.08f * leg.size.x + 0.55f * leg.size.x * footScale + 0.28f * hooks.x, -0.5f * leg.size.y + 0.5f * hooks.y, 0.0f), hooks, bone);
                        all.back().segment = segmentOf(Claws);
                        continue;
                    }
                    for (float side : {-1.0f, 1.0f}) {
                        part(leg, leg.offset + glm::vec3(0.62f * leg.size.x, -0.5f * leg.size.y + 0.5f * claw.y, side * 0.26f * footWidthZ), claw, bone);
                    }
                } else {
                    const float tall = std::min(0.1f * leg.size.y, 0.06f);
                    part(leg, leg.offset + glm::vec3(0.0f, -0.5f * leg.size.y + 0.5f * tall - 0.002f, 0.0f), glm::vec3(footWidthX + 0.006f, tall, footWidthZ + 0.006f),
                         "textures/beast_hoof.png");
                }
            }
            if (hunts && !monster) {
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
                        all.back().segment = 24;
                    }
                }
            }
            for (size_t i = 0; i < count; i++) {
                const P& p = parts[i];
                if (p.saddle) continue;
                const int shape = shapeFor(p.size, p.leg != 0, p.texture != nullptr ? p.texture : "", p.segment);
                if (p.head && shape == SpindleY && (has(p, "antler") || (has(p, "horn") && !monster))) {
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
            int longLegs = 0;
            for (size_t i = 0; i < count; i++) {
                const P& leg = parts[i];
                longLegs += leg.leg != 0 && !leg.saddle && leg.offset.y - 0.5f * leg.size.y <= 0.05f && leg.size.y >= 0.3f && shapeFor(leg.size, true, "") == Limb ? 1 : 0;
            }
            for (size_t i = 0; i < count; i++) {
                const P leg = all[i];
                const float bottom = leg.offset.y - 0.5f * leg.size.y, length = leg.size.y;
                if (pillars || leg.leg == 0 || leg.saddle || bottom > 0.05f || length < 0.3f || shapeFor(leg.size, true, "") != Limb) continue;
                bool alone = true;
                for (size_t j = 0; j < count; j++) {
                    const P& other = parts[j];
                    alone = alone && (j == i || other.leg == 0 || std::fabs(other.offset.x - leg.offset.x) >= 0.02f || std::fabs(other.offset.z - leg.offset.z) >= 0.02f
                                      || other.offset.y < leg.offset.y);
                }
                if (!alone) continue;
                // (Of what shows under the body: the leg itself goes on up into it.)
                const float shows = std::min(bottom + length, torso.offset.y - 0.5f * torso.size.y) - bottom;
                const float slim = slimOf(leg);
                // A hind leg of four (a slim one: a hippo's stands straight) is a ham and a cannon, the hock a little under halfway up
                // what shows; the ham broad fore and aft where it goes into the rump, as far as its length and the body's depth allow.
                if (!pillars && longLegs == 4 && leg.offset.x < torso.offset.x - 0.1f * torso.size.x && shows >= 2.6f * std::max(leg.size.x, leg.size.z)) {
                    const float top = bottom + length, hock = bottom + 0.44f * shows;
                    all[i].offset.y = 0.5f * (hock + top);
                    all[i].size.y = top - hock;
                    all[i].size.x = std::max(1.2f * leg.size.x, std::min({leg.size.x / 0.32f, 0.8f * torso.size.y, 0.8f * (top - hock)}));
                    all[i].size.z = 1.3f * leg.size.z;
                    all[i].segment = 19;
                    P cannon = leg;
                    const float cannonTall = (hock - bottom) / 0.88f;
                    cannon.offset.y = bottom + 0.5f * cannonTall;
                    cannon.size = glm::vec3(leg.size.x * slim, cannonTall, leg.size.z * slim);
                    cannon.segment = 17;
                    all.push_back(cannon);
                    continue;
                }
                const float knee = bottom + 0.48f * shows;
                const float shin = (knee - bottom) / 0.88f;
                all[i].offset.y = 0.5f * (knee + bottom + length);
                all[i].size.y = bottom + length - knee;
                // (Wide fore and aft where it goes into the body, as far as its length allows.)
                all[i].size.x = std::max(leg.size.x, std::min(1.75f * leg.size.x, 0.7f * all[i].size.y));
                all[i].size.z = 1.08f * leg.size.z;
                all[i].segment = 1;
                P lower = leg;
                lower.offset.y = bottom + 0.5f * shin;
                lower.size = glm::vec3(leg.size.x * slim, shin, leg.size.z * slim);
                lower.segment = 2;
                all.push_back(lower);
            }
            return all;
        }
    }
}
