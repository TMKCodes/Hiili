#include "Game/continuumworld.hpp"

#include "Game/building.hpp"
#include "Game/crafting.hpp"
#include "tinygltf/json.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace Tomulo {
    namespace Continuum {
        using Json = nlohmann::ordered_json;

        const char* const WorldId = "hiili";
        const char* const License = "CC0-1.0";

        namespace {
            const char* const Game = "hiili";

            // The envelope's origin: Hiili's own (or a player's, by handle), made here, from nothing, and the version it replaces.
            Json originOf(const std::string& author, const std::string& supersedes) {
                Json origin = {{"author", author}, {"parent", nullptr}, {"game", Game}};
                if (!supersedes.empty()) origin["supersedes"] = supersedes;
                return origin;
            }

            // "Oak bench" -> "oak-bench": a-z0-9 and single dashes, at most 50 characters.
            std::string slugOf(const std::string& name) {
                std::string out;
                for (char c : name) {
                    const char lower = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
                    if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9')) out += lower;
                    else if (!out.empty() && out.back() != '-') out += '-';
                }
                while (!out.empty() && out.back() == '-') out.pop_back();
                if (out.size() > 50) out.resize(50);
                while (!out.empty() && out.back() == '-') out.pop_back();
                return out;
            }
            std::string capitalised(std::string text) {
                if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') text[0] = static_cast<char>(text[0] - 'a' + 'A');
                return text;
            }
            bool has(const std::string& text, std::initializer_list<const char*> words) {
                for (const char* word : words) {
                    if (text.find(word) != std::string::npos) return true;
                }
                return false;
            }
            // A wood piece's closest core noun, from what it is called.
            const char* pieceLike(const std::string& piece) {
                if (has(piece, {"bench", "chair", "stool", "throne", "seat", "sofa"})) return "seat";
                if (has(piece, {"lantern", "torch", "lamp", "candle", "brazier"})) return "light";
                if (has(piece, {"chest", "crate", "barrel", "box", "cabinet", "wardrobe", "drawer"})) return "container";
                if (has(piece, {"planter", "flower", "pot"})) return "plant";
                return "structure";
            }
            // Things laid out on a square grid over the place, seen from above.
            Json gridAt(size_t index, size_t count) {
                const size_t side = std::max<size_t>(1, static_cast<size_t>(std::ceil(std::sqrt(static_cast<double>(count)))));
                const double x = (static_cast<double>(index % side) + 0.5) / static_cast<double>(side);
                const double y = (static_cast<double>(index / side) + 0.5) / static_cast<double>(side);
                return {{"x", std::round(x * 1000.0) / 1000.0}, {"y", std::round(y * 1000.0) / 1000.0}};
            }
            Json exitTo(const std::string& to, const char* dir, const std::string& description) {
                Json exit;
                exit["to"] = to;
                if (dir != nullptr) exit["dir"] = dir;
                exit["description"] = description;
                return exit;
            }
            std::string chunkPlace(size_t chunkIndex) {
                const std::string id = "gallery-" + std::to_string(chunkIndex + 1);
                return id + ":" + id;
            }
        }

        std::string statueModelPath(uint64_t uid) {
            return "sculptures/statue-" + std::to_string(uid) + ".glb";
        }
        std::string statueVoxelsPath(uint64_t uid) {
            return "sculptures/statue-" + std::to_string(uid) + ".vox";
        }

        namespace {
            bool stored(const StatueBlobs* blobs) {
                return blobs != nullptr && !blobs->glb.empty() && !blobs->vox.empty();
            }
            // A statue as a thing, in a chunk or on its own (no "at" either way; a chunk adds it): its model component naming
            // its files in the record's assets, Hiili's own data, and, in a chunk, its own record.
            Json statueThing(const Statue& statue, const StatueBlobs* blobs, bool inChunk) {
                const Sculpt::Carried& sculpture = statue.sculpture;
                const std::vector<SculptureMaterial> materials = sculptureMaterials(sculpture.block);
                int lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
                sculptureBox(sculpture.block, lo, hi);

                Json palette = Json::array(), materialList = Json::array(), behaviors = Json::array();
                for (const SculptureMaterial& m : materials) {
                    const std::string colour = cellHex(m.cell);
                    if (palette.size() < 16 && std::find(palette.begin(), palette.end(), colour) == palette.end()) palette.push_back(colour);
                    if (materialList.size() < 24) materialList.push_back({{"name", Sculpt::cellName(m.cell)}, {"cells", m.cells}, {"color", colour}});
                }
                for (uint8_t behavior : sculpture.state.behaviors) {
                    if (behavior != Sculpt::NoBehavior) behaviors.push_back(Sculpt::behaviorName(behavior));
                }
                // The shared model: the glTF in metres, Y up; the voxels as MagicaVoxel writes them, Z up, each cell_m across.
                Json model;
                model["glb"] = statueModelPath(statue.uid);
                model["vox"] = statueVoxelsPath(statue.uid);
                model["cell_m"] = Sculpt::CellSize;
                model["up"] = "z";
                // What only Hiili knows of it: its grid, where its cells are, what they are made of (the .vox palette's order),
                // what it does, and its own record.
                Json data;
                data["v"] = 2;
                data["grid"] = Sculpt::Side;
                data["origin"] = "the bottom of the block, in the middle across";
                data["box"] = {{"x", {lo[0], hi[0]}}, {"y", {lo[1], hi[1]}}, {"z", {lo[2], hi[2]}}};
                data["materials"] = materialList;
                data["behaviors"] = behaviors;
                data["lit"] = sculpture.state.glows();
                if (inChunk && blobs != nullptr && !blobs->record.empty()) data["record"] = "walrus:" + blobs->record;

                Json thing;
                thing["id"] = "statue-" + std::to_string(statue.uid);
                thing["is"] = "hiili/sculpture";
                thing["like"] = sculptureLike(sculpture);
                thing["name"] = sculptureName(sculpture);
                thing["description"] = sculptureDescription(sculpture);
                const std::vector<std::string> verbs = sculptureVerbs(sculpture);
                if (!verbs.empty()) thing["verbs"] = verbs;
                Json hints;
                hints["palette"] = palette;
                hints["style"] = "voxel sculpture, 32 cells to the metre";
                if (stored(blobs)) hints["refs"] = {"walrus:" + blobs->glb, "walrus:" + blobs->vox};
                thing["hints"] = hints;
                Json components;
                components["model"] = model;
                components["size"] = {{"value", sculptureSizeCm(sculpture.block)}, {"unit", "cm"}};
                components["holdable"] = Json::object();
                if (!statue.owner.empty()) components["owner"] = {{"handle", statue.owner}};
                components["hiili/sculpture"] = data;
                thing["components"] = components;
                return thing;
            }
            // A statue's files in a record's assets: their blob ids, or before they are stored their own names.
            void statueAssets(Json& assets, const Statue& statue, const StatueBlobs* blobs) {
                const bool isStored = stored(blobs);
                assets[statueModelPath(statue.uid)] = isStored ? blobs->glb : statueModelPath(statue.uid);
                assets[statueVoxelsPath(statue.uid)] = isStored ? blobs->vox : statueVoxelsPath(statue.uid);
            }
        }

        std::string statueRecord(const Statue& statue, const StatueBlobs& blobs, const std::string& supersedes, const std::string& published) {
            Json assets = Json::object();
            statueAssets(assets, statue, &blobs);
            Json record;
            record["schema"] = "continuum.content/0";
            record["game"] = Game;
            record["kind"] = "thing";
            record["id"] = "statue-" + std::to_string(statue.uid);
            record["name"] = sculptureName(statue.sculpture);
            record["origin"] = originOf(statue.owner.empty() ? std::string(Game) : statue.owner, supersedes);
            record["published"] = published;
            record["license"] = License;
            record["assets"] = assets;
            record["body"] = {{"vocab", "continuum.vocab/0"}, {"rating", "everyone"}, {"thing", statueThing(statue, &blobs, false)}};
            return record.dump() + "\n";
        }

        // ---- The items ----
        std::vector<ItemEntry> hiiliItems() {
            std::vector<ItemEntry> out;
            std::set<std::string> seen;
            for (int k = 1; k < Terrain::ItemKindEnd; k++) {
                const Terrain::ItemKind kind = static_cast<Terrain::ItemKind>(k);
                if (Terrain::isStatueItem(kind)) continue;
                ItemEntry item;
                item.kind = kind;
                item.name = Crafting::kindName(kind);
                if (item.name.empty() || item.name == "unknown" || item.name == "air") continue;
                const std::string name = capitalised(item.name);
                if (Terrain::isWoodPiece(kind)) {
                    const int piece = Terrain::woodPieceOf(kind), wood = Terrain::woodOfPiece(kind);
                    item.hall = std::string(Terrain::woodName(wood)) + " pieces";
                    item.asset = std::string(Terrain::woodPieceName(piece)) + "_" + Terrain::woodId(wood);
                    item.like = pieceLike(Terrain::woodPieceName(piece));
                    if (const Building::Asset* asset = Building::findAsset(item.asset)) {
                        item.sizeCm = static_cast<int>(std::lround(std::max(asset->size.x, std::max(asset->size.y, asset->size.z)) * 100.0f));
                    }
                    item.description = name + ", a piece made of " + Terrain::woodName(wood) + " wood at a crafting table and put down in Hiili's world"
                                       + (item.sizeCm > 0 ? ", " + std::to_string(item.sizeCm) + " cm at its biggest." : ".");
                } else if (kind == Terrain::TableItem) {
                    item.hall = "tools";
                    item.like = "structure";
                    item.description = "A crafting table, where Hiili's recipes are made from the bag's materials, wood and loot.";
                } else if (Terrain::isChisel(kind) || Terrain::pickaxeTier(kind) > 0 || Terrain::axeTier(kind) > 0 || Terrain::isBucket(kind) || Terrain::isLeveller(kind)
                           || Terrain::isTool(kind)) {
                    item.hall = "tools";
                    item.like = "item";
                    item.description = name + ", a tool in Hiili.";
                } else if (Terrain::isLoot(kind)) {
                    item.hall = "loot";
                    item.like = has(item.name, {"torch", "lantern"}) ? "light" : "item";
                    item.description = name + ", an item in Hiili: found, dropped by animals and monsters, crafted or traded.";
                } else if (Terrain::isWoodItem(kind)) {
                    item.hall = "wood";
                    item.like = "item";
                    item.description = name + ", from felling a tree in Hiili; made into pieces at a crafting table.";
                } else if (Terrain::isMaterialItem(kind) || kind < Terrain::MaterialItemEnd) {
                    const uint8_t material = Terrain::itemMaterial(kind);
                    if (material == Terrain::Air) continue;
                    item.hall = "materials";
                    item.like = material == Terrain::Water ? "water"
                              : (material == Terrain::Soil || material == Terrain::Clay || material == Terrain::Sand || material == Terrain::Gravel || material == Terrain::Snow) ? "ground"
                              : "rock";
                    item.description = name + ", a material in Hiili: dug out of the ground, carried in the bag, put back down, built and sculpted with.";
                    if (Sculpt::placeable(kind)) item.colour = cellHex(material);
                } else {
                    continue;
                }
                item.slug = slugOf(item.name);
                if (item.slug.empty() || !seen.insert(item.slug).second) continue;
                out.push_back(std::move(item));
            }
            return out;
        }

        // ---- The gallery ----
        std::vector<std::string> galleryChunks(size_t statues) {
            std::vector<std::string> ids;
            for (size_t i = 0; i * StatuesPerChunk < statues; i++) ids.push_back("gallery-" + std::to_string(i + 1));
            return ids;
        }

        std::string galleryChunk(const std::vector<Statue>& statues, size_t chunkIndex, const std::map<uint64_t, StatueBlobs>& blobs, const std::string& supersedes,
                                 const std::string& published) {
            const size_t first = chunkIndex * StatuesPerChunk;
            const size_t last = std::min(statues.size(), first + StatuesPerChunk);
            const size_t chunks = galleryChunks(statues.size()).size();
            const std::string id = "gallery-" + std::to_string(chunkIndex + 1);
            Json things = Json::array();
            Json assets = Json::object();
            for (size_t i = first; i < last; i++) {
                const Statue& statue = statues[i];
                const auto found = blobs.find(statue.uid);
                const StatueBlobs* own = found != blobs.end() ? &found->second : nullptr;
                Json thing = statueThing(statue, own, true);
                // "at" after the words, as a world's things have it.
                Json placed;
                for (auto it = thing.begin(); it != thing.end(); ++it) {
                    placed[it.key()] = it.value();
                    if (it.key() == "description") placed["at"] = gridAt(i - first, last - first);
                }
                things.push_back(placed);
                statueAssets(assets, statue, own);
            }

            Json exits = Json::array();
            exits.push_back(exitTo("gallery", "w", "Back to the gallery's hall."));
            if (chunkIndex > 0) exits.push_back(exitTo(chunkPlace(chunkIndex - 1), "s", "To the sculptures before these."));
            if (chunkIndex + 1 < chunks) exits.push_back(exitTo(chunkPlace(chunkIndex + 1), "n", "To more sculptures."));
            Json place;
            place["id"] = id;
            place["name"] = "Gallery " + std::to_string(chunkIndex + 1);
            place["description"] = "Sculptures " + std::to_string(first + 1) + " to " + std::to_string(last) + " of the " + std::to_string(statues.size())
                                   + " standing in Hiili's world, each carved by a player out of the world's own materials.";
            place["size"] = "large";
            place["exits"] = exits;
            place["things"] = things;

            Json record;
            record["schema"] = "continuum.content/0";
            record["game"] = Game;
            record["kind"] = "world";
            record["id"] = std::string(WorldId) + "#" + id;
            record["name"] = "Hiili, gallery " + std::to_string(chunkIndex + 1);
            record["origin"] = originOf(Game, supersedes);
            record["published"] = published;
            record["license"] = License;
            if (!assets.empty()) record["assets"] = assets;
            record["body"] = {{"world", "continuum.world/0"}, {"vocab", "continuum.vocab/0"}, {"chunk", id}, {"places", Json::array({place})}};
            return record.dump() + "\n";
        }

        // ---- The main record ----
        std::string worldRecord(const std::vector<ItemEntry>& items, size_t statues, const std::vector<std::string>& chunkRefs, const std::string& supersedes,
                                const std::string& published) {
            // The halls, in the order their items first come, each split in parts of ItemsPerHall.
            std::vector<std::string> hallOrder;
            std::map<std::string, std::vector<const ItemEntry*>> byHall;
            for (const ItemEntry& item : items) {
                if (byHall.find(item.hall) == byHall.end()) hallOrder.push_back(item.hall);
                byHall[item.hall].push_back(&item);
            }
            struct Hall {
                std::string id, name;
                std::vector<const ItemEntry*> items;
            };
            std::vector<Hall> halls;
            for (const std::string& hall : hallOrder) {
                const std::vector<const ItemEntry*>& all = byHall[hall];
                const size_t parts = (all.size() + ItemsPerHall - 1) / ItemsPerHall;
                for (size_t p = 0; p < parts; p++) {
                    Hall h;
                    h.id = "hall-" + slugOf(hall) + (parts > 1 ? "-" + std::to_string(p + 1) : std::string());
                    h.name = capitalised(hall) + (parts > 1 ? " (" + std::to_string(p + 1) + " of " + std::to_string(parts) + ")" : std::string());
                    h.items.assign(all.begin() + static_cast<long>(p * ItemsPerHall), all.begin() + static_cast<long>(std::min(all.size(), (p + 1) * ItemsPerHall)));
                    halls.push_back(std::move(h));
                }
            }

            Json places = Json::array();
            Json entrance;
            entrance["id"] = "entrance";
            entrance["name"] = "Hiili";
            entrance["description"] = "The way into Hiili, a big voxel world of digging, building, crafting and sculpting. North are the item halls, every kind of "
                                      "thing a bag can hold; east is the gallery, every sculpture standing in the world.";
            entrance["size"] = "medium";
            entrance["exits"] = Json::array({exitTo("items", "n", "To the item halls."), exitTo("gallery", "e", "To the gallery of sculptures.")});
            places.push_back(entrance);

            // The halls' hall: the first 31 halls from it (an exit each), and every hall to the next, so all are reached.
            Json hub;
            hub["id"] = "items";
            hub["name"] = "The item halls";
            hub["description"] = "Halls of every kind of item in Hiili (" + std::to_string(items.size()) + " in all): materials, wood, tools, loot, and the pieces "
                                 "made of each wood.";
            hub["size"] = "large";
            Json hubExits = Json::array({exitTo("entrance", "s", "Back to the entrance.")});
            for (size_t i = 0; i < halls.size() && i < 31; i++) hubExits.push_back(exitTo(halls[i].id, "in", "To the hall of " + halls[i].name + "."));
            hub["exits"] = hubExits;
            places.push_back(hub);
            for (size_t i = 0; i < halls.size(); i++) {
                const Hall& hall = halls[i];
                Json things = Json::array();
                for (size_t k = 0; k < hall.items.size(); k++) {
                    const ItemEntry& item = *hall.items[k];
                    Json thing;
                    thing["id"] = "item-" + item.slug;
                    thing["is"] = "hiili/" + item.slug;
                    thing["like"] = item.like;
                    thing["name"] = capitalised(item.name);
                    thing["description"] = item.description;
                    thing["at"] = gridAt(k, hall.items.size());
                    if (!item.colour.empty()) thing["hints"] = {{"palette", Json::array({item.colour})}};
                    Json components;
                    if (item.sizeCm > 0) components["size"] = {{"value", item.sizeCm}, {"unit", "cm"}};
                    components["holdable"] = Json::object();
                    Json data = {{"kind", item.kind}, {"hall", item.hall}};
                    if (!item.asset.empty()) data["asset"] = item.asset;
                    components["hiili/item"] = data;
                    thing["components"] = components;
                    things.push_back(thing);
                }
                Json exits = Json::array({exitTo("items", "out", "Back to the item halls.")});
                if (i > 0) exits.push_back(exitTo(halls[i - 1].id, "w", "To the hall of " + halls[i - 1].name + "."));
                if (i + 1 < halls.size()) exits.push_back(exitTo(halls[i + 1].id, "e", "To the hall of " + halls[i + 1].name + "."));
                Json place;
                place["id"] = hall.id;
                place["name"] = hall.name;
                place["description"] = "A hall of Hiili's items: " + std::to_string(hall.items.size()) + " kinds of " + hall.name + ".";
                place["size"] = "large";
                place["exits"] = exits;
                place["things"] = things;
                places.push_back(place);
            }

            Json gallery;
            gallery["id"] = "gallery";
            gallery["name"] = "The gallery";
            gallery["description"] = statues == 0 ? "The hall of Hiili's sculptures. None stand in the world yet."
                                                  : "The hall of Hiili's sculptures: " + std::to_string(statues) + " stand in the world, carved by its players. They are in "
                                                        "the galleries beyond.";
            gallery["size"] = "medium";
            Json galleryExits = Json::array({exitTo("entrance", "w", "Back to the entrance.")});
            if (!chunkRefs.empty()) galleryExits.push_back(exitTo(chunkPlace(0), "e", "Into the galleries of sculptures."));
            gallery["exits"] = galleryExits;
            places.push_back(gallery);

            Json chunks = Json::array();
            for (size_t i = 0; i < chunkRefs.size(); i++) {
                const std::string id = "gallery-" + std::to_string(i + 1);
                const size_t first = i * StatuesPerChunk + 1, last = std::min(statues, (i + 1) * StatuesPerChunk);
                chunks.push_back({{"id", id}, {"ref", chunkRefs[i]}, {"description", "Sculptures " + std::to_string(first) + " to " + std::to_string(last) + "."},
                                  {"places", Json::array({id})}});
            }

            Json body;
            body["world"] = "continuum.world/0";
            body["vocab"] = "continuum.vocab/0";
            body["description"] = "Hiili, a big voxel world of digging, building, crafting and sculpting, as one world: every kind of item there is ("
                                  + std::to_string(items.size()) + "), in its halls, and every sculpture standing in the world (" + std::to_string(statues)
                                  + "), in its gallery. Published again as the world changes; each version names the one before.";
            body["rating"] = "everyone";
            body["start"] = "entrance";
            body["places"] = places;
            body["doors"] = Json::array({{{"id", "entrance-door"}, {"place", "entrance"}, {"at", {{"x", 0.5}, {"y", 0.9}}}, {"description", "Where visitors arrive in Hiili."}}});
            if (!chunks.empty()) body["chunks"] = chunks;
            body["hints"] = {{"style", "voxel world"}, {"mood", "open, crafted, lived in"}};

            Json record;
            record["schema"] = "continuum.content/0";
            record["game"] = Game;
            record["kind"] = "world";
            record["id"] = WorldId;
            record["name"] = "Hiili";
            record["origin"] = originOf(Game, supersedes);
            record["published"] = published;
            record["license"] = License;
            record["body"] = body;
            return record.dump() + "\n";
        }

        std::string recordContent(const std::string& record) {
            Json json = Json::parse(record, nullptr, false);
            if (!json.is_object()) return record;
            json.erase("published");
            if (json.contains("origin") && json["origin"].is_object()) json["origin"].erase("supersedes");
            return json.dump();
        }
    }
}
