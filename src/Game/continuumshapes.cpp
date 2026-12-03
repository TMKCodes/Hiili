#include "Game/continuumshapes.hpp"

#include "Game/continuumsculpt.hpp"
#include "Game/dyeing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <utility>

namespace Tomulo {
    namespace Continuum {
        namespace {
            constexpr int S = Sculpt::Side;
            constexpr double Pi = 3.14159265358979;

            // The words of a text, lower case, a trailing plural "s" kept and dropped both ("reeds": "reeds", "reed").
            std::vector<std::string> tokens(const std::string& text) {
                std::vector<std::string> out;
                std::string word;
                auto flush = [&]() {
                    if (word.empty()) return;
                    out.push_back(word);
                    if (word.size() > 3 && word.back() == 's') out.push_back(word.substr(0, word.size() - 1));
                    word.clear();
                };
                for (char c : text) {
                    const char lower = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
                    if (lower >= 'a' && lower <= 'z') word += lower;
                    else flush();
                }
                flush();
                return out;
            }
            bool any(const std::vector<std::string>& words, std::initializer_list<const char*> wanted) {
                for (const std::string& w : words) {
                    for (const char* x : wanted) {
                        if (w == x) return true;
                    }
                }
                return false;
            }
            uint32_t mix(uint32_t h) {
                h ^= h >> 16;
                h *= 0x7feb352du;
                h ^= h >> 15;
                h *= 0x846ca68bu;
                h ^= h >> 16;
                return h;
            }
            uint32_t hash3(int x, int y, int z, uint32_t seed) {
                return mix(static_cast<uint32_t>(x) * 73856093u ^ static_cast<uint32_t>(y) * 19349663u ^ static_cast<uint32_t>(z) * 83492791u ^ seed);
            }
            uint8_t wool(int shade) { return Sculpt::woolCell(shade); }
            int roundUp(int cells) { return std::max(S, (cells + S - 1) / S * S); }

            // Drawing into a model: a cube of n cells a side, its middle across at (cx, cz).
            struct Canvas {
                Model m;
                double cx, cz;
                explicit Canvas(int n) : m(n, n, n), cx(n * 0.5), cz(n * 0.5) {}
                int n() const { return m.w; }
                void set(int x, int y, int z, uint8_t c) { m.set(x, y, z, c); }
                int lo(double v) const { return std::max(0, static_cast<int>(std::floor(v))); }
                int hi(double v) const { return std::min(n() - 1, static_cast<int>(std::ceil(v))); }
                // An ellipsoid; with fromY, only its part from that height up (a dome).
                void ellipsoid(double x0, double y0, double z0, double rx, double ry, double rz, uint8_t c, double fromY = -1e9) {
                    rx = std::max(rx, 0.6);
                    ry = std::max(ry, 0.6);
                    rz = std::max(rz, 0.6);
                    for (int y = std::max(lo(y0 - ry), lo(fromY)); y <= hi(y0 + ry); y++) {
                        for (int z = lo(z0 - rz); z <= hi(z0 + rz); z++) {
                            for (int x = lo(x0 - rx); x <= hi(x0 + rx); x++) {
                                const double dx = (x + 0.5 - x0) / rx, dy = (y + 0.5 - y0) / ry, dz = (z + 0.5 - z0) / rz;
                                if (dx * dx + dy * dy + dz * dz <= 1.0) set(x, y, z, c);
                            }
                        }
                    }
                }
                void box(double x0, double y0, double z0, double x1, double y1, double z1, uint8_t c) {
                    for (int y = lo(y0); y < static_cast<int>(std::ceil(y1)) && y < m.h; y++) {
                        for (int z = lo(z0); z < static_cast<int>(std::ceil(z1)) && z < m.d; z++) {
                            for (int x = lo(x0); x < static_cast<int>(std::ceil(x1)) && x < m.w; x++) set(x, y, z, c);
                        }
                    }
                }
                // An upright cone cut flat (radius r0 at y0 to r1 at y1); a column when they are the same. Colour 0 clears.
                void cone(double x0, double z0, double r0, double r1, double y0, double y1, uint8_t c) {
                    const double rMax = std::max({r0, r1, 0.72});
                    for (int y = lo(y0); y < static_cast<int>(std::ceil(y1)) && y < m.h; y++) {
                        const double t = y1 - y0 > 0.0 ? std::clamp((y + 0.5 - y0) / (y1 - y0), 0.0, 1.0) : 0.0;
                        // (At least the cells round its middle: a stalk one cell thick.)
                        const double r = std::max(0.72, r0 + (r1 - r0) * t);
                        for (int z = lo(z0 - rMax); z <= hi(z0 + rMax); z++) {
                            for (int x = lo(x0 - rMax); x <= hi(x0 + rMax); x++) {
                                const double dx = x + 0.5 - x0, dz = z + 0.5 - z0;
                                if (dx * dx + dz * dz <= r * r + 0.01) set(x, y, z, c);
                            }
                        }
                    }
                }
                void column(double x0, double z0, double r, double y0, double y1, uint8_t c) { cone(x0, z0, r, r, y0, y1, c); }
                // A disc standing upright, its face along z (a wheel).
                void wheel(double x0, double y0, double z0, double r, double thick, uint8_t c) {
                    for (int y = lo(y0 - r); y <= hi(y0 + r); y++) {
                        for (int x = lo(x0 - r); x <= hi(x0 + r); x++) {
                            const double dx = x + 0.5 - x0, dy = y + 0.5 - y0;
                            if (dx * dx + dy * dy <= r * r) box(x, y, z0 - thick * 0.5, x + 1, y + 1, z0 + thick * 0.5, c);
                        }
                    }
                }
                // A line of balls from a to b (a tube).
                void tube(double ax, double ay, double az, double bx, double by, double bz, double r, uint8_t c) {
                    const double length = std::sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay) + (bz - az) * (bz - az));
                    const int steps = std::max(1, static_cast<int>(length / std::max(0.5, r * 0.5)));
                    for (int i = 0; i <= steps; i++) {
                        const double t = static_cast<double>(i) / steps;
                        ellipsoid(ax + (bx - ax) * t, ay + (by - ay) * t, az + (bz - az) * t, r, r, r, c);
                    }
                }
                // Patches of another colour over the cells of one: blobs `size` cells across.
                void patches(uint8_t over, uint8_t c, uint32_t seed, int every, int size = 3) {
                    size = std::max(1, size);
                    for (int y = 0; y < m.h; y++) {
                        for (int z = 0; z < m.d; z++) {
                            for (int x = 0; x < m.w; x++) {
                                if (m.cells[m.index(x, y, z)] == over && hash3(x / size, y / size, z / size, seed) % static_cast<uint32_t>(every) == 0) m.cells[m.index(x, y, z)] = c;
                            }
                        }
                    }
                }
                // The cells of one colour between two heights in another (a band round a pot).
                void band(uint8_t over, uint8_t c, double y0, double y1) {
                    for (int y = lo(y0); y < static_cast<int>(std::ceil(y1)) && y < m.h; y++) {
                        for (int z = 0; z < m.d; z++) {
                            for (int x = 0; x < m.w; x++) {
                                if (m.cells[m.index(x, y, z)] == over) m.cells[m.index(x, y, z)] = c;
                            }
                        }
                    }
                }
            };
            // A colour by place: the given ones first, then the form's own.
            uint8_t colour(const std::vector<uint8_t>& given, size_t i, uint8_t own) {
                return i < given.size() ? given[i] : own;
            }

