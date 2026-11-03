#include "primitives.hpp"

#include <algorithm>

#include "Terrain/terrain.hpp"
#include "Game/building.hpp"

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
    void Primitives::playerPart(PlayerPart part, const Tomulo::Appearance::Look& look, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // Cell centers of the 4 x 4 atlas (u right, v down), see tools/generate_player_textures.py.
        auto cell = [](int column, int row) { return glm::vec2((static_cast<float>(column) + 0.5f) / 4.0f, (static_cast<float>(row) + 0.5f) / 4.0f); };
        const glm::vec2 skin = cell(1, 0), hair = cell(2, 0), shirt = cell(3, 0);
        const glm::vec2 sleeve = cell(0, 1), trousers = cell(1, 1), shoes = cell(2, 1), belt = cell(3, 1), darkSkin = cell(0, 2);
        // A female body has its own face (cell (1, 2): lashes and fuller lips), a waist and a bust, slimmer forearms and
        // smaller shoes. The shoulders stay as wide: the arms hang at the same joints.
        const bool female = look.body == Tomulo::Appearance::Female;
        const glm::vec4 face = female ? glm::vec4(0.26f, 0.51f, 0.49f, 0.74f) : glm::vec4(0.01f, 0.01f, 0.24f, 0.24f);
        const float spread = 0.06f;
        // The texture is white: the colours come from the vertices.
        const glm::vec3 skinTint = Tomulo::Appearance::skinColor(look.skin);
        const glm::vec3 darkSkinTint = skinTint * 0.8f;
        const glm::vec3 hairTint = Tomulo::Appearance::hairColor(look.hair);
        const glm::vec3 shirtTint = Tomulo::Appearance::shirtColor(look.shirt);
        const glm::vec3 sleeveTint = shirtTint * 0.85f;
        const glm::vec3 trouserTint = Tomulo::Appearance::trouserColor(look.trousers);
        const glm::vec3 shoeTint(0.04f, 0.025f, 0.02f);
        const glm::vec3 beltTint(0.03f, 0.025f, 0.02f);
        auto box = [&](glm::vec3 center, glm::vec3 size, glm::vec2 uv, const glm::vec3& tint, const glm::vec4* faceUV = nullptr) {
            addBox(vertices, indices, center, size, uv, faceUV, spread, tint);
        };
        switch (part) {
            case PlayerHead:
                // Origin at the neck; the head is 0.34 across.
                box({0.0f, 0.17f, 0.0f}, {0.34f, 0.34f, 0.34f}, skin, skinTint, &face);
                box({0.0f, 0.15f, 0.18f}, {0.05f, 0.07f, 0.03f}, darkSkin, darkSkinTint);
                box({0.0f, 0.15f, -0.18f}, {0.05f, 0.07f, 0.03f}, darkSkin, darkSkinTint);
                box({0.19f, 0.15f, 0.0f}, {0.04f, 0.06f, 0.05f}, darkSkin, darkSkinTint);
                // The hair: the pieces overlap, a gap between them would show the skin as a line.
                switch (look.hairStyle) {
                    case 0:
                        // Short: a cap over the top and the back, and a fringe over the forehead.
                        box({0.0f, 0.355f, 0.0f}, {0.37f, 0.08f, 0.37f}, hair, hairTint);
                        box({-0.14f, 0.19f, 0.0f}, {0.09f, 0.30f, 0.37f}, hair, hairTint);
                        box({0.176f, 0.315f, 0.0f}, {0.02f, 0.07f, 0.35f}, hair, hairTint);
                        break;
                    case 1:
                        // Long: down the back to the shoulders and along the sides of the face.
                        box({0.0f, 0.355f, 0.0f}, {0.37f, 0.08f, 0.37f}, hair, hairTint);
                        box({-0.14f, 0.07f, 0.0f}, {0.09f, 0.54f, 0.37f}, hair, hairTint);
                        box({-0.04f, 0.15f, 0.18f}, {0.20f, 0.36f, 0.03f}, hair, hairTint);
                        box({-0.04f, 0.15f, -0.18f}, {0.20f, 0.36f, 0.03f}, hair, hairTint);
                        box({0.176f, 0.315f, 0.0f}, {0.02f, 0.07f, 0.35f}, hair, hairTint);
                        break;
                    case 2:
                        // Crop: close to the head.
                        box({0.0f, 0.348f, 0.0f}, {0.355f, 0.05f, 0.355f}, hair, hairTint);
                        box({-0.165f, 0.25f, 0.0f}, {0.03f, 0.16f, 0.355f}, hair, hairTint);
                        break;
                    case 4:
                        // Ponytail: the short cap pulled back, tied at the back of the head and hanging down.
                        box({0.0f, 0.355f, 0.0f}, {0.37f, 0.08f, 0.37f}, hair, hairTint);
                        box({-0.14f, 0.19f, 0.0f}, {0.09f, 0.30f, 0.37f}, hair, hairTint);
                        box({0.176f, 0.33f, 0.0f}, {0.02f, 0.04f, 0.35f}, hair, hairTint);
                        box({-0.2f, 0.27f, 0.0f}, {0.05f, 0.05f, 0.1f}, hair, hairTint * 0.45f);
                        box({-0.225f, 0.1f, 0.0f}, {0.06f, 0.3f, 0.09f}, hair, hairTint);
                        break;
                    case 5:
                        // Bun: the short cap pulled back, with a knot on the back of the crown.
                        box({0.0f, 0.355f, 0.0f}, {0.37f, 0.08f, 0.37f}, hair, hairTint);
                        box({-0.14f, 0.19f, 0.0f}, {0.09f, 0.30f, 0.37f}, hair, hairTint);
                        box({0.176f, 0.33f, 0.0f}, {0.02f, 0.04f, 0.35f}, hair, hairTint);
                        box({-0.19f, 0.34f, 0.0f}, {0.12f, 0.12f, 0.14f}, hair, hairTint);
                        break;
                    default:
                        // Bald.
                        break;
                }
                break;
            case PlayerTorso:
                // Origin at the hips.
                if (female) {
                    // The waist narrower than the shoulders and the hips, and a bust (inside a chestplate's front).
                    box({0.0f, 0.21f, 0.0f}, {0.22f, 0.32f, 0.36f}, shirt, shirtTint);
                    box({0.0f, 0.49f, 0.0f}, {0.24f, 0.28f, 0.44f}, shirt, shirtTint);
                    box({0.125f, 0.45f, 0.0f}, {0.04f, 0.12f, 0.34f}, shirt, shirtTint);
                    box({0.0f, 0.03f, 0.0f}, {0.26f, 0.07f, 0.46f}, belt, beltTint);
                    box({0.0f, 0.63f, 0.0f}, {0.11f, 0.07f, 0.12f}, skin, skinTint);
                } else {
                    box({0.0f, 0.33f, 0.0f}, {0.26f, 0.58f, 0.44f}, shirt, shirtTint);
                    box({0.0f, 0.03f, 0.0f}, {0.28f, 0.07f, 0.46f}, belt, beltTint);
                    box({0.0f, 0.63f, 0.0f}, {0.12f, 0.07f, 0.14f}, skin, skinTint);
                }
                break;
            case PlayerArm:
                // Origin at the shoulder, hanging down.
                box({0.0f, -0.17f, 0.0f}, {0.15f, 0.34f, 0.15f}, sleeve, sleeveTint);
                box({0.0f, -0.49f, 0.0f}, female ? glm::vec3(0.105f, 0.30f, 0.105f) : glm::vec3(0.12f, 0.30f, 0.12f), skin, skinTint);
                break;
            case PlayerLeg:
                // Origin at the hip, the shoe's sole is 0.76 below.
                box({0.0f, -0.30f, 0.0f}, female ? glm::vec3(0.16f, 0.60f, 0.16f) : glm::vec3(0.17f, 0.60f, 0.17f), trousers, trouserTint);
                if (female) {
                    box({0.035f, -0.69f, 0.0f}, {0.25f, 0.14f, 0.17f}, shoes, shoeTint);
                } else {
                    box({0.04f, -0.68f, 0.0f}, {0.28f, 0.16f, 0.19f}, shoes, shoeTint);
                }
                break;
        }
    }
    void Primitives::firstPersonArm(const Tomulo::Appearance::Look& look, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        // The same atlas cells and tints as playerPart.
        auto cell = [](int column, int row) { return glm::vec2((static_cast<float>(column) + 0.5f) / 4.0f, (static_cast<float>(row) + 0.5f) / 4.0f); };
        const glm::vec3 skinTint = Tomulo::Appearance::skinColor(look.skin);
        const glm::vec3 sleeveTint = Tomulo::Appearance::shirtColor(look.shirt) * 0.85f;
        // The sleeve reaches far back past the shoulder (to +1.6): the view only ever shows the forearm, and its far end
        // must stay off the edge of the screen in every pose and field of view.
        addBox(vertices, indices, {0.0f, 0.55f, 0.0f}, {0.15f, 2.10f, 0.15f}, cell(0, 1), nullptr, 0.06f, sleeveTint);
        addBox(vertices, indices, {0.0f, -0.505f, 0.0f}, {0.155f, 0.03f, 0.155f}, cell(0, 1), nullptr, 0.06f, sleeveTint * 0.8f);
        // The closed fist, a little wider than the wrist so a gripped handle passes through it with the fingers round it.
        addBox(vertices, indices, {0.0f, -0.58f, 0.0f}, {0.175f, 0.15f, 0.175f}, cell(1, 0), nullptr, 0.06f, skinTint);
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
        // Wooden shaft with a T grip on top, a metal socket and a wide, slightly cupped blade.
        addBox(vertices, indices, {0.0f, 0.03f, 0.0f}, {0.028f, 0.26f, 0.028f}, WoodUV);
        addBox(vertices, indices, {0.0f, 0.17f, 0.0f}, {0.09f, 0.025f, 0.03f}, WoodUV);
        addBox(vertices, indices, {0.0f, -0.11f, 0.0f}, {0.04f, 0.04f, 0.04f}, MetalUV);
        addBox(vertices, indices, {0.0f, -0.17f, 0.006f}, {0.11f, 0.09f, 0.012f}, MetalUV);
        addBox(vertices, indices, {0.0f, -0.225f, 0.004f}, {0.08f, 0.025f, 0.012f}, MetalUV);
        for (float side : {-1.0f, 1.0f}) {
            addBox(vertices, indices, {0.057f * side, -0.165f, -0.004f}, {0.012f, 0.08f, 0.02f}, MetalUV);
        }
    }
    void Primitives::leveller(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        addBox(vertices, indices, {0.0f, 0.04f, 0.0f}, {0.028f, 0.30f, 0.028f}, WoodUV);
        addBox(vertices, indices, {0.0f, -0.13f, 0.0f}, {0.30f, 0.035f, 0.05f}, WoodUV);
        addBox(vertices, indices, {0.0f, -0.16f, 0.0f}, {0.32f, 0.03f, 0.014f}, MetalUV);
        for (float side : {-1.0f, 1.0f}) {
            addBox(vertices, indices, {0.07f * side, -0.08f, 0.0f}, {0.012f, 0.09f, 0.012f}, WoodUV);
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
    void Primitives::wool(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 white(0.375f, 0.125f);
        const float spread = 0.06f;
        const glm::vec3 light(0.97f, 0.96f, 0.92f), shade(0.88f, 0.86f, 0.80f);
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
        // A long wooden shaft with a leather wrap where the hand holds it and an iron foot.
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.03f, 0.6f, 0.03f}, WoodUV);
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.036f, 0.12f, 0.036f}, SleeveUV, nullptr, 0.1f, glm::vec3(0.75f, 0.5f, 0.32f));
        addBox(vertices, indices, {0.0f, -0.3f, 0.0f}, {0.038f, 0.03f, 0.038f}, MetalUV, nullptr, 0.1f, metalTint(1) * 0.8f);
        // A gold collar at the top, four prongs rising from it round the stone.
        addBox(vertices, indices, {0.0f, 0.31f, 0.0f}, {0.05f, 0.03f, 0.05f}, MetalUV, nullptr, 0.1f, gold * 0.85f);
        for (int side = 0; side < 4; side++) {
            const float x = side == 0 ? 0.034f : side == 1 ? -0.034f : 0.0f;
            const float z = side == 2 ? 0.034f : side == 3 ? -0.034f : 0.0f;
            addBox(vertices, indices, {x, 0.36f, z}, {0.012f, 0.08f, 0.012f}, MetalUV, nullptr, 0.1f, gold);
        }
        // The stone, cut as Primitives::gem's (a point below, the girdle, a table above), and a glint.
        addBox(vertices, indices, {0.0f, 0.34f, 0.0f}, {0.03f, 0.02f, 0.03f}, MetalUV, nullptr, 0.06f, stone * 0.7f);
        addBox(vertices, indices, {0.0f, 0.36f, 0.0f}, {0.055f, 0.025f, 0.055f}, MetalUV, nullptr, 0.06f, stone * 0.85f);
        addBox(vertices, indices, {0.0f, 0.385f, 0.0f}, {0.07f, 0.03f, 0.07f}, MetalUV, nullptr, 0.06f, stone);
        addBox(vertices, indices, {0.0f, 0.41f, 0.0f}, {0.055f, 0.025f, 0.055f}, MetalUV, nullptr, 0.06f, stone * 1.1f);
        addBox(vertices, indices, {0.0f, 0.43f, 0.0f}, {0.034f, 0.018f, 0.034f}, MetalUV, nullptr, 0.06f, stone * 1.2f);
        addBox(vertices, indices, {-0.016f, 0.41f, 0.03f}, {0.01f, 0.025f, 0.01f}, MetalUV, nullptr, 0.06f, glm::vec3(1.0f));
        // Longer than a sword or a bow: the shaft drawn out above the wrap (the head with it) and a little below, the wrap
        // where the hand holds it staying at model y 0.
        for (Vertex& vertex : vertices) {
            if (vertex.pos.y > 0.25f) vertex.pos.y += 0.3f;
            else if (vertex.pos.y < -0.25f) vertex.pos.y -= 0.08f;
        }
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
        addBox(vertices, indices, {0.0f, -0.03f, 0.0f}, {0.032f, 0.31f, 0.032f}, WoodUV);
        addBox(vertices, indices, {0.0f, -0.15f, 0.0f}, {0.042f, 0.07f, 0.042f}, SleeveUV);
        addBox(vertices, indices, {0.0f, 0.13f, 0.0f}, {0.05f, 0.09f, 0.05f}, headUV, nullptr, 0.1f, tint);
        addBox(vertices, indices, {0.065f, 0.13f, 0.0f}, {0.08f, 0.14f, 0.022f}, headUV, nullptr, 0.1f, tint);
        addBox(vertices, indices, {0.12f, 0.13f, 0.0f}, {0.03f, 0.18f, 0.018f}, headUV, nullptr, 0.1f, tint);
    }
    void Primitives::chisel(int tier, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec2 headUV = tier <= 0 ? WoodUV : MetalUV;
        const glm::vec3 tint = tier <= 0 ? glm::vec3(1.0f) : toolTierTint(tier);
        addBox(vertices, indices, {0.0f, 0.08f, 0.0f}, {0.05f, 0.2f, 0.05f}, WoodUV);
        addBox(vertices, indices, {0.0f, 0.19f, 0.0f}, {0.058f, 0.025f, 0.058f}, headUV, nullptr, 0.1f, tint);
        addBox(vertices, indices, {0.0f, -0.035f, 0.0f}, {0.056f, 0.03f, 0.056f}, headUV, nullptr, 0.1f, tint);
        addBox(vertices, indices, {0.0f, -0.11f, 0.0f}, {0.03f, 0.13f, 0.02f}, headUV, nullptr, 0.1f, tint);
        addBox(vertices, indices, {0.0f, -0.18f, 0.0f}, {0.05f, 0.02f, 0.012f}, headUV, nullptr, 0.1f, tint);
    }
    void Primitives::fishingRod(int wood, int metal, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec3 rod = wood < 0 ? glm::vec3(1.0f) : woodTint(wood);
        const glm::vec3 fittings = metal < 0 ? glm::vec3(1.0f) : metalTint(metal);
        // The cork handle, a metal reel on its side, then the rod narrowing in three steps to the tip, with line guides.
        addBox(vertices, indices, {0.0f, -0.07f, 0.0f}, {0.03f, 0.14f, 0.03f}, SleeveUV);
        addBox(vertices, indices, {0.026f, -0.05f, 0.0f}, {0.03f, 0.045f, 0.045f}, MetalUV, nullptr, 0.1f, fittings);
        addBox(vertices, indices, {0.0f, 0.07f, 0.0f}, {0.018f, 0.14f, 0.018f}, WoodUV, nullptr, 0.1f, rod);
        addBox(vertices, indices, {0.0f, 0.21f, 0.0f}, {0.013f, 0.14f, 0.013f}, WoodUV, nullptr, 0.1f, rod);
        addBox(vertices, indices, {0.0f, 0.35f, 0.0f}, {0.009f, 0.14f, 0.009f}, WoodUV, nullptr, 0.1f, rod);
        for (float y : {0.12f, 0.26f, 0.4f}) {
            addBox(vertices, indices, {0.012f, y, 0.0f}, {0.012f, 0.012f, 0.012f}, MetalUV, nullptr, 0.1f, fittings);
        }
    }
    namespace {
        // The plates of one armour piece, around its body part's origin (as Primitives::playerPart builds the part).
        void addArmourPiece(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int piece, int metal, glm::vec3 shift, float side) {
            const glm::vec2 white(0.375f, 0.125f);
            const float spread = 0.05f;
            const glm::vec3 tint = metalTint(metal);
            const glm::vec3 dark = tint * 0.75f;
            auto plate = [&](glm::vec3 center, glm::vec3 size, const glm::vec3& colour) {
                addBox(vertices, indices, center + shift, size, white, nullptr, spread, colour);
            };
            switch (piece) {
                case 0:
                    // Helmet: a cap over the top, the back and the sides, open in front with a nose guard.
                    plate({0.0f, 0.365f, 0.0f}, {0.4f, 0.08f, 0.4f}, tint);
                    plate({-0.17f, 0.22f, 0.0f}, {0.07f, 0.3f, 0.4f}, tint);
                    plate({0.0f, 0.27f, 0.19f}, {0.36f, 0.12f, 0.04f}, tint);
                    plate({0.0f, 0.27f, -0.19f}, {0.36f, 0.12f, 0.04f}, tint);
                    plate({0.2f, 0.22f, 0.0f}, {0.03f, 0.12f, 0.05f}, dark);
                    break;
                case 1:
                    // Chestplate: a breastplate over the shirt, with a dark rim at the waist.
                    plate({0.0f, 0.37f, 0.0f}, {0.3f, 0.46f, 0.48f}, tint);
                    plate({0.0f, 0.13f, 0.0f}, {0.31f, 0.05f, 0.49f}, dark);
                    break;
                case 4:
                    // A shoulder plate (on an arm, with the chestplate).
                    plate({0.0f, -0.06f, side * 0.005f}, {0.19f, 0.14f, 0.19f}, tint);
                    break;
                case 2:
                    // Leggings: a plate down the leg, a knee guard.
                    plate({0.0f, -0.25f, 0.0f}, {0.2f, 0.42f, 0.2f}, tint);
                    plate({0.1f, -0.36f, 0.0f}, {0.04f, 0.1f, 0.16f}, dark);
                    break;
                case 3:
                    // Boots: over the shoe.
                    plate({0.04f, -0.665f, 0.0f}, {0.31f, 0.2f, 0.22f}, tint);
                    break;
            }
        }
    }
    void Primitives::weapon(int type, int material, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec3 tint = metalTint(material);
        // Every blade's flat in the model's XY plane (the plane the hand swings it in), so it stands on edge and the edge leads
        // the cut; a guard across it, along Z.
        switch (type) {
            case 1:
                // A dagger: a short wrapped grip, a small guard and a short blade to a point.
                addBox(vertices, indices, {0.0f, -0.06f, 0.0f}, {0.03f, 0.1f, 0.03f}, SleeveUV);
                addBox(vertices, indices, {0.0f, -0.115f, 0.0f}, {0.042f, 0.03f, 0.042f}, MetalUV, nullptr, 0.1f, tint * 0.8f);
                addBox(vertices, indices, {0.0f, -0.005f, 0.0f}, {0.034f, 0.025f, 0.1f}, MetalUV, nullptr, 0.1f, tint * 0.8f);
                addBox(vertices, indices, {0.0f, 0.08f, 0.0f}, {0.05f, 0.15f, 0.018f}, MetalUV, nullptr, 0.1f, tint);
                addBox(vertices, indices, {0.0f, 0.17f, 0.0f}, {0.028f, 0.035f, 0.014f}, MetalUV, nullptr, 0.1f, tint);
                break;
            case 2:
                // A spear: a long wooden shaft through the hand, a collar and a leaf-shaped head.
                addBox(vertices, indices, {0.0f, 0.06f, 0.0f}, {0.03f, 0.56f, 0.03f}, WoodUV);
                addBox(vertices, indices, {0.0f, 0.345f, 0.0f}, {0.04f, 0.03f, 0.04f}, MetalUV, nullptr, 0.1f, tint * 0.8f);
                addBox(vertices, indices, {0.0f, 0.4f, 0.0f}, {0.055f, 0.08f, 0.018f}, MetalUV, nullptr, 0.1f, tint);
                addBox(vertices, indices, {0.0f, 0.46f, 0.0f}, {0.034f, 0.05f, 0.016f}, MetalUV, nullptr, 0.1f, tint);
                addBox(vertices, indices, {0.0f, 0.495f, 0.0f}, {0.016f, 0.025f, 0.012f}, MetalUV, nullptr, 0.1f, tint);
                break;
            case 3:
                // A warhammer: a stout wooden handle with a metal butt, and a heavy block of a head across its top, the
                // striking face toward +X and a spike behind it.
                addBox(vertices, indices, {0.0f, 0.03f, 0.0f}, {0.036f, 0.4f, 0.036f}, WoodUV);
                addBox(vertices, indices, {0.0f, -0.18f, 0.0f}, {0.046f, 0.03f, 0.046f}, MetalUV, nullptr, 0.1f, tint * 0.8f);
                addBox(vertices, indices, {0.02f, 0.25f, 0.0f}, {0.16f, 0.1f, 0.1f}, MetalUV, nullptr, 0.1f, tint);
                addBox(vertices, indices, {0.11f, 0.25f, 0.0f}, {0.03f, 0.12f, 0.12f}, MetalUV, nullptr, 0.1f, tint * 0.85f);
                addBox(vertices, indices, {-0.1f, 0.25f, 0.0f}, {0.08f, 0.035f, 0.035f}, MetalUV, nullptr, 0.1f, tint * 0.9f);
                break;
            default:
                // A sword: a wrapped grip with a pommel, a cross guard, and the blade narrowing to a point.
                addBox(vertices, indices, {0.0f, -0.08f, 0.0f}, {0.035f, 0.13f, 0.035f}, SleeveUV);
                addBox(vertices, indices, {0.0f, -0.155f, 0.0f}, {0.05f, 0.035f, 0.05f}, MetalUV, nullptr, 0.1f, tint * 0.8f);
                addBox(vertices, indices, {0.0f, -0.005f, 0.0f}, {0.04f, 0.03f, 0.16f}, MetalUV, nullptr, 0.1f, tint * 0.8f);
                addBox(vertices, indices, {0.0f, 0.15f, 0.0f}, {0.06f, 0.28f, 0.022f}, MetalUV, nullptr, 0.1f, tint);
                addBox(vertices, indices, {0.0f, 0.31f, 0.0f}, {0.035f, 0.04f, 0.018f}, MetalUV, nullptr, 0.1f, tint);
                // A longer blade: its upper part and the point drawn out, the grip and guard where they were (the hand
                // holds it by the grip, model y -0.08).
                for (Vertex& vertex : vertices) {
                    if (vertex.pos.y > 0.2f) vertex.pos.y += 0.09f;
                }
                break;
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
            addRod(vertices, indices, nock, tip - along * (length * 0.07f), glm::vec2(thickness), WoodUV, glm::vec3(0.95f, 0.8f, 0.6f));
            addRod(vertices, indices, tip - along * (length * 0.1f), tip, glm::vec2(thickness * 2.4f, thickness * 1.2f), MetalUV, stone);
            const glm::vec3 side = std::fabs(along.z) < 0.9f ? glm::normalize(glm::cross(along, glm::vec3(0.0f, 0.0f, 1.0f))) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 other = glm::cross(along, side);
            for (const glm::vec3& out : {side, other}) {
                addRod(vertices, indices, nock + along * (length * 0.03f) + out * 0.0001f, nock + along * (length * 0.2f), glm::vec2(thickness * 0.3f, thickness * 3.6f),
                       SleeveUV, glm::vec3(1.25f));
            }
        }
    }
    void Primitives::bow(float draw, int wood, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        draw = std::clamp(draw, 0.0f, 1.0f);
        // The limbs' colour by the wood.
        const glm::vec3 limb = woodTint(wood);
        // A leather-wrapped grip, and above and below it a limb bending back toward the archer, the more the further drawn.
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.032f, 0.075f, 0.03f}, SleeveUV, nullptr, 0.1f, glm::vec3(0.75f, 0.5f, 0.32f));
        const float half = 0.26f * (1.0f - 0.07f * draw);
        const float bend = 0.035f + 0.055f * draw;
        constexpr int Segments = 6;
        glm::vec3 tips[2];
        for (int side = -1; side <= 1; side += 2) {
            glm::vec3 last(0.0f, 0.03f * side, 0.0f);
            for (int i = 1; i <= Segments; i++) {
                const float f = static_cast<float>(i) / Segments;
                const glm::vec3 point(-bend * f * f, side * (0.03f + (half - 0.03f) * f), 0.0f);
                const float thick = 0.026f - 0.012f * f;
                addRod(vertices, indices, last, point, glm::vec2(thick, 0.02f), WoodUV, limb);
                last = point;
            }
            tips[side < 0 ? 0 : 1] = last;
            // A dark tip where the string is tied.
            addBox(vertices, indices, last, glm::vec3(0.018f), WoodUV, nullptr, 0.1f, limb * 0.53f);
        }
        // The string, straight between the tips, or pulled back to the nock.
        const glm::vec3 nock(-bend - 0.2f * draw, 0.0f, 0.0f);
        const glm::vec3 cord(1.1f, 1.05f, 0.95f);
        addRod(vertices, indices, tips[0], nock, glm::vec2(0.005f), SleeveUV, cord);
        addRod(vertices, indices, nock, tips[1], glm::vec2(0.005f), SleeveUV, cord);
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
        // A heater shape from rows that narrow toward the point at the bottom: wooden planks (alternating shades) or an iron
        // plate, a rim round it, a boss in the middle, and the grip behind.
        constexpr int Rows = 8;
        const float top = 0.31f, bottom = -0.31f, face = 0.035f;
        for (int row = 0; row < Rows; row++) {
            const float y0 = bottom + (top - bottom) * row / Rows;
            const float y1 = bottom + (top - bottom) * (row + 1) / Rows;
            const float middle = (row + 0.5f) / Rows;
            // Full width over the upper part, narrowing below.
            const float width = 0.5f * (middle > 0.45f ? 1.0f : 0.35f + 0.65f * std::sqrt(middle / 0.45f));
            if (iron) {
                addBox(vertices, indices, {face, (y0 + y1) * 0.5f, 0.0f}, {0.025f, y1 - y0 + 0.002f, width}, MetalUV, nullptr, 0.1f, metal);
            } else {
                constexpr int Planks = 5;
                for (int plank = 0; plank < Planks; plank++) {
                    const float z0 = -width * 0.5f + width * plank / Planks;
                    addBox(vertices, indices, {face, (y0 + y1) * 0.5f, z0 + width / Planks * 0.5f}, {0.025f, y1 - y0 + 0.002f, width / Planks - 0.003f}, WoodUV,
                           nullptr, 0.1f, glm::vec3(plank % 2 == 0 ? 0.92f : 0.78f) * glm::vec3(1.0f, 0.86f, 0.7f));
                }
            }
            // The rim at the sides.
            for (int side = -1; side <= 1; side += 2) {
                addBox(vertices, indices, {face + 0.004f, (y0 + y1) * 0.5f, side * width * 0.5f}, {0.032f, y1 - y0 + 0.002f, 0.022f}, MetalUV, nullptr, 0.1f, dark);
            }
        }
        addBox(vertices, indices, {face + 0.004f, top, 0.0f}, {0.032f, 0.022f, 0.52f}, MetalUV, nullptr, 0.1f, dark);
        // The boss, and an iron shield's cross.
        addBox(vertices, indices, {face + 0.022f, 0.04f, 0.0f}, {0.04f, 0.1f, 0.1f}, MetalUV, nullptr, 0.1f, iron ? dark : metal);
        if (iron) {
            addBox(vertices, indices, {face + 0.016f, 0.04f, 0.0f}, {0.012f, 0.5f, 0.035f}, MetalUV, nullptr, 0.1f, dark * 1.2f);
            addBox(vertices, indices, {face + 0.016f, 0.12f, 0.0f}, {0.012f, 0.035f, 0.44f}, MetalUV, nullptr, 0.1f, dark * 1.2f);
        }
        addBox(vertices, indices, {0.0f, 0.0f, 0.0f}, {0.03f, 0.03f, 0.12f}, SleeveUV, nullptr, 0.1f, glm::vec3(0.55f, 0.36f, 0.22f));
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
        // Head: the helmet; torso: the chestplate; arm: its shoulder plate; leg: the leggings (first) and the boots (second).
        if (part == PlayerHead && first >= 0) {
            addArmourPiece(vertices, indices, 0, first, glm::vec3(0.0f), 0.0f);
        } else if (part == PlayerTorso && first >= 0) {
            addArmourPiece(vertices, indices, 1, first, glm::vec3(0.0f), 0.0f);
        } else if (part == PlayerArm && first >= 0) {
            addArmourPiece(vertices, indices, 4, first, glm::vec3(0.0f), 0.0f);
        } else if (part == PlayerLeg) {
            if (first >= 0) {
                addArmourPiece(vertices, indices, 2, first, glm::vec3(0.0f), 0.0f);
            }
            if (second >= 0) {
                addArmourPiece(vertices, indices, 3, second, glm::vec3(0.0f), 0.0f);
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
                addArmourPiece(vertices, indices, 2, metal, glm::vec3(0.0f, 0.25f, -0.11f), 0.0f);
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
            // A band round the hand (an arm's skin box, 0.12 across, its end 0.64 below the shoulder), the stone on its back.
            box({0.0f, -0.6f, 0.0f}, {0.135f, 0.026f, 0.135f}, tint);
            if (gem >= 0) {
                box({0.072f, -0.6f, 0.0f}, {0.02f, 0.04f, 0.04f}, stone);
                box({0.082f, -0.59f, 0.008f}, {0.006f, 0.012f, 0.012f}, glm::vec3(1.0f));
            }
        } else if (worn) {
            // A chain round the back of the neck (the torso's skin box at 0.63), down over the chest to a pendant in front of
            // the shirt and a chestplate (its front 0.15 from the middle).
            const float y = 0.64f;
            const glm::vec3 pendant(0.17f, 0.47f, 0.0f);
            for (int side = -1; side <= 1; side += 2) {
                const float z = static_cast<float>(side);
                rod({0.035f, y, 0.075f * z}, {-0.07f, y, 0.05f * z}, 0.016f, tint);
                rod({0.035f, y, 0.075f * z}, {0.165f, 0.55f, 0.06f * z}, 0.016f, tint);
                rod({0.165f, 0.55f, 0.06f * z}, pendant + glm::vec3(0.0f, 0.02f, 0.0f), 0.016f, tint);
            }
            rod({-0.07f, y, 0.05f}, {-0.07f, y, -0.05f}, 0.016f, tint);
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
        static const Look looks[10] = {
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
        };
        kind = std::clamp(kind, 0, 9);
        const Look& look = looks[kind];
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
        if (kind == 3) {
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
        // Wooden handle with a grip, a curved metal head: a center block and two pointed arms
        // drooping towards their tips.
        addBox(vertices, indices, {0.0f, -0.03f, 0.0f}, {0.032f, 0.31f, 0.032f}, WoodUV);
        addBox(vertices, indices, {0.0f, -0.15f, 0.0f}, {0.042f, 0.07f, 0.042f}, SleeveUV);
        addBox(vertices, indices, {0.0f, 0.14f, 0.0f}, {0.06f, 0.05f, 0.05f}, headUV, nullptr, 0.1f, tint);
        for (float side : {-1.0f, 1.0f}) {
            addBox(vertices, indices, {0.075f * side, 0.142f, 0.0f}, {0.09f, 0.036f, 0.036f}, headUV, nullptr, 0.1f, tint);
            addBox(vertices, indices, {0.135f * side, 0.125f, 0.0f}, {0.045f, 0.026f, 0.026f}, headUV, nullptr, 0.1f, tint);
            addBox(vertices, indices, {0.162f * side, 0.108f, 0.0f}, {0.02f, 0.018f, 0.018f}, headUV, nullptr, 0.1f, tint);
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
        return std::min(Tomulo::Building::DoorPostWidth, doorSizeMeters().x * 0.25f) / doorSizeMeters().x;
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
    void Primitives::doorFrame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const float post = doorPostUnit();
        const float top = doorTopUnit();
        addWoodBox(vertices, indices, {-0.5f + post * 0.5f, 0.0f, 0.0f}, {post, 1.0f, 1.0f}, DoorUv);
        addWoodBox(vertices, indices, {0.5f - post * 0.5f, 0.0f, 0.0f}, {post, 1.0f, 1.0f}, DoorUv);
        // The header over the opening, boarded like a wall, with a lintel along its bottom.
        addWoodBox(vertices, indices, {0.0f, (top + 0.5f) * 0.5f, 0.0f}, {1.0f - 2.0f * post, 0.5f - top, 0.85f}, DoorUv);
        addWoodBox(vertices, indices, {0.0f, top + 0.02f, 0.0f}, {1.0f - 2.0f * post, 0.04f, 1.0f}, DoorUv);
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
    glm::vec3 Primitives::doorLeafSize(const glm::vec3& doorSize) {
        const float post = std::min(Tomulo::Building::DoorPostWidth, doorSize.x * 0.25f);
        const float top = std::min(-doorSize.y * 0.5f + Tomulo::Building::DoorOpeningHeight, doorSize.y * 0.5f - 0.05f);
        return glm::vec3(doorSize.x - 2.0f * post, top + doorSize.y * 0.5f, std::min(Tomulo::Building::DoorLeafThickness, doorSize.z));
    }
    glm::vec3 Primitives::doorHinge(const glm::vec3& doorSize) {
        const glm::vec3 leaf = doorLeafSize(doorSize);
        return glm::vec3(-leaf.x * 0.5f, -doorSize.y * 0.5f + leaf.y * 0.5f, 0.0f);
    }

    // The fence gate: like the door (Building::isDoor), but fence-sized and with no header - the frame is just the
    // two posts, full height, and the leaf (two rails, like the fence's) fills the whole opening between them.
    static glm::vec3 gateSizeMeters() {
        const Tomulo::Building::Asset* asset = Tomulo::Building::findAsset(std::string(Tomulo::Terrain::woodPieceName(Tomulo::Terrain::PieceFenceGate)) + "_" + Tomulo::Terrain::woodId(0));
        return asset != nullptr ? asset->size : glm::vec3(1.0f, 1.15f, 0.18f);
    }
    static const glm::vec3 GateUv(1.0f, 1.0f, 1.0f);
    static float gatePostUnit() {
        return std::min(Tomulo::Building::DoorPostWidth, gateSizeMeters().x * 0.25f) / gateSizeMeters().x;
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
    void Primitives::gateFrame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const float post = gatePostUnit();
        addWoodBox(vertices, indices, {-0.5f + post * 0.5f, 0.0f, 0.0f}, {post, 1.0f, 1.0f}, GateUv);
        addWoodBox(vertices, indices, {0.5f - post * 0.5f, 0.0f, 0.0f}, {post, 1.0f, 1.0f}, GateUv);
    }
    void Primitives::gateLeaf(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        const glm::vec3 leaf = gateLeafSize(gateSizeMeters());
        gateLeafParts(vertices, indices, glm::vec3(0.0f), glm::vec3(1.0f), leaf / glm::vec3(1.0f, 1.0f, 0.18f));
    }
    glm::vec3 Primitives::gateLeafSize(const glm::vec3& gateSize) {
        const float post = std::min(Tomulo::Building::DoorPostWidth, gateSize.x * 0.25f);
        return glm::vec3(gateSize.x - 2.0f * post, gateSize.y, std::min(Tomulo::Building::DoorLeafThickness, gateSize.z));
    }
    glm::vec3 Primitives::gateHinge(const glm::vec3& gateSize) {
        const glm::vec3 leaf = gateLeafSize(gateSize);
        return glm::vec3(-leaf.x * 0.5f, 0.0f, 0.0f);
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
    void Primitives::boatHull(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        vertices.clear();
        indices.clear();
        addBoatHull(vertices, indices);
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
    static void addSolidRoof(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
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
            const float rise = Tomulo::Building::StairRise * 0.5f;
            auto cap = [&](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, float alongZ) {
                const glm::vec2 uv[4] = {
                    {alongZ * p0.z + 0.5f, (0.5f - p0.y) * rise},
                    {alongZ * p1.z + 0.5f, (0.5f - p1.y) * rise},
                    {alongZ * p2.z + 0.5f, (0.5f - p2.y) * rise},
                    {alongZ * p3.z + 0.5f, (0.5f - p3.y) * rise},
                };
                addWoodQuad(vertices, indices, p0, p1, p2, p3, tint, uv);
            };
            cap(u0, u3, s3, s0, 1.0f);
            if (i == 0) {
                cap(u2, u1, s2, u1, -1.0f);
            } else {
                cap(u1, s1, s2, u2, -1.0f);
            }
        }
    }
    void Primitives::woodForm(int form, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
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
            case Tomulo::Terrain::PieceRoof:
                addSolidRoof(vertices, indices);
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
            default:
                box({0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f});
                break;
        }
    }
}
