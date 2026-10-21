#pragma once
// The trees' meshes (drawn by Client/terrainview.cpp; where they stand, their trunks to bump into and chop are
// Terrain/trees.hpp, the same everywhere): stylised low-poly shapes with flat facets. A trunk tapers up from a flared
// foot, a broadleaf tree lifts a few branches into a crown of lumpy faceted clumps, a pine stands in drooping tiers of
// faceted cones. Every number past the tree's own (kind, size, place) comes from its variant bits, so each client draws it
// alike. V is Tomulo::Vertex (pos, color, texCoord, normal).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <glm/glm.hpp>
#include "Terrain/trees.hpp"

namespace Tomulo::TreeMesh {
    namespace Detail {
        template <class V>
        struct Builder {
            std::vector<V>& vertices;
            std::vector<uint32_t>& indices;
            float spread;
            // One flat facet (a, b, c counter clockwise from outside; turned round if its face looks towards inside).
            void tri(glm::vec3 a, glm::vec3 b, glm::vec3 c, const glm::vec3& inside, glm::vec2 uv, glm::vec3 tint) {
                glm::vec3 n = glm::cross(b - a, c - a);
                const float length = glm::length(n);
                if (length < 1e-9f) return;
                n /= length;
                if (glm::dot(n, (a + b + c) / 3.0f - inside) < 0.0f) {
                    std::swap(b, c);
                    n = -n;
                }
                // (shader.frag takes a red or green above 1.5 for sky or water: keep the tints under it.)
                tint.r = std::min(tint.r, 1.4f);
                tint.g = std::min(tint.g, 1.4f);
                const uint32_t base = static_cast<uint32_t>(vertices.size());
                // (A small spread of texture under each facet: zero derivatives upset some drivers' filtering.)
                vertices.push_back(V{a, tint, uv + glm::vec2(-spread, spread), n});
                vertices.push_back(V{b, tint, uv + glm::vec2(spread, spread), n});
                vertices.push_back(V{c, tint, uv + glm::vec2(0.0f, -spread), n});
                indices.push_back(base);
                indices.push_back(base + 1);
                indices.push_back(base + 2);
            }
            // A faceted trunk or branch along a bent line: rings (centre, radius) of `sides` corners, its end closed.
            void limb(const std::vector<std::pair<glm::vec3, float>>& rings, int sides, float turn, glm::vec2 uv, glm::vec3 tint, float darkFoot = 1.0f) {
                std::vector<std::vector<glm::vec3>> at;
                for (size_t r = 0; r < rings.size(); r++) {
                    const glm::vec3 along = glm::normalize(r + 1 < rings.size() ? rings[r + 1].first - rings[r].first : rings[r].first - rings[r - 1].first);
                    const glm::vec3 side = glm::normalize(glm::cross(along, std::fabs(along.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
                    const glm::vec3 other = glm::cross(along, side);
                    std::vector<glm::vec3> ring;
                    for (int k = 0; k < sides; k++) {
                        const float a = turn + 6.2831853f * static_cast<float>(k) / static_cast<float>(sides);
                        ring.push_back(rings[r].first + rings[r].second * (std::cos(a) * side + std::sin(a) * other));
                    }
                    at.push_back(ring);
                }
                for (size_t r = 0; r + 1 < at.size(); r++) {
                    const glm::vec3 inside = 0.5f * (rings[r].first + rings[r + 1].first);
                    const glm::vec3 shade = tint * (r == 0 ? darkFoot : 1.0f);
                    for (int k = 0; k < sides; k++) {
                        const int n = (k + 1) % sides;
                        tri(at[r][k], at[r][n], at[r + 1][n], inside, uv, shade);
                        tri(at[r][k], at[r + 1][n], at[r + 1][k], inside, uv, shade);
                    }
                }
                const glm::vec3 end = rings.back().first;
                const glm::vec3 inside = end - glm::normalize(end - rings[rings.size() - 2].first) * 0.01f;
                for (int k = 1; k + 1 < sides; k++) tri(at.back()[0], at.back()[k], at.back()[k + 1], inside, uv, tint);
            }
            // A lumpy clump of leaves: an icosahedron (20 facets; 80 split once), its corners pushed in and out a little,
            // squashed to these radii and turned about the upright. Lighter on top, darker underneath.
            template <class R>
            void clump(glm::vec3 centre, glm::vec3 radii, bool fine, float turn, glm::vec2 uv, glm::vec3 tint, R& random) {
                const float t = 1.6180339f;
                std::vector<glm::vec3> p = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
                std::vector<std::array<int, 3>> f = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                                                     {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
                for (auto& q : p) q = glm::normalize(q);
                if (fine) {
                    std::vector<std::array<int, 3>> split;
                    auto middle = [&](int a, int b) {
                        p.push_back(glm::normalize(p[a] + p[b]));
                        return static_cast<int>(p.size()) - 1;
                    };
                    for (auto& face : f) {
                        // (Each new corner made once per edge: shared, so the jitter below leaves no cracks.)
                        int m[3];
                        for (int e = 0; e < 3; e++) {
                            const int a = std::min(face[e], face[(e + 1) % 3]), b = std::max(face[e], face[(e + 1) % 3]);
                            int found = -1;
                            for (size_t q = 12; q < p.size(); q++) {
                                if (glm::length(p[q] - glm::normalize(p[a] + p[b])) < 1e-4f) found = static_cast<int>(q);
                            }
                            m[e] = found >= 0 ? found : middle(a, b);
                        }
                        split.push_back({face[0], m[0], m[2]});
                        split.push_back({m[0], face[1], m[1]});
                        split.push_back({m[2], m[1], face[2]});
                        split.push_back({m[0], m[1], m[2]});
                    }
                    f = split;
                }
                const float c = std::cos(turn), s = std::sin(turn);
                for (auto& q : p) {
                    q *= 0.82f + 0.32f * random();
                    q = glm::vec3(q.x * c - q.z * s, q.y, q.x * s + q.z * c) * radii + centre;
                }
                for (const auto& face : f) {
                    const float up = ((p[face[0]].y + p[face[1]].y + p[face[2]].y) / 3.0f - centre.y) / std::max(radii.y, 0.01f);
                    tri(p[face[0]], p[face[1]], p[face[2]], centre, uv, tint * (0.9f + 0.14f * up) * (0.95f + 0.1f * random()));
                }
            }
            // A drooping tier of needles: a ragged faceted cone from its tip down to a skirt of `sides` points, closed
            // underneath by a shallow cone up to the trunk.
            template <class R>
            void tier(glm::vec3 foot, float radius, float height, int sides, float turn, glm::vec2 uv, glm::vec3 tint, R& random) {
                const glm::vec3 tip = foot + glm::vec3(0.0f, height, 0.0f);
                const glm::vec3 under = foot + glm::vec3(0.0f, height * 0.3f, 0.0f);
                std::vector<glm::vec3> rim;
                for (int k = 0; k < sides; k++) {
                    const float a = turn + 6.2831853f * (static_cast<float>(k) + 0.25f * random()) / static_cast<float>(sides);
                    const float r = radius * (0.85f + 0.25f * random());
                    rim.push_back(foot + glm::vec3(std::cos(a) * r, -0.12f * height * random(), std::sin(a) * r));
                }
                const glm::vec3 inside = foot + glm::vec3(0.0f, 0.4f * height, 0.0f);
                for (int k = 0; k < sides; k++) {
                    const int n = (k + 1) % sides;
                    tri(rim[k], rim[n], tip, inside, uv, tint * (k % 2 == 0 ? 1.0f : 0.9f));
                    tri(rim[n], rim[k], under, inside + glm::vec3(0.0f, height, 0.0f), uv, tint * 0.6f);
                }
            }
            // A small lump (a speck of light, a bud): an octahedron.
            void bead(glm::vec3 centre, float r, glm::vec2 uv, glm::vec3 tint) {
                const glm::vec3 a[6] = {{r, 0, 0}, {-r, 0, 0}, {0, r, 0}, {0, -r, 0}, {0, 0, r}, {0, 0, -r}};
                for (int x : {0, 1})
                    for (int y : {2, 3})
                        for (int z : {4, 5}) tri(centre + a[x], centre + a[y], centre + a[z], centre, uv, tint);
            }
        };
    }

    // Adds one tree to a mesh. Positions are relative to origin (small numbers). A growing tree is the same shape, smaller
    // (tree.scale). lodStep is its column's level of detail (TerrainView::stepOf): past the full ring the trunk reaches a
    // meter into the ground (the coarse ground there lies a little off), and it is drawn
    // plainer: fewer and simpler clumps, no branches, every other tier.
    template <class V>
    void appendTree(std::vector<V>& vertices, std::vector<uint32_t>& indices, const Terrain::Trees::Tree& tree, const glm::dvec3& origin, bool snowy = false, int lodStep = 1,
                    bool autumn = false) {
        using namespace Terrain;
        // The atlas has 2 x 3 cells (tools/generate_tree_texture.py); these are their middles.
        const glm::vec2 bark(0.25f, 1.0f / 6.0f), greenLeaves(0.75f, 1.0f / 6.0f), needles(0.25f, 0.5f), birchBark(0.75f, 0.5f), paleLeaves(0.25f, 5.0f / 6.0f);
        Detail::Builder<V> b{vertices, indices, 0.08f};
        // Random numbers for the shape, from its variant bits.
        uint32_t state = tree.variant | 1u;
        auto random = [&state]() {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
        };
        const float s = tree.scale;
        // Young trunks are thin, but not as thin as they are small.
        const float thick = std::max(s, 0.45f);
        const glm::vec3 foot(static_cast<float>(tree.xMm * 0.001 - origin.x), static_cast<float>(tree.baseMm * 0.001 - origin.y), static_cast<float>(tree.zMm * 0.001 - origin.z));
        const float trunk = static_cast<float>(tree.trunkMm) * 0.001f;
        const float sunk = lodStep > 1 ? 1.0f : 0.0f;
        const bool plain = lodStep >= 2;
        const float turn = random() * 6.2831853f;
        // A slight lean (the foot stays where the trunk collides; the top is off by at most 4 % of the height).
        const float leanAngle = random() * 6.2831853f, leanBy = 0.04f * random();
        const glm::vec3 lean(std::cos(leanAngle) * leanBy, 0.0f, std::sin(leanAngle) * leanBy);
        auto up = [&](float height) { return foot + glm::vec3(0.0f, height, 0.0f) + lean * height; };

        if (tree.kind == Trees::Pine || tree.kind == Trees::GiantCedar) {
            // A giant cedar is a pine grown huge: a thick red trunk, bare most of the way up, under more and wider tiers.
            const bool giantCedar = tree.kind == Trees::GiantCedar;
            const float width = (giantCedar ? Trees::GiantCedarTrunkWidth : 0.5f) * thick;
            const glm::vec3 barkTint = (giantCedar ? glm::vec3(1.25f, 0.68f, 0.52f) : glm::vec3(1.0f)) * (0.85f + 0.15f * random());
            const float pineWidths[7] = {3.6f, 3.0f, 2.4f, 1.8f, 1.2f, 0.7f, 0.0f};
            const float giantCedarWidths[7] = {5.2f, 4.6f, 4.0f, 3.3f, 2.6f, 1.8f, 1.0f};
            const int tiers = giantCedar ? 7 : 6;
            const float step = (giantCedar ? 1.15f : 0.85f) * s;
            const float tiersFrom = trunk * (giantCedar ? 0.55f : 0.35f);
            const float crownTop = tiersFrom + static_cast<float>(tiers) * step + 0.6f * s;
            // The trunk: flared at the foot, narrowing up through the tiers to a point near the top.
            const int sides = plain ? 5 : giantCedar ? 8 : 6;
            b.limb({{up(-sunk), width * 0.75f}, {up(0.3f * s), width * 0.55f}, {up(trunk), width * 0.45f}, {up(crownTop - 0.8f * s), width * 0.12f}}, sides, turn, bark, barkTint, 0.85f);
            const glm::vec3 needleTint = snowy ? glm::vec3(0.85f, 0.9f, 0.95f) : giantCedar ? glm::vec3(0.8f, 0.95f, 0.85f) : glm::vec3(1.0f);
            for (int t = 0; t < tiers; t++) {
                const float radius = 0.5f * std::max((giantCedar ? giantCedarWidths[t] : pineWidths[t]) * s * (0.9f + 0.2f * random()), 0.5f * s) * 1.12f;
                const glm::vec3 tint = needleTint * (0.8f + 0.3f * random());
                const float tierTurn = random() * 6.2831853f;
                if (plain && t % 2 == 1) continue;
                const float height = (giantCedar ? 1.25f : 0.95f) * s * 1.5f + (plain && t + 1 < tiers ? step : 0.0f);
                const glm::vec3 at = up(tiersFrom + static_cast<float>(t) * step - 0.15f * s);
                b.tier(at, radius, height, plain ? 6 : giantCedar ? 9 : 8, tierTurn, needles, tint, random);
                if (snowy) {
                    // Snow on the tier: a pale cap over its upper part (the birch bark cell, tinted white).
                    b.tier(at + glm::vec3(0.0f, height * 0.42f, 0.0f), radius * 0.62f, height * 0.6f, plain ? 5 : 7, tierTurn + 0.3f, birchBark, glm::vec3(1.3f, 1.35f, 1.4f), random);
                }
            }
            return;
        }

        const bool birch = tree.kind == Trees::Birch;
        const bool maple = tree.kind == Trees::Maple;
        const bool cherry = tree.kind == Trees::Cherry;
        const bool willow = tree.kind == Trees::Willow;
        const bool mahogany = tree.kind == Trees::Mahogany;
        const bool yew = tree.kind == Trees::Yew;
        const bool aetherwood = tree.kind == Trees::Aetherwood;
        const glm::vec2 leaves = maple || cherry || aetherwood ? paleLeaves : greenLeaves;
        const float width = (birch ? 0.4f : cherry ? 0.45f : aetherwood ? 0.5f : willow ? 0.65f : mahogany ? 0.62f : yew ? 0.75f : 0.55f) * thick;
        // Bark: birch is pale, cherry reddish, willow dark and thick, mahogany a deep red brown, yew red and flaky, an aetherwood
        // tree's pale and silvery blue, the others brown.
        const glm::vec3 barkTint = (cherry ? glm::vec3(1.1f, 0.75f, 0.7f) : willow ? glm::vec3(0.6f, 0.6f, 0.55f) : mahogany ? glm::vec3(0.85f, 0.52f, 0.42f)
                                    : yew ? glm::vec3(1.0f, 0.62f, 0.5f) : aetherwood ? glm::vec3(0.72f, 0.84f, 1.05f) : glm::vec3(1.0f)) * (0.9f + 0.1f * random());
        const glm::vec2 barkCell = birch || aetherwood ? birchBark : bark;
        // Leaves: maple turns red, orange or gold (each tree its own), cherry blossoms pink, willow is a pale yellow green,
        // mahogany a rich deep green, yew nearly black green, and an aetherwood tree glows turquoise.
        glm::vec3 tint(1.0f);
        if (birch) {
            tint = glm::vec3(1.15f, 1.2f, 0.8f);
        } else if (maple) {
            tint = glm::mix(glm::mix(glm::vec3(0.85f, 0.2f, 0.1f), glm::vec3(0.95f, 0.5f, 0.1f), random()), glm::vec3(0.9f, 0.75f, 0.15f), random() * 0.5f);
        } else if (cherry) {
            tint = glm::vec3(1.0f, 0.62f, 0.74f) * (0.92f + 0.16f * random());
        } else if (willow) {
            tint = glm::vec3(1.3f, 1.25f, 0.75f);
        } else if (mahogany) {
            tint = glm::vec3(0.7f, 0.95f, 0.55f);
        } else if (yew) {
            tint = glm::vec3(0.4f, 0.6f, 0.42f);
        } else if (aetherwood) {
            tint = glm::vec3(0.5f, 1.2f, 1.35f) * (0.92f + 0.16f * random());
        }
        // In the autumn forest the broadleaf trees turn, each its own colour (from its variant bits, not the shape's
        // numbers): orange, red, yellow, gold-brown, a few still green. The rare kinds keep theirs.
        glm::vec2 leafCell = leaves;
        if (autumn && !cherry && !yew && !aetherwood && !mahogany) {
            const glm::vec3 colours[5] = {{0.98f, 0.5f, 0.12f}, {0.88f, 0.2f, 0.1f}, {1.05f, 0.85f, 0.2f}, {0.78f, 0.46f, 0.16f}, {0.95f, 0.66f, 0.14f}};
            const uint32_t pick = (tree.variant >> 20) % 100u;
            if (pick >= 8u) {
                leafCell = paleLeaves;
                tint = colours[(tree.variant >> 9) % 5u] * (0.9f + 0.2f * static_cast<float>((tree.variant >> 3) % 64u) / 63.0f);
            }
        }
        // The crown's size and shape: a birch slim and tall, a cherry broad and low, a mahogany broad and high, a yew dense
        // and round, a willow a wide dome.
        const float size = (birch ? 0.8f : cherry ? 1.15f : willow ? 1.2f : mahogany ? 1.25f : yew ? 1.15f : 1.0f) * s;
        const glm::vec3 shape = birch ? glm::vec3(0.8f, 1.35f, 0.8f) : cherry ? glm::vec3(1.15f, 0.8f, 1.15f) : willow ? glm::vec3(1.1f, 0.85f, 1.1f)
                                : mahogany ? glm::vec3(1.15f, 0.85f, 1.15f) : yew ? glm::vec3(1.0f, 1.05f, 1.0f) : glm::vec3(1.0f);
        const float top = trunk;
        // The trunk: a flared foot (roots), tapering up into the crown, with a kink part way.
        const int sides = plain ? 5 : 7;
        const glm::vec3 kink = up(0.55f * top) + glm::vec3(std::cos(turn), 0.0f, std::sin(turn)) * (0.06f * s * random());
        if (plain) {
            b.limb({{up(-sunk), width * 0.55f}, {up(top + 0.6f * s), width * 0.35f}}, sides, turn, barkCell, barkTint);
        } else {
            b.limb({{up(-sunk), width * 0.85f}, {up(0.22f * s), width * 0.55f}, {kink, width * 0.48f}, {up(top + 0.7f * s), width * 0.32f}}, sides, turn, barkCell, barkTint, 0.85f);
        }
        // The crown: a big clump over the trunk, one above it, and one at the end of each branch (and a few more), each
        // turned and squashed its own way.
        const glm::vec3 middle = up(top + 0.9f * s);
        b.clump(middle, glm::vec3(1.95f, 1.25f, 1.95f) * shape * size, !plain, random() * 6.2831853f, leafCell, tint * (0.9f + 0.15f * random()), random);
        b.clump(up(top + 1.95f * s) + glm::vec3(0.3f * random() - 0.15f, 0.0f, 0.3f * random() - 0.15f) * s, glm::vec3(1.35f, 1.0f, 1.35f) * shape * size, false,
                random() * 6.2831853f, leafCell, tint * (1.0f + 0.15f * random()), random);
        const int branches = plain ? 2 : birch ? 3 : willow || mahogany ? 5 : 4;
        for (int i = 0; i < branches; i++) {
            const float angle = turn + (static_cast<float>(i) + 0.2f + 0.6f * random()) * 6.2831853f / static_cast<float>(branches);
            const glm::vec3 out(std::cos(angle), 0.0f, std::sin(angle));
            const float from = top * (0.62f + 0.25f * random());
            const float reach = (1.55f + 0.5f * random()) * size * (birch ? 0.75f : 1.0f);
            const glm::vec3 start = up(from);
            const glm::vec3 end = up(top + (willow ? 0.2f : 0.45f + 0.5f * random()) * s) + out * reach;
            if (!plain) {
                const glm::vec3 bend = glm::mix(start, end, 0.5f) + glm::vec3(0.0f, 0.12f * s, 0.0f) - out * 0.15f * reach;
                b.limb({{start, width * 0.26f}, {bend, width * 0.18f}, {end, width * 0.1f}}, 4, angle, barkCell, barkTint * 0.95f);
            }
            const float r = (1.05f + 0.35f * random()) * size;
            b.clump(end + glm::vec3(0.0f, 0.25f * s, 0.0f), glm::vec3(r, r * 0.78f, r) * glm::vec3(birch ? 0.8f : 1.0f, shape.y, birch ? 0.8f : 1.0f), false, random() * 6.2831853f,
                    leafCell, tint * (0.85f + 0.25f * random()), random);
        }
        if (plain) return;
        if (willow) {
            // Long strands hanging from the edge of the crown.
            for (int strand = 0; strand < 12; strand++) {
                const float angle = (static_cast<float>(strand) + random() * 0.5f) * 0.5236f;
                const float reach = (1.6f + random() * 0.6f) * size;
                const float length = (1.8f + random() * 1.4f) * s;
                const glm::vec3 hang = up(top + 0.5f * s) + glm::vec3(std::cos(angle) * reach, 0.0f, std::sin(angle) * reach);
                b.limb({{hang, 0.17f * s}, {hang + glm::vec3(0.0f, -length, 0.0f) + glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * 0.15f * s, 0.08f * s}}, 3, angle, leafCell,
                       tint * (0.9f + 0.25f * random()));
            }
        }
        if (aetherwood) {
            // Specks of light hanging about the crown.
            for (int speck = 0; speck < 10; speck++) {
                const float angle = random() * 6.2832f;
                const float reach = (0.8f + random() * 1.6f) * size;
                b.bead(up(top + (-0.6f + random() * 3.0f) * s) + glm::vec3(std::cos(angle) * reach, 0.0f, std::sin(angle) * reach), 0.11f * s, paleLeaves, glm::vec3(1.0f, 1.4f, 2.0f));
            }
        }
    }
}