            // ---- Living things ----
            void carveFish(Canvas& k, const std::vector<uint8_t>& c, double L, uint32_t seed) {
                const uint8_t body = colour(c, 0, wool(Dyeing::Orange));
                const double cx = k.cx + L * 0.06, cy = std::max(L * 0.16 + 1.0, L * 0.3), cz = k.cz;
                k.ellipsoid(cx, cy, cz, L * 0.36, L * 0.15, L * 0.11, body);
                // The tail: a fin widening toward its end, one cell thick (more on a big fish).
                const double tailFrom = cx - L * 0.32, tailTo = cx - L * 0.5, thick = std::max(1.0, L * 0.03);
                for (int x = static_cast<int>(std::floor(tailTo)); x <= static_cast<int>(std::ceil(tailFrom)); x++) {
                    const double t = (tailFrom - (x + 0.5)) / std::max(1.0, tailFrom - tailTo);
                    if (t < 0.0 || t > 1.0) continue;
                    const double half = L * (0.04 + 0.14 * t);
                    for (int y = static_cast<int>(std::floor(cy - half)); y <= static_cast<int>(std::ceil(cy + half)); y++) {
                        if (std::fabs(y + 0.5 - cy) <= half) k.box(x, y, cz - thick * 0.5, x + 1, y + 1, cz + thick * 0.5, body);
                    }
                }
                // A fin on its back, and the eyes.
                for (int x = static_cast<int>(cx - L * 0.12); x <= static_cast<int>(cx + L * 0.06); x++) {
                    const int top = static_cast<int>(cy + L * 0.15);
                    const int fin = std::max(1, static_cast<int>(L * 0.08 * (1.0 - std::fabs(x - cx + L * 0.03) / (L * 0.1 + 1.0))));
                    k.box(x, top, cz - thick * 0.5, x + 1, top + fin, cz + thick * 0.5, body);
                }
                if (c.size() > 1) k.patches(body, c[1], seed, 3, std::max(2, static_cast<int>(L / 5)));
                const int ex = static_cast<int>(cx + L * 0.26), ey = static_cast<int>(cy + L * 0.03);
                const int ez = static_cast<int>(std::ceil(L * 0.08));
                k.set(ex, ey, static_cast<int>(cz) - ez, wool(Dyeing::Black));
                k.set(ex, ey, static_cast<int>(cz) + ez - 1, wool(Dyeing::Black));
            }
            void carveBird(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t body = colour(c, 0, wool(Dyeing::White)), wing = colour(c, 1, wool(Dyeing::Grey)), beak = wool(Dyeing::Orange);
                const double cx = k.cx, cz = k.cz, bodyY = h * 0.5;
                k.column(cx - h * 0.06, cz - h * 0.08, h * 0.03, 0, bodyY - h * 0.12, beak);
                k.column(cx - h * 0.06, cz + h * 0.08, h * 0.03, 0, bodyY - h * 0.12, beak);
                k.ellipsoid(cx, bodyY, cz, h * 0.3, h * 0.2, h * 0.2, body);
                k.ellipsoid(cx - h * 0.02, bodyY + h * 0.02, cz - h * 0.19, h * 0.22, h * 0.12, h * 0.04, wing);
                k.ellipsoid(cx - h * 0.02, bodyY + h * 0.02, cz + h * 0.19, h * 0.22, h * 0.12, h * 0.04, wing);
                k.ellipsoid(cx - h * 0.34, bodyY + h * 0.08, cz, h * 0.1, h * 0.04, h * 0.08, wing);
                const double headX = cx + h * 0.26, headY = bodyY + h * 0.26;
                k.ellipsoid(headX, headY, cz, h * 0.13, h * 0.13, h * 0.12, body);
                k.ellipsoid(headX + h * 0.15, headY - h * 0.02, cz, h * 0.07, h * 0.03, h * 0.03, beak);
                k.set(static_cast<int>(headX + h * 0.06), static_cast<int>(headY + h * 0.03), static_cast<int>(cz - h * 0.11), wool(Dyeing::Black));
                k.set(static_cast<int>(headX + h * 0.06), static_cast<int>(headY + h * 0.03), static_cast<int>(cz + h * 0.11), wool(Dyeing::Black));
            }
            void carveBeast(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed, const std::vector<std::string>& words) {
                const uint8_t body = colour(c, 0, wool(Dyeing::Brown)), other = colour(c, 1, body);
                const double cx = k.cx, cz = k.cz, legTop = h * 0.42;
                for (int i = 0; i < 4; i++) {
                    k.column(cx + (i < 2 ? 1 : -1) * h * 0.24, cz + (i % 2 ? 1 : -1) * h * 0.1, h * 0.05, 0, legTop + 1, other);
                }
                k.ellipsoid(cx, h * 0.55, cz, h * 0.38, h * 0.18, h * 0.17, body);
                const double headX = cx + h * 0.4, headY = h * 0.75;
                k.ellipsoid(headX, headY, cz, h * 0.13, h * 0.12, h * 0.1, body);
                k.ellipsoid(headX + h * 0.12, headY - h * 0.04, cz, h * 0.07, h * 0.05, h * 0.06, other);
                k.column(headX - h * 0.03, cz - h * 0.06, h * 0.025, headY + h * 0.08, headY + h * 0.17, body);
                k.column(headX - h * 0.03, cz + h * 0.06, h * 0.025, headY + h * 0.08, headY + h * 0.17, body);
                k.set(static_cast<int>(headX + h * 0.08), static_cast<int>(headY + h * 0.03), static_cast<int>(cz - h * 0.09), wool(Dyeing::Black));
                k.set(static_cast<int>(headX + h * 0.08), static_cast<int>(headY + h * 0.03), static_cast<int>(cz + h * 0.09), wool(Dyeing::Black));
                k.tube(cx - h * 0.36, h * 0.6, cz, cx - h * 0.55, h * 0.45, cz, std::max(0.6, h * 0.025), body);
                if (any(words, {"dragon", "griffin", "gryphon", "pegasus", "winged", "wyvern"})) {
                    // Wings: two sails up from its back.
                    const uint8_t wing = colour(c, 1, wool(Dyeing::Red));
                    for (int side = -1; side <= 1; side += 2) {
                        for (int i = 0; i < 6; i++) {
                            const double t = i / 5.0;
                            k.ellipsoid(cx - h * 0.05 - t * h * 0.1, h * 0.75 + t * h * 0.15, cz + side * (h * 0.18 + t * h * 0.22), h * 0.2 * (1.0 - t * 0.5), h * 0.02 + 0.5, h * 0.06, wing);
                        }
                    }
                }
                if (c.size() > 1 && other != body) k.patches(body, other, seed, 4, std::max(2, static_cast<int>(h / 8)));
            }
            void carvePerson(Canvas& k, const std::vector<uint8_t>& given, double h, const std::vector<std::string>& words) {
                std::vector<uint8_t> c = given;
                // A statue of someone is stone, a robot metal.
                const bool statue = any(words, {"statue", "idol", "effigy", "golem", "monument", "bust"});
                if (c.empty() && statue) c = {Terrain::Rock, Terrain::Rock, Terrain::Rock};
                if (c.empty() && any(words, {"robot", "automaton", "android", "mech"})) c = {Terrain::SilverOre, Terrain::IronOre, Terrain::SilverOre};
                if (c.empty() && any(words, {"scarecrow"})) c = {wool(Dyeing::Brown), wool(Dyeing::Blue), static_cast<uint8_t>(Terrain::Sand)};
                const uint8_t clothes = colour(c, 0, wool(Dyeing::Blue)), legs = colour(c, 1, wool(Dyeing::Brown));
                const uint8_t skin = statue && !c.empty() ? c[0] : static_cast<uint8_t>(Terrain::Sand), hair = c.size() > 2 ? c[2] : wool(Dyeing::Brown);
                const double cx = k.cx, cz = k.cz, w = h / 32.0;
                k.box(cx - 3.5 * w, 0, cz - 1.5 * w, cx - 0.5 * w, h * 0.45, cz + 1.5 * w, legs);
                k.box(cx + 0.5 * w, 0, cz - 1.5 * w, cx + 3.5 * w, h * 0.45, cz + 1.5 * w, legs);
                k.box(cx - 4.5 * w, h * 0.45, cz - 2.5 * w, cx + 4.5 * w, h * 0.78, cz + 2.5 * w, clothes);
                k.box(cx - 6.5 * w, h * 0.5, cz - 1.5 * w, cx - 4.5 * w, h * 0.78, cz + 1.5 * w, clothes);
                k.box(cx + 4.5 * w, h * 0.5, cz - 1.5 * w, cx + 6.5 * w, h * 0.78, cz + 1.5 * w, clothes);
                k.box(cx - 6.5 * w, h * 0.45, cz - 1.5 * w, cx - 4.5 * w, h * 0.5, cz + 1.5 * w, skin);
                k.box(cx + 4.5 * w, h * 0.45, cz - 1.5 * w, cx + 6.5 * w, h * 0.5, cz + 1.5 * w, skin);
                k.ellipsoid(cx, h * 0.88, cz, h * 0.11, h * 0.11, h * 0.11, skin);
                k.ellipsoid(cx, h * 0.94, cz - h * 0.01, h * 0.12, h * 0.07, h * 0.12, hair);
                if (any(words, {"hat", "cap", "hood", "bonnet", "scarecrow"})) {
                    // A hat: a wide brim and a crown (straw is straw coloured).
                    const uint8_t hat = any(words, {"straw", "scarecrow"}) ? static_cast<uint8_t>(Terrain::Sand) : colour(c, 2, wool(Dyeing::Black));
                    k.column(cx, cz, h * 0.2, h * 0.95, h * 0.95 + std::max(1.0, w), hat);
                    k.column(cx, cz, h * 0.11, h * 0.95, std::min(static_cast<double>(k.n()), h * 1.0 + std::max(1.0, w)), hat);
                }
                if (any(words, {"beard", "bearded", "old", "elder", "wizard"})) {
                    k.ellipsoid(cx, h * 0.8, cz + h * 0.09, h * 0.07, h * 0.06, h * 0.03, any(words, {"old", "elder", "wizard"}) ? wool(Dyeing::White) : hair);
                }
                // The eyes: the face looks along +z (south, toward visitors coming in at a door).
                if (!statue) {
                    const double eye = std::max(1.0, w * 0.7), front = cz + h * 0.1;
                    k.box(cx - 2.0 * w, h * 0.88, front, cx - 2.0 * w + eye, h * 0.88 + eye, front + std::max(1.0, w * 0.5), wool(Dyeing::Black));
                    k.box(cx + 2.0 * w - eye, h * 0.88, front, cx + 2.0 * w, h * 0.88 + eye, front + std::max(1.0, w * 0.5), wool(Dyeing::Black));
                }
            }
            void carveReeds(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t stem = colour(c, 0, wool(Dyeing::Green)), head = colour(c, 1, wool(Dyeing::Brown));
                const double spread = h / 32.0;
                for (int i = 0; i < 16; i++) {
                    const uint32_t r = mix(seed + static_cast<uint32_t>(i) * 977u);
                    const double a = (r % 628) / 100.0, d = (1.0 + (r >> 10) % 10) * spread;
                    const double x = k.cx + std::cos(a) * d, z = k.cz + std::sin(a) * d;
                    const double top = h * (0.65 + ((r >> 20) % 35) / 100.0);
                    k.column(x, z, std::max(0.5, spread * 0.5), 0, top, stem);
                    if (i % 2 == 0) k.column(x, z, std::max(1.0, spread), top - std::max(2.0, h * 0.12), top, head);
                }
            }
            void carveBush(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t leaves = colour(c, 0, wool(Dyeing::Green));
                const double r = h * 0.48, cy = r;
                const int lump = std::max(2, static_cast<int>(h / 12));
                for (int y = 0; y < k.n(); y++) {
                    for (int z = k.lo(k.cz - r); z <= k.hi(k.cz + r); z++) {
                        for (int x = k.lo(k.cx - r); x <= k.hi(k.cx + r); x++) {
                            const double dx = x + 0.5 - k.cx, dy = (y + 0.5 - cy) * 1.2, dz = z + 0.5 - k.cz;
                            const double bump = 0.82 + 0.18 * ((hash3(x / lump, y / lump, z / lump, seed) % 100) / 100.0);
                            if (std::sqrt(dx * dx + dy * dy + dz * dz) <= r * bump) k.set(x, y, z, leaves);
                        }
                    }
                }
                if (c.size() > 1) k.patches(leaves, c[1], seed, 7, lump);
            }
            // A lily: a round pad on a stalk as long as the water is deep where it stands (the pad at the water's top), a
            // flower on some.
            void carveLily(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t pad = colour(c, 0, wool(Dyeing::Green)), flower = colour(c, 1, wool(Dyeing::Pink));
                const double top = h - 1.0, r = 6.0 + seed % 3;
                k.column(k.cx, k.cz, 0.5, 0, top, wool(Dyeing::Green));
                for (int z = k.lo(k.cz - r); z <= k.hi(k.cz + r); z++) {
                    for (int x = k.lo(k.cx - r); x <= k.hi(k.cx + r); x++) {
                        const double dx = x + 0.5 - k.cx, dz = z + 0.5 - k.cz;
                        // (A notch cut into the pad, as lily pads have.)
                        if (dx * dx + dz * dz <= r * r && !(dz > 0.0 && std::fabs(dx) < 0.8)) k.set(x, static_cast<int>(top), z, pad);
                    }
                }
                if (seed % 2 == 0) k.ellipsoid(k.cx + 2.0, top + 1.5, k.cz - 1.0, 1.6, 1.2, 1.6, flower);
            }
            void carveTree(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed, const std::vector<std::string>& words) {
                const uint8_t leaves = colour(c, 0, wool(Dyeing::Green)), trunk = wool(Dyeing::Brown);
                if (any(words, {"pine", "spruce", "fir", "conifer", "cedar", "christmas"})) {
                    k.column(k.cx, k.cz, std::max(1.0, h * 0.04), 0, h * 0.3, trunk);
                    for (int i = 0; i < 4; i++) k.cone(k.cx, k.cz, h * (0.3 - i * 0.05), h * 0.04, h * (0.18 + i * 0.18), h * (0.48 + i * 0.17), leaves);
                    if (c.size() > 1) k.patches(leaves, c[1], seed, 9, std::max(1, static_cast<int>(h / 32)));
                    return;
                }
                if (any(words, {"palm"})) {
                    for (int i = 0; i < static_cast<int>(h * 0.8); i++) k.ellipsoid(k.cx + std::sin(i / (h * 0.8) * 1.4) * h * 0.12, i, k.cz, h * 0.04, 1.0, h * 0.04, trunk);
                    const double topX = k.cx + std::sin(1.4) * h * 0.12, topY = h * 0.8;
                    for (int f = 0; f < 6; f++) {
                        const double a = f * Pi / 3.0;
                        k.tube(topX, topY, k.cz, topX + std::cos(a) * h * 0.4, topY - h * 0.12, k.cz + std::sin(a) * h * 0.4, std::max(0.6, h * 0.03), leaves);
                    }
                    return;
                }
                // A broad tree: a trunk splitting into boughs, a crown of lumps of leaves (an acacia's flat).
                const bool flat = any(words, {"acacia", "baobab", "umbrella"});
                const double trunkTop = h * (flat ? 0.62 : 0.5);
                k.cone(k.cx, k.cz, std::max(1.0, h * 0.07), std::max(0.8, h * 0.045), 0, trunkTop, trunk);
                for (int b = 0; b < 3; b++) {
                    const double a = b * 2.1 + (seed % 7);
                    k.tube(k.cx, trunkTop - h * 0.08, k.cz, k.cx + std::cos(a) * h * 0.16, trunkTop + h * 0.08, k.cz + std::sin(a) * h * 0.16, std::max(0.6, h * 0.025), trunk);
                }
                const int lumps = flat ? 7 : 6;
                for (int i = 0; i < lumps; i++) {
                    const uint32_t r = mix(seed + static_cast<uint32_t>(i) * 131u);
                    const double a = (r % 628) / 100.0, d = (i == 0 ? 0.0 : h * (0.1 + (r >> 9) % 12 / 100.0));
                    const double y = flat ? h * (0.72 + (r >> 4) % 6 / 100.0) : h * (0.62 + (r >> 4) % 20 / 100.0);
                    k.ellipsoid(k.cx + std::cos(a) * d, y, k.cz + std::sin(a) * d, h * (flat ? 0.26 : 0.22), h * (flat ? 0.09 : 0.17), h * (flat ? 0.26 : 0.22), leaves);
                }
                if (c.size() > 1) k.patches(leaves, c[1], seed, 3, std::max(2, static_cast<int>(h / 12)));
            }
            void carveFlower(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t petals = colour(c, 0, wool(Dyeing::Pink)), middle = colour(c, 1, wool(Dyeing::Yellow));
                const double top = h * 0.75;
                k.column(k.cx, k.cz, std::max(0.5, h * 0.03), 0, top, wool(Dyeing::Green));
                k.ellipsoid(k.cx + h * 0.08, h * 0.35, k.cz, h * 0.1, h * 0.03, h * 0.05, wool(Dyeing::Green));
                k.ellipsoid(k.cx, top, k.cz, h * 0.22, h * 0.05, h * 0.22, petals);
                k.ellipsoid(k.cx, top + std::max(1.0, h * 0.04), k.cz, h * 0.07, h * 0.04, h * 0.07, middle);
            }
            void carveTortoise(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                // (h is its length.)
                // (Its second colour is on its shell: moss on a stone one. Its skin is grey, or stone on a stone one.)
                const uint8_t shell = colour(c, 0, wool(Dyeing::Brown)), skin = colour(c, 2, shell == Terrain::Rock ? static_cast<uint8_t>(Terrain::Rock) : wool(Dyeing::Grey));
                const double legY = h * 0.14;
                for (int i = 0; i < 4; i++) k.column(k.cx + (i < 2 ? 1 : -1) * h * 0.26, k.cz + (i % 2 ? 1 : -1) * h * 0.22, h * 0.07, 0, legY + h * 0.06, skin);
                k.ellipsoid(k.cx + h * 0.42, legY + h * 0.08, k.cz, h * 0.12, h * 0.09, h * 0.09, skin);
                k.set(static_cast<int>(k.cx + h * 0.5), static_cast<int>(legY + h * 0.11), static_cast<int>(k.cz - h * 0.06), wool(Dyeing::Black));
                k.set(static_cast<int>(k.cx + h * 0.5), static_cast<int>(legY + h * 0.11), static_cast<int>(k.cz + h * 0.06) - 1, wool(Dyeing::Black));
                k.tube(k.cx - h * 0.36, legY + h * 0.04, k.cz, k.cx - h * 0.46, legY, k.cz, std::max(0.6, h * 0.03), skin);
                k.ellipsoid(k.cx, legY, k.cz, h * 0.42, h * 0.36, h * 0.36, shell, legY);
                // Its rim, and the plates of its shell in the second colour (moss on a stone one).
                k.ellipsoid(k.cx, legY + 0.5, k.cz, h * 0.44, std::max(1.0, h * 0.03), h * 0.38, c.size() > 1 ? c[1] : shell);
                if (c.size() > 1) k.patches(shell, c[1], seed, 4, std::max(2, static_cast<int>(h / 9)));
            }
            void carveSnake(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t body = colour(c, 0, wool(Dyeing::Green)), other = colour(c, 1, body);
                const double r = std::max(0.8, h * 0.04);
                double px = k.cx - h * 0.45, pz = k.cz;
                for (int i = 1; i <= 40; i++) {
                    const double t = i / 40.0;
                    const double x = k.cx - h * 0.45 + t * h * 0.85, z = k.cz + std::sin(t * Pi * 3.0) * h * 0.18;
                    k.tube(px, r, pz, x, r, z, r * (0.5 + 0.5 * std::min(1.0, t * 3.0)), body);
                    px = x;
                    pz = z;
                }
                k.ellipsoid(px + r, r * 1.2, pz, r * 1.8, r * 1.2, r * 1.4, body);
                if (other != body) k.patches(body, other, seed, 3, std::max(1, static_cast<int>(r)));
            }
            void carveInsect(Canvas& k, const std::vector<uint8_t>& c, double h, const std::vector<std::string>& words) {
                const bool butterfly = any(words, {"butterfly", "moth"});
                const uint8_t body = colour(c, 0, wool(Dyeing::Black)), wing = colour(c, 1, wool(butterfly ? Dyeing::Orange : Dyeing::White));
                const double y = h * 0.25;
                k.ellipsoid(k.cx - h * 0.22, y, k.cz, h * 0.2, h * 0.1, h * 0.1, body);
                k.ellipsoid(k.cx, y, k.cz, h * 0.1, h * 0.08, h * 0.08, body);
                k.ellipsoid(k.cx + h * 0.15, y, k.cz, h * 0.07, h * 0.07, h * 0.07, body);
                for (int i = 0; i < 3; i++) {
                    for (int side = -1; side <= 1; side += 2) k.tube(k.cx - h * 0.08 + i * h * 0.08, y, k.cz, k.cx - h * 0.12 + i * h * 0.12, 0, k.cz + side * h * 0.25, 0.6, body);
                }
                if (butterfly || any(words, {"bee", "wasp", "dragonfly", "fly", "firefly"})) {
                    const double span = butterfly ? 0.35 : 0.25;
                    for (int side = -1; side <= 1; side += 2) k.ellipsoid(k.cx - h * 0.02, y + h * 0.2, k.cz + side * h * span * 0.6, h * 0.16, h * 0.2, h * span * 0.55, wing, y + h * 0.05);
                }
                if (any(words, {"bee", "wasp"})) k.patches(body, wool(Dyeing::Yellow), 7, 2, std::max(1, static_cast<int>(h / 12)));
            }
            void carveMushroom(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t cap = colour(c, 0, wool(Dyeing::Red));
                k.cone(k.cx, k.cz, h * 0.13, h * 0.1, 0, h * 0.62, Terrain::Sand);
                k.ellipsoid(k.cx, h * 0.55, k.cz, h * 0.42, h * 0.4, h * 0.42, cap, h * 0.55);
                k.patches(cap, colour(c, 1, wool(Dyeing::White)), seed, 6, std::max(1, static_cast<int>(h / 10)));
            }

