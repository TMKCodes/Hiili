#include "skillguide.hpp"

#include "Game/beasts.hpp"
#include "Game/breeding.hpp"
#include "Game/chickens.hpp"
#include "Game/combat.hpp"
#include "Game/cooking.hpp"
#include "Game/crafting.hpp"
#include "Game/farming.hpp"
#include "Game/fishing.hpp"
#include "Game/gems.hpp"
#include "Game/herblore.hpp"
#include "Game/jewellery.hpp"
#include "Game/sculpt.hpp"
#include "Game/sorcery.hpp"
#include "Game/world.hpp"
#include "Net/protocol.hpp"
#include "Terrain/terrain.hpp"
#include "Terrain/trees.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace Tomulo {
    namespace SkillGuide {
        std::vector<Entry> entries(Skills::Skill skill) {
            std::set<std::pair<int, std::string>> found;
            auto add = [&](int level, const std::string& text) { found.insert({std::clamp(level, 1, Skills::MaxLevel), text}); };
            using Terrain::ItemKind;
            // The archer's or the mage's armour sets, a whole set's bonuses (Combat::gearAccuracy, gearDamage).
            auto gearSets = [&](int style) {
                for (int metal = Terrain::FirstGearMaterial; metal < Terrain::ArmourMaterialKinds; metal++) {
                    if (Combat::gearStyle(metal) != style) continue;
                    Combat::Worn set;
                    for (int piece = 0; piece < Terrain::ArmourPieces; piece++) set.metal[piece] = metal;
                    std::string name = Terrain::lootName(Terrain::lootOf(Combat::armourItem(metal, Combat::Boots)));
                    name = name.substr(0, name.size() - 6);
                    const bool dropped = metal == Combat::Wyrmhide || metal == Combat::Stormstalker || metal == Combat::Voidweave || metal == Combat::Starfall;
                    add(Combat::armourLevel(metal), "Wear the " + name + " set: +" + std::to_string(Combat::gearAccuracy(set, style)) + " accuracy, +"
                                                        + std::to_string(static_cast<int>(std::lround((Combat::gearDamage(set, style) - 1.0f) * 100.0f))) + "% damage, "
                                                        + std::to_string(static_cast<int>(std::lround(Combat::protection(set) * 100.0f))) + "% protection (Defence "
                                                        + std::to_string(Combat::armourLevel(metal)) + (dropped ? "; dropped by level 300+ beasts)" : "; crafted)"));
                }
            };
            // Everything made at a crafting table, by what it trains (Smithing, Fletching, Herblore, Crafting).
            const std::vector<Crafting::Recipe>& recipes = Crafting::recipes();
            for (size_t i = 0; i < recipes.size(); i++) {
                const Crafting::Training& made = Crafting::training(static_cast<int>(i));
                if (made.skill == skill) {
                    add(made.level, "Make " + recipes[i].displayName);
                }
            }
            switch (skill) {
                case Skills::Crafting:
                    for (int gem = 0; gem < Terrain::GemKinds; gem++) {
                        add(Gems::cutLevel(gem), std::string("Cut ") + Terrain::lootName(Terrain::FirstUncutGemLoot + gem));
                    }
                    break;
                case Skills::Cooking:
                    for (int loot = 0; loot < Terrain::LootKinds; loot++) {
                        const int cooked = Cooking::cookedOf(loot);
                        if (cooked < 0) continue;
                        const int heals = static_cast<int>(std::lround(Skills::hitpoints(Cooking::healthOf(cooked))));
                        add(Cooking::cookLevel(loot), std::string("Cook ") + Terrain::lootName(loot) + " (heals " + std::to_string(heals) + ")");
                    }
                    break;
                case Skills::Magic:
                    for (int spell = 0; spell < Sorcery::SpellCount; spell++) {
                        add(Sorcery::level(spell), std::string("Cast ") + Sorcery::spellName(spell));
                    }
                    gearSets(Combat::MageGear);
                    break;
                case Skills::Attack:
                    for (int loot = 0; loot < Terrain::LootKinds; loot++) {
                        int type = 0, material = 0;
                        const ItemKind kind = Terrain::lootItem(loot);
                        if (Combat::weaponOf(kind, type, material)) {
                            add(Combat::weaponLevel(material), "Wield " + Crafting::kindName(kind) + (Combat::bossMetal(material) ? " (dropped by level 300+ beasts)" : ""));
                        }
                    }
                    break;
                case Skills::Defence:
                    for (int loot = 0; loot < Terrain::LootKinds; loot++) {
                        int metal = 0, piece = 0;
                        const ItemKind kind = Terrain::lootItem(loot);
                        if (Combat::armourOf(kind, metal, piece) && !Combat::costume(metal)) {
                            const bool dropped = Combat::bossMetal(metal) || metal == Combat::Wyrmhide || metal == Combat::Stormstalker || metal == Combat::Voidweave || metal == Combat::Starfall;
                            add(Combat::armourLevel(metal), "Wear " + Crafting::kindName(kind) + " (" + Combat::armourStats(metal, piece).substr(9) + ")" + (dropped ? " (dropped by level 300+ beasts)" : ""));
                        }
                    }
                    break;
                case Skills::Ranged:
                    for (int tier = 0; tier < Combat::BowTiers; tier++) {
                        add(Combat::bowLevel(tier), "Shoot the " + Crafting::kindName(Combat::bowItem(tier)));
                    }
                    for (int tier = 1; tier < Combat::ArrowTiers; tier++) {
                        add(Combat::arrowLevel(tier), "Shoot " + Crafting::kindName(Combat::arrowItem(tier)) + " (x" + std::to_string(Combat::arrowTierDamage(tier)).substr(0, 4) + " damage)");
                    }
                    gearSets(Combat::ArcherGear);
                    break;
                case Skills::Mining:
                    for (int material = 1; material < Terrain::MaterialCount; material++) {
                        const int need = Terrain::miningLevelNeeded(static_cast<uint8_t>(material));
                        if (need > 1 || material == Terrain::Rock) {
                            add(need, std::string("Mine ") + Terrain::materialName(static_cast<uint8_t>(material)));
                        }
                    }
                    break;
                case Skills::Woodcutting:
                    for (int kind = 0; kind < Terrain::Trees::KindCount; kind++) {
                        add(Terrain::Trees::levelNeeded(static_cast<uint8_t>(kind)), std::string("Chop ") + Terrain::woodName(kind) + " trees");
                    }
                    break;
                case Skills::Fishing:
                    // Every rod at the level it takes to cast, and how much more often a rare fish bites on it.
                    for (int tier = 0; tier < Fishing::RodTiers; tier++) {
                        const int rare = static_cast<int>(std::lround((Fishing::rodChance(tier, Fishing::Rare) - 1.0f) * 100.0f));
                        add(Fishing::rodLevel(tier), "Cast the " + Crafting::kindName(Fishing::rodItem(tier)) + (tier > 0 ? " (rare fish +" + std::to_string(rare) + "%)" : ""));
                    }
                    break;
                case Skills::Farming:
                    for (int seed = 0; seed < Farming::SeedKinds; seed++) {
                        add(Farming::levelNeeded(seed), std::string("Plant ") + Farming::seedName(seed));
                    }
                    break;
                case Skills::Sculpting:
                    add(Sculpt::FreeChiselLevel, "Sculpt straight on the ground, and shape statues where they stand");
                    break;
                case Skills::Sailing:
                    // The boats by the level it takes to take one out, and the woods by the level that gives all their speed.
                    add(World::boatSpec(World::BoatKind::Rowboat).level, "Row a boat");
                    add(World::boatSpec(World::BoatKind::Skiff).level, "Row a fishing skiff (fish bite sooner from it)");
                    add(World::boatSpec(World::BoatKind::Sloop).level, "Sail a sloop (the wind drives it)");
                    add(World::boatSpec(World::BoatKind::Longship).level, "Steer a longship (its crew pull the oars)");
                    add(World::boatSpec(World::BoatKind::Brigantine).level, "Sail a brigantine (three cannons a side)");
                    add(World::boatSpec(World::BoatKind::Galleon).level, "Sail a galleon (five cannons a side)");
                    add(World::boatSpec(World::BoatKind::ManOfWar).level, "Sail a man-of-war (seven cannons a side)");
                    add(World::boatSpec(World::BoatKind::FlyingShip).level, "Fly a flying ship (it sails the air: Space climbs, Ctrl comes down)");
                    for (int wood = 0; wood < Terrain::WoodKinds; wood++) {
                        const int needed = Terrain::Trees::levelNeeded(static_cast<uint8_t>(wood));
                        if (needed > 1) {
                            add(needed, std::string("All the speed of a ") + Terrain::woodName(wood) + " boat");
                        }
                    }
                    break;
                case Skills::Breeding:
                    // Every kind a wooden tag goes on, at the level it takes to tag and to breed.
                    for (int species = 0; species < Beasts::FirstSpecies + Beasts::Count; species++) {
                        const int level = Breeding::levelFor(static_cast<uint8_t>(species));
                        if (level > 0) {
                            add(level, std::string("Tag and breed ") + Chickens::speciesName(static_cast<uint8_t>(species)));
                        }
                    }
                    break;
                case Skills::Hitpoints:
                    for (int level = 10; level <= Skills::MaxLevel; level += 10) {
                        add(level, std::to_string(Skills::maxHitpoints(level)) + " hit points");
                    }
                    // The animals and beasts by their combat level: a fair fight about there.
                    for (int species = 0; species < Beasts::FirstSpecies + Beasts::Count; species++) {
                        const int level = Net::combatLevel(static_cast<uint8_t>(species));
                        if (level >= 2) {
                            add(std::min(level, Skills::MaxLevel), std::string("Fight ") + Chickens::speciesName(static_cast<uint8_t>(species)) + " (level "
                                                                       + std::to_string(level) + ")");
                        }
                    }
                    break;
                default: break;
            }
            std::vector<Entry> out;
            for (const auto& item : found) out.push_back({item.first, item.second});
            return out;
        }

        const char* note(Skills::Skill skill) {
            switch (skill) {
                case Skills::Attack: return "Lands more melee blows (accurate style). Gates the weapons.";
                case Skills::Strength: return "Makes every melee blow harder (aggressive style). Nothing is gated.";
                case Skills::Defence: return "Less of every hit lands (defensive style). Gates the armour.";
                case Skills::Hitpoints: return "10 hit points a level. Creatures by combat level.";
                case Skills::Ranged: return "Arrows land more often and harder. Gates the bows.";
                case Skills::Magic: return "Spells land more often and harder. Gates spells.";
                case Skills::Mining: return "Gates the ores a pickaxe breaks.";
                case Skills::Smithing: return "Bars, arms, armour and tools at a crafting table.";
                case Skills::Woodcutting: return "Gates the trees an axe chops.";
                case Skills::Fletching: return "Bows, arrows and wooden gear at a crafting table.";
                case Skills::Fishing: return "Rarer fish bite more often as it rises. Gates the rods.";
                case Skills::Cooking: return "Better meat needs a level; burns less as it rises.";
                case Skills::Herblore: return "Potions at a crafting table from herbs.";
                case Skills::Farming: return "Gates the seeds you can plant.";
                case Skills::Crafting: return "Everything else made at a table, and cutting gems.";
                case Skills::Construction: return "Placing built wood pieces trains it. Nothing is gated.";
                case Skills::Sculpting: return "Carving at a sculpting table trains it; works the chisel faster.";
                case Skills::Sailing: return "Rowing, sailing and cannon hits train it. Gates the ships.";
                case Skills::Breeding: return "[E] tags animals. Pairs breed at dawn; mixed ones: hybrids";
                default: return "";
            }
        }
    }
}
