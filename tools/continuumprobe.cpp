// hiili_continuumprobe: Continuum (Game/continuum.hpp) with no game and no network. Runs the conformance kit vendored in
// tools/continuum (cases/ and worlds/, from github.com/codecustard/continuum, MIT) for the sections Hiili implements, one
// line each ("pass  roll: 104/104"), and skips the rest; then lays out the pond (a world made by another game) as Hiili
// pieces and puts every piece down on flat ground, as the server's /continuum pond does, and checks that each place, exit,
// door and thing of it is there as something. Then makes Hiili's own world (every item kind, 150 sample statues in five
// gallery chunks, each statue's own thing record) as the server's updates do, without storing it: every record passes
// Continuum's checks, every place is reached, a statue's model is a sound glTF whose faces cover exactly its cells' open
// faces and its voxels read back cell for cell. Exits non-zero on any failure.
//
//   hiili_continuumprobe [--kit DIR] [--out DIR]   (default tools/continuum, run from the repo's root; --out writes the
//                                                   world.json, chunks/, a statue's own statue.thing.json and its
//                                                   sculpture.glb and .vox there)
//   hiili_continuumprobe --server HOST PORT ADMIN PASSWORD [--publish] [--refs GLB-BLOB] [--beasts]
//   hiili_continuumprobe --sample-line PLAYER [N]   (the world file lines that give PLAYER N sample sculptures to carry)
//
// --server: on a real server, as a real network client (ADMIN must be an admin of it, see tools/hintsprobe.cpp): goes to dry
// land, /continuum pond, and checks every piece of the plan comes (the "continuum" owner's), its signs written; /continuum roll
// gives the kit's answer; /continuum clear takes every piece down again. Pieces go on the server's world while it runs.
// --publish also puts down the sample statues the admin carries (--sample-line ADMIN 3 in the world file before the server
// starts) and runs /continuum publish, which STORES HIILI'S WORLD ON WALRUS TESTNET (public, about 53 days), then reads it
// back from the testnet aggregator as another game would; one more statue, and the next version must store only what
// changed and name the one before.
// --beasts (from the repo's root) does only /continuum publish as the game sends it, with the beasts it makes: what the
// server refuses, and what it keeps and publishes (best on a server run with --continuum-publisher off).
#include "Client/continuummobs.hpp"
#include "Net/netclient.hpp"
#include "Terrain/terrain.hpp"
#include "Game/building.hpp"
#include "Game/continuum.hpp"
#include "Game/continuumworld.hpp"
#include "Game/continuumencounter.hpp"
#include "Game/continuumshapes.hpp"
#include "Game/chickens.hpp"
#include "Game/dyeing.hpp"
#include "Net/http.hpp"
#include "Scene/scene.hpp"