            // ---- Made things ----
            void carvePillar(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed, const std::vector<std::string>& words) {
                const uint8_t stone = colour(c, 0, Terrain::Rock);
                if (any(words, {"obelisk", "monolith", "menhir", "standing", "megalith", "runestone"})) {
                    // A tall stone, narrowing to a point; runes in the second colour.
                    for (int y = 0; y < static_cast<int>(h); y++) {
                        const double t = y / h, half = t < 0.9 ? h * (0.11 - 0.04 * t) : h * 0.07 * (1.0 - (t - 0.9) / 0.1);
                        k.box(k.cx - half, y, k.cz - half * 0.7, k.cx + half, y + 1, k.cz + half * 0.7, stone);
                    }
                    if (c.size() > 1) k.patches(stone, c[1], seed, 9, 1);
                    return;
                }
                if (any(words, {"totem"})) {
                    const uint8_t a = colour(c, 0, wool(Dyeing::Red)), b = colour(c, 1, wool(Dyeing::Teal)), wood = wool(Dyeing::Brown);
                    k.column(k.cx, k.cz, h * 0.1, 0, h, wood);
                    for (int f = 0; f < 3; f++) {
                        const double y = h * (0.2 + f * 0.28);
                        k.box(k.cx - h * 0.1, y, k.cz + h * 0.06, k.cx + h * 0.1, y + h * 0.04, k.cz + h * 0.11, f % 2 ? a : b);
                        k.box(k.cx - h * 0.06, y + h * 0.07, k.cz + h * 0.07, k.cx - h * 0.02, y + h * 0.1, k.cz + h * 0.11, wool(Dyeing::Black));
                        k.box(k.cx + h * 0.02, y + h * 0.07, k.cz + h * 0.07, k.cx + h * 0.06, y + h * 0.1, k.cz + h * 0.11, wool(Dyeing::Black));
                    }
                    k.box(k.cx - h * 0.3, h * 0.85, k.cz - h * 0.04, k.cx + h * 0.3, h * 0.92, k.cz + h * 0.04, a);
                    return;
                }
                // A column: a foot, a shaft, a top.
                k.box(k.cx - h * 0.14, 0, k.cz - h * 0.14, k.cx + h * 0.14, h * 0.06, k.cz + h * 0.14, stone);
                k.column(k.cx, k.cz, h * 0.09, h * 0.06, h * 0.92, stone);
                k.box(k.cx - h * 0.14, h * 0.92, k.cz - h * 0.14, k.cx + h * 0.14, h, k.cz + h * 0.14, stone);
                if (c.size() > 1) k.patches(stone, c[1], seed, 7, 2);
            }
            void carveCrystal(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t a = colour(c, 0, wool(Dyeing::Cyan)), b = colour(c, 1, wool(Dyeing::Violet));
                k.ellipsoid(k.cx, 0, k.cz, h * 0.3, h * 0.12, h * 0.3, Terrain::Rock);
                for (int i = 0; i < 6; i++) {
                    const uint32_t r = mix(seed + static_cast<uint32_t>(i) * 313u);
                    const double ang = (r % 628) / 100.0, d = i == 0 ? 0.0 : h * (0.08 + (r >> 9) % 14 / 100.0);
                    const double top = i == 0 ? h : h * (0.4 + (r >> 4) % 40 / 100.0), rad = h * (i == 0 ? 0.11 : 0.07);
                    const double x = k.cx + std::cos(ang) * d, z = k.cz + std::sin(ang) * d;
                    k.column(x, z, rad, 0, top * 0.8, i % 2 ? b : a);
                    k.cone(x, z, rad, 0.5, top * 0.8, top, i % 2 ? b : a);
                }
            }
            void carveBarrel(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t wood = colour(c, 0, wool(Dyeing::Brown)), hoop = colour(c, 1, Terrain::IronOre);
                for (int y = 0; y < static_cast<int>(h); y++) {
                    const double r = h * 0.3 * (1.0 + 0.14 * std::sin(Pi * (y + 0.5) / h));
                    const bool hooped = std::fabs(y + 0.5 - h * 0.18) < std::max(0.6, h * 0.03) || std::fabs(y + 0.5 - h * 0.82) < std::max(0.6, h * 0.03);
                    k.column(k.cx, k.cz, r + (hooped ? 0.5 : 0.0), y, y + 1, hooped ? hoop : wood);
                }
            }
            void carvePot(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t clay = colour(c, 0, Terrain::Clay);
                for (int y = 0; y < static_cast<int>(h); y++) {
                    const double t = (y + 0.5) / h;
                    const double r = t < 0.78 ? h * (0.16 + 0.17 * std::sin(Pi * std::min(1.0, t / 0.78) * 0.9 + 0.15)) : h * (0.11 + (t - 0.78) * 0.3);
                    k.column(k.cx, k.cz, r, y, y + 1, clay);
                }
                k.column(k.cx, k.cz, h * 0.08, h * 0.6, h, 0);
                if (c.size() > 1) k.band(clay, c[1], h * 0.42, h * 0.48);
            }
            void carveTable(Canvas& k, const std::vector<uint8_t>& c, double h, const std::vector<std::string>& words) {
                if (any(words, {"altar", "plinth", "pedestal", "anvil"})) {
                    const uint8_t stone = colour(c, 0, any(words, {"anvil"}) ? static_cast<uint8_t>(Terrain::IronOre) : static_cast<uint8_t>(Terrain::Rock));
                    k.box(k.cx - h * 0.5, 0, k.cz - h * 0.3, k.cx + h * 0.5, h * 0.85, k.cz + h * 0.3, stone);
                    k.box(k.cx - h * 0.56, h * 0.85, k.cz - h * 0.36, k.cx + h * 0.56, h, k.cz + h * 0.36, colour(c, 1, stone));
                    return;
                }
                const uint8_t wood = colour(c, 0, wool(Dyeing::Brown));
                k.box(k.cx - h * 0.7, h * 0.88, k.cz - h * 0.45, k.cx + h * 0.7, h, k.cz + h * 0.45, wood);
                for (int i = 0; i < 4; i++) {
                    const double x = k.cx + (i < 2 ? -1 : 1) * h * 0.6, z = k.cz + (i % 2 ? -1 : 1) * h * 0.36;
                    k.box(x - h * 0.05, 0, z - h * 0.05, x + h * 0.05, h * 0.88, z + h * 0.05, wood);
                }
                if (c.size() > 1) k.box(k.cx - h * 0.3, h, k.cz - h * 0.2, k.cx + h * 0.3, h * 1.02 + 1, k.cz + h * 0.2, c[1]);
            }
            void carveChair(Canvas& k, const std::vector<uint8_t>& c, double h, const std::vector<std::string>& words) {
                const bool throne = any(words, {"throne"});
                const uint8_t frame = colour(c, 0, throne ? static_cast<uint8_t>(Terrain::GoldOre) : wool(Dyeing::Brown)), seat = colour(c, 1, throne ? wool(Dyeing::Red) : frame);
                const double w = h * (throne ? 0.32 : 0.25), seatY = h * 0.45, leg = h * 0.06;
                for (int i = 0; i < 4; i++) {
                    const double x = i < 2 ? k.cx - w : k.cx + w - leg, z = i % 2 ? k.cz - w : k.cz + w - leg;
                    k.box(x, 0, z, x + leg, seatY, z + leg, frame);
                }
                k.box(k.cx - w, seatY, k.cz - w, k.cx + w, seatY + leg, k.cz + w, seat);
                k.box(k.cx - w, seatY, k.cz - w, k.cx + w, h, k.cz - w + h * 0.07, frame);
                if (throne) {
                    k.box(k.cx - w * 0.7, seatY + leg, k.cz - w + h * 0.07, k.cx + w * 0.7, h * 0.9, k.cz - w + h * 0.1, seat);
                    k.box(k.cx - w, seatY, k.cz - w, k.cx - w + h * 0.07, seatY + h * 0.2, k.cz + w, frame);
                    k.box(k.cx + w - h * 0.07, seatY, k.cz - w, k.cx + w, seatY + h * 0.2, k.cz + w, frame);
                }
            }
            void carveFountain(Canvas& k, const std::vector<uint8_t>& c, double h) {
                // (h is its width.)
                const uint8_t stone = colour(c, 0, Terrain::Rock), water = wool(Dyeing::Cyan);
                k.column(k.cx, k.cz, h * 0.48, 0, h * 0.18, stone);
                k.column(k.cx, k.cz, h * 0.42, h * 0.06, h * 0.18, 0);
                k.column(k.cx, k.cz, h * 0.42, h * 0.06, h * 0.14, water);
                k.column(k.cx, k.cz, h * 0.06, h * 0.06, h * 0.5, stone);
                k.column(k.cx, k.cz, h * 0.2, h * 0.44, h * 0.5, stone);
                k.column(k.cx, k.cz, h * 0.16, h * 0.47, h * 0.5, water);
                k.ellipsoid(k.cx, h * 0.55, k.cz, h * 0.04, h * 0.08, h * 0.04, water);
            }
            void carveWell(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t stone = colour(c, 0, Terrain::Rock), wood = wool(Dyeing::Brown), roof = colour(c, 1, wool(Dyeing::Red));
                k.column(k.cx, k.cz, h * 0.3, 0, h * 0.32, stone);
                k.column(k.cx, k.cz, h * 0.22, h * 0.1, h * 0.32, 0);
                k.column(k.cx, k.cz, h * 0.22, h * 0.08, h * 0.1, wool(Dyeing::Black));
                for (int side = -1; side <= 1; side += 2) k.box(k.cx + side * h * 0.27 - h * 0.03, h * 0.3, k.cz - h * 0.03, k.cx + side * h * 0.27 + h * 0.03, h * 0.75, k.cz + h * 0.03, wood);
                k.box(k.cx - h * 0.3, h * 0.62, k.cz - std::max(0.5, h * 0.015), k.cx + h * 0.3, h * 0.65, k.cz + std::max(0.5, h * 0.015), wood);
                k.box(k.cx - h * 0.01, h * 0.45, k.cz - h * 0.04, k.cx + h * 0.05, h * 0.52, k.cz + h * 0.04, wood);
                for (int y = static_cast<int>(h * 0.72); y < static_cast<int>(h); y++) {
                    const double half = h * 0.24 * (1.0 - (y - h * 0.72) / (h * 0.28));
                    k.box(k.cx - h * 0.38, y, k.cz - half, k.cx + h * 0.38, y + 1, k.cz + half, roof);
                }
            }
            void carveHouse(Canvas& k, const std::vector<uint8_t>& c, double h, const std::vector<std::string>& words) {
                // (h is its height to the ridge; it is 1.2 h wide and 0.9 h deep.)
                const bool barn = any(words, {"barn"});
                const uint8_t walls = colour(c, 0, barn ? wool(Dyeing::Red) : any(words, {"log", "cabin", "wooden", "shack", "shed"}) ? wool(Dyeing::Brown) : wool(Dyeing::White));
                const uint8_t roof = colour(c, 1, wool(barn ? Dyeing::Grey : Dyeing::Red));
                const double hw = std::min(k.n() * 0.5, h * 0.6), hd = std::min(k.n() * 0.5, h * 0.45), eaves = h * 0.55;
                k.box(k.cx - hw * 0.9, 0, k.cz - hd * 0.9, k.cx + hw * 0.9, eaves, k.cz + hd * 0.9, walls);
                for (int y = static_cast<int>(eaves); y < static_cast<int>(h); y++) {
                    const double half = hd * (1.0 - (y - eaves) / (h - eaves));
                    k.box(k.cx - hw, y, k.cz - half, k.cx + hw, y + 1, k.cz + half, roof);
                    if (half > 2.0) k.box(k.cx - hw * 0.9, y, k.cz - half + 1, k.cx + hw * 0.9, y + 1, k.cz + half - 1, walls);
                }
                // A door on the front (south), windows beside it and on the ends, a chimney.
                const double front = k.cz + hd * 0.9;
                k.box(k.cx - h * 0.08, 0, front - 1, k.cx + h * 0.08, h * 0.32, front, wool(Dyeing::Brown));
                for (int side = -1; side <= 1; side += 2) {
                    k.box(k.cx + side * hw * 0.55 - h * 0.07, h * 0.2, front - 1, k.cx + side * hw * 0.55 + h * 0.07, h * 0.36, front, wool(Dyeing::Yellow));
                    const double end = k.cx + side * hw * 0.9;
                    k.box(side > 0 ? end - 1 : end, h * 0.2, k.cz - h * 0.07, side > 0 ? end : end + 1, h * 0.36, k.cz + h * 0.07, wool(Dyeing::Yellow));
                }
                k.box(k.cx + hw * 0.45, h * 0.6, k.cz - hd * 0.3, k.cx + hw * 0.6, h, k.cz - hd * 0.15, Terrain::Rock);
            }
            void carveTent(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t cloth = colour(c, 0, wool(Dyeing::Orange)), other = colour(c, 1, wool(Dyeing::White));
                const int stripe = std::max(1, static_cast<int>(h / 6));
                for (int y = 0; y < static_cast<int>(h); y++) {
                    const double half = h * 0.55 * (1.0 - y / h);
                    k.box(k.cx - h * 0.6, y, k.cz - half, k.cx + h * 0.6, y + 1, k.cz + half, (y / stripe) % 2 ? other : cloth);
                }
                k.box(k.cx - h * 0.12, 0, k.cz + h * 0.3, k.cx + h * 0.12, h * 0.45, k.cz + h * 0.6, 0);
                k.box(k.cx - h * 0.12, 0, k.cz + h * 0.3 - 1, k.cx + h * 0.12, h * 0.45, k.cz + h * 0.3, wool(Dyeing::Black));
            }
            void carveTower(Canvas& k, const std::vector<uint8_t>& c, double h, const std::vector<std::string>& words) {
                const bool lighthouse = any(words, {"lighthouse", "beacon"}), mill = any(words, {"windmill", "mill"});
                const uint8_t walls = colour(c, 0, lighthouse ? wool(Dyeing::White) : static_cast<uint8_t>(Terrain::Rock));
                const uint8_t other = colour(c, 1, lighthouse ? wool(Dyeing::Red) : wool(mill ? Dyeing::Brown : Dyeing::Grey));
                const double r0 = h * 0.17, r1 = h * (lighthouse || mill ? 0.11 : 0.15), top = h * 0.8;
                const int stripe = std::max(1, static_cast<int>(h / 8));
                for (int y = 0; y < static_cast<int>(top); y++) {
                    const bool striped = lighthouse && (y / stripe) % 2 == 1;
                    k.cone(k.cx, k.cz, r0 + (r1 - r0) * y / top, r0 + (r1 - r0) * (y + 1) / top, y, y + 1, striped ? other : walls);
                }
                k.box(k.cx - h * 0.04, 0, k.cz + r0 - 1.5, k.cx + h * 0.04, h * 0.12, k.cz + r0 + 0.5, wool(Dyeing::Brown));
                if (lighthouse) {
                    k.column(k.cx, k.cz, r1 * 0.8, top, top + h * 0.1, wool(Dyeing::Yellow));
                    k.cone(k.cx, k.cz, r1 * 1.1, 0.5, top + h * 0.1, h, other);
                } else if (mill) {
                    k.cone(k.cx, k.cz, r1 * 1.2, 0.5, top, h, other);
                    for (int b = 0; b < 4; b++) {
                        const double a = b * Pi / 2.0 + Pi / 4.0;
                        k.tube(k.cx, top * 0.85, k.cz + r1 + 1, k.cx + std::cos(a) * h * 0.4, top * 0.85 + std::sin(a) * h * 0.4, k.cz + r1 + 1, std::max(0.6, h * 0.035), wool(Dyeing::White));
                    }
                } else {
                    // Battlements (a pointed roof on a wizard's or a castle's).
                    k.column(k.cx, k.cz, r1 * 1.25, top, top + h * 0.06, walls);
                    for (int b = 0; b < 8; b++) {
                        const double a = b * Pi / 4.0;
                        k.column(k.cx + std::cos(a) * r1 * 1.1, k.cz + std::sin(a) * r1 * 1.1, std::max(0.8, h * 0.025), top + h * 0.06, top + h * 0.12, walls);
                    }
                    if (any(words, {"wizard", "spire", "castle", "turret"})) k.cone(k.cx, k.cz, r1 * 1.2, 0.5, top + h * 0.06, h, other);
                }
            }
            void carveBoat(Canvas& k, const std::vector<uint8_t>& c, double h, const std::vector<std::string>& words) {
                // (h is its length.)
                const uint8_t hull = colour(c, 0, wool(Dyeing::Brown)), sail = colour(c, 1, wool(Dyeing::White));
                const double depth = h * 0.16;
                auto halfAt = [&](int x) {
                    const double t = (x + 0.5 - k.cx) / (h * 0.5);
                    return h * 0.17 * std::sqrt(std::max(0.0, 1.0 - t * t * t * t));
                };
                for (int x = k.lo(k.cx - h * 0.5); x < static_cast<int>(k.cx + h * 0.5); x++) {
                    for (int y = 0; y < static_cast<int>(depth); y++) {
                        const double narrow = halfAt(x) * (0.55 + 0.45 * y / depth);
                        k.box(x, y, k.cz - narrow, x + 1, y + 1, k.cz + narrow, hull);
                    }
                }
                // Hollow, with a seat across.
                const double wall = std::max(1.0, h * 0.02);
                for (int x = k.lo(k.cx - h * 0.42); x < static_cast<int>(k.cx + h * 0.42); x++) {
                    const double half = halfAt(x) - wall;
                    if (half > 0.0) k.box(x, depth * 0.35, k.cz - half, x + 1, depth, k.cz + half, 0);
                }
                k.box(k.cx - h * 0.04, depth * 0.6, k.cz - h * 0.15, k.cx + h * 0.04, depth * 0.75, k.cz + h * 0.15, hull);
                if (any(words, {"ship", "sail", "sailboat", "sailing", "yacht", "galleon", "longship", "sloop"})) {
                    k.column(k.cx, k.cz, std::max(0.6, h * 0.02), depth * 0.35, h * 0.85, wool(Dyeing::Brown));
                    k.box(k.cx - h * 0.25, h * 0.3, k.cz - 0.5, k.cx + h * 0.2, h * 0.75, k.cz + 0.5, sail);
                }
            }
            void carveCart(Canvas& k, const std::vector<uint8_t>& c, double h, const std::vector<std::string>& words) {
                // (h is its length.)
                const bool car = any(words, {"car", "truck", "van", "bus", "vehicle", "automobile", "tractor"});
                const uint8_t body = colour(c, 0, car ? wool(Dyeing::Red) : wool(Dyeing::Brown)), wheels = car ? wool(Dyeing::Black) : wool(Dyeing::Brown);
                const double r = h * 0.14, half = h * 0.22, floor = r * 1.2;
                for (int i = 0; i < 4; i++) k.wheel(k.cx + (i < 2 ? -1 : 1) * h * 0.3, r, k.cz + (i % 2 ? -1 : 1) * half, r, std::max(1.0, h * 0.04), wheels);
                k.box(k.cx - h * 0.45, floor, k.cz - half * 0.9, k.cx + h * 0.45, floor + h * 0.18, k.cz + half * 0.9, body);
                if (car) {
                    k.box(k.cx - h * 0.25, floor + h * 0.18, k.cz - half * 0.8, k.cx + h * 0.15, floor + h * 0.36, k.cz + half * 0.8, body);
                    k.box(k.cx + h * 0.15, floor + h * 0.2, k.cz - half * 0.7, k.cx + h * 0.15 + 1, floor + h * 0.33, k.cz + half * 0.7, wool(Dyeing::Cyan));
                } else {
                    k.box(k.cx - h * 0.42, floor + h * 0.04, k.cz - half * 0.8, k.cx + h * 0.42, floor + h * 0.2, k.cz + half * 0.8, 0);
                    if (c.size() > 1) k.ellipsoid(k.cx, floor + h * 0.06, k.cz, h * 0.3, h * 0.12, half * 0.7, c[1], floor + h * 0.04);
                    for (int side = -1; side <= 1; side += 2) k.tube(k.cx + h * 0.45, r * 1.5, k.cz + side * half * 0.5, k.cx + h * 0.75, r * 0.9, k.cz + side * half * 0.5, 0.7, wool(Dyeing::Brown));
                }
            }
            void carveBell(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t metal = colour(c, 0, Terrain::CopperOre), wood = wool(Dyeing::Brown);
                for (int side = -1; side <= 1; side += 2) k.box(k.cx + side * h * 0.38 - h * 0.04, 0, k.cz - h * 0.04, k.cx + side * h * 0.38 + h * 0.04, h, k.cz + h * 0.04, wood);
                k.box(k.cx - h * 0.45, h * 0.9, k.cz - h * 0.05, k.cx + h * 0.45, h, k.cz + h * 0.05, wood);
                for (int y = static_cast<int>(h * 0.35); y < static_cast<int>(h * 0.88); y++) {
                    const double t = (y - h * 0.35) / (h * 0.53);
                    k.column(k.cx, k.cz, h * (0.26 - 0.16 * std::pow(t, 0.7)), y, y + 1, metal);
                }
                k.column(k.cx, k.cz, h * 0.2, h * 0.35, h * 0.55, 0);
                k.ellipsoid(k.cx, h * 0.38, k.cz, h * 0.04, h * 0.04, h * 0.04, metal);
            }
            void carveSword(Canvas& k, const std::vector<uint8_t>& c, double h) {
                // A sword stood in a stone.
                const uint8_t blade = colour(c, 0, Terrain::SilverOre), hilt = colour(c, 1, Terrain::GoldOre);
                const double flat = std::max(0.5, h * 0.01);
                k.ellipsoid(k.cx, 0, k.cz, h * 0.28, h * 0.22, h * 0.24, Terrain::Rock);
                k.box(k.cx - h * 0.03, h * 0.1, k.cz - flat, k.cx + h * 0.03, h * 0.7, k.cz + flat, blade);
                k.box(k.cx - h * 0.13, h * 0.7, k.cz - h * 0.025, k.cx + h * 0.13, h * 0.74, k.cz + h * 0.025, hilt);
                k.box(k.cx - h * 0.02, h * 0.74, k.cz - h * 0.02, k.cx + h * 0.02, h * 0.9, k.cz + h * 0.02, wool(Dyeing::Brown));
                k.ellipsoid(k.cx, h * 0.92, k.cz, h * 0.035, h * 0.035, h * 0.035, hilt);
            }
            void carveStaff(Canvas& k, const std::vector<uint8_t>& c, double h, const std::vector<std::string>& words) {
                const bool spear = any(words, {"spear", "pike", "lance", "trident"});
                const uint8_t tip = colour(c, 0, spear ? static_cast<uint8_t>(Terrain::SilverOre) : wool(Dyeing::Violet));
                k.box(k.cx - h * 0.12, 0, k.cz - h * 0.12, k.cx + h * 0.12, h * 0.05, k.cz + h * 0.12, Terrain::Rock);
                k.column(k.cx, k.cz, std::max(0.6, h * 0.02), 0, h * 0.85, wool(Dyeing::Brown));
                if (spear) k.cone(k.cx, k.cz, h * 0.04, 0.5, h * 0.85, h, tip);
                else k.ellipsoid(k.cx, h * 0.92, k.cz, h * 0.06, h * 0.06, h * 0.06, tip);
            }
            void carveBook(Canvas& k, const std::vector<uint8_t>& c, double h) {
                // An open book on a lectern.
                const uint8_t cover = colour(c, 0, wool(Dyeing::Red)), wood = wool(Dyeing::Brown);
                const double plank = std::max(1.0, h * 0.04);
                k.box(k.cx - h * 0.2, 0, k.cz - h * 0.15, k.cx + h * 0.2, h * 0.05, k.cz + h * 0.15, wood);
                k.box(k.cx - h * 0.05, 0, k.cz - h * 0.05, k.cx + h * 0.05, h * 0.7, k.cz + h * 0.05, wood);
                for (int z = static_cast<int>(k.cz - h * 0.2); z < static_cast<int>(k.cz + h * 0.2); z++) {
                    const double y = h * 0.7 + (k.cz - z) * 0.35;
                    k.box(k.cx - h * 0.25, y, z, k.cx + h * 0.25, y + plank, z + 1, wood);
                    k.box(k.cx - h * 0.22, y + plank, z, k.cx + h * 0.22, y + plank + 1, z + 1, std::fabs(z + 0.5 - k.cz) < h * 0.17 ? wool(Dyeing::White) : cover);
                }
            }
            void carveOrb(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t orb = colour(c, 0, wool(Dyeing::Cyan)), stone = colour(c, 1, Terrain::Rock);
                k.box(k.cx - h * 0.2, 0, k.cz - h * 0.2, k.cx + h * 0.2, h * 0.08, k.cz + h * 0.2, stone);
                k.cone(k.cx, k.cz, h * 0.12, h * 0.08, h * 0.08, h * 0.5, stone);
                k.ellipsoid(k.cx, h * 0.72, k.cz, h * 0.25, h * 0.25, h * 0.25, orb);
            }
            void carveEgg(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t shell = colour(c, 0, wool(Dyeing::White));
                k.ellipsoid(k.cx, h * 0.08, k.cz, h * 0.38, h * 0.12, h * 0.38, wool(Dyeing::Brown));
                k.ellipsoid(k.cx, h * 0.5, k.cz, h * 0.3, h * 0.45, h * 0.3, shell);
                if (c.size() > 1) k.patches(shell, c[1], seed, 5, std::max(1, static_cast<int>(h / 10)));
            }
            void carveCup(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t metal = colour(c, 0, Terrain::GoldOre);
                k.column(k.cx, k.cz, h * 0.22, 0, h * 0.06, metal);
                k.column(k.cx, k.cz, h * 0.06, h * 0.06, h * 0.45, metal);
                for (int y = static_cast<int>(h * 0.45); y < static_cast<int>(h); y++) k.column(k.cx, k.cz, h * (0.1 + 0.25 * std::sqrt((y - h * 0.45) / (h * 0.55))), y, y + 1, metal);
                k.column(k.cx, k.cz, h * 0.25, h * 0.6, h, 0);
                if (c.size() > 1) k.patches(metal, c[1], 3, 12, 1);
            }
            void carveCrown(Canvas& k, const std::vector<uint8_t>& c, double h) {
                // A crown on a cushion.
                const uint8_t metal = colour(c, 0, Terrain::GoldOre), gem = colour(c, 1, wool(Dyeing::Red));
                k.box(k.cx - h * 0.45, 0, k.cz - h * 0.45, k.cx + h * 0.45, h * 0.2, k.cz + h * 0.45, wool(Dyeing::Violet));
                k.column(k.cx, k.cz, h * 0.33, h * 0.2, h * 0.5, metal);
                k.column(k.cx, k.cz, h * 0.27, h * 0.25, h * 0.5, 0);
                for (int p = 0; p < 6; p++) {
                    const double a = p * Pi / 3.0, x = k.cx + std::cos(a) * h * 0.3, z = k.cz + std::sin(a) * h * 0.3;
                    k.cone(x, z, h * 0.06, 0.5, h * 0.5, h * 0.85, metal);
                    k.ellipsoid(x, h * 0.35, z, h * 0.04, h * 0.04, h * 0.04, gem);
                }
            }
            void carveKey(Canvas& k, const std::vector<uint8_t>& c, double h) {
                // A key lying on a cushion.
                const uint8_t metal = colour(c, 0, Terrain::GoldOre);
                k.box(k.cx - h * 0.45, 0, k.cz - h * 0.3, k.cx + h * 0.45, h * 0.12, k.cz + h * 0.3, wool(Dyeing::Red));
                const double y = h * 0.12, t = std::max(1.0, h * 0.06), step = std::max(1.0, h * 0.05);
                for (int z = k.lo(k.cz - h * 0.3); z < static_cast<int>(k.cz + h * 0.3); z++) {
                    for (int x = k.lo(k.cx - h * 0.45); x < static_cast<int>(k.cx + h * 0.45); x++) {
                        const double dx = x + 0.5 - (k.cx - h * 0.25), dz = z + 0.5 - k.cz, d = std::sqrt(dx * dx + dz * dz);
                        const bool ring = d < h * 0.16 && d > h * 0.08;
                        const bool shaft = x + 0.5 > k.cx - h * 0.1 && x + 0.5 < k.cx + h * 0.4 && std::fabs(dz) < h * 0.035 + 0.5;
                        const bool teeth = x + 0.5 > k.cx + h * 0.25 && x + 0.5 < k.cx + h * 0.4 && dz > 0 && dz < h * 0.14 && static_cast<int>((x + 0.5 - k.cx) / step) % 2 == 0;
                        if (ring || shaft || teeth) k.box(x, y, z, x + 1, y + t, z + 1, metal);
                    }
                }
            }
            void carveTreasure(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t gold = colour(c, 0, Terrain::GoldOre);
                k.ellipsoid(k.cx, 0, k.cz, h * 0.5, h * 0.55, h * 0.5, gold);
                k.patches(gold, wool(Dyeing::Red), seed, 23, 1);
                k.patches(gold, wool(Dyeing::Lime), seed + 1, 29, 1);
                k.patches(gold, wool(Dyeing::Cyan), seed + 2, 31, 1);
                k.patches(gold, Terrain::SilverOre, seed + 3, 9, 1);
            }
            void carveFlag(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t cloth = colour(c, 0, wool(Dyeing::Red));
                k.box(k.cx - h * 0.06, 0, k.cz - h * 0.06, k.cx + h * 0.06, std::max(1.0, h * 0.03), k.cz + h * 0.06, Terrain::Rock);
                k.column(k.cx, k.cz, std::max(0.6, h * 0.015), 0, h, wool(Dyeing::Grey));
                for (int x = 0; x < static_cast<int>(h * 0.45); x++) {
                    const double wave = std::sin(x / std::max(1.0, h * 0.08)) * h * 0.02;
                    k.box(k.cx + 1 + x, h * 0.66, k.cz - 0.5 + wave, k.cx + 2 + x, h * 0.96, k.cz + 0.5 + wave, cloth);
                }
                if (c.size() > 1) k.patches(cloth, c[1], seed, 3, std::max(2, static_cast<int>(h / 10)));
            }
            void carveCampfire(Canvas& k, const std::vector<uint8_t>& c, double h) {
                // (h is its width.)
                const uint8_t flame = colour(c, 0, wool(Dyeing::Orange)), core = colour(c, 1, wool(Dyeing::Yellow));
                for (int s = 0; s < 10; s++) {
                    const double a = s * Pi / 5.0;
                    k.ellipsoid(k.cx + std::cos(a) * h * 0.42, h * 0.04, k.cz + std::sin(a) * h * 0.42, h * 0.08, h * 0.07, h * 0.08, Terrain::Rock);
                }
                for (int l = 0; l < 3; l++) {
                    const double a = l * Pi / 3.0;
                    k.tube(k.cx - std::cos(a) * h * 0.3, h * 0.06, k.cz - std::sin(a) * h * 0.3, k.cx + std::cos(a) * h * 0.3, h * 0.06, k.cz + std::sin(a) * h * 0.3, std::max(0.6, h * 0.05), wool(Dyeing::Brown));
                }
                k.cone(k.cx, k.cz, h * 0.2, 0.5, h * 0.08, h * 0.75, flame);
                k.cone(k.cx, k.cz, h * 0.1, 0.5, h * 0.08, h * 0.45, core);
            }
            void carveArch(Canvas& k, const std::vector<uint8_t>& c, double h, const std::vector<std::string>& words) {
                // Whole statues wide, each post inside its outer statue: the ones between stay empty to a man's height, and
                // a player walks through.
                // Of stone when its words say so (a block of an archway), else a timber gate: two posts, a tie beam under a dark
                // roof beam (red posts for a torii).
                const bool torii = any(words, {"torii"});
                const bool stony = !torii && any(words, {"stone", "stones", "marble", "rock", "granite", "brick", "bricks", "ruin", "ruins", "ancient"});
                const uint8_t stone = colour(c, 0, torii ? wool(Dyeing::Red) : stony ? static_cast<uint8_t>(Terrain::Rock) : wool(Dyeing::Brown));
                const double half = std::min(k.n() * 0.5, std::max(1.0, std::round(h * 1.33 / S)) * S * 0.5);
                const double post = stony ? std::min(S * 0.75, h * 0.18) : std::max(3.0, h * 0.11), x0 = k.cx - half, x1 = k.cx + half;
                const double depth = stony ? std::max(2.0, h * 0.09) : std::max(1.5, h * 0.055);
                k.box(x0 + 1, 0, k.cz - depth, x0 + 1 + post, h * 0.85, k.cz + depth, stone);
                k.box(x1 - 1 - post, 0, k.cz - depth, x1 - 1, h * 0.85, k.cz + depth, stone);
                const uint8_t top = stony ? stone : colour(c, 1, wool(Dyeing::Black));
                k.box(x0, h * (stony ? 0.85 : 0.88), k.cz - depth * (stony ? 1.1 : 1.6), x1, h, k.cz + depth * (stony ? 1.1 : 1.6), top);
                if (!stony) k.box(x0 + 1, h * 0.68, k.cz - depth * 0.6, x1 - 1, h * 0.75, k.cz + depth * 0.6, stone);
                if (any(words, {"portal", "gateway", "rift", "magic", "glowing"})) k.box(x0 + 1 + post, 0, k.cz - 0.5, x1 - 1 - post, h * 0.85, k.cz + 0.5, colour(c, 1, wool(Dyeing::Violet)));
            }
            void carveRock(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                const uint8_t stone = colour(c, 0, Terrain::Rock);
                const int lump = std::max(2, static_cast<int>(h / 8));
                for (int y = 0; y < static_cast<int>(h) && y < k.n(); y++) {
                    for (int z = k.lo(k.cz - h * 0.6); z <= k.hi(k.cz + h * 0.6); z++) {
                        for (int x = k.lo(k.cx - h * 0.7); x <= k.hi(k.cx + h * 0.7); x++) {
                            const double dx = (x + 0.5 - k.cx) / (h * 0.65), dy = (y + 0.5) / h, dz = (z + 0.5 - k.cz) / (h * 0.55);
                            const double bump = 0.85 + 0.15 * ((hash3(x / lump, y / lump, z / lump, seed) % 100) / 100.0);
                            if (dx * dx + dy * dy + dz * dz <= bump) k.set(x, y, z, stone);
                        }
                    }
                }
                if (c.size() > 1) k.patches(stone, c[1], seed, 4, lump);
            }
            // A round paper lantern: a ball of paper ribbed round, dark caps top and bottom, a ring to float on.
            void carveLantern(Canvas& k, const std::vector<uint8_t>& c, double h) {
                const uint8_t paper = colour(c, 0, wool(Dyeing::Orange)), rib = colour(c, 1, wool(Dyeing::Red));
                const double r = h * 0.42, cy = h * 0.5;
                k.ellipsoid(k.cx, cy, k.cz, r, r * 0.95, r, paper);
                const int every = std::max(3, static_cast<int>(h / 4));
                for (int y = static_cast<int>(cy - r); y < static_cast<int>(cy + r); y++) {
                    if ((y - static_cast<int>(cy)) % every == 0) k.band(paper, rib, y, y + 1);
                }
                k.column(k.cx, k.cz, r * 0.45, cy + r * 0.8, cy + r * 1.05, wool(Dyeing::Black));
                k.column(k.cx, k.cz, r * 0.5, 0, cy - r * 0.8, wool(Dyeing::Black));
            }
            // What nobody named: a plinth with a shape on it, chosen by the thing's seed, in its colours.
            void carveCurio(Canvas& k, const std::vector<uint8_t>& c, double h, uint32_t seed) {
                static const int shades[] = {Dyeing::Red, Dyeing::Orange, Dyeing::Yellow, Dyeing::Green, Dyeing::Teal, Dyeing::Blue, Dyeing::Violet, Dyeing::Pink};
                const uint8_t a = colour(c, 0, wool(shades[seed % 8])), b = colour(c, 1, wool(shades[(seed / 8 + 3) % 8]));
                k.box(k.cx - h * 0.25, 0, k.cz - h * 0.25, k.cx + h * 0.25, h * 0.25, k.cz + h * 0.25, Terrain::Rock);
                const double y = h * 0.25, r = h * 0.28;
                switch ((seed >> 8) % 5) {
                    case 0:
                        k.ellipsoid(k.cx, y + r, k.cz, r, r, r, a);
                        k.ellipsoid(k.cx, y + r * 1.9, k.cz, r * 0.5, r * 0.5, r * 0.5, b);
                        break;
                    case 1:
                        k.box(k.cx - r * 0.75, y, k.cz - r * 0.75, k.cx + r * 0.75, y + r * 1.5, k.cz + r * 0.75, a);
                        k.box(k.cx - r * 0.4, y + r * 1.5, k.cz - r * 0.4, k.cx + r * 0.4, y + r * 2.3, k.cz + r * 0.4, b);
                        break;
                    case 2:
                        k.cone(k.cx, k.cz, r, 0.5, y, y + r * 2.6, a);
                        k.patches(a, b, seed, 3, std::max(1, static_cast<int>(h / 12)));
                        break;
                    case 3:
                        for (int i = 0; i < 24; i++) {
                            const double t = i * Pi / 12.0;
                            k.ellipsoid(k.cx + std::cos(t) * r, y + r * 1.4 + std::sin(t) * r, k.cz, r * 0.28, r * 0.28, r * 0.28, i % 2 ? b : a);
                        }
                        break;
                    default: {
                        static const double axes[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
                        k.ellipsoid(k.cx, y + r * 1.3, k.cz, r * 0.6, r * 0.6, r * 0.6, a);
                        for (const auto& axis : axes) k.tube(k.cx, y + r * 1.3, k.cz, k.cx + axis[0] * r * 1.2, y + r * 1.3 + axis[1] * r * 1.2, k.cz + axis[2] * r * 1.2, std::max(0.6, r * 0.15), b);
                        break;
                    }
                }
            }

            // The colours a word names.
            bool colourWord(const std::string& w, uint8_t& cell) {
                static const std::map<std::string, uint8_t> words = {
                    {"white", wool(Dyeing::White)},     {"black", wool(Dyeing::Black)},   {"red", wool(Dyeing::Red)},         {"scarlet", wool(Dyeing::Red)},
                    {"crimson", wool(Dyeing::Red)},     {"orange", wool(Dyeing::Orange)}, {"yellow", wool(Dyeing::Yellow)},   {"lime", wool(Dyeing::Lime)},
                    {"green", wool(Dyeing::Green)},     {"teal", wool(Dyeing::Teal)},     {"cyan", wool(Dyeing::Cyan)},       {"turquoise", wool(Dyeing::Cyan)},
                    {"blue", wool(Dyeing::Blue)},       {"indigo", wool(Dyeing::Indigo)}, {"violet", wool(Dyeing::Violet)},   {"purple", wool(Dyeing::Violet)},
                    {"magenta", wool(Dyeing::Magenta)}, {"pink", wool(Dyeing::Pink)},     {"brown", wool(Dyeing::Brown)},     {"grey", wool(Dyeing::Grey)},
                    {"gray", wool(Dyeing::Grey)},       {"gold", Terrain::GoldOre},       {"golden", Terrain::GoldOre},       {"silver", Terrain::SilverOre},
                    {"copper", Terrain::CopperOre},     {"stone", Terrain::Rock},         {"sandy", Terrain::Sand},           {"snowy", Terrain::Snow},
                    {"moss", wool(Dyeing::Green)},      {"mossy", wool(Dyeing::Green)},   {"iron", Terrain::IronOre},         {"steel", Terrain::IronOre},
                    {"bronze", Terrain::CopperOre},     {"wooden", wool(Dyeing::Brown)},  {"marble", wool(Dyeing::White)},    {"icy", Terrain::Ice},
                    {"clay", Terrain::Clay},            {"terracotta", Terrain::Clay},    {"coal", Terrain::Coal},
                };
                const auto found = words.find(w);
                if (found == words.end()) return false;
                cell = found->second;
                return true;
            }
        }

