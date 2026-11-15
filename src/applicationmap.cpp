#include "application.hpp"
#include "Audio/audio.hpp"
#include "Game/crafting.hpp"
#include "Game/sorcery.hpp"
#include "Game/worldmap.hpp"
#include "Renderer/primitives.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

// The world map (M): see Application::mapOpen and Game/worldmap.hpp.
namespace Tomulo {
namespace {

const std::string MapFontChars =
    " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:()!-'/?*_>abcdefghijklmnopqrstuvwxyz;\"#$%&+<=@[\\]^`{|}~"
    "\xC5\xC4\xD6\xE5\xE4\xF6";
const char* MapFontMaterial = "textures/hud_font_name.png";
const char* MapWhiteMaterial = "textures/ui_white.png";
constexpr size_t MapGlyphs = 640;
constexpr size_t WaypointGlyphs = 48;
// The mesh: this many cells up the screen (and as many across as the screen is wide for them).
constexpr int MapRows = 136;
// Tiles asked for at once, and how long until one asked for and not come is asked for again.
constexpr size_t MapMaxAsked = 24;
// How often the open map asks where our tagged animals are.
constexpr double MapPetsAskSeconds = 4.0;
// A tagged animal's dot on the map: its size, and how near the pointer says what it is.
constexpr float MapPetDot = 0.013f;
constexpr float MapPetPoint = 0.035f;
constexpr double MapAskAgainSeconds = 12.0;

std::string mapUpper(std::string text) {
    for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}

glm::vec3 mapEuler(const glm::mat3& m) {
    const float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
    const float yaw = std::atan2(m[2][0], m[2][2]);
    const float roll = std::atan2(m[0][1], m[1][1]);
    return glm::degrees(glm::vec3(pitch, yaw, roll));
}

glm::vec3 from565(uint16_t c) {
    return glm::vec3(static_cast<float>((c >> 11) & 31) / 31.0f, static_cast<float>((c >> 5) & 63) / 63.0f, static_cast<float>(c & 31) / 31.0f);
}

uint64_t cellKey(int32_t x, int32_t z) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(z);
}

std::string distanceText(double meters) {
    char text[32];
    if (meters >= 1000.0) std::snprintf(text, sizeof(text), "%.1f KM", meters / 1000.0);
    else std::snprintf(text, sizeof(text), "%d M", static_cast<int>(std::lround(meters)));
    return text;
}

} // namespace

void Application::createWorldMap() {
    // (A new scene: the smoke's puffs are made again.)
    smokePlumes.clear();
    smokeLookedX = smokeLookedZ = 1.0e18;
    Tomulo::GameObject& map = scene->addObject("menu:map", nullptr, nullptr);
    map.materialName = MapWhiteMaterial;
    map.solid = false;
    map.visible = false;
    bindRenderResources(map);
    mapObjectId = map.id;
    auto glyphs = [&](const char* name, size_t count, std::vector<uint32_t>& ids) {
        for (size_t i = 0; i < count; i++) {
            Tomulo::GameObject& glyph = scene->addObject(name, nullptr, nullptr);
            glyph.modelName = "primitive:glyph_0";
            glyph.materialName = MapFontMaterial;
            glyph.solid = false;
            glyph.visible = false;
            bindRenderResources(glyph);
            ids.push_back(glyph.id);
        }
    };
    glyphs("menu:mapglyph", MapGlyphs, mapGlyphIds);
    glyphs("hud:waypoint", WaypointGlyphs, waypointGlyphIds);
    // The waypoint's beacon in the world: two crossed upright strips, 1.5 m wide and 300 m tall, the colour of the marker.
    std::vector<Tomulo::Vertex> vertices;
    std::vector<uint32_t> indices;
    const glm::vec3 colour(1.0f, 0.3f, 0.9f);
    for (int side = 0; side < 2; side++) {
        const glm::vec3 across = side == 0 ? glm::vec3(0.75f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 0.75f);
        const uint32_t base = static_cast<uint32_t>(vertices.size());
        for (int corner = 0; corner < 4; corner++) {
            Tomulo::Vertex v{};
            v.pos = (corner & 1 ? across : -across) + glm::vec3(0.0f, corner & 2 ? 300.0f : 0.0f, 0.0f);
            v.color = colour;
            v.texCoord = glm::vec2(0.5f);
            v.normal = glm::vec3(0.0f);
            vertices.push_back(v);
        }
        for (uint32_t i : {0u, 1u, 3u, 0u, 3u, 2u, 0u, 3u, 1u, 0u, 2u, 3u}) indices.push_back(base + i);
    }
    Tomulo::GameObject& beacon = scene->addObject("waypoint:beacon", renderer->getAssets()->createModel("waypoint_beacon", vertices, indices), nullptr);
    beacon.materialName = MapWhiteMaterial;
    beacon.solid = false;
    beacon.visible = false;
    bindRenderResources(beacon);
    waypointBeaconId = beacon.id;
}