#include "tinygltf/json.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <thread>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {
    using namespace Tomulo;
    using Json = nlohmann::ordered_json;
    int failures = 0;

    bool readFile(const std::string& path, std::string& out) {
        std::ifstream in(path, std::ios::binary);
        if (!in) return false;
        std::ostringstream text;
        text << in.rdbuf();
        out = text.str();
        return true;
    }
    bool readJson(const std::string& path, Json& out) {
        std::string text;
        if (!readFile(path, text)) return false;
        out = Json::parse(text, nullptr, false);
        return !out.is_discarded();
    }
    bool writeFile(const std::string& path, const std::string& bytes);
    void check(bool ok, const std::string& what) {
        std::printf("  %-72s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        if (!ok) failures++;
    }
    // One line per section, as the kit's README asks.
    void section(const char* name, int passed, int total, const std::vector<std::string>& misses) {
        std::printf("%s  %s: %d/%d\n", passed == total ? "pass" : "FAIL", name, passed, total);
        for (const std::string& m : misses) std::printf("        %s\n", m.c_str());
        if (passed != total) failures++;
    }

    void runHash(const std::string& kit) {
        Json cases;
        if (!readJson(kit + "/cases/hash.json", cases)) return section("hash", 0, 1, {"cannot read cases/hash.json"});
        int passed = 0, total = 0;
        std::vector<std::string> misses;
        for (const Json& c : cases["cases"]) {
            total++;
            const uint32_t got = Continuum::fnv1a32(c["input"].get<std::string>());
            if (got == c["expect"].get<uint32_t>()) passed++;
            else misses.push_back(c["name"].get<std::string>() + ": got " + std::to_string(got));
        }
        section("hash", passed, total, misses);
    }

    void runRoll(const std::string& kit) {
        Json cases;
        if (!readJson(kit + "/cases/roll.json", cases)) return section("roll", 0, 1, {"cannot read cases/roll.json"});
        std::map<std::string, std::shared_ptr<const Continuum::Record>> worlds;
        int passed = 0, total = 0;
        std::vector<std::string> misses;
        for (const Json& c : cases["cases"]) {
            total++;
            const std::string name = c["name"].get<std::string>();
            const std::string file = c["input"]["world"].get<std::string>();
            if (worlds.count(file) == 0) {
                std::string text;
                std::shared_ptr<const Continuum::Record> record;
                if (readFile(kit + "/" + file, text)) Continuum::validate(text, &record);
                worlds[file] = record;
            }
            if (!worlds[file]) {
                misses.push_back(name + ": world does not load");
                continue;
            }
            Continuum::Outcome o;
            std::string error;
            if (!Continuum::roll(*worlds[file], c["input"]["table"].get<std::string>(), c["input"]["seed"].get<std::string>(), o, error)) {
                misses.push_back(name + ": " + error);
                continue;
            }
            const Json& e = c["expect"];
            const bool sizeOk = e["size"].is_null() ? !o.hasSize : (o.hasSize && o.size == e["size"].get<int64_t>());
            const bool variantOk = e["variant"].is_null() ? o.variant.empty() : o.variant == e["variant"].get<std::string>();
            if (o.entry == e["entry"].get<int>() && o.nothing == e["nothing"].get<bool>() && sizeOk && variantOk) {
                passed++;
            } else {
                misses.push_back(name + ": got entry " + std::to_string(o.entry) + " \"" + o.says + "\"");
            }
        }
        section("roll", passed, total, misses);
    }

    // A validation section: each case's input files read and checked; ok matched, the first error's path told.
    using Check = std::function<bool(const std::string& kit, const Json& input, Continuum::Validation& v)>;
    void runChecks(const std::string& kit, const char* sectionName, const Check& check) {
        Json cases;
        const std::string file = std::string("cases/") + sectionName + ".json";
        if (!readJson(kit + "/" + file, cases)) return section(sectionName, 0, 1, {"cannot read " + file});
        int passed = 0, total = 0, samePath = 0;
        std::vector<std::string> misses, otherPaths;
        for (const Json& c : cases["cases"]) {
            total++;
            const std::string name = c["name"].get<std::string>();
            Continuum::Validation v;
            if (!check(kit, c["input"], v)) {
                misses.push_back(name + ": cannot read");
                continue;
            }
            const bool want = c["expect"]["ok"].get<bool>();
            if (v.ok == want) passed++;
            else misses.push_back(name + ": got " + (v.ok ? "valid" : "invalid: " + v.errors.front().path + " " + v.errors.front().message));
            // (The first error's path is optional to match; told, not counted.)
            const std::string path = v.errors.empty() ? std::string() : v.errors.front().path;
            const std::string wantPath = c["expect"]["first_error_path"].is_null() ? std::string() : c["expect"]["first_error_path"].get<std::string>();
            if (path == wantPath) samePath++;
            else otherPaths.push_back(name + ": first error at " + path + ", reference " + wantPath);
        }
        section(sectionName, passed, total, misses);
        std::printf("        (first error's path as the reference's: %d/%d)\n", samePath, total);
        for (const std::string& o : otherPaths) std::printf("        %s\n", o.c_str());
    }

    void runValidate(const std::string& kit) {
        runChecks(kit, "world-validate", [](const std::string& k, const Json& in, Continuum::Validation& v) {
            std::string text;
            if (!readFile(k + "/" + in["world"].get<std::string>(), text)) return false;
            v = Continuum::validate(text);
            return true;
        });
        runChecks(kit, "chunk-validate", [](const std::string& k, const Json& in, Continuum::Validation& v) {
            std::string text, main;
            if (!readFile(k + "/" + in["record"].get<std::string>(), text) || !readFile(k + "/" + in["world"].get<std::string>(), main)) return false;
            std::shared_ptr<const Continuum::Record> world;
            if (!Continuum::validate(main, &world).ok) return false;
            v = Continuum::validateChunk(text, *world);
            return true;
        });
        runChecks(kit, "thing-validate", [](const std::string& k, const Json& in, Continuum::Validation& v) {
            std::string text;
            if (!readFile(k + "/" + in["record"].get<std::string>(), text)) return false;
            v = Continuum::validateThingRecord(text);
            return true;
        });
        runChecks(kit, "envelope", [](const std::string& k, const Json& in, Continuum::Validation& v) {
            std::string text;
            if (!readFile(k + "/" + in["record"].get<std::string>(), text)) return false;
            v = Continuum::validateEnvelope(text);
            return true;
        });
        // The limits table: each cap the same number as Hiili's.
        Json cases;
        if (!readJson(kit + "/cases/caps.json", cases)) return section("caps", 0, 1, {"cannot read cases/caps.json"});
        int passed = 0, total = 0;
        std::vector<std::string> misses;
        for (const Json& c : cases["cases"]) {
            total++;
            const std::string name = c["input"].get<std::string>();
            const size_t mine = Continuum::limit(name);
            if (mine == c["expect"].get<size_t>()) passed++;
            else misses.push_back(name + ": Hiili's is " + std::to_string(mine) + ", the table's " + c["expect"].dump());
        }
        section("caps", passed, total, misses);
    }

    // The pond, built: every piece is a Hiili asset and goes down on flat ground without cutting into another.
    // The plan for a look from above (render it with any script): its plots, earthworks and pieces, a statue with the
    // colour of its most cells.
    void writePlan(const std::string& path, const Continuum::Plan& plan) {
        Json out;
        for (const Continuum::Plan::Plot& p : plan.plots) out["plots"].push_back({{"id", p.id}, {"x", p.x}, {"z", p.z}, {"side", p.side}});
        for (const Continuum::Earthwork& e : plan.earth) out["earth"].push_back({{"kind", e.kind == Continuum::Earthwork::Kind::Pond ? "pond" : "boulder"}, {"x", e.x}, {"z", e.z}, {"r", e.radius}});
        for (const Continuum::Piece& p : plan.pieces) {
            Json piece = {{"asset", p.asset}, {"x", p.x}, {"z", p.z}, {"what", p.what}};
            if (p.sculpture != nullptr) {
                const std::vector<Continuum::SculptureMaterial> m = Continuum::sculptureMaterials(p.sculpture->block);
                if (!m.empty()) piece["color"] = Continuum::cellHex(m.front().cell);
            }
            out["pieces"].push_back(piece);
        }
        std::ofstream(path) << out.dump(1);
    }

    void runPond(const std::string& kit, const std::string& outDir) {
        std::printf("\nThe pond in Hiili\n");
        std::string text;
        std::shared_ptr<const Continuum::Record> record;
        check(readFile(kit + "/worlds/pond.world.json", text), "the pond's record is there");
        std::string kitCopy = text;
        kitCopy.erase(std::remove(kitCopy.begin(), kitCopy.end(), '\r'), kitCopy.end());
        check(kitCopy == Continuum::pondRecord(), "the pond built into the program is the kit's (src/Game/continuumpond.inc)");
        const Continuum::Validation v = Continuum::validate(text, &record);
        check(v.ok && record != nullptr, "it is a valid world (" + std::to_string(v.warnings.size()) + " warnings)");
        if (!record) return;
        Continuum::Plan plan = Continuum::plan(*record);
        const Continuum::Plan whole = plan;
        Continuum::tileModels(plan);
        std::printf("  %zu pieces over %zu places (%d 3D objects), %zu earthworks, %d things nobody could name\n", plan.pieces.size(), plan.plots.size(), plan.statues,
                    plan.earth.size(), plan.markers);
        for (const std::string& note : plan.notes) std::printf("  note: %s\n", note.c_str());
        check(plan.plots.size() == 3, "all three places of the main record have a plot");

        Scene scene;
        Building::PlacedObjects world;
        std::map<std::string, int> refused;
        std::set<std::string> unknown;
        int down = 0;
        for (const Continuum::Piece& piece : plan.pieces) {
            if (Building::findAsset(piece.asset) == nullptr) unknown.insert(piece.asset);
            Building::PlacedObject added;
            // 100 m out, so nothing is near the world's middle; flat ground at GroundHeight.
            const Building::Result r = Continuum::put(world, scene, piece, 100.0 + piece.x, Building::GroundHeight + piece.lift, 100.0 + piece.z, "continuum", added);
            if (r == Building::Result::Ok) {
                down++;
                if (!piece.text.empty()) world.setSignText(added.id, Building::cleanSignText(piece.text));
            } else {
                refused[std::string(Building::resultText(r)) + ": " + piece.what]++;
            }
        }
        check(unknown.empty(), "every piece is a Hiili asset" + (unknown.empty() ? std::string() : " (not: " + *unknown.begin() + ")"));
        check(refused.empty(), "every piece goes down (" + std::to_string(down) + "/" + std::to_string(plan.pieces.size()) + ")");
        for (const auto& r : refused) std::printf("      refused x%d  %s\n", r.second, r.first.c_str());

        // Each thing, exit and door of the record is there as something.
        auto has = [&](const std::string& prefix) {
            for (const Continuum::Piece& p : plan.pieces) {
                if (p.what.compare(0, prefix.size(), prefix) == 0) return true;
            }
            for (const Continuum::Earthwork& e : plan.earth) {
                if (e.what.compare(0, prefix.size(), prefix) == 0) return true;
            }
            return false;
        };
        auto statuesOf = [&](const std::string& prefix) {
            std::vector<const Continuum::Piece*> found;
            for (const Continuum::Piece& p : plan.pieces) {
                if (p.what.compare(0, prefix.size(), prefix) == 0 && p.sculpture != nullptr) found.push_back(&p);
            }
            return found;
        };
        Json pond = Json::parse(text);
        for (const Json& place : pond["body"]["places"]) {
            for (const Json& t : place["things"]) {
                const std::string id = t["id"].get<std::string>();
                bool swims = false;
                for (const Continuum::Plan::Swimmer& k : plan.swimmers) swims = swims || k.what.compare(0, id.size() + 2, id + " (") == 0;
                check(has(id + " (") || swims, "thing " + id + " (" + t["is"].get<std::string>() + ") is drawn");
            }
        }
        // What each is in Hiili: the water ponds dug and filled, the pond's and the dock's joined into one water; the koi fish
        // swimming in its deep middle (white with red patches, and the next black and orange); the keeper a person as tall as
        // one, the reeds clumps along the bank, the lilies on the shelf with their pads at the water's top, the maples trees
        // taller than a man; the dock's planks out over the water and the floating lanterns on it; the rock a boulder.
        const Continuum::Earthwork* pondWork = nullptr;
        int ponds = 0, boulders = 0, channels = 0;
        for (const Continuum::Earthwork& e : plan.earth) {
            if (e.kind == Continuum::Earthwork::Kind::Pond) {
                ponds++;
                if (e.what.compare(0, 10, "pond-water") == 0) pondWork = &e;
            } else if (e.kind == Continuum::Earthwork::Kind::Channel) {
                channels++;
            } else {
                boulders++;
            }
        }
        const std::vector<std::vector<size_t>> waters = Continuum::waters(plan);
        check(ponds == 2 && pondWork != nullptr && pondWork->radius >= 4.0, "the water (the pond's and the dock's) is ponds dug and filled (" + std::to_string(ponds) + ")");
        check(channels == 1 && waters.size() == 1 && waters.front().size() == 3, "and they are one water, joined by a channel");
        check(boulders == 1, "the mossy rock is a boulder of stone");
        const std::vector<size_t> water = waters.empty() ? std::vector<size_t>() : waters.front();
        auto depthAt = [&](double x, double z) { return water.empty() ? std::nan("") : Continuum::waterDepthAt(plan, water, x, z); };
        check(std::fabs(depthAt(pondWork->x, pondWork->z) - Continuum::PondDepth) < 1e-9 && Continuum::PondDepth >= 1.5, "the pond is " + std::to_string(Continuum::PondDepth) + " m deep in its middle");
        // The koi: Hiili's own, let go in the pond's deep water, where they swim (no statues), each of the kind its colours
        // name.
        bool deepWater = plan.swimmers.size() == 5;
        std::vector<int> kinds;
        for (const Continuum::Plan::Swimmer& k : plan.swimmers) {
            deepWater = deepWater && Continuum::pondFloorAt(pondWork->radius, std::hypot(k.x - pondWork->x, k.z - pondWork->z)) > 1.0;
            kinds.push_back(k.kind);
        }
        check(plan.swimmers.size() == 5 && statuesOf("pond-koi ").empty(), "the school of five koi are five of Hiili's swimming koi, no statues (" + std::to_string(plan.swimmers.size()) + ")");
        check(deepWater, "let go in the pond's deep water");
        check(kinds.size() == 5 && kinds[0] == 0 && kinds[1] == 2 && kinds[2] == 3,
              "white with red patches a kohaku, black and orange a showa, gold an ogon (" + std::string(kinds.empty() ? "" : Tomulo::Chickens::koiKindName(kinds[0])) + ", "
                  + (kinds.size() > 1 ? Tomulo::Chickens::koiKindName(kinds[1]) : "") + ", " + (kinds.size() > 2 ? Tomulo::Chickens::koiKindName(kinds[2]) : "") + ")");
        auto groupsOf = [&](const std::vector<const Continuum::Piece*>& pieces) {
            std::set<int> groups;
            for (const Continuum::Piece* p : pieces) groups.insert(p->group);
            return groups.size();
        };
        auto tallest = [&](const std::vector<const Continuum::Piece*>& pieces) {
            double top = 0.0;
            for (const Continuum::Piece* p : pieces) {
                int lo[3], hi[3];
                if (Continuum::sculptureBox(p->sculpture->block, lo, hi)) top = std::max(top, p->lift + (hi[1] + 1) / 32.0);
            }
            return top;
        };
        const std::vector<const Continuum::Piece*> keeper = statuesOf("path-keeper ");
        check(groupsOf(keeper) == 1 && keeper.front()->what.find("person") != std::string::npos && has("path-keeper (npc) name"), "the pond keeper is a person, with a sign of his name");
        check(tallest(keeper) > 1.6 && tallest(keeper) < 2.0, "as tall as a man (" + std::to_string(tallest(keeper)).substr(0, 4) + " m: " + std::to_string(keeper.size()) + " statues, one on another)");
        const std::vector<const Continuum::Piece*> reeds = statuesOf("pond-reeds ");
        bool onBank = !reeds.empty();
        for (const Continuum::Piece* r : reeds) {
            const double d = std::hypot(r->x - pondWork->x, r->z - pondWork->z);
            const double rim = Continuum::rimAt(*pondWork, r->x, r->z);
            onBank = onBank && d > rim && d < rim + 1.5;
        }
        check(reeds.size() >= 5 && reeds.front()->what.find("reeds") != std::string::npos && onBank, "the reeds are clumps of reeds along the bank (" + std::to_string(reeds.size()) + ")");
        const std::vector<const Continuum::Piece*> lilies = statuesOf("pond-lilies ");
        bool onShelf = lilies.size() == 7;
        for (const Continuum::Piece* l : lilies) {
            const double depth = depthAt(l->x, l->z);
            const double pad = tallest({l});
            onShelf = onShelf && std::fabs(depth - Continuum::PondShelf) < 0.01 && pad > depth - 0.02 && pad < depth + 0.12;
            if (!(std::fabs(depth - Continuum::PondShelf) < 0.01 && pad > depth - 0.02 && pad < depth + 0.12)) std::printf("      lily at %.2f %.2f: water %.2f deep, pad at %.2f\n", l->x, l->z, depth, pad);
        }
        if (lilies.size() != 7) std::printf("      %zu lilies\n", lilies.size());
        check(onShelf, "the seven lilies stand on the shelf, their pads at the water's top");
        const std::vector<const Continuum::Piece*> maples = statuesOf("path-maples ");
        check(groupsOf(maples) == 4 && maples.front()->what.find("tree") != std::string::npos && tallest(maples) > 2.5,
              "the four maples are trees, " + std::to_string(tallest(maples)).substr(0, 4) + " m tall (" + std::to_string(maples.size()) + " statues)");
        int planksOverWater = 0, planksOnBank = 0, lanternsOnWater = 0;
        bool lit = true;
        for (const Continuum::Piece& p : plan.pieces) {
            if (p.what.compare(0, 12, "dock-planks ") == 0) {
                // (Over any pond: the dock's own is the dock place's.)
                bool over = false, bank = false;
                for (const Continuum::Earthwork& e : plan.earth) {
                    if (e.kind != Continuum::Earthwork::Kind::Pond) continue;
                    const double d = std::hypot(p.x - e.x, p.z - e.z), depth = Continuum::pondFloorAt(e.radius, d);
                    over = over || (!std::isnan(depth) && depth > 0.3);
                    bank = bank || (d > e.radius && d < e.radius + 1.2);
                }
                planksOverWater += over ? 1 : 0;
                planksOnBank += bank ? 1 : 0;
            }
            if (p.what.compare(0, 13, "pond-lantern ") == 0 && p.sculpture != nullptr && depthAt(p.x, p.z) > 0.3) {
                lanternsOnWater++;
                int lo[3], hi[3];
                lit = lit && p.sculpture->state.behaviors[0] == Sculpt::AlwaysLit && p.sculpture->state.behaviors[1] == Sculpt::AlwaysBob && Continuum::sculptureBox(p.sculpture->block, lo, hi)
                      && std::fabs(p.lift + lo[1] / 32.0 - depthAt(p.x, p.z)) < 0.12;
            }
        }
        check(planksOverWater >= 3 && planksOnBank >= 1, "the dock runs from the bank out over the water (" + std::to_string(planksOverWater) + " planks over it)");
        check(lanternsOnWater == 3 && lit, "the three floating lanterns are paper lanterns on the water, lit and bobbing");
        bool benchOnDock = false;
        for (const Continuum::Piece& p : plan.pieces) benchOnDock = benchOnDock || (p.what.compare(0, 11, "dock-bench ") == 0 && p.onDeck);
        check(benchOnDock, "the bench at the end of the dock is on the dock's platform, not in the water");
        // A door is an archway: posts at its sides, nothing in its middle to a man's height (you walk through it).
        bool archway = true;
        int doorParts = 0;
        for (const Continuum::Piece& p : plan.pieces) {
            if (p.what.compare(0, 14, "door dock-door") != 0) continue;
            doorParts++;
            for (const Continuum::Piece& q : whole.pieces) {
                if (q.what == p.what && p.lift < 1.5 && std::hypot(p.x - q.x, p.z - q.z) < 0.9) archway = false;
            }
        }
        check(doorParts >= 3 && archway, "the doors are archways to walk through (" + std::to_string(doorParts) + " statues)");
        bool fenced = false;
        for (const Continuum::Piece& p : plan.pieces) fenced = fenced || p.asset.compare(0, 5, "fence") == 0;
        check(!fenced, "no fences: the places are open, joined by paths");
        check(has("path dock - pond") || has("path pond - dock"), "the dock and the pond are joined by a path");
        check(has("path dock - path") || has("path path - dock"), "the dock and the path are joined by a path");
        check(has("exit path -> forest:clearing"), "the exit into the forest (a chunk) has a sign");
        check(has("door dock-door") && has("door savanna-gate"), "both doors are there");
        check(has("link of door savanna-gate"), "the door to the savanna says where it goes");
        check(has("world suikoi/world:the-pond"), "the world's name is on a sign");
        // Each sign faces the middle of its place (its text is on its front, local +z turned by its yaw).
        bool facing = true;
        int signsSeen = 0;
        for (const Continuum::Piece& p : plan.pieces) {
            if (p.asset != "sign_oak") continue;
            signsSeen++;
            const Continuum::Plan::Plot* home = &plan.plots.front();
            for (const Continuum::Plan::Plot& plot : plan.plots) {
                if (std::hypot(plot.x - p.x, plot.z - p.z) < std::hypot(home->x - p.x, home->z - p.z)) home = &plot;
            }
            const double fx = std::sin(p.yaw * 3.14159265 / 180.0), fz = std::cos(p.yaw * 3.14159265 / 180.0);
            if (std::hypot(home->x - p.x, home->z - p.z) > 0.5 && fx * (home->x - p.x) + fz * (home->z - p.z) <= 0.0) facing = false;
        }
        check(signsSeen >= 8 && facing, "every sign faces the middle of its place, to be read from there (" + std::to_string(signsSeen) + " signs)");
        // Signs say what the record says, cut to a sign's 4 lines of 15.
        for (const Continuum::Piece& p : plan.pieces) {
            if (p.what == "dock-sign (sign)") {
                std::string shown = p.text;
                for (char& ch : shown) if (ch == '\n') ch = '|';
                check(Building::cleanSignText(p.text) == p.text, "the notice fits a sign as it is: \"" + shown + "\"");
            }
        }
        // A roll as the world's owner decides it (seed-1 is a 22 cm Showa in the kit).
        Continuum::Outcome o;
        std::string error;
        const bool rolled = Continuum::roll(*record, "pond-catch", "seed-1", o, error);
        check(rolled && o.says == "Showa, 22 cm", "fishing the pond with seed-1: " + (rolled ? o.says : error));
        // A word Hiili has no piece for and no "like" it knows falls back to a sign with its name.
        check(Continuum::wrapSign("A very long name that does not fit on one line of a sign at all") ==
                  "A very long\nname that does\nnot fit on one\nline of a sign",
              "a long name wraps onto four lines of a sign");
        if (!outDir.empty()) {
            writePlan(outDir + "/pond-plan.json", plan);
            for (const char* who : {"pond-lantern", "path-keeper", "pond-reeds", "path-maples", "pond-lilies", "door"}) {
                for (const Continuum::Piece& p : whole.pieces) {
                    if (p.what.compare(0, std::strlen(who) + 1, std::string(who) + " ") != 0 || p.model == nullptr) continue;
                    writeFile(outDir + "/" + who + ".glb", Continuum::modelGlb(Continuum::turned(*p.model, p.quarterTurns), who));
                    break;
                }
            }
        }
    }

    // ---- 3D objects for what Hiili has no piece for ----
    Sculpt::Carried sampleSculpture();
    void runObjects(const std::string& kit, const std::string& outDir) {
        std::printf("\n3D objects for things Hiili has no piece for\n");
        // Another game's world: the savanna. Its acacias, grass and a giant stone tortoise "as big as a house".
        std::string text;
        std::shared_ptr<const Continuum::Record> record;
        check(readFile(kit + "/worlds/savanna.world.json", text) && Continuum::validate(text, &record).ok && record != nullptr, "the savanna is a valid world");
        if (record) {
            Continuum::Plan plan = Continuum::plan(*record);
            const Continuum::Plan whole = plan;
            Continuum::tileModels(plan);
            std::map<std::string, std::set<int>> groups;
            std::map<std::string, double> top;
            std::map<std::string, double> wide;
            for (const Continuum::Piece& p : plan.pieces) {
                if (p.sculpture == nullptr) continue;
                const std::string id = p.what.substr(0, p.what.find(' '));
                groups[id].insert(p.group);
                int lo[3], hi[3];
                if (Continuum::sculptureBox(p.sculpture->block, lo, hi)) top[id] = std::max(top[id], p.lift + (hi[1] + 1) / 32.0);
            }
            for (const Continuum::Piece& p : whole.pieces) {
                if (p.model != nullptr) wide[p.what.substr(0, p.what.find(' '))] = std::max(p.model->w, p.model->d) / 32.0;
            }
            std::printf("  %zu pieces, %d 3D objects, %d nobody could name\n", plan.pieces.size(), plan.statues, plan.markers);
            const bool tortoise = !groups["stone-tortoise"].empty();
            std::string tortoiseWhat;
            for (const Continuum::Piece& p : plan.pieces) {
                if (p.what.compare(0, 15, "stone-tortoise ") == 0) tortoiseWhat = p.what;
            }
            check(tortoise && tortoiseWhat.size() > 9 && tortoiseWhat.compare(tortoiseWhat.size() - 9, 9, " tortoise") == 0, "the stone tortoise (an npc of the savanna's own kind) is a tortoise");
            check(wide["stone-tortoise"] >= 3.9, "as big as a house: " + std::to_string(wide["stone-tortoise"]).substr(0, 4) + " m long, " + std::to_string(top["stone-tortoise"]).substr(0, 4) + " m high");
            check(plan.markers == 0, "everything of it is a piece or a 3D object (nothing left as a sign)");
            if (!outDir.empty()) {
                for (const Continuum::Piece& p : whole.pieces) {
                    if (p.model != nullptr && p.what.compare(0, 15, "stone-tortoise ") == 0) writeFile(outDir + "/savanna-tortoise.glb", Continuum::modelGlb(*p.model, "tortoise"));
                    if (p.model != nullptr && p.what.compare(0, 8, "acacias ") == 0) writeFile(outDir + "/savanna-acacia.glb", Continuum::modelGlb(*p.model, "acacia"));
                }
            }
        }
        // Words nobody has a piece for: carved as what they name, else a curio on a plinth with a sign of its name.
        struct Case {
            const char* words;
            Continuum::Form form;
        };
        const Case cases[] = {{"An old stone well with a little red roof", Continuum::Form::Well},
                              {"A tall white lighthouse with red stripes", Continuum::Form::Tower},
                              {"A rowboat pulled up on the sand", Continuum::Form::Boat},
                              {"A statue of a knight", Continuum::Form::Person},
                              {"A crackling campfire", Continuum::Form::Campfire},
                              {"A barrel of apples", Continuum::Form::Barrel},
                              {"A cosy cottage", Continuum::Form::House},
                              {"A treasure chest full of gold coins", Continuum::Form::Treasure},
                              {"A glowing purple crystal", Continuum::Form::Crystal},
                              {"A golden key", Continuum::Form::Key}};
        int named = 0;
        std::string misses;
        for (const Case& c : cases) {
            Continuum::Form form = Continuum::Form::Curio;
            if (Continuum::objectOf(c.words, form) && form == c.form) named++;
            else misses += std::string(misses.empty() ? "" : ", ") + c.words + " -> " + Continuum::formName(form);
        }
        check(named == static_cast<int>(sizeof(cases) / sizeof(cases[0])), "made things are what their words name (" + std::to_string(named) + "/" + std::to_string(sizeof(cases) / sizeof(cases[0])) + ")" + (misses.empty() ? "" : ": " + misses));
        bool everyForm = true;
        std::string empty;
        for (int f = 0; f <= static_cast<int>(Continuum::Form::Curio); f++) {
            const Continuum::Form form = static_cast<Continuum::Form>(f);
            for (uint32_t seed : {1u, 2u, 3u, 4u, 5u}) {
                const Continuum::Model m = Continuum::carveModel(form, {}, Continuum::defaultSize(form), seed * 977u, "a thing");
                if (m.empty() || m.w > Continuum::MaxModelCells || m.h > Continuum::MaxModelCells || m.d > Continuum::MaxModelCells || m.w % 32 || m.h % 32 || m.d % 32) {
                    everyForm = false;
                    empty = Continuum::formName(form);
                }
            }
        }
        check(everyForm, "every form carves into whole statues, none empty, none over 4 m" + (empty.empty() ? std::string() : " (not: " + empty + ")"));

        // A thing's own model file, read back as cells: a GLB (Hiili's own sculpture's, a model any engine draws) comes back
        // as the cells it was made of; a .vox as itself, at twice its size when asked, and a big one scaled down.
        const Sculpt::Carried sample = sampleSculpture();
        Continuum::Model fromGlb;
        std::string error;
        const bool glbRead = Continuum::modelFromFile(Continuum::sculptureGlb(sample.block, "sample"), {}, 0, fromGlb, error);
        int same = 0, filled = 0;
        if (glbRead) {
            const Continuum::Model want = Continuum::compact(Continuum::modelOf(sample.block));
            for (size_t i = 0; i < want.cells.size() && i < fromGlb.cells.size(); i++) {
                if (want.cells[i] != 0) filled++, same += fromGlb.cells[i] == want.cells[i] ? 1 : 0;
            }
            check(fromGlb.w == want.w && fromGlb.h == want.h && fromGlb.d == want.d, "a GLB is read back at its size (" + std::to_string(fromGlb.w) + "x" + std::to_string(fromGlb.h) + "x" + std::to_string(fromGlb.d) + ")");
        }
        check(glbRead && filled > 0 && same * 100 >= filled * 97, "a sculpture's GLB is voxelized back into its own cells (" + std::to_string(same) + "/" + std::to_string(filled) + ")" + (glbRead ? "" : ": " + error));
        Continuum::Model fromVox, bigger;
        const std::string vox = Continuum::sculptureVox(sample.block);
        const bool voxRead = Continuum::modelFromFile(vox, {}, 0, fromVox, error) && Continuum::modelFromFile(vox, {}, 64, bigger, error);
        check(voxRead && fromVox.cells == Continuum::compact(Continuum::modelOf(sample.block)).cells, "a .vox reads back as itself");
        check(voxRead && bigger.h == 64 && bigger.at(bigger.w / 2, 1, bigger.d / 2) == Terrain::Rock, "and twice as big when its thing is twice as big (" + std::to_string(bigger.w) + "x" + std::to_string(bigger.h) + "x" + std::to_string(bigger.d) + ")");
        Continuum::Model garbage;
        check(!Continuum::modelFromFile("not a model at all", {}, 0, garbage, error) && !Continuum::modelFromFile(std::string("glTF\x02\0\0\0\xff\xff\xff\xff", 12), {}, 0, garbage, error),
              "what isn't a model is refused (" + error + ")");
        if (!outDir.empty() && glbRead) writeFile(outDir + "/sample-from-glb.glb", Continuum::modelGlb(fromGlb, "sample"));
    }

    // ---- A sculpture shared with other games ----
    // The sample: a little lighthouse of stone, clay with red wool bands, a gold lamp and a coal roof, which lights up when
    // used (by anyone).
    Sculpt::Carried sampleSculpture() {
        Sculpt::Carried s;
        s.name = "Little lighthouse";
        s.state.behaviors[0] = Sculpt::LightOnE;
        s.state.behaviors[1] = Sculpt::PublicE;
        for (int y = 0; y < Sculpt::Side; y++) {
            for (int z = 0; z < Sculpt::Side; z++) {
                for (int x = 0; x < Sculpt::Side; x++) {
                    const double r = std::hypot(x - 15.5, z - 15.5);
                    uint8_t m = 0;
                    if (y < 3) m = r <= 11.0 ? Terrain::Rock : 0;
                    else if (y < 22) m = r <= 7.0 - (y - 3) * 2.0 / 19.0 ? ((y / 3) % 2 == 0 ? Terrain::Clay : Sculpt::woolCell(Dyeing::Red)) : 0;
                    else if (y < 26) m = r <= 4.5 ? Terrain::GoldOre : 0;
                    else if (y < 31) m = r <= 5.5 - (y - 26) ? Terrain::Coal : 0;
                    s.block.cells[static_cast<size_t>(Sculpt::index(x, y, z))] = m;
                }
            }
        }
        return s;
    }

    // Encounters (/continuum run): a run of Every One Counts' own shape and one of the shared kind read the same way, each
    // creature the Hiili animal nearest its words, the boss last, a big wave scaled down.
    void runEncounter() {
        int passed = 0, total = 0;
        std::vector<std::string> misses;
        auto expect = [&](bool ok, const std::string& what) {
            total++;
            if (ok) passed++;
            else misses.push_back(what);
        };
        const std::string run = R"({"schema":"continuum.content/0","game":"probe-game","kind":"run","id":"probe-party","name":"Probe Party",
            "body":{"blurb":"Geese, then the duck.","file":{"v":1,"boss":{"id":"duck","name":"a horse-sized duck"},"waves":[
              {"id":"a","name":"20 geese and 6 raccoons","tip":"Finish them fast.","foes":[{"foe":"goose","count":20},{"foe":"raccoon","count":6}]},
              {"id":"b","name":"80 toddlers and 2 piñatas","foes":[{"foe":"toddler","count":80},{"foe":"pinata","count":2,"lane":"r"}]},
              {"id":"c","name":"billy goats","foes":[{"foe":"goat","count":2,"lane":"r"},{"foe":"firework","count":10,"hp":28,"atk":4.2},{"foe":"mothergoose","count":1,"boss":true}]}]}}})";
        Continuum::Encounter e;
        std::string error;
        const bool read = Continuum::readEncounter(run, e, error);
        expect(read, "a run reads (" + error + ")");
        auto foe = [&](size_t wave, size_t k) -> const Continuum::Foe* { return wave < e.waves.size() && k < e.waves[wave].foes.size() ? &e.waves[wave].foes[k] : nullptr; };
        auto is = [&](size_t wave, size_t k, const char* as, bool matched) {
            const Continuum::Foe* f = foe(wave, k);
            return f != nullptr && f->as == as && f->matched == matched;
        };
        expect(e.name == "Probe Party" && e.bossName == "a horse-sized duck" && e.blurb == "Geese, then the duck.", "its name, boss and blurb");
        expect(e.waves.size() == 4, "its three waves, then the boss's own (" + std::to_string(e.waves.size()) + ")");
        expect(is(0, 0, "duck", true) && foe(0, 0)->count == 20 && is(0, 1, "raccoon", true), "geese are ducks, raccoons raccoons");
        expect(is(1, 0, "meerkat", true) && is(1, 1, "alpaca", true) && e.waves[1].name == "80 toddlers and 2 pinatas", "toddlers are meerkats, pinatas alpacas (its name in ASCII)");
        expect(is(2, 0, "mountain goat", true) && foe(2, 0)->lane == "r", "billy goats are mountain goats, from their lane");
        expect(is(2, 1, "dire wolf", false), "a firework is like nothing here: a stand-in");
        expect(foe(2, 2) != nullptr && foe(2, 2)->boss && foe(2, 2)->as == "duck", "mother goose is a duck, a boss");
        expect(e.waves.size() == 4 && e.waves[3].foes.size() == 1 && e.waves[3].foes[0].boss && e.waves[3].foes[0].as == "duck", "the duck, in no wave, comes last, alone");
        bool numbers = false;
        for (const std::string& n : e.notes) numbers = numbers || n.find("hp") != std::string::npos;
        expect(numbers, "its own numbers (hp, atk) are told as left out");
        if (e.waves.size() > 1) {
            const int toddlers = Continuum::scaledCount(e.waves[1], e.waves[1].foes[0], 40), pinatas = Continuum::scaledCount(e.waves[1], e.waves[1].foes[1], 40);
            expect(toddlers + pinatas <= 41 && toddlers >= 35 && pinatas == 1, "a wave of 82 comes as at most 40 (" + std::to_string(toddlers) + " + " + std::to_string(pinatas) + ")");
        }
        const std::string shared = R"({"schema":"continuum.content/0","game":"probe-game","kind":"encounter","id":"probe-encounter","name":"Probe Encounter",
            "body":{"vocab":"continuum.vocab/0","waves":[{"name":"geese","creatures":[{"is":"eoc/goose","like":"goose","count":3},{"is":"eoc/raccoon","like":"raccoon","count":1,"traits":["enrages"]}]},
              {"name":"a horse-sized duck","creatures":[{"is":"eoc/duck","like":"duck","count":1,"boss":true,"size":"huge"},{"is":"eoc/goose","like":"goose","count":24}]}],
              "boss":{"is":"eoc/duck","like":"duck","name":"a horse-sized duck"}}})";
        Continuum::Encounter f;
        expect(Continuum::readEncounter(shared, f, error), "an encounter (proposal 0007) reads (" + error + ")");
        expect(f.waves.size() == 2 && f.waves[0].foes.size() == 2 && f.waves[0].foes[0].as == "duck" && f.waves[0].foes[0].word == "eoc/goose"
                   && f.waves[1].foes[0].boss && f.waves[1].foes[0].as == "duck",
               "its creatures by their like, the boss in its own wave (no wave added)");
        Continuum::Encounter g;
        expect(!Continuum::readEncounter(Continuum::pondRecord(), g, error) && error.find("/continuum load") != std::string::npos, "a world is no encounter: told to load it");
        expect(!Continuum::readEncounter("{\"schema\":\"continuum.content/0\",\"kind\":\"run\",\"body\":{}}", g, error), "a run with no waves is refused");
        section("encounter", passed, total, misses);
    }

    void runLicense(const std::string& kit) {
        Json cases;
        int passed = 0, total = 0;
        std::vector<std::string> misses;
        if (readJson(kit + "/cases/license.json", cases)) {
            for (const Json& c : cases["cases"]) {
                total++;
                const bool isText = c["input"].is_string();
                const std::string text = isText ? c["input"].get<std::string>() : std::string();
                const bool valid = isText && Continuum::isLicense(text);
                const std::string reuse = Continuum::reuseOf(isText ? &text : nullptr);
                if (valid == c["expect"]["valid"].get<bool>() && reuse == c["expect"]["reuse"].get<std::string>()) passed++;
                else misses.push_back(c["name"].get<std::string>() + ": " + (valid ? "valid " : "invalid ") + reuse);
            }
        }
        section("license", passed, total == 0 ? 1 : total, misses);
    }

    // The faces of filled cells open to air (or the block's edge): what a sculpture's model must cover, no more, no less.
    int openFaces(const Sculpt::Block& block) {
        int faces = 0;
        for (int i = 0; i < Sculpt::Cells; i++) {
            if (block.cells[static_cast<size_t>(i)] == 0) continue;
            int x, y, z;
            Sculpt::coords(i, x, y, z);
            const int n[6][3] = {{x + 1, y, z}, {x - 1, y, z}, {x, y + 1, z}, {x, y - 1, z}, {x, y, z + 1}, {x, y, z - 1}};
            for (const auto& c : n) {
                faces += !Sculpt::inside(c[0], c[1], c[2]) || block.cells[static_cast<size_t>(Sculpt::index(c[0], c[1], c[2]))] == 0 ? 1 : 0;
            }
        }
        return faces;
    }
    uint32_t u32(const std::string& b, size_t at) {
        uint32_t v = 0;
        for (int i = 0; i < 4; i++) v |= static_cast<uint32_t>(static_cast<unsigned char>(b[at + static_cast<size_t>(i)])) << (8 * i);
        return v;
    }
    // A GLB as a reader takes it: the header, the JSON, and every primitive's triangles. Area: the triangles' area in cells
    // (a cell's face is 1), facingOut: every triangle's winding agrees with its normal.
    bool readGlb(const std::string& glb, Json& gltf, double& area, bool& facingOut, bool& inBlock, std::string& why) {
        area = 0.0;
        facingOut = true;
        inBlock = true;
        if (glb.size() < 28 || u32(glb, 0) != 0x46546C67u || u32(glb, 4) != 2 || u32(glb, 8) != glb.size()) { why = "header"; return false; }
        const uint32_t jsonLength = u32(glb, 12);
        if (u32(glb, 16) != 0x4E4F534Au || 20 + jsonLength + 8 > glb.size()) { why = "JSON chunk"; return false; }
        gltf = Json::parse(glb.substr(20, jsonLength), nullptr, false);
        const size_t binAt = 20 + jsonLength + 8;
        if (gltf.is_discarded() || u32(glb, 20 + jsonLength + 4) != 0x004E4942u || binAt + u32(glb, 20 + jsonLength) > glb.size()) { why = "BIN chunk"; return false; }
        const std::string bin = glb.substr(binAt, u32(glb, 20 + jsonLength));
        if (gltf["buffers"][0]["byteLength"].get<size_t>() != bin.size()) { why = "buffer length"; return false; }
        auto floats = [&](const Json& accessor, std::vector<float>& out) {
            const Json& view = gltf["bufferViews"][accessor["bufferView"].get<size_t>()];
            const size_t at = view["byteOffset"].get<size_t>(), count = accessor["count"].get<size_t>() * 3;
            if (accessor["componentType"] != 5126 || at + count * 4 > bin.size() || view["byteLength"].get<size_t>() != count * 4) return false;
            out.resize(count);
            std::memcpy(out.data(), bin.data() + at, count * 4);
            return true;
        };
        for (const Json& primitive : gltf["meshes"][0]["primitives"]) {
            std::vector<float> p, n;
            const Json& indexAccessor = gltf["accessors"][primitive["indices"].get<size_t>()];
            if (!floats(gltf["accessors"][primitive["attributes"]["POSITION"].get<size_t>()], p) || !floats(gltf["accessors"][primitive["attributes"]["NORMAL"].get<size_t>()], n)
                || primitive["material"].get<size_t>() >= gltf["materials"].size()) { why = "a primitive"; return false; }
            const Json& view = gltf["bufferViews"][indexAccessor["bufferView"].get<size_t>()];
            const size_t at = view["byteOffset"].get<size_t>(), count = indexAccessor["count"].get<size_t>();
            if (indexAccessor["componentType"] != 5125 || count % 3 != 0 || at + count * 4 > bin.size()) { why = "indices"; return false; }
            for (size_t t = 0; t < count; t += 3) {
                uint32_t i[3];
                for (int k = 0; k < 3; k++) {
                    i[k] = u32(bin, at + (t + static_cast<size_t>(k)) * 4);
                    if (i[k] * 3 >= p.size()) { why = "an index past the vertices"; return false; }
                }
                const glm::vec3 a(p[i[0] * 3], p[i[0] * 3 + 1], p[i[0] * 3 + 2]), b(p[i[1] * 3], p[i[1] * 3 + 1], p[i[1] * 3 + 2]), c(p[i[2] * 3], p[i[2] * 3 + 1], p[i[2] * 3 + 2]);
                const glm::vec3 cross = glm::cross(b - a, c - a);
                area += glm::length(cross) * 0.5 / (Sculpt::CellSize * Sculpt::CellSize);
                facingOut = facingOut && glm::dot(cross, glm::vec3(n[i[0] * 3], n[i[0] * 3 + 1], n[i[0] * 3 + 2])) > 0.0f;
                for (const glm::vec3& v : {a, b, c}) inBlock = inBlock && v.x >= -0.5001f && v.x <= 0.5001f && v.y >= -0.0001f && v.y <= 1.0001f && v.z >= -0.5001f && v.z <= 0.5001f;
            }
        }
        return true;
    }
    bool writeFile(const std::string& path, const std::string& bytes) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        return static_cast<bool>(out);
    }

    // A few statues for the gallery: the sample, under different names (and so different models; the voxels stay the same).
    std::vector<Continuum::Statue> sampleStatues(size_t count, const std::string& owner) {
        std::vector<Continuum::Statue> statues;
        for (size_t i = 0; i < count; i++) {
            Continuum::Statue statue;
            statue.uid = 1000 + i * 7;
            statue.sculpture = sampleSculpture();
            statue.sculpture.name = "Little lighthouse " + std::to_string(i + 1);
            statue.owner = owner;
            statues.push_back(std::move(statue));
        }
        return statues;
    }
    // Every place of the world, reached from its start through exits (into and between its chunks too).
    size_t reachable(const Json& main, const std::vector<Json>& chunks, size_t& total) {
        std::map<std::string, const Json*> places;
        for (const Json& pl : main["body"]["places"]) places[pl["id"].get<std::string>()] = &pl;
        for (const Json& c : chunks) {
            for (const Json& pl : c["body"]["places"]) places[pl["id"].get<std::string>()] = &pl;
        }
        total = places.size();
        std::set<std::string> seen = {main["body"]["start"].get<std::string>()};
        std::vector<std::string> todo(seen.begin(), seen.end());
        while (!todo.empty()) {
            const std::string at = todo.back();
            todo.pop_back();
            const auto found = places.find(at);
            if (found == places.end() || !found->second->contains("exits")) continue;
            for (const Json& exit : (*found->second)["exits"]) {
                std::string to = exit["to"].get<std::string>();
                if (to.find(':') != std::string::npos) to = to.substr(to.find(':') + 1);
                if (seen.insert(to).second) todo.push_back(to);
            }
        }
        return seen.size();
    }

    void runWorld(const std::string& outDir) {
        std::printf("\nHiili as one Continuum world (Game/continuumworld.hpp; nothing stored)\n");
        const Sculpt::Carried sample = sampleSculpture();

        const std::string handle = Continuum::authorHandle("probe-secret", "Probe");
        bool hexed = handle.size() == 14 && handle.compare(0, 2, "p-") == 0;
        for (size_t i = 2; i < handle.size() && hexed; i++) hexed = std::isxdigit(static_cast<unsigned char>(handle[i])) && !std::isupper(static_cast<unsigned char>(handle[i]));
        check(hexed, "an owner's handle is p- and 12 hex (" + handle + ")");
        check(handle == Continuum::authorHandle("probe-secret", "PROBE"), "the same however the name is written");
        check(handle != Continuum::authorHandle("another-secret", "Probe"), "another server's secret gives another handle");
        check(Continuum::rfc3339(0) == "1970-01-01T00:00:00Z" && Continuum::rfc3339(951782400) == "2000-02-29T00:00:00Z" && Continuum::rfc3339(1767225599) == "2025-12-31T23:59:59Z",
              "times are RFC 3339 in UTC");

        // The items.
        const std::vector<Continuum::ItemEntry> items = Continuum::hiiliItems();
        std::map<std::string, int> halls;
        std::set<std::string> slugs;
        const Continuum::ItemEntry* clay = nullptr;
        const Continuum::ItemEntry* bench = nullptr;
        const Continuum::ItemEntry* lantern = nullptr;
        bool tool = false;
        for (const Continuum::ItemEntry& item : items) {
            halls[item.hall]++;
            slugs.insert(item.slug);
            if (item.slug == "clay") clay = &item;
            if (item.slug == "oak-bench") bench = &item;
            if (item.slug == "oak-lantern") lantern = &item;
            tool = tool || (item.hall == "tools" && item.name.find("pickaxe") != std::string::npos);
        }
        std::string hallList;
        for (const auto& h : halls) hallList += (hallList.empty() ? "" : ", ") + h.first + " " + std::to_string(h.second);
        std::printf("    %zu item kinds: %s\n", items.size(), hallList.c_str());
        check(items.size() > 300 && slugs.size() == items.size(), "every item kind once (" + std::to_string(items.size()) + ")");
        check(clay != nullptr && clay->hall == "materials" && clay->like == "ground" && clay->colour == Continuum::cellHex(Terrain::Clay), "clay is a material, like ground, in its colour");
        check(bench != nullptr && bench->like == "seat" && bench->asset == "bench_oak" && bench->sizeCm > 0, "an oak bench is a piece like a seat, with its size");
        check(lantern == nullptr || lantern->like == "light", "an oak lantern is like a light");
        check(tool, "the pickaxes are in the tools' hall");

        // The model and the voxels of a statue.
        const std::string glb = Continuum::sculptureGlb(sample.block, "Little lighthouse");
        Json gltf;
        double area = 0.0;
        bool facingOut = false, inBlock = false;
        std::string why;
        const bool read = readGlb(glb, gltf, area, facingOut, inBlock, why);
        check(read, "a statue's model is a sound GLB (" + std::to_string(glb.size() / 1024) + " KB)" + (read ? std::string() : ": " + why));
        if (read) {
            const int faces = openFaces(sample.block);
            check(std::fabs(area - faces) < 0.01, "its faces cover the cells' open faces exactly (" + std::to_string(static_cast<int>(std::lround(area))) + " of " + std::to_string(faces) + ")");
            check(facingOut, "every triangle faces out (counter-clockwise, as glTF wants)");
            check(inBlock, "it stands on the origin, inside the 1 m block");
            check(gltf["materials"].size() == Continuum::sculptureMaterials(sample.block).size(), "one material per sculpting material (" + std::to_string(gltf["materials"].size()) + ")");
        }
        const std::string vox = Continuum::sculptureVox(sample.block);
        std::vector<uint8_t> cells;
        std::vector<uint32_t> rgba;
        std::string error;
        const bool voxRead = Continuum::readVox(vox, cells, rgba, error);
        const std::vector<Continuum::SculptureMaterial> materials = Continuum::sculptureMaterials(sample.block);
        bool same = voxRead && rgba.size() == 256;
        for (int i = 0; i < Sculpt::Cells && same; i++) {
            const uint8_t index = cells[static_cast<size_t>(i)], cell = sample.block.cells[static_cast<size_t>(i)];
            same = index == 0 ? cell == 0 : index <= materials.size() && materials[index - 1].cell == cell;
        }
        bool colours = same;
        for (size_t i = 0; i < materials.size() && colours; i++) {
            char hex[8];
            std::snprintf(hex, sizeof(hex), "#%02x%02x%02x", rgba[i] & 0xFF, (rgba[i] >> 8) & 0xFF, (rgba[i] >> 16) & 0xFF);
            colours = Continuum::cellHex(materials[i].cell) == hex;
        }
        check(same, "its voxels read back cell for cell (" + std::to_string(vox.size() / 1024) + " KB)" + (voxRead ? std::string() : ": " + error));
        check(colours, "their palette is the sculpture's colours");

        // The world with 150 statues: each statue's own record, the main record and five gallery chunks, every file stored
        // (blob ids made up, 43 characters as Walrus's are).
        const std::vector<Continuum::Statue> statues = sampleStatues(150, handle);
        std::map<uint64_t, Continuum::StatueBlobs> blobs;
        for (const Continuum::Statue& st : statues) {
            blobs[st.uid] = {"Xb3kq0vRz8yT1mN4pL6wJ2dF9sA7cH5gE0uI3oK" + std::to_string(1000 + st.uid), "Yc4lr1wSa9zU2nO5qM7xK3eG0tB8dI6hF1vJ4pL" + std::to_string(1000 + st.uid),
                             "Zr5ms2xTb0aV3oP6rN8yL4fH1uC9eJ7iG2wK5qM" + std::to_string(1000 + st.uid)};
        }
        // Each statue on its own: a thing record any game reads, its owner its author, free to reuse.
        {
            bool thingsOk = true;
            std::string why2;
            for (const Continuum::Statue& st : statues) {
                const std::string text = Continuum::statueRecord(st, blobs[st.uid], st.uid == statues[0].uid ? std::string() : "walrus:Aa1bb2cc3dd4ee5ff6gg7hh8ii9jj0kk1ll2mm3nOo", std::string("2026-12-02T10:00:00Z"));
                const Continuum::Validation v = Continuum::validateThingRecord(text);
                const Json r = Json::parse(text);
                const Json& model = r["body"]["thing"]["components"]["model"];
                const bool ok = v.ok && v.warnings.empty() && r["license"] == "CC0-1.0" && r["origin"]["author"] == handle && r["origin"]["parent"].is_null()
                                && r["assets"][model["glb"].get<std::string>()] == blobs[st.uid].glb && r["assets"][model["vox"].get<std::string>()] == blobs[st.uid].vox
                                && model["up"] == "z" && model["cell_m"] == Sculpt::CellSize && !r["body"]["thing"].contains("at");
                if (!ok && thingsOk) why2 = v.ok ? (v.warnings.empty() ? r.dump().substr(0, 200) : v.warnings.front().path + " " + v.warnings.front().message) : v.errors.front().path + " " + v.errors.front().message;
                thingsOk = thingsOk && ok;
            }
            check(thingsOk, "each statue is a thing record of its own, its owner's, CC0, its model its files (" + std::to_string(Continuum::statueRecord(statues[0], blobs[statues[0].uid], std::string(), std::string("2026-12-02T10:00:00Z")).size()) + " bytes)" + (thingsOk ? std::string() : ": " + why2));
            check(Json::parse(Continuum::statueRecord(statues[1], blobs[statues[1].uid], "walrus:Aa1bb2cc3dd4ee5ff6gg7hh8ii9jj0kk1ll2mm3nOo", std::string("2026-12-02T10:00:00Z")))["origin"]["supersedes"] == "walrus:Aa1bb2cc3dd4ee5ff6gg7hh8ii9jj0kk1ll2mm3nOo",
                  "and a new version of one supersedes the one before");
        }
        const std::vector<std::string> chunkIds = Continuum::galleryChunks(statues.size());
        check(chunkIds == std::vector<std::string>({"gallery-1", "gallery-2", "gallery-3", "gallery-4", "gallery-5"}), "150 statues are five gallery chunks of 32 (two files each, 64 assets at most)");
        std::vector<std::string> refs;
        for (size_t i = 0; i < chunkIds.size(); i++) refs.push_back("walrus:Zd5ms2xTb0aV3oP6rN8yL4fH1uC9eJ7iG2wK5q" + std::to_string(100 + i));
        const std::string published = "2026-12-02T10:00:00Z";
        const std::string main = Continuum::worldRecord(items, statues.size(), refs, "walrus:Aa1bb2cc3dd4ee5ff6gg7hh8ii9jj0kk1ll2mm3nOo", published);
        std::shared_ptr<const Continuum::Record> mainRecord;
        const Continuum::Validation mainCheck = Continuum::validate(main, &mainRecord);
        check(mainCheck.ok && mainCheck.warnings.empty(), "the main record passes Continuum's checks (" + std::to_string(main.size() / 1024) + " KB of 512; "
                                                              + std::to_string(mainCheck.errors.size()) + " errors, " + std::to_string(mainCheck.warnings.size()) + " warnings)"
                                                              + (mainCheck.ok ? std::string() : ": " + mainCheck.errors.front().path + " " + mainCheck.errors.front().message));
        if (!mainCheck.ok) return;
        check(main.size() < 450 * 1024, "room for more item kinds under the 512 KB cap (one that fails this moves the halls into chunks)");
        const Json m = Json::parse(main);
        std::vector<Json> chunks;
        size_t statueThings = 0, chunkBytes = 0;
        bool chunksOk = true, assetsOk = true;
        for (size_t i = 0; i < chunkIds.size(); i++) {
            const std::string text = Continuum::galleryChunk(statues, i, blobs, std::string(), published);
            const Continuum::Validation v = Continuum::validateChunk(text, *mainRecord);
            if (!v.ok || !v.warnings.empty()) {
                chunksOk = false;
                std::printf("    %s: %s %s\n", chunkIds[i].c_str(), v.ok ? "warning" : v.errors.front().path.c_str(), v.ok ? v.warnings.front().message.c_str() : v.errors.front().message.c_str());
            }
            chunks.push_back(Json::parse(text));
            chunkBytes = std::max(chunkBytes, text.size());
            for (const Json& thing : chunks.back()["body"]["places"][0]["things"]) {
                statueThings++;
                const uint64_t uid = std::stoull(thing["id"].get<std::string>().substr(7));
                assetsOk = assetsOk && chunks.back()["assets"][Continuum::statueModelPath(uid)] == blobs[uid].glb && chunks.back()["assets"][Continuum::statueVoxelsPath(uid)] == blobs[uid].vox
                           && thing["hints"]["refs"] == Json::array({"walrus:" + blobs[uid].glb, "walrus:" + blobs[uid].vox})
                           && thing["components"]["model"]["glb"] == Continuum::statueModelPath(uid) && thing["components"]["model"]["vox"] == Continuum::statueVoxelsPath(uid)
                           && thing["components"]["hiili/sculpture"]["record"] == "walrus:" + blobs[uid].record && thing["components"]["owner"]["handle"] == handle;
            }
        }
        check(chunksOk, "each gallery chunk passes Continuum's chunk checks against it (" + std::to_string(chunkBytes / 1024) + " KB at most)");
        bool licensed = true;
        for (const Json& ch : chunks) licensed = licensed && ch["license"] == "CC0-1.0" && ch["assets"].size() <= Continuum::limit("assets");
        check(licensed, "every chunk CC0, its assets under the cap");

        // Read back into Hiili as another game's world would be (/continuum load hiili): its pieces as the pieces they are,
        // each statue carved exactly as it was from its .vox (fetched here from what was made, not from Walrus).
        {
            std::vector<std::shared_ptr<const Continuum::Record>> chunkRecords;
            for (size_t i = 0; i < chunkIds.size(); i++) {
                std::shared_ptr<const Continuum::Record> chunkRecord;
                Continuum::validateChunk(Continuum::galleryChunk(statues, i, blobs, std::string(), published), *mainRecord, &chunkRecord);
                chunkRecords.push_back(chunkRecord);
            }
            Continuum::Plan back = Continuum::plan(*mainRecord, chunkRecords);
            int pieces = 0, wanted = 0, exact = 0;
            std::set<std::string> assets;
            for (Continuum::Piece& piece : back.pieces) {
                if (piece.what.compare(0, 5, "item-") == 0) {
                    pieces++;
                    assets.insert(piece.asset);
                }
                if (piece.voxBlob.empty()) continue;
                wanted++;
                Sculpt::Block block;
                std::string why2;
                if (Continuum::blockFromVox(vox, piece.voxMaterials, block, why2) && block.cells == sample.block.cells) exact++;
            }
            size_t woodPieces = 0;
            for (const Continuum::ItemEntry& item : items) {
                const Building::Asset* asset = item.asset.empty() ? nullptr : Building::findAsset(item.asset);
                woodPieces += asset != nullptr && !Building::isBoat(*asset) ? 1 : 0;
            }
            size_t placesAll = m["body"]["places"].size();
            for (const auto& c : chunkRecords) placesAll += c != nullptr ? 1 : 0;
            check(back.plots.size() == placesAll, "Hiili's own world reads back with its chunks: every place (" + std::to_string(back.plots.size()) + ")");
            check(pieces == static_cast<int>(woodPieces) && assets.count("bench_oak") && back.skipped == static_cast<int>(items.size() - woodPieces),
                  "its wood pieces are the pieces they are (" + std::to_string(pieces) + "), boats and the other items aren't put down (" + std::to_string(back.skipped) + ")");
            check(wanted == static_cast<int>(statues.size()) && exact == wanted, "every statue comes back cell for cell from its .vox (" + std::to_string(exact) + " of " + std::to_string(wanted) + ")");
        }
        check(statueThings == statues.size(), "every statue is in the gallery once (" + std::to_string(statueThings) + ")");
        check(assetsOk, "each with its model component naming its files in its chunk's assets, its own record, and its owner's handle");
        size_t itemThings = 0;
        for (const Json& pl : m["body"]["places"]) itemThings += pl.contains("things") ? pl["things"].size() : 0;
        check(itemThings == items.size(), "every item kind is a thing in the item halls (" + std::to_string(itemThings) + ")");
        size_t total = 0;
        const size_t reached = reachable(m, chunks, total);
        check(reached == total, "every place is reached from the entrance (" + std::to_string(reached) + " of " + std::to_string(total) + ")");
        check(m["origin"]["supersedes"] == "walrus:Aa1bb2cc3dd4ee5ff6gg7hh8ii9jj0kk1ll2mm3nOo" && m["origin"]["parent"].is_null() && m["license"] == "CC0-1.0" && m["id"] == "hiili"
                  && m["body"]["chunks"].size() == 5,
              "it is hiili/world:hiili, CC0, superseding the version before it (no remix of it)");
        const Json& firstStatue = chunks[0]["body"]["places"][0]["things"][0];
        check(firstStatue["is"] == "hiili/sculpture" && firstStatue["like"] == "light" && firstStatue["components"]["size"] == Json({{"value", 97}, {"unit", "cm"}}),
              "a statue is a hiili/sculpture like a light, 97 cm");
        std::printf("    %s\n", firstStatue["description"].get<std::string>().c_str());

        // What tells whether a new version is needed.
        check(Continuum::recordContent(main) == Continuum::recordContent(Continuum::worldRecord(items, statues.size(), refs, std::string(), "2027-01-01T00:00:00Z")),
              "a new time or version before alone is no change");
        std::vector<Continuum::Statue> renamed = statues;
        renamed[70].sculpture.name = "Big lighthouse";
        check(Continuum::recordContent(Continuum::galleryChunk(renamed, 2, blobs, std::string(), published)) != Continuum::recordContent(Continuum::galleryChunk(statues, 2, blobs, std::string(), published))
                  && Continuum::recordContent(Continuum::galleryChunk(renamed, 0, blobs, std::string(), published)) == Continuum::recordContent(Continuum::galleryChunk(statues, 0, blobs, std::string(), published)),
              "a statue renamed changes its own chunk only");
        const std::string empty = Continuum::worldRecord(items, 0, {}, std::string(), published);
        check(Continuum::validate(empty).ok && !Json::parse(empty)["body"].contains("chunks"), "a world with no statues is a world too");
        const std::string local = Continuum::galleryChunk(statues, 0, {}, std::string(), published);
        const Json localJson = Json::parse(local);
        check(Continuum::validateChunk(local, *mainRecord).ok && localJson["assets"][Continuum::statueModelPath(statues[0].uid)] == Continuum::statueModelPath(statues[0].uid),
              "before its files are stored a chunk names them only (each its own placeholder)");

        if (!outDir.empty()) {
            std::error_code failed;
            std::filesystem::create_directories(outDir + "/chunks", failed);
            bool written = writeFile(outDir + "/world.json", main) && writeFile(outDir + "/sculpture.glb", glb) && writeFile(outDir + "/sculpture.vox", vox);
            written = written && writeFile(outDir + "/statue.thing.json", Continuum::statueRecord(statues[0], blobs[statues[0].uid], std::string(), published));
            for (size_t i = 0; i < chunkIds.size(); i++) written = written && writeFile(outDir + "/chunks/" + chunkIds[i] + ".json", chunks[i].dump(1));
            check(written, "written to " + outDir);
        }
    }
}