        Model::Model(int width, int height, int depth)
            : w(width), h(height), d(depth), cells(static_cast<size_t>(width) * static_cast<size_t>(height) * static_cast<size_t>(depth), 0) {}
        bool Model::empty() const {
            return std::all_of(cells.begin(), cells.end(), [](uint8_t c) { return c == 0; });
        }
        Model compact(const Model& model) {
            int lo[3] = {model.w, model.h, model.d}, hi[3] = {-1, -1, -1};
            for (int y = 0; y < model.h; y++) {
                for (int z = 0; z < model.d; z++) {
                    for (int x = 0; x < model.w; x++) {
                        if (model.cells[model.index(x, y, z)] == 0) continue;
                        lo[0] = std::min(lo[0], x), hi[0] = std::max(hi[0], x);
                        lo[1] = std::min(lo[1], y), hi[1] = std::max(hi[1], y);
                        lo[2] = std::min(lo[2], z), hi[2] = std::max(hi[2], z);
                    }
                }
            }
            if (hi[0] < 0) return Model(S, S, S);
            // (Never off its bottom: that is where the ground is, under a pad on a stalk too thin to fill.)
            lo[1] = 0;
            int size[3];
            for (int a = 0; a < 3; a++) size[a] = std::min(MaxModelCells, hi[a] - lo[a] + 1);
            Model out(roundUp(size[0]), roundUp(size[1]), roundUp(size[2]));
            const int offX = (out.w - size[0]) / 2, offZ = (out.d - size[2]) / 2;
            for (int y = 0; y < size[1]; y++) {
                for (int z = 0; z < size[2]; z++) {
                    for (int x = 0; x < size[0]; x++) out.set(offX + x, y, offZ + z, model.at(lo[0] + x, lo[1] + y, lo[2] + z));
                }
            }
            return out;
        }
        Model turned(const Model& model, int quarters) {
            quarters = ((quarters % 4) + 4) % 4;
            if (quarters == 0) return model;
            const bool swap = quarters % 2 == 1;
            Model out(swap ? model.d : model.w, model.h, swap ? model.w : model.d);
            for (int y = 0; y < model.h; y++) {
                for (int z = 0; z < model.d; z++) {
                    for (int x = 0; x < model.w; x++) {
                        int nx = x, nz = z;
                        if (quarters == 1) nx = model.d - 1 - z, nz = x;
                        else if (quarters == 2) nx = model.w - 1 - x, nz = model.d - 1 - z;
                        else nx = z, nz = model.w - 1 - x;
                        out.set(nx, y, nz, model.cells[model.index(x, y, z)]);
                    }
                }
            }
            return out;
        }
        Model modelOf(const Sculpt::Block& block) {
            Model out(S, S, S);
            for (int i = 0; i < Sculpt::Cells; i++) {
                int x, y, z;
                Sculpt::coords(i, x, y, z);
                out.set(x, y, z, block.cells[static_cast<size_t>(i)]);
            }
            return out;
        }
        std::vector<Tile> tilesOf(const Model& model) {
            std::vector<Tile> out;
            for (int ty = 0; ty * S < model.h; ty++) {
                for (int tz = 0; tz * S < model.d; tz++) {
                    for (int tx = 0; tx * S < model.w; tx++) {
                        Tile tile;
                        tile.x = tx, tile.y = ty, tile.z = tz;
                        bool filled = false;
                        for (int y = 0; y < S; y++) {
                            for (int z = 0; z < S; z++) {
                                for (int x = 0; x < S; x++) {
                                    const uint8_t c = model.at(tx * S + x, ty * S + y, tz * S + z);
                                    if (c == 0) continue;
                                    tile.block.cells[static_cast<size_t>(Sculpt::index(x, y, z))] = c;
                                    filled = true;
                                }
                            }
                        }
                        if (filled) out.push_back(std::move(tile));
                    }
                }
            }
            return out;
        }