void Application::handleMapKeys() {
    if (cameraController->pressed(Keys::Map)) {
        const bool shift = cameraController->keyDown(GLFW_KEY_LEFT_SHIFT) || cameraController->keyDown(GLFW_KEY_RIGHT_SHIFT);
        if (shift) {
            Tomulo::Audio::setMuted(!Tomulo::Audio::muted());
            showMessage(Tomulo::Audio::muted() ? "Sound off" : "Sound on");
            saveOptions();
        } else if (!menuOpen) {
            mapOpen = !mapOpen;
            mapTeleportMode = false;
            if (mapOpen) {
                const Tomulo::GameObject* body = ownPlayerObject();
                const glm::dvec3 at = body != nullptr ? body->transform.position : camera->getPosition();
                mapCenterX = at.x;
                mapCenterZ = at.z;
                inventoryOpen = false;
                craftOpen = false;
                spellbookOpen = false;
            }
            mapDragging = false;
            mapLeftWasDown = cameraController->mouseDown(GLFW_MOUSE_BUTTON_LEFT);
            mapDirty = true;
            // (Opened: where the tagged animals are is asked again at once.)
            mapPetsAskedAt = -1.0e9;
            Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
        }
    }
    if (!mapOpen) {
        mapTeleportMode = false;
        return;
    }
    if (cameraController->keyPressed(GLFW_KEY_ESCAPE) || menuOpen) {
        mapOpen = false;
        mapTeleportMode = false;
        return;
    }
    int windowWidth = 0, windowHeight = 0;
    glfwGetWindowSize(renderer->getWindow(), &windowWidth, &windowHeight);
    double mouseX = 0.0, mouseY = 0.0;
    glfwGetCursorPos(renderer->getWindow(), &mouseX, &mouseY);
    if (windowWidth <= 0 || windowHeight <= 0) return;
    const float aspect = static_cast<float>(windowWidth) / static_cast<float>(windowHeight);
    const float u = static_cast<float>(mouseX / windowWidth * 2.0 - 1.0) * aspect;
    const float v = static_cast<float>(1.0 - mouseY / windowHeight * 2.0);
    // Wheel: zoom about the point under the mouse.
    const double scroll = cameraController->takeScroll();
    if (scroll != 0.0) {
        const double before = mapHalf;
        mapHalf = std::clamp(mapHalf * std::pow(0.8, scroll), 40.0, 600000.0);
        mapCenterX += u * (before - mapHalf);
        mapCenterZ -= v * (before - mapHalf);
        mapDirty = true;
    }
    // Left: drag to move, click for a waypoint. Right click: no waypoint.
    // The map's own edge of the left button: another panel asking CameraController::mousePressed in the same frame cannot
    // take the click from it. Shift counts if it was down at the press, during the drag or at the release.
    const bool leftDown = cameraController->mouseDown(GLFW_MOUSE_BUTTON_LEFT);
    const bool shiftNow = cameraController->keyDown(GLFW_KEY_LEFT_SHIFT) || cameraController->keyDown(GLFW_KEY_RIGHT_SHIFT)
                          || glfwGetKey(renderer->getWindow(), GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(renderer->getWindow(), GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
    const bool leftPressed = leftDown && !mapLeftWasDown;
    mapLeftWasDown = leftDown;
    if (leftPressed) {
        mapClickShift = shiftNow;
        mapDragging = true;
        mapDragMoved = false;
        mapDragX = u;
        mapDragY = v;
        mapDragCenterX = mapCenterX;
        mapDragCenterZ = mapCenterZ;
    }
    if (mapDragging) {
        if (std::fabs(u - mapDragX) + std::fabs(v - mapDragY) > 0.01f) mapDragMoved = true;
        if (mapDragMoved) {
            mapCenterX = mapDragCenterX - (u - mapDragX) * mapHalf;
            mapCenterZ = mapDragCenterZ + (v - mapDragY) * mapHalf;
            mapDirty = true;
        }
        if (shiftNow) mapClickShift = true;
        if (!leftDown) {
            mapDragging = false;
            if (!mapDragMoved && (mapClickShift || mapTeleportMode)) {
                castMapTeleport(mapCenterX + u * mapHalf, mapCenterZ - v * mapHalf);
            } else if (!mapDragMoved) {
                waypointOn = true;
                waypointX = mapCenterX + u * mapHalf;
                waypointZ = mapCenterZ - v * mapHalf;
                // (One's own: no longer the tracked quest's.)
                waypointQuest = 0;
                mapDirty = true;
                Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
            }
        }
    }
    if (cameraController->mousePressed(GLFW_MOUSE_BUTTON_RIGHT) && waypointOn) {
        waypointOn = false;
        waypointQuest = 0;
        mapDirty = true;
        Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.2f);
    }
    const double half = WorldMap::WorldSize * 0.5;
    mapCenterX = std::clamp(mapCenterX, -half, half);
    mapCenterZ = std::clamp(mapCenterZ, -half, half);
}

void Application::updateWorldMap() {
    auto show = [&](uint32_t id, bool on) {
        if (Tomulo::GameObject* object = scene->findById(id)) object->visible = on;
    };
    // Tiles that came (from the server, or drawn here without one).
    if (net != nullptr) {
        for (Net::MapTileMessage& tile : net->takeMapTiles()) {
            const uint64_t key = WorldMap::tileKey(tile.level, tile.tx, tile.tz);
            MapTileData& data = mapTileCache[key];
            data.pixels = std::move(tile.pixels);
            data.explored = tile.explored;
            data.fog = tile.fog != 0;
            mapAsked.erase(key);
            mapDirty = true;
        }
    }
    if (net != nullptr && net->takeMapPets(mapPets)) mapDirty = true;
    if (!mapOpen) {
        if (mapObjectId != 0) show(mapObjectId, false);
        for (uint32_t id : mapGlyphIds) show(id, false);
        return;
    }
    const double now = glfwGetTime();
    if (net != nullptr && now - mapPetsAskedAt > MapPetsAskSeconds) {
        mapPetsAskedAt = now;
        net->sendMapPetsRequest();
    }
    int windowWidth = 0, windowHeight = 0;
    glfwGetWindowSize(renderer->getWindow(), &windowWidth, &windowHeight);
    if (windowWidth <= 0 || windowHeight <= 0) return;
    const float aspect = static_cast<float>(windowWidth) / static_cast<float>(windowHeight);
    const int rows = MapRows;
    const int columns = std::max(1, static_cast<int>(std::lround(rows * aspect)));
    // The level whose pixels are about as far apart as the mesh's vertices.
    const double perVertex = mapHalf * 2.0 / rows;
    const int level = std::clamp(static_cast<int>(std::floor(std::log2(std::max(1.0, perVertex)))), 0, WorldMap::Levels - 1);
    const double half = WorldMap::WorldSize * 0.5;
    // Ask for the tiles in view that are missing.
    {
        const double tile = WorldMap::tileMeters(level);
        const double x0 = mapCenterX - mapHalf * aspect, x1 = mapCenterX + mapHalf * aspect;
        const double z0 = mapCenterZ - mapHalf, z1 = mapCenterZ + mapHalf;
        const int across = WorldMap::tilesAcross(level);
        const int tx0 = std::clamp(static_cast<int>(std::floor((x0 + half) / tile)), 0, across - 1);
        const int tx1 = std::clamp(static_cast<int>(std::floor((x1 + half) / tile)), 0, across - 1);
        const int tz0 = std::clamp(static_cast<int>(std::floor((z0 + half) / tile)), 0, across - 1);
        const int tz1 = std::clamp(static_cast<int>(std::floor((z1 + half) / tile)), 0, across - 1);
        for (auto it = mapAsked.begin(); it != mapAsked.end();) {
            it = now - it->second > MapAskAgainSeconds ? mapAsked.erase(it) : std::next(it);
        }
        // The nearest to the middle of the screen first: what one looks at comes before the corners.
        std::vector<std::pair<double, std::pair<int, int>>> missing;
        for (int tz = tz0; tz <= tz1; tz++) {
            for (int tx = tx0; tx <= tx1; tx++) {
                const uint64_t key = WorldMap::tileKey(level, tx, tz);
                if (mapTileCache.count(key) != 0 || mapAsked.count(key) != 0) continue;
                const double dx = WorldMap::tileX0(level, tx) + tile * 0.5 - mapCenterX, dz = WorldMap::tileX0(level, tz) + tile * 0.5 - mapCenterZ;
                missing.push_back({dx * dx + dz * dz, {tx, tz}});
            }
        }
        std::sort(missing.begin(), missing.end());
        for (const auto& entry : missing) {
            const int tx = entry.second.first, tz = entry.second.second;
            const uint64_t key = WorldMap::tileKey(level, tx, tz);
            if (net != nullptr) {
                if (mapAsked.size() >= MapMaxAsked) break;
                net->sendMapRequest(level, tx, tz);
                mapAsked[key] = now;
                continue;
            }
            // No server: draw it here, one a frame.
            std::vector<uint8_t> rgb(static_cast<size_t>(WorldMap::TilePixels) * WorldMap::TilePixels * 3);
            Tomulo::Terrain::mapPixels(terrain.getSeed(), WorldMap::tileX0(level, tx), WorldMap::tileX0(level, tz), WorldMap::metersPerPixel(level), WorldMap::TilePixels, rgb.data());
            MapTileData& data = mapTileCache[key];
            data.pixels.resize(rgb.size() / 3);
            for (size_t i = 0; i < data.pixels.size(); i++) {
                data.pixels[i] = static_cast<uint16_t>(((rgb[i * 3] >> 3) << 11) | ((rgb[i * 3 + 1] >> 2) << 5) | (rgb[i * 3 + 2] >> 3));
            }
            data.explored.fill(0xFF);
            mapDirty = true;
            break;
        }
        // Keep the client's tiles to a few thousand: the ones furthest from the view go.
        if (mapTileCache.size() > 3000) {
            for (auto it = mapTileCache.begin(); it != mapTileCache.end() && mapTileCache.size() > 2500;) {
                const int l = static_cast<int>(it->first >> 40);
                it = l != level ? mapTileCache.erase(it) : std::next(it);
            }
        }
    }
    // A point's colour from the finest tile there is for it (this level, else coarser ones); explored: not dark.
    auto sample = [&](double x, double z, bool& known, bool& explored) {
        known = false;
        explored = true;
        if (std::fabs(x) >= half || std::fabs(z) >= half) return glm::vec3(0.03f, 0.03f, 0.05f);
        for (int l = level; l < WorldMap::Levels; l++) {
            const double mpp = WorldMap::metersPerPixel(l);
            const double tile = WorldMap::tileMeters(l);
            const int tx = static_cast<int>(std::floor((x + half) / tile));
            const int tz = static_cast<int>(std::floor((z + half) / tile));
            auto found = mapTileCache.find(WorldMap::tileKey(l, tx, tz));
            if (found == mapTileCache.end() || found->second.pixels.empty()) continue;
            const int i = std::clamp(static_cast<int>((x + half - tx * tile) / mpp), 0, WorldMap::TilePixels - 1);
            const int j = std::clamp(static_cast<int>((z + half - tz * tile) / mpp), 0, WorldMap::TilePixels - 1);
            known = true;
            if (found->second.fog) {
                const int block = WorldMap::TilePixels / WorldMap::ExploreBlocks;
                const int b = (j / block) * WorldMap::ExploreBlocks + i / block;
                explored = (found->second.explored[static_cast<size_t>(b / 8)] >> (b % 8)) & 1;
            }
            return from565(found->second.pixels[static_cast<size_t>(j) * WorldMap::TilePixels + i]);
        }
        return glm::vec3(0.10f, 0.11f, 0.13f);
    };
    // Dungeons (close in) and villages (further out) in view: a few new cells a frame, remembered.
    const Tomulo::GameObject* body = ownPlayerObject();
    const glm::dvec3 me = body != nullptr ? body->transform.position : camera->getPosition();
    {
        int budget = 48;
        auto scan = [&](double cell, double reach, std::unordered_map<uint64_t, std::pair<bool, glm::dvec2>>& known, bool dungeon) {
            if (mapHalf > reach) return;
            const int x0 = static_cast<int>(std::floor((mapCenterX - mapHalf * aspect) / cell)), x1 = static_cast<int>(std::floor((mapCenterX + mapHalf * aspect) / cell));
            const int z0 = static_cast<int>(std::floor((mapCenterZ - mapHalf) / cell)), z1 = static_cast<int>(std::floor((mapCenterZ + mapHalf) / cell));
            for (int cz = z0; cz <= z1 && budget > 0; cz++) {
                for (int cx = x0; cx <= x1 && budget > 0; cx++) {
                    const uint64_t key = cellKey(cx, cz);
                    if (known.count(key) != 0) continue;
                    budget--;
                    std::pair<bool, glm::dvec2> entry{false, glm::dvec2(0.0)};
                    if (dungeon) {
                        double ex = 0.0, ez = 0.0;
                        bool solo = false;
                        if (terrain.dungeonEntrance(cx, cz, ex, ez, &solo)) entry = {true, glm::dvec2(ex, ez)};
                        if (entry.first && solo) mapSoloDungeons.insert(key);
                    } else {
                        Tomulo::Terrain::TownSite site;
                        if (Tomulo::Terrain::townSite(cx, cz, terrain.getSeed(), site)) entry = {true, glm::dvec2(site.x, site.z)};
                    }
                    known[key] = entry;
                    mapDirty = true;
                }
            }
        };
        scan(Tomulo::Terrain::DungeonCellSize, 4000.0, mapDungeons, true);
        scan(Tomulo::Terrain::TownCellSize, 30000.0, mapTowns, false);
    }
    // The mesh, again when something changed (and a few times a second for the player's arrow).
    if (mapDirty || now - mapBuiltAt > 0.25) {
        if (now - mapBuiltAt > 0.08) {
            mapDirty = false;
            mapBuiltAt = now;
            std::vector<Tomulo::Vertex> vertices;
            std::vector<uint32_t> indices;
            vertices.reserve(static_cast<size_t>(columns + 1) * (rows + 1) + 400);
            indices.reserve(static_cast<size_t>(columns) * rows * 6 + 1200);
            auto vertex = [&](float x, float y, float z, const glm::vec3& colour) {
                Tomulo::Vertex v{};
                v.pos = glm::vec3(x, y, z);
                v.color = glm::clamp(colour, glm::vec3(0.0f), glm::vec3(1.0f));
                v.texCoord = glm::vec2(0.5f);
                v.normal = glm::vec3(0.0f);
                vertices.push_back(v);
                return static_cast<uint32_t>(vertices.size() - 1);
            };
            // Both windings: the map is seen from its front whichever way the quad faces.
            auto triangle = [&](uint32_t a, uint32_t b, uint32_t c) {
                indices.insert(indices.end(), {a, b, c, a, c, b});
            };
            for (int r = 0; r <= rows; r++) {
                for (int c = 0; c <= columns; c++) {
                    const float x = (static_cast<float>(c) / columns * 2.0f - 1.0f) * aspect;
                    const float y = static_cast<float>(r) / rows * 2.0f - 1.0f;
                    bool known = false, explored = true;
                    glm::vec3 colour = sample(mapCenterX + x * mapHalf, mapCenterZ - y * mapHalf, known, explored);
                    vertex(x, y, 0.0f, colour);
                }
            }
            for (int r = 0; r < rows; r++) {
                for (int c = 0; c < columns; c++) {
                    const uint32_t a = static_cast<uint32_t>(r * (columns + 1) + c);
                    triangle(a, a + 1, a + columns + 2);
                    triangle(a, a + columns + 2, a + columns + 1);
                }
            }
            auto toScreen = [&](double x, double z, float& sx, float& sy) {
                sx = static_cast<float>((x - mapCenterX) / mapHalf);
                sy = static_cast<float>(-(z - mapCenterZ) / mapHalf);
                return std::fabs(sx) <= aspect && std::fabs(sy) <= 1.0f;
            };
            auto visibleThere = [&](double x, double z) {
                bool known = false, explored = true;
                sample(x, z, known, explored);
                return explored;
            };
            auto square = [&](float x, float y, float size, const glm::vec3& colour, float lift) {
                const uint32_t a = vertex(x - size, y - size, lift, colour), b = vertex(x + size, y - size, lift, colour);
                const uint32_t c = vertex(x + size, y + size, lift, colour), d = vertex(x - size, y + size, lift, colour);
                triangle(a, b, c);
                triangle(a, c, d);
            };
            auto diamond = [&](float x, float y, float size, const glm::vec3& colour, float lift) {
                const uint32_t a = vertex(x, y - size, lift, colour), b = vertex(x + size, y, lift, colour);
                const uint32_t c = vertex(x, y + size, lift, colour), d = vertex(x - size, y, lift, colour);
                triangle(a, b, c);
                triangle(a, c, d);
            };
            float sx = 0.0f, sy = 0.0f;
            // Own parcels: green squares as big as they are (at least a dot).
            for (const Net::OwnedParcel& parcel : ownedParcels) {
                if (!parcel.active || !toScreen(parcel.x, parcel.z, sx, sy)) continue;
                const float size = std::max(0.008f, static_cast<float>(parcel.radius / mapHalf));
                square(sx, sy, size * 1.15f, glm::vec3(0.05f, 0.25f, 0.05f), 0.0004f);
                square(sx, sy, size, glm::vec3(0.35f, 0.95f, 0.35f), 0.0005f);
            }
            for (const auto& entry : mapTowns) {
                if (!entry.second.first || !toScreen(entry.second.second.x, entry.second.second.y, sx, sy) || !visibleThere(entry.second.second.x, entry.second.second.y)) continue;
                square(sx, sy, 0.019f, glm::vec3(0.1f, 0.06f, 0.02f), 0.0004f);
                square(sx, sy, 0.014f, glm::vec3(1.0f, 0.62f, 0.15f), 0.0005f);
            }
            // Volcanoes (in the ash fields): an orange peak over a dark one, at every zoom.
            {
                std::vector<Tomulo::Terrain::Volcano> volcanoes;
                Tomulo::Terrain::volcanoesIn(mapCenterX - mapHalf * aspect, mapCenterZ - mapHalf, mapCenterX + mapHalf * aspect, mapCenterZ + mapHalf, terrain.getSeed(), volcanoes);
                for (const Tomulo::Terrain::Volcano& v : volcanoes) {
                    if (!toScreen(v.x, v.z, sx, sy) || !visibleThere(v.x, v.z)) continue;
                    const float size = std::max(0.02f, static_cast<float>(v.radius / mapHalf) * 0.5f);
                    for (int layer = 0; layer < 2; layer++) {
                        const float k = layer == 0 ? size * 1.3f : size;
                        const glm::vec3 colour = layer == 0 ? glm::vec3(0.08f, 0.03f, 0.02f) : glm::vec3(1.0f, 0.38f, 0.06f);
                        const float lift = layer == 0 ? 0.0004f : 0.0005f;
                        triangle(vertex(sx - k, sy - k * 0.8f, lift, colour), vertex(sx + k, sy - k * 0.8f, lift, colour), vertex(sx, sy + k, lift, colour));
                    }
                }
            }
            if (mapHalf <= 4000.0) {
                for (const auto& entry : mapDungeons) {
                    if (!entry.second.first || !toScreen(entry.second.second.x, entry.second.second.y, sx, sy) || !visibleThere(entry.second.second.x, entry.second.second.y)) continue;
                    diamond(sx, sy, 0.017f, glm::vec3(0.05f, 0.0f, 0.0f), 0.0004f);
                    const bool solo = mapSoloDungeons.count(entry.first) != 0;
                    diamond(sx, sy, 0.012f, solo ? glm::vec3(0.15f, 0.75f, 0.25f) : glm::vec3(0.75f, 0.08f, 0.08f), 0.0005f);
                }
            }
            // Our quests (Game/quests.hpp): a yellow square at each one's place, and round the tracked one the ring of where
            // its deeds count (or where it must be come to).
            for (const Tomulo::Quests::Quest& quest : quests) {
                // (A first step done anywhere has no place.)
                if (!Tomulo::Quests::placed(quest)) continue;
                const bool tracked = quest.id == trackedQuest;
                if (tracked) {
                    const float inner = static_cast<float>(quest.radius / mapHalf);
                    const float outer = inner + 0.005f;
                    const float qx = static_cast<float>((quest.x - mapCenterX) / mapHalf), qy = static_cast<float>(-(quest.z - mapCenterZ) / mapHalf);
                    const glm::vec3 ring(1.0f, 0.85f, 0.2f);
                    constexpr int Segments = 64;
                    for (int k = 0; k < Segments && inner > 0.01f; k++) {
                        const float a0 = 6.2831853f * k / Segments, a1 = 6.2831853f * (k + 1) / Segments;
                        const uint32_t a = vertex(qx + std::cos(a0) * inner, qy + std::sin(a0) * inner, 0.0005f, ring);
                        const uint32_t b = vertex(qx + std::cos(a1) * inner, qy + std::sin(a1) * inner, 0.0005f, ring);
                        const uint32_t c = vertex(qx + std::cos(a1) * outer, qy + std::sin(a1) * outer, 0.0005f, ring);
                        const uint32_t d = vertex(qx + std::cos(a0) * outer, qy + std::sin(a0) * outer, 0.0005f, ring);
                        triangle(a, b, c);
                        triangle(a, c, d);
                    }
                }
                if (!toScreen(quest.x, quest.z, sx, sy)) continue;
                const float size = tracked ? 0.017f : 0.012f;
                square(sx, sy, size * 1.35f, glm::vec3(0.12f, 0.08f, 0.0f), 0.0006f);
                square(sx, sy, size, tracked ? glm::vec3(1.0f, 0.85f, 0.2f) : glm::vec3(0.85f, 0.7f, 0.25f), 0.0007f);
            }
            // Our tagged animals: a light blue dot each, dark-rimmed (their names are written over them below), shown in
            // unexplored land too.
            for (const Net::MapPet& pet : mapPets) {
                if (!toScreen(pet.x, pet.z, sx, sy)) continue;
                for (int layer = 0; layer < 2; layer++) {
                    const float k = layer == 0 ? MapPetDot * 1.4f : MapPetDot;
                    const glm::vec3 colour = layer == 0 ? glm::vec3(0.0f, 0.06f, 0.12f) : glm::vec3(0.35f, 0.85f, 1.0f);
                    const float lift = layer == 0 ? 0.00062f : 0.00066f;
                    constexpr int Segments = 12;
                    const uint32_t middle = vertex(sx, sy, lift, colour);
                    for (int s = 0; s < Segments; s++) {
                        const float a0 = 6.2831853f * s / Segments, a1 = 6.2831853f * (s + 1) / Segments;
                        triangle(middle, vertex(sx + std::cos(a0) * k, sy + std::sin(a0) * k, lift, colour), vertex(sx + std::cos(a1) * k, sy + std::sin(a1) * k, lift, colour));
                    }
                }
            }
            if (waypointOn && toScreen(waypointX, waypointZ, sx, sy)) {
                diamond(sx, sy, 0.026f, glm::vec3(0.1f, 0.0f, 0.1f), 0.0006f);
                diamond(sx, sy, 0.019f, glm::vec3(1.0f, 0.3f, 0.9f), 0.0007f);
            }
            // Map teleport's reach: a ring around the player.
            if (canMapTeleport()) {
                const double reach = Tomulo::Sorcery::spell(Tomulo::Sorcery::MapTeleport).radius;
                const float inner = static_cast<float>(reach / mapHalf);
                const float outer = inner + 0.006f;
                const float px = static_cast<float>((me.x - mapCenterX) / mapHalf), py = static_cast<float>(-(me.z - mapCenterZ) / mapHalf);
                const glm::vec3 ring(0.75f, 0.45f, 1.0f);
                constexpr int Segments = 128;
                for (int k = 0; k < Segments; k++) {
                    const float a0 = 6.2831853f * k / Segments, a1 = 6.2831853f * (k + 1) / Segments;
                    const uint32_t a = vertex(px + std::cos(a0) * inner, py + std::sin(a0) * inner, 0.0003f, ring);
                    const uint32_t b = vertex(px + std::cos(a1) * inner, py + std::sin(a1) * inner, 0.0003f, ring);
                    const uint32_t c = vertex(px + std::cos(a1) * outer, py + std::sin(a1) * outer, 0.0003f, ring);
                    const uint32_t d = vertex(px + std::cos(a0) * outer, py + std::sin(a0) * outer, 0.0003f, ring);
                    triangle(a, b, c);
                    triangle(a, c, d);
                }
            }
            // The player: an arrow the way the camera looks (north up).
            if (toScreen(me.x, me.z, sx, sy)) {
                const glm::vec3 front = camera->getFront();
                glm::vec2 heading(front.x, -front.z);
                if (glm::length(heading) < 1.0e-4f) heading = glm::vec2(0.0f, 1.0f);
                heading = glm::normalize(heading);
                const glm::vec2 side(heading.y, -heading.x);
                for (int pass = 0; pass < 2; pass++) {
                    const float s = pass == 0 ? 0.042f : 0.032f;
                    const glm::vec3 colour = pass == 0 ? glm::vec3(0.05f) : glm::vec3(1.0f, 0.95f, 0.3f);
                    const float lift = pass == 0 ? 0.0008f : 0.0009f;
                    const glm::vec2 tip = glm::vec2(sx, sy) + heading * s;
                    const glm::vec2 left = glm::vec2(sx, sy) - heading * s * 0.6f + side * s * 0.6f;
                    const glm::vec2 right = glm::vec2(sx, sy) - heading * s * 0.6f - side * s * 0.6f;
                    const glm::vec2 notch = glm::vec2(sx, sy) - heading * s * 0.25f;
                    const uint32_t a = vertex(tip.x, tip.y, lift, colour), b = vertex(left.x, left.y, lift, colour);
                    const uint32_t c = vertex(notch.x, notch.y, lift, colour), d = vertex(right.x, right.y, lift, colour);
                    triangle(a, b, c);
                    triangle(a, c, d);
                }
            }
            Tomulo::GameObject* object = scene->findById(mapObjectId);
            if (object != nullptr) {
                Tomulo::Model* made = renderer->getAssets()->createDynamicModel(vertices, indices);
                Tomulo::Model* old = object->model;
                object->model = made;
                if (old != nullptr && old == mapModel) renderer->getAssets()->retireModel(old);
                mapModel = made;
            }
        }
    }
    // In front of the camera, like the menus; the map behind the writing.
    const float distance = 0.15f;
    const float halfHeight = distance * std::tan(glm::radians(camera->getFov()) * 0.5f);
    const glm::vec3 front = camera->getFront();
    const glm::vec3 right = camera->getRight();
    const glm::vec3 up = glm::normalize(glm::cross(right, front));
    const glm::mat3 facing(right, up, -front);
    auto put = [&](uint32_t id, float x, float y, float w, float h, float forward) {
        Tomulo::GameObject* object = scene->findById(id);
        if (object == nullptr) return;
        const glm::vec3 point = front * distance + right * (x * halfHeight) + up * (y * halfHeight);
        const float closer = (distance - forward) / distance;
        object->transform = Tomulo::Transform(point * closer, mapEuler(facing), glm::vec3(w * halfHeight * closer, h * halfHeight * closer, 1.0f));
        object->snap();
        object->visible = true;
    };
    if (mapModel != nullptr) put(mapObjectId, 0.0f, 0.0f, 1.0f, 1.0f, -0.02f);
    size_t glyphs = 0;
    auto label = [&](float x, float y, float height, const std::string& text) {
        const std::string line = mapUpper(text);
        const float width = height * 0.75f;
        for (size_t g = 0; g < line.size() && glyphs < mapGlyphIds.size(); g++) {
            const uint32_t id = mapGlyphIds[glyphs++];
            if (Tomulo::GameObject* glyph = scene->findById(id)) {
                const size_t cell = MapFontChars.find(line[g]);
                const std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                if (glyph->modelName != model) {
                    glyph->modelName = model;
                    glyph->model = resolveModel(model);
                }
            }
            put(id, x + width * (static_cast<float>(g) + 0.5f - static_cast<float>(line.size()) * 0.5f), y, width, height, 0.01f);
        }
    };
    double mouseX = 0.0, mouseY = 0.0;
    glfwGetCursorPos(renderer->getWindow(), &mouseX, &mouseY);
    const double pointerX = mapCenterX + (mouseX / windowWidth * 2.0 - 1.0) * aspect * mapHalf;
    const double pointerZ = mapCenterZ - (1.0 - mouseY / windowHeight * 2.0) * mapHalf;
    label(0.0f, 0.92f, 0.05f, mapTeleportMode ? "MAP TELEPORT" : "WORLD MAP");
    char line[160];
    std::snprintf(line, sizeof(line), "X %ld  Z %ld   ACROSS %s", std::lround(pointerX), std::lround(pointerZ), distanceText(mapHalf * 2.0 * aspect).c_str());
    label(0.0f, 0.85f, 0.028f, line);
    if (waypointOn) {
        const double dx = waypointX - me.x, dz = waypointZ - me.z;
        label(0.0f, -0.86f, 0.028f, "WAYPOINT " + distanceText(std::sqrt(dx * dx + dz * dz)) + " AWAY");
    }
    // What was last said (a cast refused, the server's answer): the HUD's line is under the map.
    if (now < hudMessageUntil && !hudMessage.empty()) label(0.0f, 0.78f, 0.028f, hudMessage);
    if (mapTeleportMode) label(0.0f, -0.93f, 0.026f, "TELEPORT MODE   CLICK: TELEPORT (UP TO 5 KM)   WHEEL: ZOOM   DRAG: MOVE   " + keyUp(Keys::Map) + "/ESC: CANCEL");
    else label(0.0f, -0.93f, 0.026f, canMapTeleport() ? "WHEEL: ZOOM  DRAG: MOVE  CLICK: WAYPOINT  RIGHT CLICK: CLEAR  SHIFT+CLICK: TELEPORT  " + keyUp(Keys::Map) + "/ESC: CLOSE"
                                                : "WHEEL: ZOOM   DRAG: MOVE   CLICK: WAYPOINT   RIGHT CLICK: CLEAR IT   " + keyUp(Keys::Map) + " OR ESC: CLOSE");
    // Our tagged animals: the one under the pointer said in full, and each one's name over its dot (the nearest to the
    // pointer first, for as long as the letters last).
    if (!mapPets.empty()) {
        const float pointerU = static_cast<float>((mouseX / windowWidth * 2.0 - 1.0) * aspect), pointerV = static_cast<float>(1.0 - mouseY / windowHeight * 2.0);
        std::vector<std::pair<float, const Net::MapPet*>> shown;
        for (const Net::MapPet& pet : mapPets) {
            const float px = static_cast<float>((pet.x - mapCenterX) / mapHalf), py = static_cast<float>(-(pet.z - mapCenterZ) / mapHalf);
            if (std::fabs(px) > aspect || std::fabs(py) > 0.97f) continue;
            shown.push_back({std::hypot(px - pointerU, py - pointerV), &pet});
        }
        std::sort(shown.begin(), shown.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (!shown.empty() && shown.front().first < MapPetPoint) {
            const Net::MapPet& pet = *shown.front().second;
            const double dx = pet.x - me.x, dz = pet.z - me.z;
            label(0.0f, -0.79f, 0.028f, pet.name + " THE " + pet.kind + "  " + distanceText(std::sqrt(dx * dx + dz * dz)) + " AWAY");
        }
        for (const auto& entry : shown) {
            const Net::MapPet& pet = *entry.second;
            if (glyphs + pet.name.size() > mapGlyphIds.size()) break;
            label(static_cast<float>((pet.x - mapCenterX) / mapHalf), static_cast<float>(-(pet.z - mapCenterZ) / mapHalf) + MapPetDot + 0.024f, 0.022f, pet.name);
        }
    }
    for (size_t i = glyphs; i < mapGlyphIds.size(); i++) show(mapGlyphIds[i], false);
}

bool Application::canMapTeleport() const {
    return skills.level(Tomulo::Skills::Magic) >= Tomulo::Sorcery::level(Tomulo::Sorcery::MapTeleport);
}

std::string Application::mapTeleportProblem(Tomulo::Terrain::ItemKind& staff) {
    const int id = Tomulo::Sorcery::MapTeleport;
    const Tomulo::Sorcery::Spell& cast = Tomulo::Sorcery::spell(id);
    staff = 0;
    if (net == nullptr) return std::string(cast.name) + " needs a server";
    if (!canMapTeleport()) return std::string("You need Sorcery level ") + std::to_string(cast.level) + " to cast " + cast.name;
    // The best staff carried that channels it (it need not be in the hand).
    const Tomulo::Terrain::Inventory bag = carried();
    for (int gem = Tomulo::Sorcery::GemKinds - 1; gem >= Tomulo::Sorcery::focusGem(id) && staff == 0; gem--) {
        if (bag.items(Tomulo::Sorcery::staffItem(gem)) > 0) staff = Tomulo::Sorcery::staffItem(gem);
    }
    if (staff == 0) return std::string(cast.name) + " needs the " + Tomulo::Crafting::kindName(Tomulo::Sorcery::staffItem(Tomulo::Sorcery::focusGem(id))) + " or better in your bag";
    const double now = glfwGetTime();
    if (now < spellReadyAt[static_cast<size_t>(id)] || now < castReadyTime) {
        return std::string(cast.name) + " is ready again in " + std::to_string(static_cast<int>(std::ceil(std::max(spellReadyAt[static_cast<size_t>(id)], castReadyTime) - now))) + " s";
    }
    if (mana < cast.mana) {
        return std::string("Not enough mana for ") + cast.name + " (it takes " + std::to_string(static_cast<int>(std::lround(cast.mana * 100.0f))) + "%, you have "
               + std::to_string(static_cast<int>(mana * 100.0f)) + "%)";
    }
    return std::string();
}

void Application::openMapTeleport() {
    Tomulo::Terrain::ItemKind staff = 0;
    const std::string problem = mapTeleportProblem(staff);
    if (!problem.empty()) {
        showMessage(problem, 3.0);
        Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.5f);
        return;
    }
    const Tomulo::GameObject* body = ownPlayerObject();
    const glm::dvec3 at = body != nullptr ? body->transform.position : camera->getPosition();
    mapOpen = true;
    mapTeleportMode = true;
    mapCenterX = at.x;
    mapCenterZ = at.z;
    // The whole reach on the screen.
    mapHalf = std::max(mapHalf, Tomulo::Sorcery::spell(Tomulo::Sorcery::MapTeleport).radius * 1.15);
    inventoryOpen = false;
    craftOpen = false;
    spellbookOpen = false;
    mapDragging = false;
    // The click that chose it is not a click on the map.
    mapLeftWasDown = cameraController->mouseDown(GLFW_MOUSE_BUTTON_LEFT);
    mapDirty = true;
    showMessage("Map teleport: click where to go", 3.0);
    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
}

void Application::castMapTeleport(double x, double z) {
    const int id = Tomulo::Sorcery::MapTeleport;
    const Tomulo::Sorcery::Spell& cast = Tomulo::Sorcery::spell(id);
    const double now = glfwGetTime();
    auto deny = [&](const std::string& why) {
        std::cout << "Map teleport: " << why << std::endl;
        showMessage(why, 3.0);
        Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.5f);
    };
    Tomulo::Terrain::ItemKind staff = 0;
    const std::string problem = mapTeleportProblem(staff);
    if (!problem.empty()) {
        deny(problem);
        return;
    }
    const Tomulo::GameObject* body = ownPlayerObject();
    const glm::dvec3 me = body != nullptr ? body->transform.position : camera->getPosition();
    const double distance = std::hypot(x - me.x, z - me.z);
    if (distance > cast.radius) {
        deny("Too far: " + distanceText(distance) + " (" + cast.name + " goes up to " + distanceText(cast.radius) + ")");
        return;
    }
    std::cout << "Map teleport: cast to " << x << ", " << z << " (" << distance << " m)" << std::endl;
    net->sendMapTeleport(staff, x, z);
    castingSpell = id;
    castingAt = now;
    castReadyTime = now + Tomulo::Sorcery::CastSeconds;
    showMessage(std::string(cast.name) + ": " + distanceText(distance), 2.0);
    Tomulo::Audio::playUi(Tomulo::Sfx::Hiss, 0.45f, 1.6f + 0.05f * static_cast<float>(cast.colour));
    mapOpen = false;
    mapTeleportMode = false;
}