namespace {
    // The live check (--server).
    struct Seen {
        NetClient net;
        std::vector<std::string> heard;
        std::map<uint32_t, Net::ObjectAddMessage> ours;
        std::map<uint32_t, std::string> signs;
        std::set<uint32_t> removed;
        std::map<uint32_t, Net::ObjectAddMessage> statues;
        // Each statue's cells (whole), the terrain edits that dug or poured, and the answers to requests refused.
        std::map<uint32_t, Sculpt::Block> sculpts;
        int digs = 0, pours = 0;
        // The server's answers to casts and reels.
        std::vector<Net::FishMessage> fish;
        std::map<uint32_t, uint8_t> rejected;
        void apply(const NetClient::WorldEvent& event) {
            switch (event.type) {
                case NetClient::WorldEvent::Type::Sculpt:
                    if (event.sculpt.whole) Sculpt::fromRuns(event.sculpt.runs, sculpts[event.sculpt.table]);
                    break;
                case NetClient::WorldEvent::Type::TerrainEdit:
                    if (!event.terrain.water.empty()) pours++;
                    if (!event.terrain.changes.empty()) digs++;
                    break;
                case NetClient::WorldEvent::Type::Rejected: rejected[event.requestId] = event.result; break;
                case NetClient::WorldEvent::Type::Chat: heard.push_back(event.chat.text); break;
                case NetClient::WorldEvent::Type::ObjectAdded:
                    if (event.object.owner == "continuum") ours[event.object.id] = event.object;
                    if (event.object.asset == "statue") statues[event.object.id] = event.object;
                    break;
                case NetClient::WorldEvent::Type::ObjectRemoved:
                    removed.insert(event.objectId);
                    // (Ids are given again to new objects.)
                    statues.erase(event.objectId);
                    ours.erase(event.objectId);
                    sculpts.erase(event.objectId);
                    break;
                case NetClient::WorldEvent::Type::Sign: signs[event.sign.sign] = event.sign.text; break;
                case NetClient::WorldEvent::Type::Fish: fish.push_back(event.fish); break;
                default: break;
            }
        }
        bool heardWith(const std::string& part) const {
            for (const std::string& line : heard) {
                if (line.find(part) != std::string::npos) return true;
            }
            return false;
        }
    };
    bool until(Seen& seen, double seconds, const std::function<bool()>& done) {
        const auto start = std::chrono::steady_clock::now();
        auto last = start;
        double sendDue = 0.0;
        while (true) {
            const auto now = std::chrono::steady_clock::now();
            const double frame = std::chrono::duration<double>(now - last).count();
            last = now;
            sendDue += frame;
            seen.net.advanceClock(frame);
            seen.net.service();
            for (const NetClient::WorldEvent& event : seen.net.takeWorldEvents()) seen.apply(event);
            if (sendDue >= 0.05) {
                sendDue = 0.0;
                seen.net.sendInput(Tomulo::PlayerInput());
            }
            if (done()) return true;
            if (std::chrono::duration<double>(now - start).count() >= seconds) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    // Dry land (no water) over what the pond takes: 20 m across, from 40 m north of the spot to 30 m south.
    bool findDry(const Terrain::Field& field, double x, double z, glm::dvec2& found) {
        for (double r = 0.0; r < 4000.0; r += 40.0) {
            const int steps = std::max(1, static_cast<int>(r / 40.0) * 6);
            for (int i = 0; i < steps; i++) {
                const double a = 6.2831853 * i / steps;
                const double px = x + std::cos(a) * r, pz = z + std::sin(a) * r;
                bool ok = true;
                for (double dz = -40.0; dz <= 30.0 && ok; dz += 4.0) {
                    for (double dx = -10.0; dx <= 10.0 && ok; dx += 4.0) {
                        ok = field.waterLevelAt(px + dx, pz + dz) < -1.0e8f;
                    }
                }
                if (ok) {
                    found = glm::dvec2(px, pz);
                    return true;
                }
            }
        }
        return false;
    }
    // Fetches a blob from Walrus testnet's aggregator, as another game would.
    bool fetchBlob(const std::string& blob, std::string& bytes) {
        int status = 0;
        std::string error;
        return Net::httpRequest("GET", std::string("https://aggregator.walrus-testnet.walrus.space/v1/blobs/") + blob, nullptr, 60, status, bytes, error) && status == 200;
    }
    // The latest walrus: id the server told.
    std::string toldBlob(const Seen& seen, const char* words) {
        std::string blob;
        for (const std::string& line : seen.heard) {
            const size_t at = line.find("walrus:");
            if (line.find(words) != std::string::npos && at != std::string::npos) {
                const size_t end = line.find_first_of(" ,.)", at + 7);
                blob = line.substr(at + 7, end == std::string::npos ? std::string::npos : end - at - 7);
            }
        }
        return blob;
    }
    // A world as another game reads it: the main record from the testnet aggregator, checked, and its chunks against it.
    bool readWorld(const std::string& blob, Json& main, std::vector<Json>& chunks, std::string& why) {
        std::string text;
        if (!fetchBlob(blob, text)) { why = "no record at the aggregator"; return false; }
        std::shared_ptr<const Continuum::Record> record;
        const Continuum::Validation v = Continuum::validate(text, &record);
        if (!v.ok) { why = v.errors.front().path + " " + v.errors.front().message; return false; }
        main = Json::parse(text);
        chunks.clear();
        if (main["body"].contains("chunks")) {
            for (const Json& c : main["body"]["chunks"]) {
                std::string chunkText;
                const std::string ref = c["ref"].get<std::string>();
                if (ref.compare(0, 7, "walrus:") != 0 || !fetchBlob(ref.substr(7), chunkText)) { why = "chunk " + c["id"].get<std::string>() + " not at the aggregator"; return false; }
                const Continuum::Validation cv = Continuum::validateChunk(chunkText, *record);
                if (!cv.ok) { why = "chunk " + c["id"].get<std::string>() + ": " + cv.errors.front().path + " " + cv.errors.front().message; return false; }
                chunks.push_back(Json::parse(chunkText));
            }
        }
        return true;
    }
    std::vector<const Json*> statueThings(const std::vector<Json>& chunks) {
        std::vector<const Json*> out;
        for (const Json& c : chunks) {
            for (const Json& pl : c["body"]["places"]) {
                for (const Json& t : pl["things"]) out.push_back(&t);
            }
        }
        return out;
    }
    // Statues put down from what the admin carries (the world file gave three, --sample-line), then Hiili's world published
    // on Walrus testnet and read back as another game would; one more statue, and the next version names the one before.
    void livePublish(Seen& admin, const std::string& adminName, const Terrain::Field& field, const glm::dvec2& spot, const std::function<void(const std::string&)>& say) {
        std::printf("Hiili as one Continuum world, through Walrus testnet\n");
        auto place = [&](int slot, double dx) {
            const double x = spot.x + dx, z = spot.y - 6.0;
            const size_t before = admin.statues.size();
            admin.net.sendPlace("statue:" + std::to_string(slot), glm::dvec3(x, field.groundHeight(x, z, 1.0e4f) + 0.5, z), glm::vec3(0.0f));
            return until(admin, 4.0, [&] { return admin.statues.size() > before; });
        };
        const bool placed = place(0, -2.0) && place(1, 0.0);
        check(placed, "two of the sample statues stand in the world (" + std::to_string(admin.statues.size()) + ")");
        if (!placed) {
            std::printf("    (give the admin the samples first: hiili_continuumprobe --sample-line ADMIN 3 >> the world file, before the server starts)\n");
            return;
        }
        admin.heard.clear();
        say("/continuum publish");
        auto started = std::chrono::steady_clock::now();
        bool told = until(admin, 300.0, [&] { return admin.heardWith("world updated") || admin.heardWith("up to date") || admin.heardWith("failed"); });
        for (const std::string& line : admin.heard) std::printf("    server: %s\n", line.c_str());
        const std::string first = toldBlob(admin, "world updated");
        check(told && !first.empty(), "stored on Walrus testnet (" + std::to_string(static_cast<int>(std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count())) + " s): walrus:" + first);
        if (first.empty()) return;
        Json main;
        std::vector<Json> chunks;
        std::string why;
        const bool read = readWorld(first, main, chunks, why);
        check(read, "another game reads it from the testnet aggregator: the main record and its chunks pass Continuum's checks" + (read ? std::string() : " (" + why + ")"));
        if (!read) return;
        size_t items = 0;
        for (const Json& pl : main["body"]["places"]) items += pl.contains("things") ? pl["things"].size() : 0;
        check(items == Continuum::hiiliItems().size(), "every item kind is in it (" + std::to_string(items) + ")");
        std::vector<const Json*> statues = statueThings(chunks);
        check(statues.size() == admin.statues.size(), "every statue standing in the world is in its gallery (" + std::to_string(statues.size()) + ")");
        bool files = !statues.empty();
        for (const Json* t : statues) {
            const uint64_t uid = std::stoull((*t)["id"].get<std::string>().substr(7));
            const Json& assets = chunks[0]["assets"];
            std::string glb, vox;
            const bool gotGlb = fetchBlob(assets[Continuum::statueModelPath(uid)].get<std::string>(), glb);
            const bool gotVox = fetchBlob(assets[Continuum::statueVoxelsPath(uid)].get<std::string>(), vox);
            const Sculpt::Carried sample = sampleSculpture();
            files = files && gotGlb && gotVox && glb == Continuum::sculptureGlb(sample.block, (*t)["name"].get<std::string>()) && vox == Continuum::sculptureVox(sample.block);
        }
        check(files, "each statue's model and voxels are the sculpture's, byte for byte");
        check(main.dump().find(adminName) == std::string::npos && chunks[0].dump().find(adminName) == std::string::npos, "owners are handles, never their names");

        admin.heard.clear();
        say("/continuum publish");
        told = until(admin, 120.0, [&] { return admin.heardWith("up to date") || admin.heardWith("world updated") || admin.heardWith("failed"); });
        check(told && admin.heardWith("up to date") && toldBlob(admin, "up to date") == first, "nothing changed: nothing new is stored");

        check(place(2, 2.0), "a third statue goes up");
        admin.heard.clear();
        say("/continuum publish");
        started = std::chrono::steady_clock::now();
        told = until(admin, 300.0, [&] { return admin.heardWith("world updated") || admin.heardWith("up to date") || admin.heardWith("failed"); });
        for (const std::string& line : admin.heard) std::printf("    server: %s\n", line.c_str());
        const std::string second = toldBlob(admin, "world updated");
        check(told && !second.empty() && second != first && admin.heardWith("stored 1 files, 1 statue records, 1 gallery chunks"),
              "the update stores only the new model (its voxels were there), its record, its chunk and the world: walrus:" + second);
        if (second.empty()) return;
        Json next;
        std::vector<Json> nextChunks;
        const bool readNext = readWorld(second, next, nextChunks, why);
        check(readNext && statueThings(nextChunks).size() == 3 && next["origin"]["supersedes"] == "walrus:" + first && next["origin"]["parent"].is_null(),
              "the new version has all three, and supersedes the one before it" + (readNext ? std::string() : " (" + why + ")"));
        admin.heard.clear();
        say("/continuum world");
        check(until(admin, 3.0, [&] { return admin.heardWith("walrus:" + second); }), "/continuum world tells the latest");
    }

    // A world of another game whose things point to their own models on Walrus (testnet): stored on the public testnet
    // publisher (it pays; nothing is signed), loaded with /continuum load walrus:<id>, each thing built as its own model.
    void liveRefs(Seen& admin, const std::function<void(const std::string&)>& say, const std::string& glbBlob) {
        std::printf("A world whose things bring their own models (Walrus testnet)\n");
        Json world = Json::object();
        world["schema"] = "continuum.content/0";
        world["game"] = "model-room";
        world["kind"] = "world";
        world["id"] = "models";
        world["name"] = "A room of models";
        world["origin"] = {{"author", "probe"}, {"parent", nullptr}, {"game", "model-room"}};
        world["published"] = "2026-12-02T00:00:00Z";
        world["assets"] = {{"models/well.glb", glbBlob}};
        Json things = Json::array();
        things.push_back({{"id", "lighthouse"}, {"is", "model-room/lighthouse"}, {"like", "item"}, {"name", "Lighthouse"}, {"description", "A little lighthouse."}, {"at", {{"x", 0.3}, {"y", 0.5}}},
                          {"components", {{"model", {{"glb", "walrus:" + glbBlob}}}}}});
        things.push_back({{"id", "well"}, {"is", "model-room/well"}, {"like", "structure"}, {"name", "Old well"}, {"description", "An old well, by its own model."}, {"at", {{"x", 0.7}, {"y", 0.5}}},
                          {"hints", {{"refs", {"models/well.glb", "https://example.com/never-fetched.glb"}}}}});
        things.push_back({{"id", "zorp"}, {"is", "model-room/zorp"}, {"like", "item"}, {"name", "Zorp"}, {"description", "A zorp, whatever that is."}, {"at", {{"x", 0.5}, {"y", 0.2}}}});
        world["body"] = {{"world", "continuum.world/0"}, {"vocab", "continuum.vocab/0"}, {"description", "One room with things that bring their own models."}, {"rating", "everyone"},
                         {"places", Json::array({{{"id", "room"}, {"name", "Room"}, {"description", "A room of models."}, {"size", "small"}, {"things", things}}})},
                         {"doors", Json::array({{{"id", "in"}, {"place", "room"}, {"description", "The door."}}})}};
        const std::string text = world.dump();
        const Continuum::Validation valid = Continuum::validate(text);
        check(valid.ok, "the world is a valid Continuum world" + (valid.ok ? std::string() : " (" + valid.errors.front().path + " " + valid.errors.front().message + ")"));
        int status = 0;
        std::string reply, error;
        const bool stored = Net::httpRequest("PUT", "https://walrus-testnet-publisher.nodes.guru/v1/blobs?epochs=5", &text, "application/json", 120, status, reply, error) && status == 200;
        Json answer = Json::parse(reply, nullptr, false);
        std::string blob;
        if (stored && answer.is_object()) {
            if (answer.contains("newlyCreated")) blob = answer["newlyCreated"]["blobObject"]["blobId"].get<std::string>();
            else if (answer.contains("alreadyCertified")) blob = answer["alreadyCertified"]["blobId"].get<std::string>();
        }
        check(!blob.empty(), "stored on Walrus testnet: walrus:" + blob + (stored ? std::string() : " (" + error + ", HTTP " + std::to_string(status) + ")"));
        if (blob.empty()) return;
        admin.ours.clear();
        admin.heard.clear();
        say("/continuum load walrus:" + blob);
        const bool built = until(admin, 180.0, [&] { return admin.heardWith("Built \"A room of models\"") || admin.heardWith("failed"); });
        until(admin, 2.0, [] { return false; });
        for (const std::string& line : admin.heard) std::printf("    server: %s\n", line.c_str());
        const Sculpt::Carried sample = sampleSculpture();
        int exact = 0, statues = 0;
        for (const auto& o : admin.ours) {
            if (o.second.asset != "statue") continue;
            statues++;
            const auto found = admin.sculpts.find(o.first);
            exact += found != admin.sculpts.end() && found->second.cells == sample.block.cells ? 1 : 0;
        }
        check(built && exact == 2, "the lighthouse (by its walrus: ref) and the well (by its asset path) are their own models, voxelized cell for cell (" + std::to_string(exact) + ")");
        check(statues > exact, "the zorp, which nobody can name, is a curio on a plinth (" + std::to_string(statues - exact) + " statues)");
        bool named = false;
        for (const auto& sign : admin.signs) named = named || sign.second.find("Zorp") != std::string::npos;
        check(named, "with a sign of its name");
        say("/continuum clear");
        check(until(admin, 10.0, [&] { return admin.ours.empty(); }), "/continuum clear takes it down");
    }

    // --build-only: the pond is left standing (to look at in the game), nothing after its checks.
    bool buildOnly = false;
    // --run <ref>: only an encounter fought (liveRun), no pond.
    std::string runRef;
    // --beasts: only an admin's /continuum publish with the beasts the game makes (liveBeasts), no pond.
    bool beastsOnly = false;
    // /continuum publish as the game sends it: the beasts made here (Client/continuummobs.hpp, as the game makes them; run
    // from the repo's root, textures/ is read) go along, and the server checks each. A record changed, a model that is no
    // glTF, a beast it doesn't know and one sent twice are refused and nothing is published; a player who is no admin
    // publishes nothing; the admin's are kept in the server's continuum/mobs/ and published with the world, and a plain
    // /continuum publish after it (a probe's, the server's own) has them still.
    void liveBeasts(Seen& admin, const std::string& host, int port, const std::function<void(const std::string&)>& say) {
        std::printf("/continuum publish with the beasts the game makes\n");
        Net::ContinuumBeastsMessage made;
        for (Continuum::Mob& mob : Continuum::makeMobs("2026-12-12T00:00:00Z")) {
            if (mob.error.empty()) made.beasts.push_back({mob.id, mob.record, mob.glb});
        }
        check(made.beasts.size() >= 100, "the beasts are made here (" + std::to_string(made.beasts.size()) + ")");
        if (made.beasts.empty()) return;
        auto refused = [&](const Net::ContinuumBeastsMessage& message, const std::string& what) {
            admin.heard.clear();
            admin.net.sendContinuumBeasts(message);
            const bool told = until(admin, 20.0, [&] { return admin.heardWith("were refused") || admin.heardWith("Updating"); });
            check(told && admin.heardWith("nothing was published") && !admin.heardWith("Updating"), what + " is refused, nothing published"
                  + (admin.heard.empty() ? std::string() : " (" + admin.heard.front() + ")"));
        };
        Net::ContinuumBeastsMessage changed = made;
        const size_t at = changed.beasts[0].record.find("\"v\":1");
        if (at != std::string::npos) changed.beasts[0].record.replace(at, 5, "\"v\":2");
        refused(changed, "a record changed (not the server's numbers)");
        changed.beasts = {{Continuum::mobId(Beasts::List[0]), Continuum::mobRecord(Beasts::List[0], 30, {"#ff0000", "red"}, "2026-12-12T00:00:00Z"), made.beasts[0].glb}};
        refused(changed, "a palette that is no colours");
        changed = made;
        changed.beasts[2].glb[0] = 'X';
        refused(changed, "a model that is no glTF");
        changed = made;
        changed.beasts[3].glb.resize(Continuum::MaxMobGlb + 4, ' ');
        refused(changed, "a model over " + std::to_string(Continuum::MaxMobGlb / 1024) + " KB");
        changed = made;
        changed.beasts[4].id = "mob-nothing-at-all";
        refused(changed, "a beast the server doesn't know");
        changed = made;
        changed.beasts.push_back(made.beasts[5]);
        refused(changed, "a beast sent twice");
        refused(Net::ContinuumBeastsMessage(), "no beasts at all");

        // A player who is no admin.
        Seen player;
        const std::string name = "beasts" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count() % 1000000);
        try {
            player.net.connect(host, static_cast<uint16_t>(port), name, "probe-password", true, 20000101, 15.0);
            until(player, 1.0, [] { return false; });
            player.net.sendContinuumBeasts(made);
            until(player, 10.0, [&] { return player.heardWith("Continuum world"); });
            check(player.heardWith("Continuum world") && !player.heardWith("Updating"),
                  "a player who is no admin publishes nothing (" + (player.heard.empty() ? std::string() : player.heard.back()) + ")");
            player.net.disconnect();
        } catch (const std::exception& error) {
            check(false, std::string("a player who is no admin logs in: ") + error.what());
        }

        const std::string count = std::to_string(made.beasts.size()) + " beasts";
        admin.heard.clear();
        admin.net.sendContinuumBeasts(made);
        bool told = until(admin, 300.0, [&] { return admin.heardWith("world updated") || admin.heardWith("world written") || admin.heardWith("up to date") || admin.heardWith("failed")
                                                     || admin.heardWith("refused"); });
        for (const std::string& line : admin.heard) std::printf("    server: %s\n", line.c_str());
        check(told && admin.heardWith("with the " + count + " your game made") && !admin.heardWith("failed") && !admin.heardWith("refused")
                  && (admin.heardWith(count + "):") || admin.heardWith(count + ")") || admin.heardWith(count + ";")),
              "the admin's are checked, kept and published with the world (" + count + ")");
        admin.heard.clear();
        say("/continuum publish");
        told = until(admin, 300.0, [&] { return admin.heardWith("world updated") || admin.heardWith("world written") || admin.heardWith("up to date") || admin.heardWith("failed"); });
        check(told && !admin.heardWith("failed") && admin.heardWith(count), "a plain /continuum publish after it has them still");
    }
    // An encounter fought on the server (/continuum run <ref>): each wave's foes come out round the admin and at them, the
    // admin cuts them down with an axe, the next wave comes, the boss's last; and one stopped takes its foes away.
    void liveRun(Seen& admin, const std::function<void(const std::string&)>& say, const std::string& ref) {
        say("/give axe");
        auto aliveIds = [&]() {
            std::set<uint32_t> ids;
            for (const Net::ChickenEntry& animal : admin.net.getChickens()) {
                if (animal.state != Net::ChickenState::Dead) ids.insert(animal.id);
            }
            return ids;
        };
        // What the first wave's foes are (from the record itself, when it is on Walrus): wild animals about are not them.
        std::set<uint8_t> expected;
        std::string recordText;
        if (ref.compare(0, 7, "walrus:") == 0 && fetchBlob(ref.substr(7), recordText)) {
            Continuum::Encounter read;
            std::string error;
            if (Continuum::readEncounter(recordText, read, error)) {
                for (const Continuum::Foe& f : read.waves.front().foes) expected.insert(f.species);
            }
        }
        auto isFoe = [&](const Net::ChickenEntry& animal) { return expected.empty() || expected.count(animal.species) != 0; };
        if (ref.compare(0, 7, "walrus:") == 0) {
            // Given to /continuum load (it builds worlds), it says what it is and how to fight it.
            admin.heard.clear();
            say("/continuum load " + ref);
            const bool told = until(admin, 30.0, [&] { return admin.heardWith("failed"); });
            check(told && admin.heardWith("is an encounter") && admin.heardWith("/continuum run " + ref),
                  "/continuum load of it says it is an encounter, and to fight it with /continuum run");
        }
        const glm::dvec3 middle = admin.net.ownServerTransform().position;
        const std::set<uint32_t> before = aliveIds();
        admin.heard.clear();
        say("/continuum run " + ref);
        const bool first = until(admin, 30.0, [&] { return admin.heardWith("Wave 1 of") || admin.heardWith("failed"); });
        until(admin, 2.0, [] { return false; });
        for (const std::string& line : admin.heard) std::printf("    server: %s\n", line.c_str());
        check(first && admin.heardWith("Wave 1 of"), "/continuum run " + ref + " starts and its first wave comes");
        if (!first) return;
        // The foes: animals that came since (near the admin), and how far they are.
        std::set<uint32_t> foes;
        auto lookFoes = [&]() {
            const glm::dvec3 me = admin.net.ownServerTransform().position;
            for (const Net::ChickenEntry& animal : admin.net.getChickens()) {
                if (!before.count(animal.id) && (foes.size() > 0 || isFoe(animal)) && animal.state != Net::ChickenState::Dead && glm::distance(glm::dvec2(animal.position.x, animal.position.z), glm::dvec2(me.x, me.z)) < 45.0) {
                    foes.insert(animal.id);
                }
            }
        };
        lookFoes();
        std::map<std::string, int> kinds;
        for (const Net::ChickenEntry& animal : admin.net.getChickens()) {
            if (foes.count(animal.id)) kinds[Tomulo::Chickens::speciesName(animal.species)]++;
        }
        std::string list;
        for (const auto& k : kinds) list += (list.empty() ? "" : ", ") + std::to_string(k.second) + " " + k.first;
        check(!foes.empty(), "its foes come out round the admin (" + list + ")");
        const bool come = until(admin, 20.0, [&] {
            const glm::dvec3 me = admin.net.ownServerTransform().position;
            for (const Net::ChickenEntry& animal : admin.net.getChickens()) {
                if (foes.count(animal.id) && animal.state != Net::ChickenState::Dead && glm::distance(glm::dvec2(animal.position.x, animal.position.z), glm::dvec2(me.x, me.z)) < 3.5) return true;
            }
            return false;
        });
        check(come, "they come at the admin (no running off, the ducks on land too)");
        // The fight: whatever foe is in reach is struck, wave after wave, until the run is won (or long enough).
        const auto started = std::chrono::steady_clock::now();
        double lastStrike = 0.0, lastBack = -10.0;
        const bool won = until(admin, 600.0, [&] {
            lookFoes();
            const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
            // (Thrown off by a charge, as a player would walk back.)
            const glm::dvec3 here = admin.net.ownServerTransform().position;
            if (glm::distance(glm::dvec2(here.x, here.z), glm::dvec2(middle.x, middle.z)) > 25.0 && now - lastBack > 3.0) {
                admin.net.sendChat("/tp " + std::to_string(middle.x) + " " + std::to_string(middle.z));
                lastBack = now;
            }
            if (now - lastStrike > 0.7) {
                const glm::dvec3 me = admin.net.ownServerTransform().position;
                for (const Net::ChickenEntry& animal : admin.net.getChickens()) {
                    if (foes.count(animal.id) && animal.state != Net::ChickenState::Dead && glm::distance(animal.position, me) < 3.0) {
                        admin.net.sendAttack(animal.id, static_cast<uint8_t>(Net::Weapon::Axe), 0);
                        lastStrike = now;
                        break;
                    }
                }
            }
            return admin.heardWith(" is won") || admin.heardWith(" is lost") || admin.heardWith(" is over");
        });
        for (const std::string& line : admin.heard) std::printf("    server: %s\n", line.c_str());
        size_t waves = 0;
        while (admin.heardWith("Wave " + std::to_string(waves + 1) + " of")) waves++;
        const bool every = waves >= 2 && !admin.heardWith("ran off");
        check(won && admin.heardWith(" is won"), "the admin beats every wave and the boss, and the run is won (" + std::to_string(waves) + " waves, "
                                                     + std::to_string(static_cast<int>(std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count())) + " s)");
        check(every, "each wave came after the one before was beaten");
        // Stopped halfway: its foes are taken away.
        const std::set<uint32_t> before2 = aliveIds();
        admin.heard.clear();
        say("/continuum run " + ref);
        until(admin, 30.0, [&] { return admin.heardWith("Wave 1 of"); });
        until(admin, 2.0, [] { return false; });
        std::set<uint32_t> second;
        for (const Net::ChickenEntry& animal : admin.net.getChickens()) {
            if (!before2.count(animal.id) && animal.state != Net::ChickenState::Dead && isFoe(animal)) second.insert(animal.id);
        }
        say("/continuum run stop");
        const bool gone = until(admin, 6.0, [&] {
            for (uint32_t id : aliveIds()) {
                if (second.count(id)) return false;
            }
            return true;
        });
        check(!second.empty() && gone && admin.heardWith("stopped"), "/continuum run stop ends it and takes its foes away (" + std::to_string(second.size()) + ")");
    }

    int live(const std::string& host, int port, const std::string& name, const std::string& password, bool publish, const std::string& refs) {
        Seen admin;
        try {
            admin.net.connect(host, static_cast<uint16_t>(port), name, password, true, 20000101, 15.0);
        } catch (const std::exception& error) {
            std::printf("could not connect as %s: %s\n", name.c_str(), error.what());
            return 2;
        }
        auto say = [&](const std::string& text) {
            admin.net.sendChat(text);
            until(admin, 0.6, [] { return false; });
        };
        until(admin, 1.0, [] { return false; });
        say("/continuum");
        if (!admin.heardWith("/continuum pond")) {
            std::printf("%s is not an admin of this server (or the server has no /continuum): see the top of tools/hintsprobe.cpp\n", name.c_str());
            return 2;
        }
        std::printf("Continuum on a real server (%s:%d)\n", host.c_str(), port);
        say("/continuum clear");
        // (Strong enough to live there: on seed 12345 dire wolves roam round the pond's land, at night above all, and one
        // that kills the admin sends it back to spawn, out of sight of the koi.)
        say("/maxout");
        Terrain::Field field(admin.net.getTerrainSeed());
        glm::dvec2 spot;
        check(findDry(field, 400.0, 900.0, spot), "dry land for the pond");
        say("/tp " + std::to_string(spot.x) + " " + std::to_string(spot.y));
        check(until(admin, 6.0, [&] { const glm::dvec3 at = admin.net.ownServerTransform().position; return glm::distance(glm::dvec2(at.x, at.z), spot) < 2.0; }),
              "there");
        until(admin, 2.0, [] { return false; });
        if (beastsOnly) {
            liveBeasts(admin, host, port, say);
            admin.net.disconnect();
            std::printf("\n%s\n", failures == 0 ? "all ok" : (std::to_string(failures) + " FAILED").c_str());
            return failures == 0 ? 0 : 1;
        }
        if (!runRef.empty()) {
            // (--run: only the encounter.)
            liveRun(admin, say, runRef);
            admin.net.disconnect();
            std::printf("\n%s\n", failures == 0 ? "all ok" : (std::to_string(failures) + " FAILED").c_str());
            return failures == 0 ? 0 : 1;
        }

        std::shared_ptr<const Continuum::Record> record;
        Continuum::validate(Continuum::pondRecord(), &record);
        Continuum::Plan plan = Continuum::plan(*record);
        Continuum::tileModels(plan);
        size_t signsPlanned = 0;
        int statuesPlanned = 0;
        for (const Continuum::Piece& p : plan.pieces) {
            signsPlanned += p.text.empty() ? 0 : 1;
            statuesPlanned += p.asset == Building::StatueAsset ? 1 : 0;
        }
        // Where the server puts it: the start place's middle a few meters north of the admin.
        const glm::dvec3 standing = admin.net.ownServerTransform().position;
        double startHalf = 8.0;
        for (const Continuum::Plan::Plot& plot : plan.plots) {
            if (plot.x == 0.0 && plot.z == 0.0) startHalf = plot.side * 0.5;
        }
        const double ox = std::round(standing.x), oz = std::round(standing.z - startHalf - 3.0);
        admin.ours.clear();
        admin.signs.clear();
        admin.heard.clear();
        const auto started = std::chrono::steady_clock::now();
        admin.net.sendChat("/continuum pond");
        admin.digs = admin.pours = 0;
        auto statuesIn = [&]() {
            int carved = 0;
            for (const auto& o : admin.ours) {
                const auto found = admin.sculpts.find(o.first);
                carved += o.second.asset == "statue" && found != admin.sculpts.end() && !found->second.empty() ? 1 : 0;
            }
            return carved;
        };
        const bool all = until(admin, 20.0, [&] { return admin.ours.size() >= plan.pieces.size() && admin.signs.size() >= signsPlanned && statuesIn() >= statuesPlanned; });
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        until(admin, 1.0, [] { return false; });
        for (const std::string& line : admin.heard) std::printf("    server: %s\n", line.c_str());
        check(all, "every piece of the pond came, the continuum owner's (" + std::to_string(admin.ours.size()) + "/" + std::to_string(plan.pieces.size()) + ", "
                       + std::to_string(static_cast<int>(seconds * 1000.0)) + " ms)");
        check(admin.signs.size() >= signsPlanned, "its signs are written (" + std::to_string(admin.signs.size()) + "/" + std::to_string(signsPlanned) + ")");
        bool notice = false;
        for (const auto& s : admin.signs) notice = notice || s.second.find("Catch and keep") != std::string::npos;
        if (!notice) {
            for (const auto& s : admin.signs) std::printf("      sign %u: %s\n", s.first, s.second.c_str());
        }
        check(notice, "the pond's notice is on its sign");
        check(statuesIn() == statuesPlanned, "its creatures, keeper and plants are statues with their cells (" + std::to_string(statuesIn()) + " statues for " + std::to_string(plan.statues) + " objects)");
        check(admin.digs > 0 && admin.pours > 0, "its ponds are dug and filled with water (" + std::to_string(admin.digs) + " digs, " + std::to_string(admin.pours) + " pours)");
        // The water, once it has found its level: deep in each pond's middle, over the lilies' shelf, none of it out over the
        // bank (the server measures it where it is: /continuum ponds, a report for each pond in the plan's order).
        std::vector<const Continuum::Earthwork*> pondWorks;
        for (const Continuum::Earthwork& e : plan.earth) {
            if (e.kind == Continuum::Earthwork::Kind::Pond) pondWorks.push_back(&e);
        }
        struct Measured {
            float level = 0.0f, middle = 0.0f, shelf = 0.0f;
            int wet = -1;
        };
        std::vector<Measured> measured;
        auto ponds = [&]() {
            admin.heard.clear();
            say("/continuum ponds");
            until(admin, 2.0, [&] { return admin.heardWith("pond 1:"); });
            measured.clear();
            for (const std::string& line : admin.heard) {
                for (size_t n = 1; n <= pondWorks.size(); n++) {
                    const std::string tag = "pond " + std::to_string(n) + ": level ";
                    const size_t at = line.find(tag);
                    if (at == std::string::npos) continue;
                    Measured m;
                    int samples = 0;
                    if (std::sscanf(line.c_str() + at + tag.size(), "%f, middle %f m deep, shelf %f m, %d/%d", &m.level, &m.middle, &m.shelf, &m.wet, &samples) == 5) measured.push_back(m);
                }
                if (!measured.empty()) return line;
            }
            return std::string();
        };
        auto deepEnough = [&]() {
            if (measured.size() != pondWorks.size()) return false;
            for (const Measured& m : measured) {
                if (m.middle < Continuum::PondDepth - 0.3 || m.shelf < Continuum::PondShelf - 0.15) return false;
            }
            return true;
        };
        std::string report;
        for (int wait = 0; wait < 20 && !deepEnough(); wait++) {
            report = ponds();
            if (!deepEnough()) until(admin, 2.0, [] { return false; });
        }
        until(admin, 6.0, [] { return false; });
        report = ponds();
        std::printf("    server: %s\n", report.c_str());
        bool deep = measured.size() == pondWorks.size(), shelfWet = deep, dry = deep;
        std::string depths;
        for (const Measured& m : measured) {
            deep = deep && m.middle > Continuum::PondDepth - 0.3;
            shelfWet = shelfWet && m.shelf > Continuum::PondShelf - 0.15;
            dry = dry && m.wet == 0;
            depths += (depths.empty() ? "" : ", ") + std::to_string(m.middle).substr(0, 4) + " m";
        }
        check(deep, "the ponds are deep: " + depths + " of water in their middles");
        check(shelfWet, "their shelves are under water, where the lilies stand");
        check(dry, "and none of it runs out over their banks");
        // Where the rest stands: on the ground (as generated: nothing dug there), what is over a pond floating on its water.
        const std::vector<std::vector<size_t>> waters = Continuum::waters(plan);
        int grounded = 0, onLand = 0, floating = 0, overWater = 0;
        for (const auto& o : admin.ours) {
            if (o.second.asset == "statue") continue;
            const Building::Asset* asset = Building::findAsset(o.second.asset);
            const double foot = o.second.position.y - (asset ? asset->size.y * 0.5 : 0.0);
            const double px = o.second.position.x - ox, pz = o.second.position.z - oz;
            bool near = false;
            for (const auto& water : waters) near = near || Continuum::waterEdgeAt(plan, water, px, pz) < 7.0;
            int in = -1;
            for (size_t n = 0; n < pondWorks.size(); n++) {
                const double depth = Continuum::pondFloorAt(pondWorks[n]->radius, std::hypot(px - pondWorks[n]->x, pz - pondWorks[n]->z));
                if (!std::isnan(depth) && depth > 0.08) in = static_cast<int>(n);
            }
            if (in >= 0 && static_cast<size_t>(in) < measured.size()) {
                overWater++;
                const float level = measured[static_cast<size_t>(in)].level;
                // (On the water, or on the bank where it comes up out of it.)
                if (foot > level - 0.1 && foot < level + Continuum::PondBank + 0.25) floating++;
                else std::printf("      %s at %.2f, %.2f: its foot %.2f, the water %.2f\n", o.second.asset.c_str(), px, pz, foot, level);
            } else if (!near) {
                onLand++;
                const float ground = field.groundHeight(o.second.position.x, o.second.position.z, static_cast<float>(o.second.position.y) + 5.0f);
                if (std::fabs(foot - ground) < 0.6) grounded++;
            }
        }
        check(grounded * 10 >= onLand * 9, "nine in ten pieces away from the water stand on the ground (" + std::to_string(grounded) + " of " + std::to_string(onLand) + ")");
        check(overWater >= 5 && floating == overWater, "what is over a pond floats on it: the dock's planks, the lanterns (" + std::to_string(floating) + " of " + std::to_string(overWater) + ")");

        // The pond's koi: Hiili's own, swimming in it (animals the server tells of, not statues), of the kinds the record
        // names.
        std::set<int> koiKinds;
        int koiSwimming = 0;
        // (Until the server has told of them all: its animals come a few at a time.)
        until(admin, 10.0, [&] {
            int seen = 0;
            for (const Net::ChickenEntry& animal : admin.net.getChickens()) seen += animal.species == Net::Species::Koi ? 1 : 0;
            return seen >= 5;
        });
        for (const Net::ChickenEntry& animal : admin.net.getChickens()) {
            if (animal.species != Net::Species::Koi) continue;
            bool inPond = false;
            for (const Continuum::Earthwork* w : pondWorks) inPond = inPond || std::hypot(animal.position.x - ox - w->x, animal.position.z - oz - w->z) < w->radius;
            if (!inPond) {
                std::printf("      a koi at %.1f, %.1f, %.1f: not in a pond\n", animal.position.x - ox, animal.position.y, animal.position.z - oz);
                continue;
            }
            koiSwimming++;
            koiKinds.insert(animal.growth & 15);
        }
        check(koiSwimming == 5, "five koi swim in the pond (" + std::to_string(koiSwimming) + ")");
        check(koiKinds.count(0) && koiKinds.count(2) && koiKinds.count(3), "a kohaku, a showa and an ogon among them");
        // A rod cast onto the biggest pond from its bank: the float lands (poured water is fishable, as a lake).
        if (!pondWorks.empty()) {
            const Continuum::Earthwork* big = pondWorks.front();
            for (const Continuum::Earthwork* w : pondWorks) big = w->radius > big->radius ? w : big;
            const double bankX = ox + big->x + Continuum::rimAt(*big, big->x + 1.0, big->z) + 2.0, bankZ = oz + big->z;
            say("/give fishing rod");
            say("/tp " + std::to_string(bankX) + " " + std::to_string(bankZ));
            until(admin, 3.0, [] { return false; });
            admin.fish.clear();
            admin.net.sendFish(Net::FishMessage::Cast, glm::dvec3(ox + big->x, 0.0, oz + big->z), 0);
            until(admin, 3.0, [&] { return !admin.fish.empty(); });
            const bool landed = !admin.fish.empty() && admin.fish.front().action == Net::FishMessage::Cast;
            check(landed, "a rod cast from the bank lands its float on the pond" + std::string(landed ? "" : admin.fish.empty() ? " (no answer)" : " (refused)"));
            admin.net.sendFish(Net::FishMessage::Reel, glm::dvec3(0.0), 0);
            until(admin, 1.0, [] { return false; });
        }
        if (buildOnly) {
            admin.net.disconnect();
            std::printf("\n%s (the pond is left standing)\n", failures == 0 ? "all ok" : (std::to_string(failures) + " FAILED").c_str());
            return failures == 0 ? 0 : 1;
        }
        // A player who is no admin can't take it down (its pieces and statues would be things for nothing).
        {
            Seen guest;
            bool in = false;
            for (bool registering : {true, false}) {
                try {
                    guest.net.connect(host, static_cast<uint16_t>(port), "ContinuumGuest", "guest-pass-1", registering, 20000101, 15.0);
                    in = true;
                    break;
                } catch (const std::exception&) {
                }
            }
            check(in, "a guest (no admin) comes in");
            if (in) {
                uint32_t bench = 0, statue = 0;
                for (const auto& o : admin.ours) {
                    if (o.second.asset == "bench_oak") bench = o.first;
                    if (o.second.asset == "statue") statue = o.first;
                }
                until(guest, 1.0, [] { return false; });
                const uint32_t a = guest.net.sendRemove(bench), b = guest.net.sendRemove(statue);
                const bool refused = until(guest, 4.0, [&] { return guest.rejected.count(a) && guest.rejected.count(b); });
                check(refused && guest.rejected[a] == static_cast<uint8_t>(Building::Result::NotRemovable) && guest.rejected[b] == static_cast<uint8_t>(Building::Result::NotRemovable),
                      "the guest can't take down its bench or a statue");
                guest.net.disconnect();
            }
        }

        admin.heard.clear();
        say("/continuum roll pond-catch seed-1");
        check(until(admin, 3.0, [&] { return admin.heardWith("Showa, 22 cm"); }), "/continuum roll pond-catch seed-1 is a 22 cm Showa, as in every game");
        admin.heard.clear();
        say("/continuum load ../world");
        check(until(admin, 3.0, [&] { return admin.heardWith("a-z, 0-9 and -"); }), "/continuum load reads nothing outside its folder");

        // (Back at the pond first: the wildlife there may have killed the admin meanwhile, and a player far away hears
        // nothing of it.)
        say("/tp " + std::to_string(spot.x) + " " + std::to_string(spot.y));
        until(admin, 6.0, [&] { const glm::dvec3 at = admin.net.ownServerTransform().position; return glm::distance(glm::dvec2(at.x, at.z), spot) < 2.0; });
        until(admin, 2.0, [] { return false; });
        admin.removed.clear();
        admin.digs = admin.pours = 0;
        const size_t built = admin.ours.size();
        say("/continuum clear");
        const auto clearing = std::chrono::steady_clock::now();
        const bool cleared = until(admin, 30.0, [&] { return admin.ours.empty() && admin.removed.size() >= built; });
        check(cleared, "/continuum clear takes every piece down (" + std::to_string(admin.removed.size()) + ", " + std::to_string(static_cast<int>(std::chrono::duration<double>(std::chrono::steady_clock::now() - clearing).count() * 1000.0)) + " ms)");
        until(admin, 2.0, [] { return false; });
        check(admin.digs > 0 && admin.pours > 0, "and puts the ground back, the water out of its ponds");
        if (publish) {
            livePublish(admin, name, field, spot, say);
            // Hiili's own world, as another game reads it from Walrus, built back here: its statues exactly as carved.
            admin.ours.clear();
            admin.heard.clear();
            say("/continuum load hiili");
            const bool built = until(admin, 240.0, [&] { return admin.heardWith("Built \"Hiili\"") || admin.heardWith("failed"); });
            until(admin, 2.0, [] { return false; });
            for (const std::string& line : admin.heard) std::printf("    server: %s\n", line.c_str());
            const Sculpt::Carried sample = sampleSculpture();
            int exact = 0, statues = 0, pieces = 0;
            for (const auto& o : admin.ours) {
                if (o.second.asset == "statue") {
                    statues++;
                    const auto found = admin.sculpts.find(o.first);
                    exact += found != admin.sculpts.end() && found->second.cells == sample.block.cells ? 1 : 0;
                } else if (o.second.asset.find('_') != std::string::npos) {
                    pieces++;
                }
            }
            check(built && statues == 3 && exact == 3, "/continuum load hiili builds this server's own world from Walrus: its 3 statues exactly as carved (" + std::to_string(exact) + ")");
            check(pieces >= 270, "and its wood pieces as themselves, boats left out (" + std::to_string(pieces) + ")");
            say("/continuum clear");
            check(until(admin, 10.0, [&] { return admin.ours.empty(); }), "/continuum clear takes it down");
        }
        if (!refs.empty()) liveRefs(admin, say, refs);
        admin.net.disconnect();
        std::printf("\n%s\n", failures == 0 ? "all ok" : (std::to_string(failures) + " FAILED").c_str());
        return failures == 0 ? 0 : 1;
    }
}

int main(int argc, char** argv) {
    if (argc >= 6 && std::string(argv[1]) == "--server") {
        bool publish = false;
        std::string refs;
        for (int i = 6; i < argc; i++) {
            if (std::string(argv[i]) == "--publish") publish = true;
            if (std::string(argv[i]) == "--build-only") buildOnly = true;
            if (std::string(argv[i]) == "--refs" && i + 1 < argc) refs = argv[++i];
            if (std::string(argv[i]) == "--run" && i + 1 < argc) runRef = argv[++i];
            if (std::string(argv[i]) == "--beasts") beastsOnly = true;
        }
        return live(argv[2], std::atoi(argv[3]), argv[4], argv[5], publish, refs);
    }
    if (argc >= 3 && std::string(argv[1]) == "--sample-line") {
        // As PlacedObjects writes a carried sculpture (statue-item <place> <behaviour 1> <behaviour 2> <name> <runs> <player>).
        const int count = argc >= 4 ? std::max(1, std::min(8, std::atoi(argv[3]))) : 1;
        const Sculpt::Carried sample = sampleSculpture();
        for (int i = 0; i < count; i++) {
            std::printf("statue-item %d %d %d Little_lighthouse_%d %s %s\n", i, sample.state.behaviors[0], sample.state.behaviors[1], i + 1, Sculpt::encode(sample.block).c_str(), argv[2]);
        }
        return 0;
    }
    std::string kit = "tools/continuum", out;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--kit" && i + 1 < argc) kit = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
    }
    std::printf("Continuum conformance kit (%s)\n", kit.c_str());
    runHash(kit);
    runRoll(kit);
    runValidate(kit);
    runLicense(kit);
    runEncounter();
    for (const char* s : {"ed25519", "witness-message", "takeout"}) std::printf("skip  %s: not needed to show worlds or publish Hiili's own\n", s);
    runPond(kit, out);
    runObjects(kit, out);
    runWorld(out);
    std::printf("\n%s\n", failures == 0 ? "all ok" : (std::to_string(failures) + " FAILED").c_str());
    return failures == 0 ? 0 : 1;
}