        bool formOf(const std::string& like, const std::string& words, Form& form) {
            const std::vector<std::string> w = tokens(words);
            const bool fish = any(w, {"fish", "koi", "carp", "trout", "salmon", "eel", "minnow", "goldfish", "shark", "pike", "perch", "cod", "tuna", "whale", "dolphin"});
            const bool bird = any(w, {"bird", "duck", "goose", "heron", "crane", "crow", "raven", "owl", "gull", "swan", "chicken", "hen", "parrot", "pigeon", "sparrow",
                                      "eagle", "hawk", "robin", "penguin", "flamingo", "rooster", "stork", "ostrich", "peacock", "dove", "seagull"});
            const bool tortoise = any(w, {"tortoise", "turtle", "terrapin"});
            const bool snake = any(w, {"snake", "serpent", "viper", "cobra", "python", "adder"});
            const bool insect = any(w, {"insect", "bug", "beetle", "butterfly", "moth", "bee", "wasp", "ant", "spider", "dragonfly", "firefly", "ladybug", "cricket"});
            const bool beast = any(w, {"dog", "cat", "horse", "pony", "cow", "ox", "bull", "pig", "boar", "sheep", "lamb", "goat", "deer", "stag", "elk", "moose", "fox", "wolf",
                                       "bear", "lion", "tiger", "leopard", "cheetah", "elephant", "giraffe", "zebra", "rhino", "hippo", "camel", "rabbit", "hare", "mouse",
                                       "rat", "badger", "otter", "beaver", "squirrel", "hedgehog", "frog", "toad", "lizard", "crocodile", "alligator", "dragon", "griffin",
                                       "unicorn", "monkey", "ape", "gorilla", "kangaroo", "llama", "alpaca", "buffalo", "bison", "antelope", "gazelle", "hyena", "puppy", "kitten"});
            const bool animal = fish || bird || tortoise || snake || insect || beast;
            auto creature = [&]() {
                form = fish ? Form::Fish : bird ? Form::Bird : tortoise ? Form::Tortoise : snake ? Form::Snake : insect ? Form::Insect : Form::Beast;
            };
            if (like == "creature") {
                creature();
                return true;
            }
            // (An npc that is an animal is that animal: a talking tortoise is a tortoise.)
            if (like == "npc") {
                if (animal) creature();
                else form = Form::Person;
                return true;
            }
            if (like == "plant") {
                if (any(w, {"mushroom", "toadstool", "fungus", "fungi"})) form = Form::Mushroom;
                else if (any(w, {"reed", "rush", "cattail", "bulrush", "grass", "bamboo", "sedge", "wheat", "corn"})) form = Form::Reeds;
                else if (any(w, {"tree", "oak", "maple", "pine", "willow", "birch", "palm", "cedar", "cherry", "sakura", "spruce", "elm", "ash", "baobab", "acacia", "fir"})) form = Form::Tree;
                else if (any(w, {"pad", "lilypad", "waterlily", "lotus"}) || (any(w, {"lily"}) && any(w, {"water", "pond", "pad"}))) form = Form::Lily;
                else if (any(w, {"flower", "rose", "lily", "lotus", "tulip", "blossom", "daisy", "poppy", "orchid", "sunflower"})) form = Form::Flower;
                else form = Form::Bush;
                return true;
            }
            // Anything else that is plainly an animal (a "custard-savanna/tortoise" like nothing Hiili knows).
            if (animal && !any(w, {"statue", "carving", "figurine", "toy", "painting"})) {
                creature();
                return true;
            }
            return false;
        }
        bool objectOf(const std::string& words, Form& form) {
            const std::vector<std::string> w = tokens(words);
            // The most particular first (a statue of a knight is a statue, a lighthouse a tower however big).
            static const std::vector<std::pair<Form, std::vector<const char*>>> nouns = {
                {Form::Person, {"statue", "idol", "effigy", "golem", "robot", "automaton", "android", "scarecrow", "mannequin", "knight", "guard", "soldier", "figure", "bust"}},
                {Form::Fountain, {"fountain"}},
                {Form::Well, {"well"}},
                {Form::Tower, {"tower", "lighthouse", "windmill", "spire", "turret", "beacon", "minaret", "castle"}},
                {Form::Tent, {"tent", "yurt", "teepee", "tipi", "pavilion"}},
                {Form::House, {"house", "hut", "cottage", "cabin", "shack", "shed", "barn", "home", "inn", "tavern", "shop", "store", "chapel", "hall", "lodge", "bakery", "smithy", "forge"}},
                {Form::Arch, {"arch", "archway", "portal", "gateway", "torii", "doorway"}},
                {Form::Boat, {"boat", "canoe", "raft", "ship", "rowboat", "kayak", "dinghy", "skiff", "yacht", "galleon", "sailboat", "gondola"}},
                {Form::Cart, {"cart", "wagon", "carriage", "wheelbarrow", "car", "truck", "van", "bus", "vehicle", "automobile", "tractor", "sled", "sleigh"}},
                {Form::Bell, {"bell", "gong"}},
                {Form::Sword, {"sword", "blade", "sabre", "saber", "katana", "dagger", "excalibur"}},
                {Form::Staff, {"staff", "wand", "spear", "pike", "lance", "trident", "scepter", "sceptre", "rod"}},
                {Form::Book, {"book", "tome", "scroll", "journal", "diary", "grimoire", "ledger", "lectern", "map"}},
                {Form::Crown, {"crown", "tiara", "circlet", "diadem"}},
                {Form::Cup, {"cup", "chalice", "goblet", "trophy", "grail", "mug", "tankard"}},
                {Form::Key, {"key"}},
                {Form::Treasure, {"treasure", "hoard", "coins", "coin", "jewels", "riches", "loot", "doubloons"}},
                {Form::Egg, {"egg", "nest"}},
                {Form::Orb, {"orb", "sphere", "globe", "pearl", "ball", "moon", "planet"}},
                {Form::Crystal, {"crystal", "gem", "geode", "shard", "amethyst", "quartz", "diamond", "ruby", "emerald", "sapphire"}},
                {Form::Campfire, {"campfire", "fire", "bonfire", "firepit", "hearth", "brazier", "fireplace"}},
                {Form::Flag, {"flag", "banner", "pennant", "standard"}},
                {Form::Barrel, {"barrel", "keg", "cask", "drum"}},
                {Form::Pot, {"pot", "vase", "urn", "jar", "amphora", "pitcher", "jug", "pottery", "cauldron"}},
                {Form::Chair, {"chair", "stool", "throne", "armchair"}},
                {Form::Table, {"table", "desk", "altar", "workbench", "counter", "plinth", "pedestal", "anvil"}},
                {Form::Pillar, {"pillar", "column", "obelisk", "monolith", "menhir", "totem", "megalith", "runestone", "post", "pole"}},
                {Form::Rock, {"rock", "boulder", "stone", "pebble", "meteorite", "meteor"}},
            };
            for (const auto& noun : nouns) {
                for (const char* x : noun.second) {
                    for (const std::string& word : w) {
                        if (word == x) {
                            form = noun.first;
                            return true;
                        }
                    }
                }
            }
            return false;
        }
        const char* formName(Form form) {
            static const char* const names[] = {"fish",  "bird",    "beast", "person", "reeds", "bush",  "tree",  "flower",  "lily",     "tortoise", "snake",
                                                "insect", "mushroom", "pillar", "crystal", "barrel", "pot", "table", "chair", "fountain", "well", "house",
                                                "tent",  "tower",   "boat",  "cart",   "bell",  "sword", "staff", "book",    "orb",      "egg",      "cup",
                                                "crown", "key",     "treasure", "flag", "campfire", "arch", "rock", "lantern", "curio"};
            const size_t i = static_cast<size_t>(form);
            return i < sizeof(names) / sizeof(names[0]) ? names[i] : "thing";
        }
        int defaultSize(Form form) {
            switch (form) {
                case Form::Fish: return 14;
                case Form::Bird: return 16;
                case Form::Beast: return 40;
                case Form::Person: return 56;
                case Form::Reeds: return 30;
                case Form::Bush: return 28;
                case Form::Tree: return 88;
                case Form::Flower: return 14;
                case Form::Lily: return 16;
                case Form::Tortoise: return 24;
                case Form::Snake: return 32;
                case Form::Insect: return 10;
                case Form::Mushroom: return 14;
                case Form::Pillar: return 80;
                case Form::Crystal: return 32;
                case Form::Barrel: return 30;
                case Form::Pot: return 20;
                case Form::Table: return 24;
                case Form::Chair: return 32;
                case Form::Fountain: return 64;
                case Form::Well: return 64;
                case Form::House: return 112;
                case Form::Tent: return 64;
                case Form::Tower: return 128;
                case Form::Boat: return 72;
                case Form::Cart: return 56;
                case Form::Bell: return 40;
                case Form::Sword: return 40;
                case Form::Staff: return 56;
                case Form::Book: return 36;
                case Form::Orb: return 32;
                case Form::Egg: return 16;
                case Form::Cup: return 18;
                case Form::Crown: return 14;
                case Form::Key: return 18;
                case Form::Treasure: return 24;
                case Form::Flag: return 72;
                case Form::Campfire: return 28;
                case Form::Arch: return MaxModelCells;
                case Form::Rock: return 24;
                case Form::Lantern: return 12;
                case Form::Curio: return 32;
            }
            return 32;
        }
        int sizeByWords(int cells, const std::string& words) {
            std::string lower;
            for (char c : words) lower += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            for (const char* house : {"big as a house", "size of a house", "big as a barn", "big as a hill", "house-sized"}) {
                if (lower.find(house) != std::string::npos) return MaxModelCells;
            }
            const std::vector<std::string> w = tokens(words);
            double scale = 1.0;
            if (any(w, {"giant", "huge", "enormous", "massive", "colossal", "gigantic", "towering", "vast", "mighty"})) scale = 2.5;
            else if (any(w, {"big", "large", "tall", "great"})) scale = 1.5;
            else if (any(w, {"tiny", "miniature", "little", "small", "wee"})) scale = 0.6;
            return std::max(4, std::min(MaxModelCells, static_cast<int>(std::lround(cells * scale))));
        }