void Application::updateVolcanoSmoke() {
    constexpr int Puffs = 14;
    constexpr double Reach = 40000.0;
    constexpr double Near = 850.0;
    const glm::dvec3 eye = camera->getPosition();
    // Which volcanoes: looked up again after moving 2 km.
    if (std::fabs(eye.x - smokeLookedX) > 2000.0 || std::fabs(eye.z - smokeLookedZ) > 2000.0) {
        smokeLookedX = eye.x;
        smokeLookedZ = eye.z;
        std::vector<Tomulo::Terrain::Volcano> found;
        Tomulo::Terrain::volcanoesIn(eye.x - Reach, eye.z - Reach, eye.x + Reach, eye.z + Reach, terrain.getSeed(), found);
        std::sort(found.begin(), found.end(), [&](const Tomulo::Terrain::Volcano& a, const Tomulo::Terrain::Volcano& b) {
            return std::hypot(a.x - eye.x, a.z - eye.z) < std::hypot(b.x - eye.x, b.z - eye.z);
        });
        if (found.size() > 3) found.resize(3);
        for (SmokePlume& plume : smokePlumes) {
            for (uint32_t id : plume.puffIds) scene->removeObject(id);
        }
        smokePlumes.clear();
        if (smokeModels[0] == nullptr && !found.empty()) {
            // A puff: a few boxes heaped into a rough ball (unit size), in four shades for the time of day. No normals: unlit,
            // no fog.
            for (int shade = 0; shade < 4; shade++) {
                std::vector<Tomulo::Vertex> vertices;
                std::vector<uint32_t> indices;
                const float light = 0.12f + 0.2f * static_cast<float>(shade);
                const glm::vec3 grey(light, light * 0.97f, light * 0.95f);
                const glm::vec2 uv(0.5f);
                Tomulo::Primitives::coloredBox(vertices, indices, glm::vec3(0.0f), glm::vec3(1.0f, 0.8f, 1.0f), uv, 0.0f, grey);
                Tomulo::Primitives::coloredBox(vertices, indices, glm::vec3(0.0f), glm::vec3(0.75f, 1.05f, 0.75f), uv, 0.0f, grey * 0.92f);
                Tomulo::Primitives::coloredBox(vertices, indices, glm::vec3(0.18f, 0.15f, -0.1f), glm::vec3(0.8f, 0.7f, 0.85f), uv, 0.0f, grey * 1.06f);
                for (Tomulo::Vertex& v : vertices) v.normal = glm::vec3(0.0f);
                smokeModels[shade] = renderer->getAssets()->createModel("volcano_smoke_" + std::to_string(shade), vertices, indices);
            }
        }
        for (const Tomulo::Terrain::Volcano& v : found) {
            SmokePlume plume;
            plume.x = v.x;
            plume.z = v.z;
            int32_t surfaceMm = 0, rockMm = 0;
            const int vx = static_cast<int>(std::floor((v.x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int vz = static_cast<int>(std::floor((v.z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            plume.base = terrain.columnAt(vx, vz, surfaceMm, rockMm) ? surfaceMm * 0.001f : v.height;
            plume.height = 700.0f + 0.6f * v.height;
            for (int i = 0; i < Puffs; i++) {
                Tomulo::GameObject& puff = scene->addObject("volcano:smoke", smokeModels[2], nullptr);
                puff.materialName = MapWhiteMaterial;
                puff.solid = false;
                bindRenderResources(puff);
                plume.puffIds.push_back(puff.id);
            }
            smokePlumes.push_back(std::move(plume));
        }
    }
    // Daylight: the sun's height (Renderer::setTimeOfDay), dark grey at night.
    const float sunHeight = std::sin(6.2831853f * (dayFraction() - 0.25f));
    const int shade = std::clamp(static_cast<int>(std::floor((sunHeight + 0.15f) / 0.3f * 3.0f)), 0, 3);
    const double now = glfwGetTime();
    // The wind of the clouds, towards (-2, -1).
    const glm::dvec2 wind = glm::normalize(glm::dvec2(-2.0, -1.0));
    for (SmokePlume& plume : smokePlumes) {
        for (int i = 0; i < static_cast<int>(plume.puffIds.size()); i++) {
            Tomulo::GameObject* puff = scene->findById(plume.puffIds[i]);
            if (puff == nullptr) continue;
            // Each puff takes 70 s to rise, the next a fourteenth of that behind; a little sway of its own.
            const double t = std::fmod(now / 70.0 + static_cast<double>(i) / Puffs, 1.0);
            const double sway = std::sin(static_cast<double>(i) * 2.3 + now * 0.05) * 40.0 * t;
            const double rise = plume.height * (1.0 - (1.0 - t) * (1.0 - t)) ;
            const double drift = 500.0 * t * t;
            glm::dvec3 at(plume.x + wind.x * drift - wind.y * sway, plume.base + 20.0 + rise, plume.z + wind.y * drift + wind.x * sway);
            double size = (60.0 + 260.0 * t) * std::min(1.0, (1.0 - t) / 0.12) * std::min(1.0, t / 0.05 + 0.3);
            const glm::dvec3 toward = at - eye;
            const double distance = glm::length(toward);
            if (distance > Near) {
                at = eye + toward * (Near / distance);
                size *= Near / distance;
            }
            puff->model = smokeModels[shade];
            puff->visible = size > 0.01;
            puff->transform = Tomulo::Transform(at, glm::vec3(0.0f, static_cast<float>(i) * 37.0f, 0.0f), glm::vec3(static_cast<float>(size)));
            puff->snap();
        }
    }
}

void Application::updateWaypointHud() {
    auto show = [&](uint32_t id, bool on) {
        if (Tomulo::GameObject* object = scene->findById(id)) object->visible = on;
    };
    Tomulo::GameObject* beacon = scene->findById(waypointBeaconId);
    const Tomulo::GameObject* body = ownPlayerObject();
    const glm::dvec3 me = body != nullptr ? body->transform.position : camera->getPosition();
    const double dx = waypointX - me.x, dz = waypointZ - me.z;
    const double distance = std::sqrt(dx * dx + dz * dz);
    // (A quest's waypoint stays while the quest does: its place may be to be gone round, or worked at.)
    if (waypointOn && distance < 6.0 && waypointQuest == 0) {
        waypointOn = false;
        showMessage("Waypoint reached");
    }
    if (beacon != nullptr) {
        beacon->visible = waypointOn;
        if (waypointOn) {
            int32_t surfaceMm = 0, rockMm = 0;
            float ground = static_cast<float>(me.y);
            const int vx = static_cast<int>(std::floor((waypointX - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int vz = static_cast<int>(std::floor((waypointZ - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            // (The ground as generated: near enough for a 300 m beacon, and it costs nothing more once the tile is made.)
            if (distance < 2000.0 && terrain.columnAt(vx, vz, surfaceMm, rockMm)) ground = surfaceMm * 0.001f;
            beacon->transform.position = glm::dvec3(waypointX, ground, waypointZ);
            beacon->snap();
        }
    }
    if (!waypointOn || mapOpen || menuOpen) {
        for (uint32_t id : waypointGlyphIds) show(id, false);
        return;
    }
    // Which way: the angle from where the camera looks to the waypoint, on the ground.
    const glm::vec3 front = camera->getFront();
    const double look = std::atan2(front.x, -front.z);
    const double toward = std::atan2(dx, -dz);
    double turn = glm::degrees(toward - look);
    while (turn > 180.0) turn -= 360.0;
    while (turn < -180.0) turn += 360.0;
    std::string where;
    if (std::fabs(turn) < 12.0) where = "AHEAD";
    else if (std::fabs(turn) > 160.0) where = "BEHIND YOU";
    else where = (turn > 0.0 ? "> RIGHT " : "< LEFT ") + std::to_string(static_cast<int>(std::lround(std::fabs(turn))));
    const std::string text = (waypointQuest != 0 ? "QUEST " : "WAYPOINT ") + distanceText(distance) + "  " + where;
    const float distanceToHud = 0.15f;
    const float halfHeight = distanceToHud * std::tan(glm::radians(camera->getFov()) * 0.5f);
    const glm::vec3 right = camera->getRight();
    const glm::vec3 up = glm::normalize(glm::cross(right, front));
    const glm::mat3 facing(right, up, -front);
    const float height = 0.032f;
    const float width = height * 0.75f;
    size_t used = 0;
    for (size_t g = 0; g < text.size() && used < waypointGlyphIds.size(); g++) {
        const uint32_t id = waypointGlyphIds[used++];
        Tomulo::GameObject* glyph = scene->findById(id);
        if (glyph == nullptr) continue;
        const size_t cell = MapFontChars.find(text[g]);
        const std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
        if (glyph->modelName != model) {
            glyph->modelName = model;
            glyph->model = resolveModel(model);
        }
        const float x = width * (static_cast<float>(g) + 0.5f - static_cast<float>(text.size()) * 0.5f);
        const glm::vec3 point = front * distanceToHud + right * (x * halfHeight) + up * (0.80f * halfHeight);
        glyph->transform = Tomulo::Transform(point, mapEuler(facing), glm::vec3(width * halfHeight, height * halfHeight, 1.0f));
        glyph->snap();
        glyph->visible = true;
    }
    for (size_t i = used; i < waypointGlyphIds.size(); i++) show(waypointGlyphIds[i], false);
}

} // namespace Tomulo
