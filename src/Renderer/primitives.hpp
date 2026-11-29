#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <cmath>

#include <glm/glm.hpp>

#include "Game/appearance.hpp"
#include "vertexbuffer.hpp"

namespace Tomulo {
    // Procedurally generated meshes.
    class Primitives {
        public:
            // Flat square on the XZ plane centered at the origin, facing +Y.
            // The texture repeats uvRepeat times along each side.
            static void plane(float size, float uvRepeat, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Simple blocky character built from boxes: legs, shoes, torso, arms, head and nose.
            // About 1.86 units tall, origin between the feet, facing +X (the nose points there).
            // UVs expect a player atlas texture (see tools/generate_player_textures.py): the face
            // quadrant on the head's front, flat color quadrants everywhere else.
            static void humanoid(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Unit square on the XY plane facing +Z, UVs 0-1, without normals so it is drawn unlit
            // (hotbar slot backgrounds).
            static void flatQuad(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Same, showing one cell of a texture split into `cells` equal columns (HUD digits).
            static void flatQuadCell(int cell, int cells, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // The parts of the animated player body, each with its origin at the joint it turns around
            // (neck, hip, shoulder, hip) so a part is turned by rotating the object. Same size and
            // facing (+X) as humanoid(). UVs expect the 4 x 4 cell atlas of
            // tools/generate_player_textures.py.
            // Appends an axis-aligned box to a mesh: UVs sample a small area around uv (spread, in texture
            // units) and the vertex color tints the texture.
            static void coloredBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 center, glm::vec3 size, glm::vec2 uv, float spread, glm::vec3 tint);
            // PlayerArm and PlayerLeg are the upper arm and the thigh, or on a far mesh the whole limb in one piece, straight.
            // PlayerForearm and PlayerShin (near only) have their origins at the elbow and the knee, where they turn.
            // PlayerGripForearm is the forearm with its hand closed round what it holds (a fist, for the middle at ForearmLength below the
            // elbow, a handle passing through it along x).
            enum PlayerPart { PlayerHead = 0, PlayerTorso = 1, PlayerArm = 2, PlayerLeg = 3, PlayerForearm = 4, PlayerShin = 5, PlayerGripForearm = 6,
                              PlayerAnkleShin = 7, PlayerFoot = 8 };
            // A player's near leg ends in an ankle: PlayerAnkleShin is the shin down to it (the origin at the knee, the boot's top
            // ending in a ball) and PlayerFoot the boot below it (the origin at the ankle, in a ball of the same size, so it turns
            // there with no gap). PlayerShin is both in one piece (a far leg, a person's), straight.
            static constexpr float ShinToAnkle = 0.32f;
            // The ankle is this far behind the shin's own line (the line the boot comes down).
            static constexpr float AnkleBack = 0.012f;
            // The bones (meters): shoulder to elbow, elbow to where the hand grips, hip to knee, knee to the sole.
            static constexpr float UpperArmLength = 0.31f;
            static constexpr float ForearmLength = 0.31f;
            static constexpr float ThighLength = 0.37f;
            static constexpr float ShinLength = 0.39f;
            // What armourOnPart covers beyond the PlayerParts: a far mesh's whole limb.
            static constexpr int ArmourWholeArm = 6;
            static constexpr int ArmourWholeLeg = 7;
            // The plates on a PlayerAnkleShin and on a PlayerFoot.
            static constexpr int ArmourOnAnkleShin = 10;
            static constexpr int ArmourOnFoot = 11;
            // One body part of a player with this look (textures/player_base.png tinted with its colours): rounded shapes round
            // those joints, the same size as ever. far: a mesh with a quarter of the triangles for a body a long way off, the
            // eyes and the fingers only in the face's cell and in one piece (Application::updateRigs).
            static void playerPart(PlayerPart part, const Tomulo::Appearance::Look& look, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool far = false);
            // How far to the side of the middle a body's shoulder joints are: what turns an arm, for whoever places the parts.
            static float playerShoulder(const Tomulo::Appearance::Look& look);
            // The arm seen in first person: the player's arm (origin at the shoulder, hanging down), mostly sleeve, which runs on far
            // past the shoulder so its end never shows, the cuff ending at 0.46 and the wrist below it.
            static void firstPersonArm(const Tomulo::Appearance::Look& look, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Its closed fist, an object of its own so it can turn round what it holds at the wrist: the origin where a handle goes
            // through it, along x (the thumb's side +x), the fingers toward -y and the wrist 0.17 toward +y. The right hand has the
            // back of the hand toward +z; the left one (left) is its mirror, the back toward -z.
            static void firstPersonFist(const Tomulo::Appearance::Look& look, bool left, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // The handle lies across the fist's palm on a slant, as in a real hand: from the base of the index finger (+x) toward
            // the heel of the hand, FistDiagonal off square to the hand (radians), the little finger curled further back than the
            // index. The handle in the mesh runs along (cos, -sin, 0).
            static constexpr float FistDiagonal = 0.52f;
            // How the fist turns for a handle along `handle` (its thumb side), the hand as close to toward `wrist` (the forearm,
            // toward the elbow) as the slant lets it: the columns are the mesh's x, y and z. A handle leaning FistDiagonal toward
            // the fingers leaves the hand straight on the forearm.
            static glm::mat3 fistTurn(const glm::vec3& handle, const glm::vec3& wrist) {
                const glm::vec3 h = glm::normalize(handle);
                const glm::vec3 square = glm::normalize(wrist - h * glm::dot(wrist, h));
                const float c = std::cos(FistDiagonal), s = std::sin(FistDiagonal);
                const glm::vec3 x = h * c + square * s, y = square * c - h * s;
                return glm::mat3(x, y, glm::cross(x, y));
            }
            // The handle an empty fist holds as if round one, so its hand stays straight on the forearm: square to it (across,
            // the thumb's side) leaned toward the fingers by the slant.
            static glm::vec3 emptyFistHandle(const glm::vec3& across, const glm::vec3& toFingers) {
                return across * std::cos(FistDiagonal) + toFingers * std::sin(FistDiagonal);
            }
            // Unit sphere seen from the inside (the sky): UVs are equirectangular for textures/sky.png
            // (u = azimuth from +X towards +Z, v from the zenith down), no normals so it is unlit.
            static void skyDome(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // The rain: thousands of quads, each a drop whose place in the box around the camera is computed in
            // shader.vert (a vertex colour with blue above 2.5 marks them).
            static void rainDrops(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A bolt of lightning 1 unit tall, its foot at the origin, with branches: ribbons that shader.vert turns to the camera and
            // gives their width (a vertex colour with blue below -0.5 marks them). The position is a point of its line, the normal the
            // way the line goes there, u the side of the ribbon; v fades it out at the top, red is how bright, green how thick.
            static void lightningBolt(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int shape);
            // Hotbar item models, about 0.36 units tall, centered at the origin. UVs expect the
            // item atlas textures/items.png (see tools/generate_build_textures.py): skin, wood, metal
            // and sleeve quadrants.
            // While one made with true lives, what a hand holds (the tools, the arms, the staff, the bow, the rod and the shield)
            // is built for a body far off (Application::updateRigs, "~" after the model's name as the body's far parts have):
            // about half the sides round and the sections along, the same shapes.
            struct FarItems {
                explicit FarItems(bool far);
                ~FarItems();
                FarItems(const FarItems&) = delete;
                FarItems& operator=(const FarItems&) = delete;
                private:
                    bool was;
            };
            static void hand(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void hammer(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void shovel(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // The leveller: a long handle and a wide, flat board with a metal edge across its foot.
            static void leveller(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // tier is a Terrain::ToolTier: the head is wood (same texture as the handle) at TierWood, plain stone-grey
            // at TierStone, and tinted like the matching ingot (Primitives::weapon's metal tint) above that.
            static void pickaxe(int tier, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Wooden handle, a metal head with the blade pointing to +X.
            static void axe(int tier, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A wooden handle with a metal ferrule and a flat metal blade pointing down (-Y).
            static void chisel(int tier, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Life in the water (Client/waterlife.hpp), in metres, on the white cell of the player atlas
            // (textures/player_base.png) with vertex colours. A fish faces +X, its middle at the origin: kind 0 a silvery
            // roach, 1 a golden carp, 2 a green pike. A lily pad lies flat round the origin (a flower on it, or not). Reeds
            // stand up from the origin (variant: which clump).
            // Kinds 0 to 9 are the fish of Game/fishing.hpp (roach, carp, pike, perch, bream, trout, eel, catfish, golden
            // carp, sturgeon); 10 is an old boot and 11 a pearl in a mussel shell (things the rod catches), and 12 the koi.
            static void fish(int kind, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // More life by the water: a dragonfly (variant: its colour, facing +X) and a glowing firefly.
            static void dragonfly(int variant, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void firefly(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Fishing (Game/fishing.hpp). The rod, on the item atlas like the tools: a cork handle with a reel from y -0.14
            // to 0, then a thin rod up to its tip at (0, 0.42, 0), in the colour of its wood (Terrain::Trees::Kind; -1 plain)
            // with its reel and guides in its metal's (as Primitives::weapon's; -1 plain). The float, on the player atlas: red over white, the
            // waterline at the origin. The line: a light box of 1 x 1 x 1 from y 0 to 1 (scaled along its length).
            // A rowed boat (World::rowBoat): the boat's hull without the oars lying in it (in the unit cube, like woodForm),
            // and one oar in meters, from its oarlock at the origin out along +Z (the client sweeps it while rowing).
            static void boatHull(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // The same for a boat of any kind (World::BoatKind's piece: Terrain::PieceBoat, PieceSkiff, PieceSloop, PieceLongship).
            // A sloop's has its mast but no boom or sail: those are boatSail.
            static void boatHullOf(int piece, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void boatOar(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A sloop's boom and its sail set, on the player atlas, in meters: the mast's foot at the hull's bottom is the origin,
            // the boom out along -X from the mast over a sitting helmsman's head, the sail up the mast from it.
            // The client turns it about the mast for the wind.
            static void boatSail(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A ship's square sails on one mast (Building::shipMasts), on the player atlas, in meters for a mast Building::ShipSailMast
            // high: its foot on the deck is the origin, the yards across along Z, the sails bellying toward +X (the bow). The client
            // scales it to each mast and braces it round for the wind.
            static void shipSail(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void fishingRod(int wood, int metal, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Arms (Game/combat.hpp; metal 0 copper, 1 iron, 2 gold). A sword on the item atlas like the tools, about 0.48
            // tall: the grip at the origin, the blade up along +Y. Armour on the white cell of the player atlas, tinted:
            // the plates over one body part (part as Primitives::PlayerPart, its origin and size; first and second: the
            // metals of the pieces on it, -1 for none: a leg carries the leggings and the boots), or a piece as an item
            // picture (about 0.36 across).
            // A melee weapon (Combat::WeaponType) of a material (a Combat::Metal, or Combat::StoneWeapon), the grip at the origin
            // and the business end up along +Y: a sword about 0.48 tall, a dagger 0.3, a spear 0.66 (its shaft also below the
            // hand), a warhammer 0.44 with its head across, along X.
            static void weapon(int type, int material, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Sorcery (Game/sorcery.hpp), on the item atlas: a staff with a cut gem (as Primitives::gem's kinds) at its head, held
            // in gold prongs. About 0.74 tall: the grip at the origin, the shaft 0.3 down and up along +Y, the gem at the top.
            static void staff(int gem, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Archery (Game/combat.hpp), on the item atlas. A bow drawn this far (0 to 1), about 0.52 tall: the grip at the
            // origin, the limbs up and down along Y, bent back toward -X (the archer), the string behind them pulled back
            // along -X as it is drawn, with an arrow on it (drawn above 0) pointing along +X; the limbs in the colour of its
            // wood (Terrain::Trees::Kind). An arrow in meters, the tip at the origin and the shaft back along -X
            // (Combat::ArrowLength); its picture, about 0.45 across on a slant.
            static void bow(float draw, int wood, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // tier: Combat::arrowItem's, its tip tinted (0 stone).
            static void arrow(bool icon, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int tier = 0);
            // A shield (Game/combat.hpp; kind 0 wooden, 1 iron) on the item atlas, in meters: about 0.62 tall and 0.5 wide in
            // the YZ plane, its face toward +X, the grip behind at the origin. Its picture: smaller, the face toward +Z.
            static void shield(int kind, bool icon, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void armourOnPart(int part, int first, int second, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void armourIcon(int metal, int piece, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // The coin (Terrain::CoinLoot), on the player texture: a little stack of gold coins, about 0.36 across.
            static void coinIcon(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Christmas's people (Game/christmas.hpp), round the head's origin as a helmet is: an elf's pointed green hat, and
            // Santa's white beard (his hat is the Santa hat's armour mesh, armourOnPart).
            static void elfHat(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void santaBeard(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // Santa's sled (on the player atlas, as the hats): pointing along +x, its runners on y = 0, its middle at x = z = 0,
            // 3.4 m long; a red body with a high back and a curled front on gold runners, a sack and presents in the back,
            // and the reindeer's traces running forward from its front to x = SantaSledTraces (the team's pairs stand along
            // them: SantaSledPairs, SantaSledPairSpacing, SantaSledPairSide).
            static void santaSled(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static constexpr float SantaSledFirstPair = 3.0f;
            static constexpr float SantaSledPairSpacing = 2.3f;
            static constexpr int SantaSledPairs = 2;
            static constexpr float SantaSledPairSide = 0.62f;
            static constexpr float SantaSledTraces = SantaSledFirstPair + SantaSledPairSpacing * (SantaSledPairs - 1) + 0.75f;
            // Jewellery (Game/jewellery.hpp), on the player texture: a ring (type 0) or a necklace (1) of silver (metal 0) or
            // gold (1), with a cut gem in it (as Primitives::gem's kinds; -1 none). Its picture, about 0.36 across; and as worn,
            // over the body part it is on (Primitives::PlayerPart's origins): the necklace round the torso's neck, a pendant
            // on the chest, and the ring round an arm's hand, its stone toward +X.
            static void jewellery(int metal, int type, int gem, bool worn, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // What goes in an empty equip slot, drawn faintly in it (slot as Net::EquipMessage::piece: helmet, chestplate,
            // leggings, boots, shield, ring, necklace): the piece's picture in one flat grey, on the player texture.
            static void slotHint(int slot, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void bobber(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void fishingLine(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // One strand of a stream of water poured from a bucket: a quad one unit wide (x, -0.5 to 0.5) and one long (y, 0
            // to 1) facing +z, seen from both sides, marked as falling water for shader.frag (u runs across it). Laid in a
            // chain from the bucket to the ground, each turned to the camera (Application::updatePourStreams).
            static void waterStrand(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void lilyPad(bool flower, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void reeds(int variant, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A wooden bucket with metal bands and a handle (hung from the top of the handle at y = 0.17), with what is in
            // it: 0 nothing, 1 water, 2 glowing lava. iron: the same pail in iron sheet, with a rolled rim and a wire bail.
            static void bucket(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int contents, bool iron = false);
            // A tongue of fire about one unit tall (centered at the origin), three blocks narrowing upwards from orange to a
            // pale tip, marked as a flame for shader.frag like the torch's (draw it with the player atlas): DigEffects::flames.
            // A lick of flame in the box -0.5 to 0.55 high, a unit wide: a leaning teardrop, yellow in the body and orange-red at
            // its tip. shape: which of them (they lean and bulge differently).
            static void flame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int shape = 0);
            // What a chicken drops: a raw drumstick (meat round the bone) and a feather, about 0.36 units tall, centered at the
            // origin. They sample the white cell of the player atlas (textures/player_base.png) and take their colours from the vertices.
            // Cooked (on a campfire, Game/cooking.hpp), the meat is browned.
            static void drumstick(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool cooked = false);
            static void feather(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // What a cow drops: a raw steak with a bone and a rim of fat, and a folded piece of leather.
            static void steak(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool cooked = false);
            static void leather(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // What the animals of the hotspots drop: a ball of wool, a bone (knobs at both ends) and a chunk of meat on the
            // bone (raw, or roasted brown on a campfire).
            // The ball of wool, off-white or dyed (the colour tints it).
            static void wool(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& tint = glm::vec3(1.0f));
            // A vial with dye in it (Game/dyeing.hpp), the dye of this colour.
            static void dyeVial(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& dye);
            static void bone(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void meat(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool cooked = false);
            // A unicorn's horn: a golden spiral narrowing to its tip, standing up.
            static void unicornHorn(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // What is made at a crafting table, drawn the same way: a stack of bricks, a pane of glass, two bars of a metal
            // (0 iron, 1 copper, 2 gold) and a torch.
            static void brick(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void glass(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void ingot(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int metal);
            static void torch(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A cut gem (Game/gems.hpp: 0 opal, 1 jade, 2 red topaz, 3 sapphire, 4 emerald, 5 ruby, 6 diamond, 7 amethyst,
            // 8 obsidian, 9 sunstone): a faceted stone with a bright glint.
            static void gem(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind);
            // The same gem uncut, as mining finds it: a rough, dull lump of the stone with grey rock still on it.
            static void uncutGem(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind);
            // Herblore (Game/herblore.hpp): a sprig of a herb (0 yarrow, 1 chamomile, 2 mugwort, 3 comfrey, 4 snapdragon), or 5
            // the herbal poultice, a pad of wool with green in it; and a glass vial, empty (0) or with a potion (1 to 5).
            static void herb(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind);
            static void vial(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind);
            // A wooden tag on a loop of wool cord (Game/breeding.hpp): a flat board with a hole at its top.
            static void woodenTag(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A ship's cannon on its carriage (Terrain::CannonLoot), a heap of cannon shot (CannonShotLoot), and one ball in flight
            // (15 cm across), on the player atlas.
            static void cannonItem(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void cannonShot(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void cannonBall(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A wild herb plant standing on the ground (its foot at y = 0, about 0.4 m tall): sprigs of the herb (0 to 4, as
            // herb) round a clump, flowers on top; 5 a picked one, a low green stub growing back.
            static void herbPlant(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind);
            // A campfire filling the unit cube (Game/cooking.hpp): a ring of stones, logs leaning in over the ashes and a flame,
            // on the white cell of the player atlas with vertex colours.
            static void campfire(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A stove filling the unit cube: a dark iron body on short legs, a hob with two rings on top, a stove pipe at the
            // back and a fire glowing behind the door's grate (front, +Z).
            static void stove(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A rope filling the unit cube (Building::RopeAsset scales it to its box): a hemp line twisted all the way down, a
            // knot round what it is tied to at the top and a knot at its end. ropeCoil: the rope in the bag, coiled up.
            static void rope(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void ropeCoil(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A wind pennant (a ship's or a sloop's, at its masthead): a short staff standing on the origin and a long tapering
            // streamer flying from it toward +X, in red and white bands, waving: frame (0 to 7) is a step of its flutter, so the
            // client swaps between eight models instead of remaking one.
            static void windPennant(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int frame);
            // The raid's furnishings (Building::RaidBones and the rest), each filling the unit cube: "bones" (a heap of bones
            // and skulls), "cage" (a floor cage, a skeleton inside), "hanging_cage" (a round cage on a chain), "banner" (a
            // crimson and black banner on a bar, a gold sigil), "debris" (a broken crate, its boards about) and "chest" (the
            // big ornate raid chest, dark wood bound in gold).
            static void raidObject(const std::string& kind, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A workbench filling the unit cube: a thick top, legs, a shelf and a vise. The asset scales it by
            // (1, 0.9, 0.6), so the depth of each piece is already fatter here and comes out square.
            // UVs expect textures/crafting_table.png: oak planks on the left, brushed steel on the right.
            static void craftingTable(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A crafted wooden piece fitted to the unit cube. form is Terrain::WoodPiece. The texture is that wood's picture.
            // turned is for a roof board placed upside down (Building::sceneModel): the same shape, its ends' grain
            // mapped the other way so that, once turned, it reads the same as the upright boards beside it.
            static void woodForm(int form, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, bool turned = false);
            // A roof board in the unit cube: planks slope up toward local +Z, from the bottom of the box at -Z to the
            // top at +Z. The gable end is one board for a house of that width (3 or 11): local X runs eave to eave,
            // local Y from the wall top to the peak, local Z is the thickness.
            static void roof(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void gable(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static void gableEnd(int width, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // A placed door is drawn in two parts: the frame (posts and header, in the door's unit cube) and the leaf (its own
            // unit cube, scaled to the leaf's size and turned around its hinge by the client). woodForm's door is both, closed.
            // join (Building::DoorJoin): half of a double door, no post on that side.
            static void doorFrame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, uint8_t join = 0);
            static void doorLeaf(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // The glass of a placed window: one sheet in the opening of woodForm's window, in the same unit cube. The client
            // draws it as its own see-through object (GameObject::veil); u is marked for shader.frag (4096 to 8192).
            static void windowGlass(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // The size of a door's leaf (meters) for a door of the given size, and where its hinge axis is (from the door's
            // center, in the door's axes). Half of a double door (join) has its leaf reach to the middle, hinged on the
            // outer post: on +X when joined at -X (the client turns that leaf round, so it swings the same way).
            static glm::vec3 doorLeafSize(const glm::vec3& doorSize, uint8_t join = 0);
            static glm::vec3 doorHinge(const glm::vec3& doorSize, uint8_t join = 0);
            // A placed fence gate, drawn the same way as a door: a static frame (here just two posts, fence-height,
            // no header) and a leaf (two rails between them) that swings on a hinge at the client.
            static void gateFrame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, uint8_t join = 0);
            static void gateLeaf(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            static glm::vec3 gateLeafSize(const glm::vec3& gateSize, uint8_t join = 0);
            static glm::vec3 gateHinge(const glm::vec3& gateSize, uint8_t join = 0);
    };
}