        uint8_t nearestCell(int r, int g, int b) {
            static const std::vector<std::pair<uint8_t, std::array<int, 3>>> candidates = [] {
                std::vector<std::pair<uint8_t, std::array<int, 3>>> out;
                std::vector<uint8_t> cells;
                for (int s = 0; s < Sculpt::WoolShades; s++) cells.push_back(Sculpt::woolCell(s));
                for (int m : {Terrain::Soil, Terrain::Clay, Terrain::Rock, Terrain::Sand, Terrain::Gravel, Terrain::Coal, Terrain::CopperOre, Terrain::GoldOre, Terrain::SilverOre,
                              Terrain::MithrilOre, Terrain::AstraliteOre, Terrain::Snow, Terrain::Ice}) {
                    cells.push_back(static_cast<uint8_t>(m));
                }
                for (uint8_t cell : cells) {
                    unsigned cr = 0, cg = 0, cb = 0;
                    std::sscanf(cellHex(cell).c_str(), "#%02x%02x%02x", &cr, &cg, &cb);
                    out.push_back({cell, {static_cast<int>(cr), static_cast<int>(cg), static_cast<int>(cb)}});
                }
                return out;
            }();
            uint8_t best = Terrain::Rock;
            double bestDistance = 1e18;
            for (const auto& candidate : candidates) {
                // (Weighted for how eyes see: green counts most.)
                const double dr = static_cast<double>(r) - candidate.second[0], dg = static_cast<double>(g) - candidate.second[1], db = static_cast<double>(b) - candidate.second[2];
                const double distance = 2.0 * dr * dr + 4.0 * dg * dg + 3.0 * db * db;
                if (distance < bestDistance) {
                    bestDistance = distance;
                    best = candidate.first;
                }
            }
            return best;
        }

        std::vector<uint8_t> coloursOf(const std::vector<std::string>& palette, const std::string& words) {
            std::vector<uint8_t> out;
            auto add = [&](uint8_t cell) {
                if (std::find(out.begin(), out.end(), cell) == out.end()) out.push_back(cell);
            };
            for (const std::string& hex : palette) {
                unsigned r = 0, g = 0, b = 0;
                if (hex.size() == 7 && std::sscanf(hex.c_str(), "#%02x%02x%02x", &r, &g, &b) == 3) add(nearestCell(static_cast<int>(r), static_cast<int>(g), static_cast<int>(b)));
            }
            for (const std::string& w : tokens(words)) {
                uint8_t cell = 0;
                if (colourWord(w, cell)) add(cell);
            }
            return out;
        }

        Model carveModel(Form form, const std::vector<uint8_t>& colours, int sizeCells, uint32_t seed, const std::string& words) {
            const double h = std::max(4, std::min(MaxModelCells, sizeCells));
            // Things wider than they are tall get the room across (a house is 1.2 times as wide as it is high).
            const double across = form == Form::House || form == Form::Table || form == Form::Tent ? 1.45 : 1.0;
            Canvas k(std::min(MaxModelCells, roundUp(static_cast<int>(std::ceil(h * across)) + 2)));
            const std::vector<std::string> w = tokens(words);
            switch (form) {
                case Form::Fish: carveFish(k, colours, h, seed); break;
                case Form::Bird: carveBird(k, colours, h); break;
                case Form::Beast: carveBeast(k, colours, h, seed, w); break;
                case Form::Person: carvePerson(k, colours, h, w); break;
                case Form::Reeds: carveReeds(k, colours, h, seed); break;
                case Form::Bush: carveBush(k, colours, h, seed); break;
                case Form::Tree: carveTree(k, colours, h, seed, w); break;
                case Form::Flower: carveFlower(k, colours, h); break;
                case Form::Lily: carveLily(k, colours, h, seed); break;
                case Form::Tortoise: carveTortoise(k, colours, h, seed); break;
                case Form::Snake: carveSnake(k, colours, h, seed); break;
                case Form::Insect: carveInsect(k, colours, h, w); break;
                case Form::Mushroom: carveMushroom(k, colours, h, seed); break;
                case Form::Pillar: carvePillar(k, colours, h, seed, w); break;
                case Form::Crystal: carveCrystal(k, colours, h, seed); break;
                case Form::Barrel: carveBarrel(k, colours, h); break;
                case Form::Pot: carvePot(k, colours, h); break;
                case Form::Table: carveTable(k, colours, h, w); break;
                case Form::Chair: carveChair(k, colours, h, w); break;
                case Form::Fountain: carveFountain(k, colours, h); break;
                case Form::Well: carveWell(k, colours, h); break;
                case Form::House: carveHouse(k, colours, h, w); break;
                case Form::Tent: carveTent(k, colours, h); break;
                case Form::Tower: carveTower(k, colours, h, w); break;
                case Form::Boat: carveBoat(k, colours, h, w); break;
                case Form::Cart: carveCart(k, colours, h, w); break;
                case Form::Bell: carveBell(k, colours, h); break;
                case Form::Sword: carveSword(k, colours, h); break;
                case Form::Staff: carveStaff(k, colours, h, w); break;
                case Form::Book: carveBook(k, colours, h); break;
                case Form::Orb: carveOrb(k, colours, h); break;
                case Form::Egg: carveEgg(k, colours, h, seed); break;
                case Form::Cup: carveCup(k, colours, h); break;
                case Form::Crown: carveCrown(k, colours, h); break;
                case Form::Key: carveKey(k, colours, h); break;
                case Form::Treasure: carveTreasure(k, colours, h, seed); break;
                case Form::Flag: carveFlag(k, colours, h, seed); break;
                case Form::Campfire: carveCampfire(k, colours, h); break;
                case Form::Arch: carveArch(k, colours, h, w); break;
                case Form::Rock: carveRock(k, colours, h, seed); break;
                case Form::Curio: carveCurio(k, colours, h, seed); break;
                case Form::Lantern: carveLantern(k, colours, h); break;
            }
            return compact(k.m);
        }
        Sculpt::Block carveForm(Form form, const std::vector<uint8_t>& colours, int sizeCells, uint32_t seed, const std::string& words) {
            const std::vector<Tile> tiles = tilesOf(carveModel(form, colours, std::min(S, sizeCells), seed, words));
            return tiles.empty() ? Sculpt::Block() : tiles.front().block;
        }

        int sizeInCells(double value, const std::string& unit) {
            const double metres = unit == "mm" ? value / 1000.0 : unit == "cm" ? value / 100.0 : unit == "m" ? value : 0.0;
            if (!(metres > 0.0)) return 0;
            return std::max(4, std::min(MaxModelCells, static_cast<int>(std::lround(metres * S))));
        }
    }
}
