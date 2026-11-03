#include "chickenview.hpp"
#include "gait.hpp"
#include "hybrid.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include <glm/gtc/matrix_transform.hpp>

namespace Tomulo {
    namespace {
        // The parts of an animal that stands facing +X: where the middle of each is (x forward, y up, z to the side), its size,
        // and the texture.
        struct Part {
            glm::vec3 offset;
            glm::vec3 size;
            const char* texture;
            // Moves with the head when it pecks or grazes.
            bool head;
            // A leg: it swings with this sign (0 for the rest).
            int leg;
            // Part of the saddle: shown only on a ridden horse.
            bool saddle = false;
            // A leg's thigh (1) or shin (2), split by BeastShapes::withDetails to bend at the knee (0 the rest).
            unsigned char segment = 0;
            // Hidden while it is saddled: a detail that would stick up through the seat (saddleUp).
            bool bare = false;
        };
        struct SpeciesLook {
            const Part* parts;
            size_t count;
            // Height of the middle of the body, and half its width: the pivot and the height when it lies on its side.
            float pivot;
            float half;
            // How far the head goes down and forward when it pecks, how far legs swing, the length of a step (m), and the speed
            // that counts as walking.
            float peckDrop;
            float peckForward;
            float swing;
            float stepLength;
            float walkSpeed;
            // Where a strike or a ray finds it: the height of the middle and the radius.
            float aimHeight;
            float aimRadius;
        };
        const char* Feather = "textures/chicken_feather.png";
        const char* Comb = "textures/chicken_comb.png";
        const char* Beak = "textures/chicken_beak.png";
        const char* Eye = "textures/chicken_eye.png";
        const Part ChickenParts[] = {
            {{0.00f, 0.31f, 0.00f}, {0.40f, 0.27f, 0.27f}, Feather, false, 0},
            {{-0.24f, 0.40f, 0.00f}, {0.10f, 0.22f, 0.12f}, Feather, false, 0},
            {{-0.20f, 0.33f, 0.00f}, {0.12f, 0.12f, 0.20f}, Feather, false, 0},
            {{0.20f, 0.52f, 0.00f}, {0.13f, 0.17f, 0.12f}, Feather, true, 0},
            {{0.30f, 0.50f, 0.00f}, {0.08f, 0.05f, 0.06f}, Beak, true, 0},
            {{0.20f, 0.63f, 0.00f}, {0.09f, 0.06f, 0.035f}, Comb, true, 0},
            {{0.26f, 0.55f, 0.062f}, {0.03f, 0.03f, 0.02f}, Eye, true, 0},
            {{0.26f, 0.55f, -0.062f}, {0.03f, 0.03f, 0.02f}, Eye, true, 0},
            {{0.00f, 0.09f, 0.065f}, {0.035f, 0.18f, 0.035f}, Beak, false, 1},
            {{0.00f, 0.09f, -0.065f}, {0.035f, 0.18f, 0.035f}, Beak, false, -1},
            // Its wings, folded against its sides (a hybrid may have them: Hybrid::wing).
            {{-0.03f, 0.34f, 0.14f}, {0.26f, 0.15f, 0.03f}, Feather, false, 0},
            {{-0.03f, 0.34f, -0.14f}, {0.26f, 0.15f, 0.03f}, Feather, false, 0}
        };
        const char* Hide = "textures/cow_hide.png";
        const char* Dark = "textures/cow_dark.png";
        const char* Pink = "textures/cow_pink.png";
        const char* Horn = "textures/cow_horn.png";
        const Part CowParts[] = {
            {{0.00f, 0.95f, 0.00f}, {1.30f, 0.70f, 0.65f}, Hide, false, 0},
            {{0.30f, 0.54f, 0.00f}, {0.22f, 0.14f, 0.22f}, Pink, false, 0},
            {{0.82f, 1.12f, 0.00f}, {0.40f, 0.38f, 0.34f}, Hide, true, 0},
            {{1.04f, 1.04f, 0.00f}, {0.13f, 0.20f, 0.28f}, Pink, true, 0},
            {{0.78f, 1.38f, 0.15f}, {0.06f, 0.15f, 0.06f}, Horn, true, 0},
            {{0.78f, 1.38f, -0.15f}, {0.06f, 0.15f, 0.06f}, Horn, true, 0},
            {{0.74f, 1.26f, 0.24f}, {0.10f, 0.05f, 0.14f}, Dark, true, 0},
            {{0.74f, 1.26f, -0.24f}, {0.10f, 0.05f, 0.14f}, Dark, true, 0},
            {{0.99f, 1.20f, 0.15f}, {0.03f, 0.05f, 0.04f}, Eye, true, 0},
            {{0.99f, 1.20f, -0.15f}, {0.03f, 0.05f, 0.04f}, Eye, true, 0},
            {{-0.68f, 0.82f, 0.00f}, {0.06f, 0.55f, 0.06f}, Dark, false, 0},
            {{0.45f, 0.30f, 0.20f}, {0.17f, 0.60f, 0.17f}, Dark, false, 1},
            {{0.45f, 0.30f, -0.20f}, {0.17f, 0.60f, 0.17f}, Dark, false, -1},
            {{-0.45f, 0.30f, 0.20f}, {0.17f, 0.60f, 0.17f}, Dark, false, -1},
            {{-0.45f, 0.30f, -0.20f}, {0.17f, 0.60f, 0.17f}, Dark, false, 1},
            // The saddle of a ridden cow.
            {{0.00f, 1.325f, 0.00f}, {0.50f, 0.06f, 0.42f}, "textures/horse_saddle.png", false, 0, true},
            {{-0.20f, 1.38f, 0.00f}, {0.08f, 0.10f, 0.38f}, "textures/horse_saddle.png", false, 0, true},
            {{0.00f, 0.95f, 0.335f}, {0.10f, 0.72f, 0.02f}, "textures/horse_saddle.png", false, 0, true},
            {{0.00f, 0.95f, -0.335f}, {0.10f, 0.72f, 0.02f}, "textures/horse_saddle.png", false, 0, true},
            {{0.02f, 0.96f, 0.39f}, {0.10f, 0.03f, 0.10f}, "textures/horse_hoof.png", false, 0, true},
            {{0.02f, 0.96f, -0.39f}, {0.10f, 0.03f, 0.10f}, "textures/horse_hoof.png", false, 0, true}
        };
        // A mallard floating with its waterline at the position: when it stands still it dabbles (head under).
        const char* DuckBody = "textures/duck_body.png";
        const char* DuckHead = "textures/duck_head.png";
        const char* DuckWing = "textures/duck_wing.png";
        const Part DuckParts[] = {
            {{0.00f, 0.06f, 0.00f}, {0.34f, 0.14f, 0.20f}, DuckBody, false, 0},
            {{-0.19f, 0.10f, 0.00f}, {0.08f, 0.06f, 0.10f}, DuckBody, false, 0},
            {{-0.02f, 0.10f, 0.09f}, {0.22f, 0.07f, 0.03f}, DuckWing, false, 0},
            {{-0.02f, 0.10f, -0.09f}, {0.22f, 0.07f, 0.03f}, DuckWing, false, 0},
            {{0.12f, 0.16f, 0.00f}, {0.06f, 0.03f, 0.07f}, Feather, false, 0},
            {{0.15f, 0.22f, 0.00f}, {0.10f, 0.10f, 0.09f}, DuckHead, true, 0},
            {{0.23f, 0.20f, 0.00f}, {0.07f, 0.025f, 0.05f}, Beak, true, 0},
            {{0.19f, 0.235f, 0.047f}, {0.02f, 0.02f, 0.01f}, Eye, true, 0},
            {{0.19f, 0.235f, -0.047f}, {0.02f, 0.02f, 0.01f}, Eye, true, 0}
        };
        // A frog sitting, its feet at the position: it moves in hops.
        const char* FrogSkin = "textures/frog_skin.png";
        const char* FrogBelly = "textures/frog_belly.png";
        const Part FrogParts[] = {
            {{0.00f, 0.05f, 0.00f}, {0.12f, 0.06f, 0.10f}, FrogSkin, false, 0},
            {{0.00f, 0.03f, 0.00f}, {0.11f, 0.03f, 0.09f}, FrogBelly, false, 0},
            {{0.07f, 0.07f, 0.00f}, {0.06f, 0.045f, 0.085f}, FrogSkin, true, 0},
            {{0.08f, 0.10f, 0.03f}, {0.025f, 0.025f, 0.025f}, Eye, true, 0},
            {{0.08f, 0.10f, -0.03f}, {0.025f, 0.025f, 0.025f}, Eye, true, 0},
            {{-0.04f, 0.02f, 0.065f}, {0.08f, 0.03f, 0.035f}, FrogSkin, false, 1},
            {{-0.04f, 0.02f, -0.065f}, {0.08f, 0.03f, 0.035f}, FrogSkin, false, -1},
            {{0.05f, 0.015f, 0.045f}, {0.02f, 0.03f, 0.02f}, FrogSkin, false, -1},
            {{0.05f, 0.015f, -0.045f}, {0.02f, 0.03f, 0.02f}, FrogSkin, false, 1}
        };
        // A sheep: a fleece on thin legs, a bare face. One in sixteen is black (Chickens::blackSheep).
        const char* Wool = "textures/sheep_wool.png";
        const char* WoolBlack = "textures/sheep_wool_black.png";
        const char* SheepFace = "textures/sheep_face.png";
        const Part SheepParts[] = {
            {{0.00f, 0.62f, 0.00f}, {0.85f, 0.50f, 0.56f}, Wool, false, 0},
            {{-0.04f, 0.90f, 0.00f}, {0.62f, 0.10f, 0.44f}, Wool, false, 0},
            {{-0.46f, 0.70f, 0.00f}, {0.10f, 0.16f, 0.12f}, Wool, false, 0},
            {{0.50f, 0.82f, 0.00f}, {0.24f, 0.26f, 0.22f}, SheepFace, true, 0},
            {{0.47f, 0.97f, 0.00f}, {0.20f, 0.08f, 0.22f}, Wool, true, 0},
            {{0.45f, 0.88f, 0.16f}, {0.07f, 0.04f, 0.13f}, SheepFace, true, 0},
            {{0.45f, 0.88f, -0.16f}, {0.07f, 0.04f, 0.13f}, SheepFace, true, 0},
            {{0.62f, 0.87f, 0.075f}, {0.02f, 0.03f, 0.03f}, Eye, true, 0},
            {{0.62f, 0.87f, -0.075f}, {0.02f, 0.03f, 0.03f}, Eye, true, 0},
            {{0.625f, 0.75f, 0.00f}, {0.02f, 0.05f, 0.09f}, Dark, true, 0},
            {{0.28f, 0.20f, 0.15f}, {0.11f, 0.40f, 0.11f}, SheepFace, false, 1},
            {{0.28f, 0.20f, -0.15f}, {0.11f, 0.40f, 0.11f}, SheepFace, false, -1},
            {{-0.28f, 0.20f, 0.15f}, {0.11f, 0.40f, 0.11f}, SheepFace, false, -1},
            {{-0.28f, 0.20f, -0.15f}, {0.11f, 0.40f, 0.11f}, SheepFace, false, 1}
        };
        // A grey wolf: pale belly and muzzle, yellow eyes, ears up and a bushy tail.
        const char* WolfFur = "textures/wolf_fur.png";
        const char* WolfPale = "textures/wolf_pale.png";
        const char* WolfEye = "textures/wolf_eye.png";
        const Part WolfParts[] = {
            {{0.00f, 0.56f, 0.00f}, {0.80f, 0.32f, 0.30f}, WolfFur, false, 0},
            {{0.30f, 0.62f, 0.00f}, {0.24f, 0.36f, 0.32f}, WolfFur, false, 0},
            {{0.00f, 0.41f, 0.00f}, {0.58f, 0.05f, 0.25f}, WolfPale, false, 0},
            {{-0.52f, 0.52f, 0.00f}, {0.32f, 0.10f, 0.10f}, WolfFur, false, 0},
            {{-0.70f, 0.48f, 0.00f}, {0.08f, 0.08f, 0.08f}, WolfPale, false, 0},
            {{0.52f, 0.72f, 0.00f}, {0.24f, 0.22f, 0.22f}, WolfFur, true, 0},
            {{0.69f, 0.67f, 0.00f}, {0.14f, 0.10f, 0.12f}, WolfPale, true, 0},
            {{0.765f, 0.70f, 0.00f}, {0.03f, 0.04f, 0.05f}, Eye, true, 0},
            {{0.48f, 0.87f, 0.07f}, {0.06f, 0.10f, 0.05f}, WolfFur, true, 0},
            {{0.48f, 0.87f, -0.07f}, {0.06f, 0.10f, 0.05f}, WolfFur, true, 0},
            {{0.645f, 0.76f, 0.07f}, {0.02f, 0.025f, 0.03f}, WolfEye, true, 0},
            {{0.645f, 0.76f, -0.07f}, {0.02f, 0.025f, 0.03f}, WolfEye, true, 0},
            {{0.27f, 0.20f, 0.10f}, {0.08f, 0.40f, 0.08f}, WolfFur, false, 1},
            {{0.27f, 0.20f, -0.10f}, {0.08f, 0.40f, 0.08f}, WolfFur, false, -1},
            {{-0.27f, 0.20f, 0.10f}, {0.08f, 0.40f, 0.08f}, WolfFur, false, -1},
            {{-0.27f, 0.20f, -0.10f}, {0.08f, 0.40f, 0.08f}, WolfFur, false, 1}
        };
        // A horse: the coat (and the mane with it) by Chickens::coatOf; a saddle when it is ridden. The unicorn is a white
        // horse with a pale rainbow mane and a golden horn.
        const char* HorseCoat = "textures/horse_coat_0.png";
        const char* HorseMane = "textures/horse_mane_0.png";
        const char* Hoof = "textures/horse_hoof.png";
        // (A seat no wider than the rider's hips, on any back: the thighs go out over its edge, Application::updateRigs.)
        const char* Saddle = "textures/horse_saddle.png";
        const char* UnicornCoat = "textures/unicorn_coat.png";
        const char* UnicornMane = "textures/unicorn_mane.png";
        const char* UnicornHorn = "textures/unicorn_horn.png";
#define TOMULO_HORSE_PARTS(COAT, MANE) \
            {{0.00f, 1.15f, 0.00f}, {1.45f, 0.55f, 0.55f}, COAT, false, 0}, \
            {{0.66f, 1.45f, 0.00f}, {0.30f, 0.56f, 0.30f}, COAT, true, 0}, \
            {{0.60f, 1.62f, 0.00f}, {0.32f, 0.48f, 0.08f}, MANE, true, 0}, \
            {{0.95f, 1.64f, 0.00f}, {0.44f, 0.22f, 0.24f}, COAT, true, 0}, \
            {{1.14f, 1.59f, 0.00f}, {0.10f, 0.18f, 0.21f}, Dark, true, 0}, \
            {{0.84f, 1.77f, 0.00f}, {0.09f, 0.06f, 0.10f}, MANE, true, 0}, \
            {{0.80f, 1.80f, 0.075f}, {0.05f, 0.11f, 0.04f}, COAT, true, 0}, \
            {{0.80f, 1.80f, -0.075f}, {0.05f, 0.11f, 0.04f}, COAT, true, 0}, \
            {{1.00f, 1.69f, 0.125f}, {0.04f, 0.04f, 0.02f}, Eye, true, 0}, \
            {{1.00f, 1.69f, -0.125f}, {0.04f, 0.04f, 0.02f}, Eye, true, 0}, \
            {{-0.78f, 1.08f, 0.00f}, {0.11f, 0.62f, 0.13f}, MANE, false, 0}, \
            {{0.50f, 0.46f, 0.17f}, {0.14f, 0.90f, 0.14f}, COAT, false, 1}, \
            {{0.50f, 0.46f, -0.17f}, {0.14f, 0.90f, 0.14f}, COAT, false, -1}, \
            {{-0.50f, 0.46f, 0.17f}, {0.14f, 0.90f, 0.14f}, COAT, false, -1}, \
            {{-0.50f, 0.46f, -0.17f}, {0.14f, 0.90f, 0.14f}, COAT, false, 1}, \
            {{0.50f, 0.06f, 0.17f}, {0.16f, 0.12f, 0.16f}, Hoof, false, 1}, \
            {{0.50f, 0.06f, -0.17f}, {0.16f, 0.12f, 0.16f}, Hoof, false, -1}, \
            {{-0.50f, 0.06f, 0.17f}, {0.16f, 0.12f, 0.16f}, Hoof, false, -1}, \
            {{-0.50f, 0.06f, -0.17f}, {0.16f, 0.12f, 0.16f}, Hoof, false, 1}, \
            {{0.00f, 1.445f, 0.00f}, {0.50f, 0.07f, 0.42f}, Saddle, false, 0, true}, \
            {{-0.20f, 1.50f, 0.00f}, {0.08f, 0.10f, 0.38f}, Saddle, false, 0, true}, \
            {{0.00f, 1.15f, 0.29f}, {0.10f, 0.56f, 0.02f}, Saddle, false, 0, true}, \
            {{0.00f, 1.15f, -0.29f}, {0.10f, 0.56f, 0.02f}, Saddle, false, 0, true}, \
            {{0.02f, 0.98f, 0.34f}, {0.10f, 0.03f, 0.10f}, Hoof, false, 0, true}, \
            {{0.02f, 0.98f, -0.34f}, {0.10f, 0.03f, 0.10f}, Hoof, false, 0, true}
        const Part HorseParts[] = {
            TOMULO_HORSE_PARTS(HorseCoat, HorseMane)
        };
        const Part UnicornParts[] = {
            TOMULO_HORSE_PARTS(UnicornCoat, UnicornMane),
            {{1.02f, 1.87f, 0.00f}, {0.06f, 0.20f, 0.06f}, UnicornHorn, true, 0},
            {{1.04f, 2.01f, 0.00f}, {0.03f, 0.10f, 0.03f}, UnicornHorn, true, 0}
        };
#undef TOMULO_HORSE_PARTS
        // A pink pig with a curly tail and floppy ears; a saddle when it is ridden.
        const char* PigSkin = "textures/pig_skin.png";
        const char* PigSnout = "textures/pig_snout.png";
        const Part PigParts[] = {
            {{0.00f, 0.50f, 0.00f}, {0.90f, 0.50f, 0.52f}, PigSkin, false, 0},
            {{0.52f, 0.56f, 0.00f}, {0.28f, 0.32f, 0.34f}, PigSkin, true, 0},
            {{0.69f, 0.52f, 0.00f}, {0.07f, 0.14f, 0.18f}, PigSnout, true, 0},
            {{0.725f, 0.53f, 0.04f}, {0.01f, 0.04f, 0.03f}, Dark, true, 0},
            {{0.725f, 0.53f, -0.04f}, {0.01f, 0.04f, 0.03f}, Dark, true, 0},
            {{0.54f, 0.74f, 0.12f}, {0.12f, 0.05f, 0.10f}, PigSnout, true, 0},
            {{0.54f, 0.74f, -0.12f}, {0.12f, 0.05f, 0.10f}, PigSnout, true, 0},
            {{0.665f, 0.62f, 0.10f}, {0.02f, 0.03f, 0.03f}, Eye, true, 0},
            {{0.665f, 0.62f, -0.10f}, {0.02f, 0.03f, 0.03f}, Eye, true, 0},
            {{-0.47f, 0.62f, 0.00f}, {0.05f, 0.06f, 0.05f}, PigSnout, false, 0},
            {{-0.50f, 0.67f, 0.00f}, {0.04f, 0.05f, 0.04f}, PigSnout, false, 0},
            {{0.28f, 0.13f, 0.15f}, {0.12f, 0.26f, 0.12f}, PigSkin, false, 1},
            {{0.28f, 0.13f, -0.15f}, {0.12f, 0.26f, 0.12f}, PigSkin, false, -1},
            {{-0.28f, 0.13f, 0.15f}, {0.12f, 0.26f, 0.12f}, PigSkin, false, -1},
            {{-0.28f, 0.13f, -0.15f}, {0.12f, 0.26f, 0.12f}, PigSkin, false, 1},
            {{0.00f, 0.775f, 0.00f}, {0.42f, 0.05f, 0.42f}, Saddle, false, 0, true},
            {{-0.16f, 0.82f, 0.00f}, {0.07f, 0.08f, 0.36f}, Saddle, false, 0, true},
            {{0.00f, 0.50f, 0.27f}, {0.09f, 0.50f, 0.02f}, Saddle, false, 0, true},
            {{0.00f, 0.50f, -0.27f}, {0.09f, 0.50f, 0.02f}, Saddle, false, 0, true}
        };
        // A crocodile: low and long, a scaly back with a ridge, a long snout full of teeth and a heavy tail. Its feet are at
        // the position; swimming, its back is at the water's surface.
        const char* CrocSkin = "textures/croc_skin.png";
        const char* CrocDark = "textures/croc_dark.png";
        const char* CrocBelly = "textures/croc_belly.png";
        const Part CrocodileParts[] = {
            {{0.00f, 0.22f, 0.00f}, {1.20f, 0.22f, 0.42f}, CrocSkin, false, 0},
            {{0.00f, 0.35f, 0.00f}, {1.00f, 0.05f, 0.20f}, CrocDark, false, 0},
            {{0.00f, 0.12f, 0.00f}, {1.10f, 0.04f, 0.38f}, CrocBelly, false, 0},
            {{-0.85f, 0.18f, 0.00f}, {0.60f, 0.16f, 0.28f}, CrocSkin, false, 0},
            {{-1.35f, 0.14f, 0.00f}, {0.50f, 0.10f, 0.16f}, CrocSkin, false, 0},
            {{-1.00f, 0.27f, 0.00f}, {0.80f, 0.04f, 0.08f}, CrocDark, false, 0},
            {{0.78f, 0.22f, 0.00f}, {0.36f, 0.18f, 0.32f}, CrocSkin, true, 0},
            {{1.15f, 0.18f, 0.00f}, {0.42f, 0.10f, 0.22f}, CrocSkin, true, 0},
            {{1.15f, 0.125f, 0.00f}, {0.38f, 0.02f, 0.23f}, Horn, true, 0},
            {{0.70f, 0.34f, 0.10f}, {0.06f, 0.06f, 0.06f}, "textures/wolf_eye.png", true, 0},
            {{0.70f, 0.34f, -0.10f}, {0.06f, 0.06f, 0.06f}, "textures/wolf_eye.png", true, 0},
            {{0.40f, 0.08f, 0.27f}, {0.14f, 0.16f, 0.12f}, CrocSkin, false, 1},
            {{0.40f, 0.08f, -0.27f}, {0.14f, 0.16f, 0.12f}, CrocSkin, false, -1},
            {{-0.40f, 0.08f, 0.27f}, {0.14f, 0.16f, 0.12f}, CrocSkin, false, -1},
            {{-0.40f, 0.08f, -0.27f}, {0.14f, 0.16f, 0.12f}, CrocSkin, false, 1}
        };
        // Life in deep water. Their position is the bottom of the body (Chickens::seaSpot): the surface is seaDraft over its
        // middle, so a shark's fin and a whale's back break it. Each faces +X.
        const char* DolphinSkin = "textures/dolphin_skin.png";
        const char* DolphinBelly = "textures/dolphin_belly.png";
        const Part DolphinParts[] = {
            {{0.00f, 0.25f, 0.00f}, {1.30f, 0.42f, 0.42f}, DolphinSkin, false, 0},
            {{0.00f, 0.08f, 0.00f}, {1.10f, 0.08f, 0.36f}, DolphinBelly, false, 0},
            {{0.80f, 0.27f, 0.00f}, {0.35f, 0.34f, 0.34f}, DolphinSkin, false, 0},
            {{1.08f, 0.21f, 0.00f}, {0.25f, 0.10f, 0.14f}, DolphinBelly, false, 0},
            {{-0.05f, 0.55f, 0.00f}, {0.22f, 0.22f, 0.05f}, DolphinSkin, false, 0},
            {{0.35f, 0.10f, 0.25f}, {0.20f, 0.04f, 0.18f}, DolphinSkin, false, 0},
            {{0.35f, 0.10f, -0.25f}, {0.20f, 0.04f, 0.18f}, DolphinSkin, false, 0},
            {{-0.85f, 0.28f, 0.00f}, {0.45f, 0.22f, 0.20f}, DolphinSkin, false, 0},
            {{-1.15f, 0.30f, 0.00f}, {0.14f, 0.04f, 0.55f}, DolphinSkin, false, 1},
            {{0.88f, 0.32f, 0.17f}, {0.04f, 0.04f, 0.02f}, Eye, false, 0},
            {{0.88f, 0.32f, -0.17f}, {0.04f, 0.04f, 0.02f}, Eye, false, 0}
        };
        const char* SharkSkin = "textures/shark_skin.png";
        const char* SharkBelly = "textures/shark_belly.png";
        const Part SharkParts[] = {
            {{0.00f, 0.30f, 0.00f}, {1.60f, 0.50f, 0.50f}, SharkSkin, false, 0},
            {{0.00f, 0.08f, 0.00f}, {1.40f, 0.08f, 0.42f}, SharkBelly, false, 0},
            {{1.00f, 0.30f, 0.00f}, {0.50f, 0.40f, 0.42f}, SharkSkin, false, 0},
            {{1.32f, 0.32f, 0.00f}, {0.20f, 0.26f, 0.30f}, SharkSkin, false, 0},
            {{1.12f, 0.14f, 0.00f}, {0.30f, 0.04f, 0.30f}, Horn, false, 0},
            {{0.05f, 0.75f, 0.00f}, {0.30f, 0.42f, 0.06f}, SharkSkin, false, 0},
            {{0.45f, 0.12f, 0.40f}, {0.30f, 0.04f, 0.35f}, SharkSkin, false, 0},
            {{0.45f, 0.12f, -0.40f}, {0.30f, 0.04f, 0.35f}, SharkSkin, false, 0},
            {{-1.05f, 0.33f, 0.00f}, {0.55f, 0.26f, 0.22f}, SharkSkin, false, 0},
            {{-1.38f, 0.55f, 0.00f}, {0.14f, 0.50f, 0.05f}, SharkSkin, false, 1},
            {{-1.34f, 0.15f, 0.00f}, {0.12f, 0.28f, 0.05f}, SharkSkin, false, 1},
            {{1.12f, 0.40f, 0.21f}, {0.04f, 0.04f, 0.02f}, Eye, false, 0},
            {{1.12f, 0.40f, -0.21f}, {0.04f, 0.04f, 0.02f}, Eye, false, 0}
        };
        const char* WhaleSkin = "textures/whale_skin.png";
        const char* WhaleBelly = "textures/whale_belly.png";
        const Part WhaleParts[] = {
            {{0.00f, 0.80f, 0.00f}, {4.00f, 1.50f, 1.60f}, WhaleSkin, false, 0},
            {{0.20f, 0.12f, 0.00f}, {3.40f, 0.16f, 1.40f}, WhaleBelly, false, 0},
            {{2.40f, 0.85f, 0.00f}, {1.00f, 1.30f, 1.40f}, WhaleSkin, false, 0},
            {{2.50f, 0.25f, 0.00f}, {1.00f, 0.20f, 1.20f}, WhaleBelly, false, 0},
            {{-2.60f, 0.90f, 0.00f}, {1.40f, 0.80f, 0.80f}, WhaleSkin, false, 0},
            {{-3.50f, 0.95f, 0.00f}, {0.50f, 0.12f, 2.20f}, WhaleSkin, false, 1},
            {{1.20f, 0.30f, 0.95f}, {0.80f, 0.10f, 0.60f}, WhaleSkin, false, 0},
            {{1.20f, 0.30f, -0.95f}, {0.80f, 0.10f, 0.60f}, WhaleSkin, false, 0},
            {{1.60f, 1.56f, 0.00f}, {0.12f, 0.04f, 0.12f}, Dark, false, 0},
            {{2.60f, 0.80f, 0.71f}, {0.08f, 0.08f, 0.03f}, Eye, false, 0},
            {{2.60f, 0.80f, -0.71f}, {0.08f, 0.08f, 0.03f}, Eye, false, 0},
            {{-1.60f, 1.58f, 0.00f}, {0.50f, 0.18f, 0.12f}, WhaleSkin, false, 0}
        };
        // An octopus on the bottom: a round mantle over eight arms spread on the ground (they ripple as it crawls).
        const char* OctopusSkin = "textures/octopus_skin.png";
        const Part OctopusParts[] = {
            {{0.00f, 0.45f, 0.00f}, {0.45f, 0.50f, 0.45f}, OctopusSkin, true, 0},
            {{0.20f, 0.35f, 0.13f}, {0.06f, 0.08f, 0.06f}, Eye, true, 0},
            {{0.20f, 0.35f, -0.13f}, {0.06f, 0.08f, 0.06f}, Eye, true, 0},
            {{0.00f, 0.15f, 0.00f}, {0.36f, 0.12f, 0.36f}, OctopusSkin, false, 0},
            {{0.42f, 0.06f, 0.00f}, {0.50f, 0.08f, 0.10f}, OctopusSkin, false, 1},
            {{-0.42f, 0.06f, 0.00f}, {0.50f, 0.08f, 0.10f}, OctopusSkin, false, -1},
            {{0.00f, 0.06f, 0.42f}, {0.10f, 0.08f, 0.50f}, OctopusSkin, false, -1},
            {{0.00f, 0.06f, -0.42f}, {0.10f, 0.08f, 0.50f}, OctopusSkin, false, 1},
            {{0.28f, 0.05f, 0.28f}, {0.24f, 0.07f, 0.24f}, OctopusSkin, false, 1},
            {{-0.28f, 0.05f, 0.28f}, {0.24f, 0.07f, 0.24f}, OctopusSkin, false, -1},
            {{0.28f, 0.05f, -0.28f}, {0.24f, 0.07f, 0.24f}, OctopusSkin, false, -1},
            {{-0.28f, 0.05f, -0.28f}, {0.24f, 0.07f, 0.24f}, OctopusSkin, false, 1},
            {{0.70f, 0.10f, 0.00f}, {0.08f, 0.10f, 0.08f}, OctopusSkin, false, 1},
            {{-0.70f, 0.10f, 0.00f}, {0.08f, 0.10f, 0.08f}, OctopusSkin, false, -1}
        };
        // The birds. Their feet are at the position, on the ground or in the air (placeBird: there the wings spread from
        // the shoulders and beat). The parts are in the order placeBird takes them: body, tail, head, beak, eyes, the
        // wings and their tips (left, right), legs. A crow: glossy black, a stout dark beak.
        const char* CrowFeather = "textures/crow_feather.png";
        const char* CrowBeak = "textures/crow_beak.png";
        const Part CrowParts[] = {
            {{0.00f, 0.17f, 0.00f}, {0.30f, 0.14f, 0.14f}, CrowFeather, false, 0},
            {{-0.21f, 0.18f, 0.00f}, {0.16f, 0.03f, 0.10f}, CrowFeather, false, 0},
            {{0.17f, 0.25f, 0.00f}, {0.11f, 0.10f, 0.09f}, CrowFeather, true, 0},
            {{0.25f, 0.24f, 0.00f}, {0.08f, 0.035f, 0.035f}, CrowBeak, true, 0},
            {{0.20f, 0.27f, -0.046f}, {0.02f, 0.02f, 0.01f}, Eye, true, 0},
            {{0.20f, 0.27f, 0.046f}, {0.02f, 0.02f, 0.01f}, Eye, true, 0},
            {{-0.02f, 0.19f, -0.075f}, {0.24f, 0.09f, 0.02f}, CrowFeather, false, 0},
            {{-0.02f, 0.19f, 0.075f}, {0.24f, 0.09f, 0.02f}, CrowFeather, false, 0},
            {{-0.16f, 0.19f, -0.072f}, {0.10f, 0.06f, 0.015f}, CrowFeather, false, 0},
            {{-0.16f, 0.19f, 0.072f}, {0.10f, 0.06f, 0.015f}, CrowFeather, false, 0},
            {{0.00f, 0.05f, -0.035f}, {0.025f, 0.10f, 0.025f}, CrowBeak, false, 1},
            {{0.00f, 0.05f, 0.035f}, {0.025f, 0.10f, 0.025f}, CrowBeak, false, -1}
        };
        // An eagle: a crow 2.2 times the size, dark brown with a white head and tail, a hooked yellow beak, yellow feet and
        // amber eyes.
        const char* EagleFeather = "textures/eagle_feather.png";
        const char* EagleWhite = "textures/eagle_white.png";
        const char* EagleBeak = "textures/eagle_beak.png";
        const Part EagleParts[] = {
            {{0.00f, 0.374f, 0.00f}, {0.66f, 0.31f, 0.31f}, EagleFeather, false, 0},
            {{-0.46f, 0.396f, 0.00f}, {0.35f, 0.066f, 0.22f}, EagleWhite, false, 0},
            {{0.374f, 0.55f, 0.00f}, {0.24f, 0.22f, 0.20f}, EagleWhite, true, 0},
            {{0.54f, 0.52f, 0.00f}, {0.16f, 0.09f, 0.08f}, EagleBeak, true, 0},
            {{0.44f, 0.594f, -0.101f}, {0.044f, 0.044f, 0.022f}, "textures/wolf_eye.png", true, 0},
            {{0.44f, 0.594f, 0.101f}, {0.044f, 0.044f, 0.022f}, "textures/wolf_eye.png", true, 0},
            {{-0.044f, 0.418f, -0.165f}, {0.53f, 0.20f, 0.044f}, EagleFeather, false, 0},
            {{-0.044f, 0.418f, 0.165f}, {0.53f, 0.20f, 0.044f}, EagleFeather, false, 0},
            {{-0.35f, 0.418f, -0.158f}, {0.22f, 0.13f, 0.033f}, EagleFeather, false, 0},
            {{-0.35f, 0.418f, 0.158f}, {0.22f, 0.13f, 0.033f}, EagleFeather, false, 0},
            {{0.00f, 0.11f, -0.077f}, {0.055f, 0.22f, 0.055f}, EagleBeak, false, 1},
            {{0.00f, 0.11f, 0.077f}, {0.055f, 0.22f, 0.055f}, EagleBeak, false, -1}
        };
        // A chimera: a lion's body and mane, a goat's head with horns up on its back, a snake for a tail and a pair of small wings.
        const char* ChimeraFur = "textures/horse_coat_2.png";
        const char* ChimeraMane = "textures/boss_mane.png";
        const char* ChimeraHorn = "textures/cow_horn.png";
        const char* ChimeraEye = "textures/boss_eye.png";
        const char* ChimeraSnake = "textures/frog_skin.png";
        const char* ChimeraWing = "textures/boss_wing.png";
        const Part ChimeraParts[] = {
            {{0.00f, 0.80f, 0.00f}, {1.10f, 0.50f, 0.46f}, ChimeraFur, false, 0},
            {{0.40f, 0.86f, 0.00f}, {0.40f, 0.62f, 0.54f}, ChimeraMane, false, 0},
            {{0.72f, 0.92f, 0.00f}, {0.34f, 0.32f, 0.32f}, ChimeraFur, true, 0},
            {{0.92f, 0.86f, 0.00f}, {0.16f, 0.14f, 0.18f}, ChimeraFur, true, 0},
            {{0.88f, 0.98f, 0.09f}, {0.04f, 0.04f, 0.05f}, ChimeraEye, true, 0},
            {{0.88f, 0.98f, -0.09f}, {0.04f, 0.04f, 0.05f}, ChimeraEye, true, 0},
            {{0.10f, 1.22f, 0.00f}, {0.26f, 0.30f, 0.22f}, ChimeraHorn, false, 0},
            {{0.20f, 1.38f, 0.00f}, {0.20f, 0.18f, 0.18f}, ChimeraHorn, false, 0},
            {{0.16f, 1.52f, 0.10f}, {0.05f, 0.22f, 0.05f}, ChimeraHorn, false, 0},
            {{0.16f, 1.52f, -0.10f}, {0.05f, 0.22f, 0.05f}, ChimeraHorn, false, 0},
            {{-0.20f, 1.12f, 0.36f}, {0.40f, 0.04f, 0.34f}, ChimeraWing, false, 0},
            {{-0.20f, 1.12f, -0.36f}, {0.40f, 0.04f, 0.34f}, ChimeraWing, false, 0},
            {{-0.66f, 0.84f, 0.00f}, {0.36f, 0.09f, 0.09f}, ChimeraSnake, false, 0},
            {{-0.92f, 1.02f, 0.00f}, {0.30f, 0.08f, 0.08f}, ChimeraSnake, false, 0},
            {{-1.10f, 1.16f, 0.00f}, {0.12f, 0.10f, 0.10f}, ChimeraEye, false, 0},
            {{0.38f, 0.30f, 0.17f}, {0.16f, 0.60f, 0.16f}, ChimeraFur, false, 1},
            {{0.38f, 0.30f, -0.17f}, {0.16f, 0.60f, 0.16f}, ChimeraFur, false, -1},
            {{-0.38f, 0.30f, 0.17f}, {0.16f, 0.60f, 0.16f}, ChimeraFur, false, -1},
            {{-0.38f, 0.30f, -0.17f}, {0.16f, 0.60f, 0.16f}, ChimeraFur, false, 1}
        };
        // A manticore: a bull's dark red body, a bearded face, bat wings and a scorpion's tail with a sting.
        const char* ManticoreHide = "textures/cow_dark.png";
        const char* ManticoreFace = "textures/cow_pink.png";
        const char* ManticoreBeard = "textures/boss_mane.png";
        const char* ManticoreWing = "textures/boss_wing.png";
        const char* ManticoreTail = "textures/croc_dark.png";
        const char* ManticoreSting = "textures/boss_quill.png";
        const char* ManticoreEye = "textures/boss_eye.png";
        const Part ManticoreParts[] = {
            {{0.00f, 0.86f, 0.00f}, {1.20f, 0.56f, 0.52f}, ManticoreHide, false, 0},
            {{0.62f, 1.02f, 0.00f}, {0.40f, 0.44f, 0.38f}, ManticoreFace, true, 0},
            {{0.64f, 0.80f, 0.00f}, {0.30f, 0.20f, 0.30f}, ManticoreBeard, true, 0},
            {{0.83f, 1.06f, 0.09f}, {0.04f, 0.04f, 0.05f}, ManticoreEye, true, 0},
            {{0.83f, 1.06f, -0.09f}, {0.04f, 0.04f, 0.05f}, ManticoreEye, true, 0},
            {{0.62f, 1.28f, 0.14f}, {0.06f, 0.20f, 0.06f}, ManticoreSting, true, 0},
            {{0.62f, 1.28f, -0.14f}, {0.06f, 0.20f, 0.06f}, ManticoreSting, true, 0},
            {{-0.10f, 1.34f, 0.44f}, {0.50f, 0.04f, 0.46f}, ManticoreWing, false, 0},
            {{-0.10f, 1.34f, -0.44f}, {0.50f, 0.04f, 0.46f}, ManticoreWing, false, 0},
            {{-0.70f, 1.00f, 0.00f}, {0.34f, 0.12f, 0.12f}, ManticoreTail, false, 0},
            {{-0.94f, 1.24f, 0.00f}, {0.12f, 0.34f, 0.12f}, ManticoreTail, false, 0},
            {{-0.90f, 1.50f, 0.00f}, {0.30f, 0.12f, 0.12f}, ManticoreTail, false, 0},
            {{-0.72f, 1.54f, 0.00f}, {0.10f, 0.20f, 0.08f}, ManticoreSting, false, 0},
            {{0.40f, 0.32f, 0.19f}, {0.18f, 0.64f, 0.18f}, ManticoreHide, false, 1},
            {{0.40f, 0.32f, -0.19f}, {0.18f, 0.64f, 0.18f}, ManticoreHide, false, -1},
            {{-0.40f, 0.32f, 0.19f}, {0.18f, 0.64f, 0.18f}, ManticoreHide, false, -1},
            {{-0.40f, 0.32f, -0.19f}, {0.18f, 0.64f, 0.18f}, ManticoreHide, false, 1}
        };
        // Scylla: a long dark green sea body with three dogs' heads on necks at the front, tentacles round them and a finned tail.
        // (A sea animal's parts stand on the bottom of its body in the water: the back breaks the surface.)
        const char* ScyllaSkin = "textures/croc_skin.png";
        const char* ScyllaBelly = "textures/croc_belly.png";
        const char* ScyllaTentacle = "textures/boss_tentacle.png";
        const char* ScyllaEye = "textures/boss_eye.png";
        const char* ScyllaFin = "textures/boss_scales.png";
        const Part ScyllaParts[] = {
            {{0.00f, 0.30f, 0.00f}, {1.50f, 0.56f, 0.60f}, ScyllaSkin, false, 0},
            {{0.00f, 0.06f, 0.00f}, {1.30f, 0.08f, 0.46f}, ScyllaBelly, false, 0},
            {{0.85f, 0.46f, 0.00f}, {0.30f, 0.24f, 0.24f}, ScyllaSkin, true, 0},
            {{1.18f, 0.66f, 0.00f}, {0.44f, 0.24f, 0.26f}, ScyllaSkin, true, 0},
            {{1.44f, 0.68f, 0.00f}, {0.22f, 0.14f, 0.16f}, ScyllaBelly, true, 0},
            {{0.85f, 0.52f, 0.30f}, {0.30f, 0.20f, 0.20f}, ScyllaSkin, true, 0},
            {{1.12f, 0.66f, 0.40f}, {0.38f, 0.22f, 0.24f}, ScyllaSkin, true, 0},
            {{1.36f, 0.68f, 0.40f}, {0.20f, 0.12f, 0.14f}, ScyllaBelly, true, 0},
            {{0.85f, 0.52f, -0.30f}, {0.30f, 0.20f, 0.20f}, ScyllaSkin, true, 0},
            {{1.12f, 0.66f, -0.40f}, {0.38f, 0.22f, 0.24f}, ScyllaSkin, true, 0},
            {{1.36f, 0.68f, -0.40f}, {0.20f, 0.12f, 0.14f}, ScyllaBelly, true, 0},
            {{1.50f, 0.74f, 0.07f}, {0.03f, 0.04f, 0.04f}, ScyllaEye, true, 0},
            {{1.50f, 0.74f, -0.07f}, {0.03f, 0.04f, 0.04f}, ScyllaEye, true, 0},
            {{1.42f, 0.74f, 0.47f}, {0.03f, 0.04f, 0.04f}, ScyllaEye, true, 0},
            {{1.42f, 0.74f, 0.33f}, {0.03f, 0.04f, 0.04f}, ScyllaEye, true, 0},
            {{1.42f, 0.74f, -0.47f}, {0.03f, 0.04f, 0.04f}, ScyllaEye, true, 0},
            {{1.42f, 0.74f, -0.33f}, {0.03f, 0.04f, 0.04f}, ScyllaEye, true, 0},
            {{0.30f, 0.76f, 0.00f}, {0.40f, 0.34f, 0.05f}, ScyllaFin, false, 0},
            {{0.50f, 0.12f, 0.50f}, {0.50f, 0.07f, 0.12f}, ScyllaTentacle, false, 1},
            {{0.50f, 0.12f, -0.50f}, {0.50f, 0.07f, 0.12f}, ScyllaTentacle, false, -1},
            {{0.10f, 0.12f, 0.55f}, {0.50f, 0.07f, 0.12f}, ScyllaTentacle, false, -1},
            {{0.10f, 0.12f, -0.55f}, {0.50f, 0.07f, 0.12f}, ScyllaTentacle, false, 1},
            {{-1.10f, 0.32f, 0.00f}, {0.70f, 0.30f, 0.26f}, ScyllaSkin, false, 0},
            {{-1.55f, 0.50f, 0.00f}, {0.16f, 0.56f, 0.05f}, ScyllaFin, false, 1}
        };
        // A griffin: an eagle's head, wings and forelegs on a lion's body.
        const char* GriffinFur = "textures/horse_coat_1.png";
        const char* GriffinFeather = "textures/eagle_feather.png";
        const char* GriffinWhite = "textures/eagle_white.png";
        const char* GriffinBeak = "textures/eagle_beak.png";
        const Part GriffinParts[] = {
            {{-0.10f, 0.80f, 0.00f}, {1.00f, 0.48f, 0.44f}, GriffinFur, false, 0},
            {{0.42f, 0.88f, 0.00f}, {0.36f, 0.56f, 0.46f}, GriffinFeather, false, 0},
            {{0.66f, 1.06f, 0.00f}, {0.30f, 0.30f, 0.28f}, GriffinWhite, true, 0},
            {{0.88f, 1.02f, 0.00f}, {0.22f, 0.12f, 0.12f}, GriffinBeak, true, 0},
            {{0.80f, 1.14f, 0.08f}, {0.04f, 0.04f, 0.04f}, GriffinBeak, true, 0},
            {{0.80f, 1.14f, -0.08f}, {0.04f, 0.04f, 0.04f}, GriffinBeak, true, 0},
            {{-0.05f, 1.10f, 0.62f}, {0.80f, 0.05f, 0.80f}, GriffinFeather, false, 0},
            {{-0.05f, 1.10f, -0.62f}, {0.80f, 0.05f, 0.80f}, GriffinFeather, false, 0},
            {{-0.62f, 0.82f, 0.00f}, {0.46f, 0.08f, 0.08f}, GriffinFur, false, 0},
            {{-0.90f, 0.86f, 0.00f}, {0.16f, 0.16f, 0.16f}, GriffinWhite, false, 0},
            {{0.40f, 0.34f, 0.15f}, {0.10f, 0.66f, 0.10f}, GriffinBeak, false, 1},
            {{0.40f, 0.34f, -0.15f}, {0.10f, 0.66f, 0.10f}, GriffinBeak, false, -1},
            {{-0.42f, 0.34f, 0.15f}, {0.16f, 0.66f, 0.16f}, GriffinFur, false, -1},
            {{-0.42f, 0.34f, -0.15f}, {0.16f, 0.66f, 0.16f}, GriffinFur, false, 1}
        };
        const SpeciesLook Looks[] = {
            {ChickenParts, sizeof(ChickenParts) / sizeof(ChickenParts[0]), 0.30f, 0.14f, 0.20f, 0.07f, 0.07f, 0.28f, 0.6f, 0.3f, 0.4f},
            {CowParts, sizeof(CowParts) / sizeof(CowParts[0]), 0.95f, 0.33f, 0.45f, 0.12f, 0.20f, 0.8f, 0.5f, 0.95f, 0.85f},
            {DuckParts, sizeof(DuckParts) / sizeof(DuckParts[0]), 0.08f, 0.10f, 0.16f, 0.06f, 0.0f, 0.3f, 0.3f, 0.12f, 0.3f},
            {FrogParts, sizeof(FrogParts) / sizeof(FrogParts[0]), 0.05f, 0.05f, 0.01f, 0.0f, 0.06f, 0.4f, 0.5f, 0.06f, 0.22f},
            // The boss has parts of its own (bossview.cpp); this is its stride and where it is struck.
            {nullptr, 0, 1.4f, 0.65f, 0.0f, 0.0f, 0.0f, 1.8f, 2.0f, 1.5f, 1.5f},
            {SheepParts, sizeof(SheepParts) / sizeof(SheepParts[0]), 0.62f, 0.28f, 0.28f, 0.08f, 0.16f, 0.6f, 0.4f, 0.65f, 0.55f},
            {WolfParts, sizeof(WolfParts) / sizeof(WolfParts[0]), 0.56f, 0.16f, 0.22f, 0.06f, 0.22f, 0.9f, 0.6f, 0.55f, 0.5f},
            {HorseParts, sizeof(HorseParts) / sizeof(HorseParts[0]), 1.15f, 0.28f, 0.62f, 0.22f, 0.30f, 1.5f, 0.6f, 1.2f, 0.9f},
            {UnicornParts, sizeof(UnicornParts) / sizeof(UnicornParts[0]), 1.15f, 0.28f, 0.62f, 0.22f, 0.30f, 1.5f, 0.6f, 1.25f, 0.95f},
            {PigParts, sizeof(PigParts) / sizeof(PigParts[0]), 0.50f, 0.26f, 0.16f, 0.05f, 0.12f, 0.5f, 0.4f, 0.5f, 0.5f},
            {CrocodileParts, sizeof(CrocodileParts) / sizeof(CrocodileParts[0]), 0.22f, 0.21f, 0.02f, 0.0f, 0.15f, 0.5f, 0.3f, 0.25f, 0.65f},
            {DolphinParts, sizeof(DolphinParts) / sizeof(DolphinParts[0]), 0.25f, 0.21f, 0.0f, 0.0f, 0.12f, 1.5f, 1.0f, 0.25f, 0.55f},
            {SharkParts, sizeof(SharkParts) / sizeof(SharkParts[0]), 0.30f, 0.25f, 0.0f, 0.0f, 0.15f, 1.5f, 1.0f, 0.3f, 0.65f},
            {WhaleParts, sizeof(WhaleParts) / sizeof(WhaleParts[0]), 0.80f, 0.80f, 0.0f, 0.0f, 0.4f, 3.0f, 0.8f, 0.8f, 1.6f},
            {OctopusParts, sizeof(OctopusParts) / sizeof(OctopusParts[0]), 0.30f, 0.25f, 0.0f, 0.0f, 0.12f, 0.4f, 0.15f, 0.4f, 0.55f},
            {CrowParts, sizeof(CrowParts) / sizeof(CrowParts[0]), 0.17f, 0.07f, 0.08f, 0.05f, 0.05f, 0.25f, 0.3f, 0.18f, 0.25f},
            {EagleParts, sizeof(EagleParts) / sizeof(EagleParts[0]), 0.374f, 0.155f, 0.12f, 0.08f, 0.1f, 0.45f, 0.3f, 0.4f, 0.45f},
            {ChimeraParts, sizeof(ChimeraParts) / sizeof(ChimeraParts[0]), 0.80f, 0.23f, 0.30f, 0.10f, 0.30f, 1.2f, 0.6f, 0.9f, 0.7f},
            {ManticoreParts, sizeof(ManticoreParts) / sizeof(ManticoreParts[0]), 0.86f, 0.26f, 0.30f, 0.10f, 0.32f, 1.2f, 0.6f, 1.0f, 0.75f},
            {ScyllaParts, sizeof(ScyllaParts) / sizeof(ScyllaParts[0]), 0.30f, 0.30f, 0.0f, 0.0f, 0.15f, 1.5f, 1.0f, 0.4f, 0.8f},
            {GriffinParts, sizeof(GriffinParts) / sizeof(GriffinParts[0]), 0.80f, 0.22f, 0.30f, 0.10f, 0.30f, 1.2f, 0.6f, 0.9f, 0.8f}
        };
        // The beasts' parts and looks (BeastLooks, by species from Beasts::FirstSpecies).
#include "beastlooks.inl"
        // The people are drawn as the players are (the application: ChickenView::people); this is their stride and where they
        // are struck.
        const SpeciesLook PersonLook = {nullptr, 0, 0.9f, 0.25f, 0.0f, 0.0f, 0.0f, 0.8f, 1.1f, 1.0f, 0.45f};
        const SpeciesLook& baseLookOf(uint8_t species) {
            if (Tomulo::Npc::person(species)) {
                return PersonLook;
            }
            if (species >= Tomulo::Beasts::FirstSpecies && species < Tomulo::Beasts::FirstSpecies + Tomulo::Beasts::Count) {
                return BeastLooks[species - Tomulo::Beasts::FirstSpecies];
            }
            return Looks[species < Tomulo::Beasts::FirstSpecies ? species : 0];
        }
        // A saddle for a mount whose look has none of its own (own: its look's parts, before the details): a horse's,
        // fitted to its back. The seat at World::saddleHeight over the middle of its body (on a camel's hump), a cantle
        // behind, the girth down both flanks to the belly and, unless the rider's legs go out in front, stirrups under
        // the feet. And the details (BeastShapes::withDetails' spines) that would stick up through the seat come off
        // while it is on.
        void saddleUp(std::vector<Part>& parts, size_t own, uint8_t species) {
            const Tomulo::World::MountKind& kind = Tomulo::World::mountKind(Tomulo::Chickens::mountKind(species));
            const float seat = kind.saddle;
            for (size_t i = own; i < parts.size(); i++) {
                Part& p = parts[i];
                if (!p.head && p.leg == 0 && std::fabs(p.offset.x) < 0.3f + 0.5f * p.size.x && p.offset.y + 0.5f * p.size.y > seat - 0.1f) {
                    p.bare = true;
                }
            }
            if (std::any_of(parts.begin(), parts.begin() + own, [](const Part& p) { return p.saddle; })) {
                return;
            }
            // The body: the biggest part that is not the head or a leg (as Gait's torso).
            size_t body = 0;
            float biggest = -1.0f;
            for (size_t i = 0; i < own; i++) {
                const float volume = parts[i].size.x * parts[i].size.y * parts[i].size.z;
                if (!parts[i].head && parts[i].leg == 0 && volume > biggest) {
                    biggest = volume;
                    body = i;
                }
            }
            const float half = 0.5f * parts[body].size.z;
            const float belly = parts[body].offset.y - 0.5f * parts[body].size.y + 0.04f;
            parts.push_back({{0.0f, seat - 0.005f, 0.0f}, {0.5f, 0.07f, std::min(0.42f, 2.0f * half + 0.05f)}, Saddle, false, 0, true});
            parts.push_back({{-0.2f, seat + 0.05f, 0.0f}, {0.08f, 0.1f, std::min(0.38f, 2.0f * half)}, Saddle, false, 0, true});
            for (const float side : {1.0f, -1.0f}) {
                parts.push_back({{0.0f, 0.5f * (seat + belly), side * (half + 0.015f)}, {0.1f, seat - belly, 0.02f}, Saddle, false, 0, true});
                if (kind.astride <= 45.0f) {
                    parts.push_back({{0.02f, seat - 0.465f, side * std::max(kind.straddle + 0.13f, half + 0.05f)}, {0.1f, 0.03f, 0.1f}, Hoof, false, 0, true});
                }
            }
        }
        // Its look with the details added (BeastShapes::withDetails: feet, fangs, spines, horn tips, tail tufts) and,
        // on a mount, its saddle (saddleUp), made once a species. Birds (placed part by part) and the boss
        // (bossview.cpp) keep their own.
        const SpeciesLook& lookOf(uint8_t species) {
            const SpeciesLook& base = baseLookOf(species);
            if (base.parts == nullptr || Tomulo::Chickens::bird(species)) return base;
            static std::map<uint8_t, std::pair<std::vector<Part>, SpeciesLook>> detailed;
            auto found = detailed.find(species);
            if (found == detailed.end()) {
                std::vector<Part> parts = Tomulo::BeastShapes::withDetails(base.parts, base.count, Net::combatLevel(species));
                if (Tomulo::Chickens::rideable(species)) {
                    saddleUp(parts, base.count, species);
                }
                found = detailed.emplace(species, std::make_pair(std::move(parts), base)).first;
                found->second.second.parts = found->second.first.data();
                found->second.second.count = found->second.first.size();
            }
            return found->second.second;
        }
        // How it walks (Gait: which parts are legs, where they turn), worked out once a species from its look.
        const Tomulo::Gait::Rig& rigOf(uint8_t species) {
            static std::map<uint8_t, Tomulo::Gait::Rig> rigs;
            auto found = rigs.find(species);
            if (found == rigs.end()) {
                const SpeciesLook& look = lookOf(species);
                Tomulo::Gait::Rig rig;
                if (look.parts != nullptr && !Tomulo::Chickens::bird(species) && !Tomulo::Chickens::seaAnimal(species) && species != Net::Species::Frog) {
                    rig = Tomulo::Gait::rig(look.parts, look.count);
                }
                found = rigs.emplace(species, std::move(rig)).first;
            }
            return found->second;
        }
        // The rig a kind gives its head, tail or wings to a hybrid by: its own, or for a bird (placed part by part, with no rig of
        // its own) one worked out from its parts, for the grafting only.
        const Tomulo::Gait::Rig& donorRigOf(uint8_t species) {
            if (!Tomulo::Chickens::bird(species)) {
                return rigOf(species);
            }
            static std::map<uint8_t, Tomulo::Gait::Rig> rigs;
            auto found = rigs.find(species);
            if (found == rigs.end()) {
                const SpeciesLook& look = lookOf(species);
                found = rigs.emplace(species, look.parts != nullptr ? Tomulo::Gait::rig(look.parts, look.count) : Tomulo::Gait::Rig()).first;
            }
            return found->second;
        }
        // Which of a look's parts are wings (Hybrid::wing), by its rig: the ones that beat when the animal flies. Made once a look.
        const std::vector<char>& wingParts(const SpeciesLook& look, const Tomulo::Gait::Rig& rig) {
            static std::map<const Part*, std::vector<char>> made;
            auto found = made.find(look.parts);
            if (found == made.end()) {
                std::vector<char> flags(look.count, 0);
                if (rig.torso >= 0 && rig.role.size() >= look.count) {
                    for (size_t i = 0; i < look.count; i++) {
                        flags[i] = Tomulo::Hybrid::wing(look.parts[i], look.parts[rig.torso], rig.role[i]) ? 1 : 0;
                    }
                }
                found = made.emplace(look.parts, std::move(flags)).first;
            }
            return found->second;
        }
        // A hybrid's look (Game/breeding.hpp, hybrid.hpp): its body kind's parts with its head kind's head, its tail kind's
        // tail and its wings kind's wings (the kinds, not NoHead). Made once a make-up.
        const SpeciesLook& hybridLookOf(uint8_t body, uint8_t head, uint8_t tail, uint8_t wings) {
            static std::map<uint32_t, std::pair<std::vector<Part>, SpeciesLook>> made;
            const uint32_t key = (static_cast<uint32_t>(body) << 24) | (static_cast<uint32_t>(head) << 16) | (static_cast<uint32_t>(tail) << 8) | wings;
            auto found = made.find(key);
            if (found == made.end()) {
                const SpeciesLook& b = lookOf(body);
                const SpeciesLook& h = lookOf(head);
                const SpeciesLook& t = lookOf(tail);
                const SpeciesLook& w = lookOf(wings);
                std::vector<Part> parts = Tomulo::Hybrid::parts(b.parts, b.count, rigOf(body), head != body ? h.parts : nullptr, h.count, donorRigOf(head),
                                                                tail != body ? t.parts : nullptr, t.count, donorRigOf(tail), wings != body ? w.parts : nullptr, w.count,
                                                                donorRigOf(wings));
                found = made.emplace(key, std::make_pair(std::move(parts), b)).first;
                if (!found->second.first.empty()) {
                    found->second.second.parts = found->second.first.data();
                    found->second.second.count = found->second.first.size();
                }
            }
            return found->second.second;
        }
        // An animal's look and rig: its kind's, or a hybrid's (head, tail and wings as Breeding::Tag has them: NoHead for its
        // own, the head's, its own).
        const SpeciesLook& lookFor(uint8_t species, uint8_t head, uint8_t tail, uint8_t wings) {
            const uint8_t headIs = Tomulo::Breeding::headKind(species, head), tailIs = Tomulo::Breeding::tailKind(species, head, tail);
            const uint8_t wingsIs = Tomulo::Breeding::wingsKind(species, wings);
            return headIs == species && tailIs == species && wingsIs == species ? lookOf(species) : hybridLookOf(species, headIs, tailIs, wingsIs);
        }
        const Tomulo::Gait::Rig& rigFor(uint8_t species, uint8_t head, uint8_t tail, uint8_t wings) {
            const uint8_t headIs = Tomulo::Breeding::headKind(species, head), tailIs = Tomulo::Breeding::tailKind(species, head, tail);
            const uint8_t wingsIs = Tomulo::Breeding::wingsKind(species, wings);
            if (headIs == species && tailIs == species && wingsIs == species) {
                return rigOf(species);
            }
            static std::map<uint32_t, Tomulo::Gait::Rig> rigs;
            const uint32_t key = (static_cast<uint32_t>(species) << 24) | (static_cast<uint32_t>(headIs) << 16) | (static_cast<uint32_t>(tailIs) << 8) | wingsIs;
            auto found = rigs.find(key);
            if (found == rigs.end()) {
                const SpeciesLook& look = hybridLookOf(species, headIs, tailIs, wingsIs);
                Tomulo::Gait::Rig rig;
                if (look.parts != nullptr && !Tomulo::Chickens::bird(species) && !Tomulo::Chickens::seaAnimal(species) && species != Net::Species::Frog) {
                    rig = Tomulo::Gait::rig(look.parts, look.count);
                }
                found = rigs.emplace(key, std::move(rig)).first;
            }
            return found->second;
        }
        // The picture of a part of this animal: its own coat, a black fleece.
        std::string partTexture(const Part& part, int coat, bool black) {
            if (part.texture == HorseCoat) {
                return "textures/horse_coat_" + std::to_string(coat) + ".png";
            }
            if (part.texture == HorseMane) {
                return "textures/horse_mane_" + std::to_string(coat) + ".png";
            }
            if (part.texture == Wool && black) {
                return WoolBlack;
            }
            return part.texture;
        }
        // How much farther than a player's reach the middle of a big animal may be when a blow lands on its side.
        float bulkOf(uint8_t species) {
            switch (species) {
                case Net::Species::Cow:
                case Net::Species::Horse:
                case Net::Species::Unicorn: return 0.8f;
                case Net::Species::Krikkenkakkelkookel: return 1.3f;
                case Net::Species::Sheep:
                case Net::Species::Pig: return 0.3f;
                case Net::Species::Crocodile: return 0.9f;
                case Net::Species::Dolphin: return 0.5f;
                case Net::Species::Shark: return 0.6f;
                case Net::Species::Whale: return 2.0f;
                case Net::Species::Scylla: return 0.8f;
                case Net::Species::Griffin: return 0.6f;
                case Net::Species::Octopus: return 0.4f;
                case Net::Species::Wolf: return 0.2f;
                case Net::Species::Chimera: return 0.5f;
                case Net::Species::Manticore: return 0.6f;
                default: return Tomulo::Beasts::of(species) != nullptr ? std::max(0.0f, Tomulo::Beasts::of(species)->radius - 0.3f) : 0.0f;
            }
        }
        constexpr float Pi = 3.14159265f;
        // An animal goes on at its last told speed this long after it was told of (the far ones are told of every fourth
        // snapshot, Net::AnimalMidRange), and only tells this far apart give it a speed (more were lost in between).
        constexpr double GoOnSeconds = 0.3;
        // On in its step by the way it went: a walker by its gait's step (so its feet keep still on the ground), running
        // (told so, or going half again its walking pace) eased in and out; the rest by the length of a step of its look.
        template <class V>
        void advance(V& view, float dt, bool told) {
            const SpeciesLook& look = lookFor(view.species, view.head, view.tail, view.wings);
            const Tomulo::Gait::Rig* rig = view.species == Net::Species::Krikkenkakkelkookel ? nullptr : &rigFor(view.species, view.head, view.tail, view.wings);
            const float running = told || view.speed > 1.5f * look.walkSpeed ? 1.0f : 0.0f;
            view.run += (running - view.run) * std::min(1.0f, dt * 3.0f);
            if (rig != nullptr && rig->walks) {
                Tomulo::Gait::Motion motion;
                motion.moving = std::clamp(view.speed / look.walkSpeed, 0.0f, 1.0f);
                motion.run = view.run;
                view.phase += dt * view.speed * 2.0f * Pi / Tomulo::Gait::stepLength(*rig, motion);
            } else {
                view.phase += dt * view.speed * (2.0f * Pi / look.stepLength) * 0.5f;
            }
        }
        glm::mat4 rotX(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(1.0f, 0.0f, 0.0f)); }
        glm::mat4 rotY(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f)); }
        glm::mat4 rotZ(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 0.0f, 1.0f)); }
        glm::mat4 shift(const glm::vec3& by) { return glm::translate(glm::mat4(1.0f), by); }
        // A turn about a joint.
        glm::mat4 about(const glm::vec3& joint, const glm::mat4& turn) { return shift(joint) * turn * shift(-joint); }
        // Euler angles (degrees, Transform's order: yaw Y, pitch X, roll Z) of a turn.
        glm::vec3 eulerYXZ(const glm::mat3& m) {
            const float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
            const float yaw = std::atan2(m[2][0], m[2][2]);
            const float roll = std::atan2(m[0][1], m[1][1]);
            return glm::degrees(glm::vec3(pitch, yaw, roll));
        }
    }

    ChickenView::ChickenView(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets{assets}, scene{scene} {
    }

    ChickenView::~ChickenView() {
        for (auto& entry : chickens) {
            remove(entry.second);
        }
        for (auto& entry : ridden) {
            remove(entry.second);
        }
    }

    void ChickenView::createParts(View& view) {
        if (view.species == Net::Species::Krikkenkakkelkookel) {
            createBossParts(view);
            return;
        }
        const SpeciesLook& look = lookFor(view.species, view.head, view.tail, view.wings);
        for (size_t i = 0; i < look.count; i++) {
            // Each part drawn in the shape that suits it (BeastShapes::shapeFor): rounded bodies and heads, tapered legs,
            // horns and tails swelling to a point, eyes with a glint.
            const Part& part = look.parts[i];
            const std::string texture = partTexture(part, view.coat, view.black);
            // (The saddle's straps and flaps stay flat boxes, and never shine.)
            Tomulo::Model* model = beastShapeModel(assets, part.saddle ? BeastShapes::Box : BeastShapes::shapeFor(part.size, part.leg != 0, part.texture != nullptr ? part.texture : "", part.segment),
                                                   view.shiny && !part.saddle);
            Tomulo::GameObject& object = scene->addObject("animal", model, assets->loadMaterial(texture));
            // Things the player aims at are found through ChickenView, not the scene's raycast.
            object.solid = false;
            view.parts.push_back(object.id);
        }
    }

    void ChickenView::remove(View& view) {
        for (uint32_t id : view.parts) {
            scene->removeObject(id);
        }
        view.parts.clear();
    }

    void ChickenView::placeBird(View& view) {
        const SpeciesLook& look = lookFor(view.species, view.head, view.tail, view.wings);
        // On the ground it hops and pecks; in the air (view.air) its wings spread and beat, its legs tuck up and its tail
        // fans, it banks into its turns and tips its beak up as it climbs. It beats its wings hard going up and glides
        // now and then on the level or coming down (an eagle glides nearly all the time, and beats them slowly). A dead
        // one lies on its side, wings half open. The numbers are a crow's; a bigger bird is the same shape, k times the
        // size.
        const float k = look.pivot / 0.17f;
        const float beatsPerSecond = view.species == Net::Species::Eagle ? 1.7f : 3.4f;
        const float alive = 1.0f - std::clamp(view.lying * 2.0f, 0.0f, 1.0f);
        const float air = view.air;
        const float ground = 1.0f - air;
        const float moving = std::clamp(view.speed / look.walkSpeed, 0.0f, 1.0f) * alive * ground;
        const float peckCycle = std::fmod(view.time * 0.6f, 1.0f);
        const float peck = (1.0f - moving) * alive * ground * (peckCycle < 0.25f ? std::sin(peckCycle / 0.25f * Pi) : 0.0f);
        const float hop = moving * 0.05f * k * std::fabs(std::sin(view.phase));
        const float beat = std::sin(view.time * 2.0f * Pi * beatsPerSecond);
        const float beatAmplitude = 42.0f * (1.0f - 0.85f * view.glide) * alive;
        const float raise = 12.0f + beatAmplitude * beat;
        const float tipRaise = 0.5f * beatAmplitude * std::sin(view.time * 2.0f * Pi * beatsPerSecond - 0.8f);
        const float pitch = std::clamp(view.climb * 6.0f, -25.0f, 30.0f) * air * alive;
        const float bank = std::clamp(-view.turnRate * 0.35f, -40.0f, 40.0f) * air * alive;

        const glm::vec3 middle(0.0f, look.pivot, 0.0f);
        const glm::mat4 lie = shift(glm::vec3(0.0f, (look.half - look.pivot) * view.lying, 0.0f)) * about(middle, rotX(90.0f * view.lying));
        // (Around the bird: its place in the world is added to each part's, in double.)
        const glm::mat4 body = shift(glm::vec3(0.0f, hop, 0.0f)) * rotY(view.yaw) * lie * about(middle, rotZ(pitch) * rotX(bank));
        size_t index = 0;
        auto put = [&](const glm::mat4& frame, const glm::vec3& offset, const glm::vec3& size) {
            Tomulo::GameObject* object = index < view.parts.size() ? scene->findById(view.parts[index]) : nullptr;
            index++;
            if (object == nullptr) {
                return;
            }
            const glm::mat4 m = frame * shift(offset);
            object->transform = Tomulo::Transform(view.position + glm::dvec3(glm::vec3(m[3])), eulerYXZ(glm::mat3(m)), size);
            object->previous = object->transform;
            object->visible = true;
        };
        auto mix = [&](const glm::vec3& folded, const glm::vec3& spread) { return glm::mix(folded, spread, air); };
        // (In CrowParts' order.)
        const Part* parts = look.parts;
        put(body, parts[0].offset, parts[0].size);
        put(body, parts[1].offset, mix(parts[1].size, glm::vec3(0.15f, 0.02f, 0.17f) * k));
        const glm::vec3 nod(look.peckForward * peck, -look.peckDrop * peck, 0.0f);
        for (size_t i = 2; i <= 5; i++) {
            put(body, parts[i].offset + nod, parts[i].size);
        }
        for (int side = 0; side < 2; side++) {
            // Left (-z) and right (+z): the same turn raises the one and lowers the other.
            const float s = side == 0 ? -1.0f : 1.0f;
            const glm::vec3 shoulder = glm::vec3(0.02f, 0.21f, 0.06f * s) * k, elbow = glm::vec3(0.02f, 0.21f, 0.32f * s) * k;
            const glm::mat4 inner = body * about(shoulder, rotX(-s * raise * air));
            const glm::mat4 outer = inner * about(elbow, rotX(-s * tipRaise * air));
            const Part& wing = parts[6 + side];
            const Part& tip = parts[8 + side];
            put(inner, mix(wing.offset, glm::vec3(0.02f, 0.21f, 0.19f * s) * k), mix(wing.size, glm::vec3(0.15f, 0.02f, 0.26f) * k));
            put(outer, mix(tip.offset, glm::vec3(0.0f, 0.21f, 0.43f * s) * k), mix(tip.size, glm::vec3(0.12f, 0.015f, 0.22f) * k));
        }
        for (int side = 0; side < 2; side++) {
            const Part& leg = parts[10 + side];
            // (Walking, each leg swings about its hip by turns, the foot lifted forward and set down behind.)
            float swing, lift;
            Tomulo::Gait::step(view.phase / (2.0f * Pi) + (leg.leg > 0 ? 0.0f : 0.5f), 0.55f, swing, lift);
            const glm::vec3 hip = leg.offset + glm::vec3(0.0f, 0.5f * leg.size.y, 0.0f);
            const glm::mat4 stepping = about(hip, rotZ(28.0f * moving * swing)) * shift(glm::vec3(0.0f, 0.15f * leg.size.y * lift * moving, 0.0f));
            put(body * stepping, mix(leg.offset, glm::vec3(-0.08f * k, 0.12f * k, leg.offset.z)), mix(leg.size, glm::vec3(0.025f, 0.05f, 0.025f) * k));
        }
    }

    void ChickenView::place(View& view) {
        if (Tomulo::Chickens::bird(view.species)) {
            placeBird(view);
            return;
        }
        const SpeciesLook& look = lookFor(view.species, view.head, view.tail, view.wings);
        const float yawRadians = glm::radians(view.yaw);
        const float c = std::cos(yawRadians), s = std::sin(yawRadians);
        const bool running = view.state == Net::ChickenState::Running;
        // Standing still it pecks or grazes now and then; walking it bobs its head and swings its legs.
        // (A dead one lies still: no pecking, no stride.)
        const float alive = 1.0f - std::clamp(view.lying * 2.0f, 0.0f, 1.0f);
        const float moving = std::clamp(view.speed / look.walkSpeed, 0.0f, 1.0f) * alive;
        const float peckCycle = std::fmod(view.time * 0.45f, 1.0f);
        const float peck = (1.0f - moving) * alive * (peckCycle < 0.3f ? std::sin(peckCycle / 0.3f * Pi) : 0.0f);
        // A charging cow (and a wolf) keeps its head low.
        const float lowered = (view.species == Net::Species::Cow || view.species == Net::Species::Wolf) && running && view.lying < 0.5f ? 1.0f : 0.0f;
        // A crocodile does not graze: its jaws snap open now and then instead (the head tips up), wide while it charges.
        const bool croc = view.species == Net::Species::Crocodile;
        // A frog moves in hops: the whole body leaps with each stride.
        const float bob = view.species == Net::Species::Frog ? moving * 0.08f * std::fabs(std::sin(view.phase)) : moving * 0.02f * std::sin(view.phase * 2.0f);
        const bool frog = view.species == Net::Species::Frog;
        // Swimmers rise and fall a little with the water; a fleeing dolphin leaps clear of it, again and again.
        const bool swimmer = Tomulo::Chickens::seaAnimal(view.species) && view.species != Net::Species::Octopus;
        const float rise = (swimmer ? 0.04f * std::sin(view.time * 1.5f) * alive : 0.0f)
                           + (view.species == Net::Species::Dolphin && running && alive > 0.5f ? 0.8f * std::max(0.0f, std::sin(view.time * 3.2f)) : 0.0f);
        const Tomulo::Gait::Rig& rig = rigFor(view.species, view.head, view.tail, view.wings);
        if (rig.walks) {
            // A walker (gait.hpp): its legs swing about the hips and bend at the knees, trotting or galloping, its body
            // rides on them, nods and sways, and standing it breathes; grazing, pecking and a charge's low head as before.
            // Lying on its side: a turn of 90 degrees about the way it faces.
            Tomulo::Gait::Motion motion;
            motion.phase = view.phase;
            motion.moving = moving;
            motion.run = view.run;
            motion.time = view.time;
            motion.alive = alive;
            glm::vec3 breathe;
            Tomulo::Gait::pose(rig, motion, view.bones, breathe);
            const glm::vec3 middle(0.0f, look.pivot, 0.0f);
            const glm::mat4 world = rotY(view.yaw) * shift(glm::vec3(0.0f, (look.half - look.pivot) * view.lying, 0.0f)) * about(middle, rotX(-90.0f * view.lying));
            static const std::vector<char> noWings;
            const std::vector<char>& wings = view.open > 0.01f ? wingParts(look, rig) : noWings;
            for (size_t i = 0; i < look.count && i < view.parts.size(); i++) {
                Tomulo::GameObject* object = scene->findById(view.parts[i]);
                if (object == nullptr) {
                    continue;
                }
                const Part& part = look.parts[i];
                glm::vec3 offset = part.offset;
                if (part.head) {
                    offset.x += look.peckForward * std::max(peck, lowered * 0.6f);
                    offset.y -= look.peckDrop * std::max(peck, lowered * 0.6f);
                    if (croc) {
                        offset.y += 0.08f * std::max(peck, running && view.lying < 0.5f ? std::fabs(std::sin(view.time * 9.0f)) : 0.0f);
                    }
                }
                // Flying, the wings spread (folded ones swing out from their top edge, spread ones from their root) and beat.
                glm::mat4 beat(1.0f);
                if (view.open > 0.01f && i < wings.size() && wings[i]) {
                    const float side = part.offset.z < 0.0f ? -1.0f : 1.0f;
                    const float stroke = std::sin(view.flapClock);
                    if (part.size.z <= part.size.y) {
                        beat = about(glm::vec3(offset.x, offset.y + 0.5f * part.size.y, offset.z), rotX(-side * view.open * (60.0f + 35.0f * stroke)));
                    } else {
                        beat = about(glm::vec3(offset.x, offset.y, side * (std::fabs(offset.z) - 0.5f * part.size.z)), rotX(-side * view.open * 40.0f * stroke));
                    }
                }
                const glm::mat4 m = world * view.bones[i] * beat * shift(offset);
                const glm::vec3 size = static_cast<int>(i) == rig.torso ? part.size * breathe : part.size;
                // (A young one is the same, smaller.)
                object->transform = Tomulo::Transform(view.position + glm::dvec3(glm::vec3(m[3]) * view.size), eulerYXZ(glm::mat3(m)), size * view.size);
                object->previous = object->transform;
                object->visible = part.saddle ? view.saddled : !(part.bare && view.saddled);
            }
            return;
        }
        const float stride = std::sin(view.phase);
        for (size_t i = 0; i < look.count && i < view.parts.size(); i++) {
            Tomulo::GameObject* object = scene->findById(view.parts[i]);
            if (object == nullptr) {
                continue;
            }
            const Part& part = look.parts[i];
            glm::vec3 offset = part.offset;
            glm::vec3 size = part.size;
            if (part.head) {
                offset.x += look.peckForward * std::max(peck, lowered * 0.6f) + 0.03f * moving * std::sin(view.phase * 2.0f);
                offset.y -= look.peckDrop * std::max(peck, lowered * 0.6f);
                if (croc) {
                    offset.y += 0.08f * std::max(peck, running && view.lying < 0.5f ? std::fabs(std::sin(view.time * 9.0f)) : 0.0f);
                }
            } else if (part.leg != 0) {
                offset.x += look.swing * 0.25f * moving * static_cast<float>(part.leg) * stride;
            } else {
                offset.y += bob;
            }
            offset.y += rise;
            if (frog && (part.head || part.leg != 0)) {
                offset.y += bob;
            }
            // Lying on its side: a turn of 90 degrees about the way it faces.
            const glm::vec3 lyingOffset(offset.x, look.half + offset.z, -(offset.y - look.pivot));
            const glm::vec3 lyingSize(size.x, size.z, size.y);
            offset = glm::mix(offset, lyingOffset, view.lying);
            size = glm::mix(size, lyingSize, view.lying);
            // Turned by the yaw (forward (1, 0, 0) becomes (cos, 0, -sin)).
            const glm::vec3 world(offset.x * c + offset.z * s, offset.y, -offset.x * s + offset.z * c);
            object->transform = Tomulo::Transform(view.position + glm::dvec3(world * view.size), glm::vec3(0.0f, view.yaw, 0.0f), size * view.size);
            object->previous = object->transform;
            object->visible = part.saddle ? view.saddled : !(part.bare && view.saddled);
        }
    }

    void ChickenView::update(const std::vector<Net::ChickenEntry>& told, float deltaTime) {
        const float dt = std::clamp(deltaTime, 0.0001f, 0.1f);
        // The ones the server no longer tells about are gone (far away, or looted).
        for (auto it = chickens.begin(); it != chickens.end();) {
            const bool still = std::any_of(told.begin(), told.end(), [&](const Net::ChickenEntry& entry) { return entry.id == it->first; });
            if (!still) {
                remove(it->second);
                it = chickens.erase(it);
            } else {
                ++it;
            }
        }
        for (const Net::ChickenEntry& entry : told) {
            auto found = chickens.find(entry.id);
            if (found == chickens.end()) {
                View view;
                view.species = entry.species;
                view.position = view.target = entry.position;
                view.yaw = view.targetYaw = entry.yaw;
                view.state = entry.state;
                view.time = static_cast<float>(entry.id % 97);
                view.callIn = 2.0f + static_cast<float>((entry.id * 7919u) % 100u) * (entry.species == Net::Species::Cow ? 0.2f : 0.1f);
                view.lying = entry.state == Net::ChickenState::Dead ? 1.0f : 0.0f;
                view.health = entry.health;
                view.coat = Tomulo::Chickens::coatOf(entry.id);
                view.black = entry.species == Net::Species::Sheep && Tomulo::Chickens::blackSheep(entry.id);
                view.air = entry.state == Net::ChickenState::Flying ? 1.0f : 0.0f;
                view.head = entry.head;
                view.tail = entry.tail;
                view.wings = entry.wings;
                view.shiny = entry.shiny;
                view.person = entry.person;
                createParts(view);
                found = chickens.emplace(entry.id, view).first;
            }
            View& view = found->second;
            // (A hybrid's head, tail, wings or shine told late, or changed: its parts made again.)
            if (view.head != entry.head || view.tail != entry.tail || view.wings != entry.wings || view.shiny != entry.shiny) {
                remove(view);
                view.head = entry.head;
                view.tail = entry.tail;
                view.wings = entry.wings;
                view.shiny = entry.shiny;
                createParts(view);
            }
            // (A bird shot in the air thuds when it lands, not up there.)
            if (view.state != Net::ChickenState::Dead && entry.state == Net::ChickenState::Dead) {
                if (view.state == Net::ChickenState::Flying) {
                    view.falling = 0.0f;
                } else {
                    deaths.push_back(entry.position);
                }
            }
            // Hit and running (a chicken) or charging (a cow): it cries out.
            if (view.state == Net::ChickenState::Walking && entry.state == Net::ChickenState::Running) {
                calls.push_back({Call::Kind::Hurt, view.species, entry.position, 0.88f + 0.26f * static_cast<float>((entry.id * 31u) % 10u) / 9.0f});
            }
            if (Tomulo::Chickens::bird(view.species)) {
                // A bird does not run: hurt it cries out (and the flock flies off); taking off, its wings clap.
                if (entry.health < view.health && entry.state != Net::ChickenState::Dead) {
                    calls.push_back({Call::Kind::Hurt, view.species, entry.position, 0.88f + 0.26f * static_cast<float>((entry.id * 31u) % 10u) / 9.0f});
                }
                if (view.state != Net::ChickenState::Flying && view.state != Net::ChickenState::Dead && entry.state == Net::ChickenState::Flying) {
                    calls.push_back({Call::Kind::Gust, view.species, entry.position, 0.88f + 0.26f * static_cast<float>((entry.id * 31u) % 10u) / 9.0f});
                }
            }
            if (view.species == Net::Species::Krikkenkakkelkookel) {
                // (Hurt: a grunt, at most every so often, as the blows rain on it.)
                if (entry.health + 2 < view.health && view.hurtQuiet <= 0.0f && entry.state != Net::BossState::Dead) {
                    view.hurtQuiet = 0.45f;
                    calls.push_back({Call::Kind::Hurt, view.species, entry.position, 1.0f});
                }
                if (entry.state != view.state) {
                    const uint8_t from = view.state;
                    view.state = entry.state;
                    view.stateTime = 0.0f;
                    bossStateChanged(view, from, entry.id);
                }
            }
            view.health = entry.health;
            view.state = entry.state;
            view.pet = entry.pet;
            view.person = entry.person;
            view.size = Tomulo::Breeding::sizeFor(static_cast<float>(entry.growth) / 255.0f);
            if (entry.toldAt != view.toldAt) {
                // (Not told of for a while before, a snapshot or two lost: no speed from that.)
                const double apart = entry.toldAt - view.toldAt;
                view.velocity = view.toldAt > 0.0 && apart > 0.0 && apart <= GoOnSeconds && glm::distance(entry.position, view.target) < 8.0
                                    ? glm::vec3((entry.position - view.target) / apart) : glm::vec3(0.0f);
                view.toldAt = entry.toldAt;
                view.sinceTold = 0.0f;
            }
            view.target = entry.position;
            view.targetYaw = entry.yaw;
        }
        for (auto& entry : chickens) {
            View& view = entry.second;
            const glm::dvec3 before = view.position;
            view.sinceTold += dt;
            const glm::dvec3 goal = view.target + glm::dvec3(view.velocity * std::min(view.sinceTold, static_cast<float>(GoOnSeconds)));
            if (glm::distance(view.position, goal) > 8.0) {
                view.position = goal;
            } else {
                view.position += (goal - view.position) * static_cast<double>(std::min(1.0f, dt * 9.0f));
            }
            const float turn = std::fmod(view.targetYaw - view.yaw + 540.0f, 360.0f) - 180.0f;
            view.yaw += turn * std::min(1.0f, dt * 12.0f);
            const float travelled = static_cast<float>(glm::length(glm::dvec2(view.position.x - before.x, view.position.z - before.z))) / dt;
            view.speed += (travelled - view.speed) * std::min(1.0f, dt * 8.0f);
            // How fast it climbs and turns (a bird tips and banks by them), and how far its wings are spread: in the air,
            // half open on a dead one.
            view.climb += (static_cast<float>(view.position.y - before.y) / dt - view.climb) * std::min(1.0f, dt * 4.0f);
            view.turnRate += (turn * std::min(1.0f, dt * 12.0f) / dt - view.turnRate) * std::min(1.0f, dt * 4.0f);
            const float spread = view.state == Net::ChickenState::Flying ? 1.0f : view.state == Net::ChickenState::Dead ? 0.45f : 0.0f;
            view.air += (spread - view.air) * std::min(1.0f, dt * 6.0f);
            // (An eagle glides unless it climbs hard, with a few slow beats now and then.)
            const float gliding = view.species == Net::Species::Eagle
                                      ? (view.climb < 0.8f && std::sin(view.time * 0.3f + static_cast<float>(entry.first % 7u)) < 0.8f ? 1.0f : 0.0f)
                                      : std::clamp(std::sin(view.time * 0.45f + static_cast<float>(entry.first % 7u)) * 3.0f - 0.6f, 0.0f, 1.0f) * (view.climb < 0.3f ? 1.0f : 0.0f);
            view.glide += (gliding - view.glide) * std::min(1.0f, dt * 3.0f);
            if (view.falling >= 0.0f) {
                view.falling += dt;
                if (view.falling > 0.4f && view.climb > -0.5f) {
                    deaths.push_back(view.position);
                    view.falling = -1.0f;
                }
            }
            view.time += dt;
            view.stateTime += dt;
            view.hurtQuiet -= dt;
            view.callIn -= dt;
            if (view.callIn <= 0.0f) {
                // The next call: cows are slower to speak than chickens (and the boss growls, or snores in its sleep);
                // a horse now and then, a wolf howls seldom.
                const bool cow = view.species == Net::Species::Cow || view.species == Net::Species::Krikkenkakkelkookel || view.species == Net::Species::Horse
                                 || view.species == Net::Species::Unicorn || view.species == Net::Species::Sheep || view.species == Net::Species::Pig
                                 || view.species == Net::Species::Crocodile || view.species == Net::Species::Dolphin || view.species == Net::Species::Shark
                                 || view.species == Net::Species::Octopus || view.species == Net::Species::Crow;
                // (A wolf howls seldom, a whale sings seldom, and an eagle seldom cries.)
                const bool wolf = view.species == Net::Species::Wolf || view.species == Net::Species::Whale || view.species == Net::Species::Eagle;
                view.callIn = (wolf ? 25.0f : cow ? 9.0f : 4.0f) + std::fmod(view.time * 7.31f, 1.0f) * (wolf ? 40.0f : cow ? 18.0f : 11.0f);
                // (The people say nothing on their own.)
                if (view.state != Net::ChickenState::Dead && !Tomulo::Npc::person(view.species)) {
                    calls.push_back({Call::Kind::Idle, view.species, view.position, 0.88f + 0.26f * static_cast<float>((entry.first * 31u) % 10u) / 9.0f});
                }
            }
            // Small steps, quicker the faster it goes (a walker's feet keep still on the ground: gait.hpp).
            advance(view, dt, view.state == Net::ChickenState::Running);
            if (view.phase > 2000.0f * Pi) {
                view.phase = std::fmod(view.phase, 2.0f * Pi);
            }
            const float lyingTarget = view.state == Net::ChickenState::Dead ? 1.0f : 0.0f;
            if (view.species == Net::Species::Krikkenkakkelkookel) {
                // The boss falls slowly, and has a skeleton of its own.
                view.lying += (lyingTarget - view.lying) * std::min(1.0f, dt * 2.5f);
                placeBoss(view, dt);
                continue;
            }
            view.lying += (lyingTarget - view.lying) * std::min(1.0f, dt * 10.0f);
            place(view);
        }
    }

    uint32_t ChickenView::aliveUnderRay(const glm::dvec3& origin, const glm::vec3& direction, const glm::dvec3& from, float blockedAt, float meleeReach, bool flying,
                                        bool forgiving) const {
        uint32_t best = 0;
        float bestScore = 1.0e9f;
        const float coneCos = std::cos(glm::radians(Net::MeleeConeDegrees));
        const float underCos = std::cos(glm::radians(Net::MeleeUnderDegrees));
        glm::vec2 flat(direction.x, direction.z);
        flat = glm::length(flat) > 1.0e-4f ? glm::normalize(flat) : glm::vec2(0.0f);
        for (const auto& entry : chickens) {
            const View& view = entry.second;
            const SpeciesLook& look = lookFor(view.species, view.head, view.tail, view.wings);
            // (A cow is big: its middle is further from the player when they touch. The boss is bigger still.)
            const float reach = meleeReach + bulkOf(view.species) + (forgiving ? Net::MeleeSlack : 0.0f);
            const float away = static_cast<float>(glm::distance(view.position, from));
            if (view.state == Net::ChickenState::Dead || (view.state == Net::ChickenState::Flying && !flying) || away > reach) {
                continue;
            }
            // (From the ray's origin.)
            const glm::vec3 center(view.position + glm::dvec3(0.0, look.aimHeight * view.size, 0.0) - origin);
            const float along = glm::dot(center, direction);
            if (!forgiving) {
                if (along < 0.0f || along >= blockedAt + 0.5f || along >= bestScore) {
                    continue;
                }
                if (glm::length(direction * along - center) <= look.aimRadius * view.size) {
                    bestScore = along;
                    best = entry.first;
                }
                continue;
            }
            // A blow: on the ray's line (a body at least MeleeMinRadius wide), in the cone when close, or close by at the feet
            // a little to the side; not behind a wall. The nearest to the player wins.
            if (along >= blockedAt + 0.5f) {
                continue;
            }
            const float length = glm::length(center);
            const bool onLine = along > 0.0f && glm::length(direction * along - center) <= std::max(look.aimRadius * view.size, Net::MeleeMinRadius);
            const bool inCone = away <= Net::MeleeConeReach + bulkOf(view.species) && length > 1.0e-4f && glm::dot(center / length, direction) >= coneCos;
            glm::vec2 toward(static_cast<float>(view.position.x - from.x), static_cast<float>(view.position.z - from.z));
            const float flatAway = glm::length(toward);
            const bool atFeet = flatAway <= Net::MeleeUnderReach && (flatAway < 0.3f || glm::dot(toward / std::max(flatAway, 1.0e-4f), flat) >= underCos);
            if ((onLine || inCone || atFeet) && away < bestScore) {
                bestScore = away;
                best = entry.first;
            }
        }
        return best;
    }

    bool ChickenView::aimPoint(uint32_t id, glm::dvec3& point) const {
        auto found = chickens.find(id);
        if (found == chickens.end() || found->second.state == Net::ChickenState::Dead) {
            return false;
        }
        point = found->second.position + glm::dvec3(0.0, lookFor(found->second.species, found->second.head, found->second.tail, found->second.wings).aimHeight * found->second.size, 0.0);
        return true;
    }

    std::vector<ChickenView::Living> ChickenView::living() const {
        std::vector<Living> found;
        found.reserve(chickens.size());
        for (const auto& entry : chickens) {
            if (entry.second.state != Net::ChickenState::Dead) {
                found.push_back({entry.first, entry.second.species, entry.second.position, entry.second.health, entry.second.pet, entry.second.size, entry.second.head,
                                 entry.second.tail, entry.second.wings, entry.second.shiny, entry.second.person});
            }
        }
        return found;
    }

    void ChickenView::people(std::vector<Figure>& out) const {
        out.clear();
        for (const auto& entry : chickens) {
            const View& view = entry.second;
            if (Tomulo::Npc::person(view.species)) {
                out.push_back({entry.first, view.species, view.person, view.position, view.yaw, view.speed, view.state == Net::ChickenState::Running, view.lying});
            }
        }
    }

    uint32_t ChickenView::personNear(const glm::dvec3& from, float reach, float vertical) const {
        uint32_t best = 0;
        double bestDistance = reach;
        for (const auto& entry : chickens) {
            const View& view = entry.second;
            const double across = glm::length(glm::dvec2(view.position.x - from.x, view.position.z - from.z));
            if (Tomulo::Npc::person(view.species) && view.state != Net::ChickenState::Dead && across <= bestDistance && std::fabs(view.position.y - from.y) <= vertical) {
                bestDistance = across;
                best = entry.first;
            }
        }
        return best;
    }

    bool ChickenView::personOf(uint32_t id, uint8_t& species, Tomulo::Npc::Person& person, glm::dvec3& position) const {
        auto found = chickens.find(id);
        if (found == chickens.end() || found->second.state == Net::ChickenState::Dead || !Tomulo::Npc::person(found->second.species)) {
            return false;
        }
        species = found->second.species;
        person = found->second.person;
        position = found->second.position;
        return true;
    }

    std::vector<ChickenView::Burning> ChickenView::burning(const Tomulo::Terrain::Field& terrain, const Tomulo::Fire::Flames& flames) const {
        std::vector<Burning> found;
        for (const auto& entry : chickens) {
            const View& view = entry.second;
            if (view.state == Net::ChickenState::Dead || view.state == Net::ChickenState::Flying || view.species == Net::Species::Krikkenkakkelkookel
                || Tomulo::Chickens::seaAnimal(view.species)) {
                continue;
            }
            // Where the server has it (the drawn spot trails it a little).
            if (terrain.lavaAt(view.target) || flames.burningAt(view.target)) {
                found.push_back({entry.first, view.position, Tomulo::Chickens::bodyHeight(view.species), Tomulo::Chickens::bodyRadius(view.species)});
            }
        }
        return found;
    }

    uint32_t ChickenView::deadNear(const glm::dvec3& position) const {
        uint32_t best = 0;
        float bestDistance = Net::LootReach;
        for (const auto& entry : chickens) {
            const float distance = glm::distance(entry.second.position, position);
            if (entry.second.state == Net::ChickenState::Dead && distance <= bestDistance) {
                bestDistance = distance;
                best = entry.first;
            }
        }
        return best;
    }

    bool ChickenView::alive(uint32_t id) const {
        auto found = chickens.find(id);
        return found != chickens.end() && found->second.state != Net::ChickenState::Dead;
    }

    uint8_t ChickenView::speciesOf(uint32_t id) const {
        auto found = chickens.find(id);
        return found != chickens.end() && found->second.state != Net::ChickenState::Dead ? found->second.species : Net::Species::Count;
    }

    uint8_t ChickenView::attackerNear(const glm::dvec3& position, float range) const {
        uint8_t best = Net::Species::Count;
        float bestDistance = range;
        for (const auto& entry : chickens) {
            const View& view = entry.second;
            const bool fights = view.species == Net::Species::Cow || view.species == Net::Species::Wolf || view.species == Net::Species::Griffin || view.species == Net::Species::Scylla || view.species == Net::Species::Chimera || view.species == Net::Species::Manticore || view.species == Net::Species::Krikkenkakkelkookel
                                || view.species == Net::Species::Crocodile || view.species == Net::Species::Shark || view.species == Net::Species::Whale
                                || view.species == Net::Species::Octopus || view.species == Net::Species::Trader
                                || (Tomulo::Beasts::of(view.species) != nullptr && Tomulo::Beasts::of(view.species)->temper != Tomulo::Beasts::Temper::Skittish);
            const float distance = glm::distance(view.position, position) - Tomulo::Chickens::bodyRadius(view.species);
            if (fights && view.state != Net::ChickenState::Dead && distance <= bestDistance) {
                bestDistance = distance;
                best = view.species;
            }
        }
        return best;
    }

    void ChickenView::updateRidden(const std::vector<Ridden>& told, float deltaTime) {
        const float dt = std::clamp(deltaTime, 0.0001f, 0.1f);
        for (auto it = ridden.begin(); it != ridden.end();) {
            const bool still = std::any_of(told.begin(), told.end(), [&](const Ridden& entry) {
                return entry.rider == it->first && entry.species == it->second.species && entry.coat == it->second.coat && entry.head == it->second.head
                       && entry.tail == it->second.tail && entry.wings == it->second.wings && entry.shiny == it->second.shiny;
            });
            if (!still) {
                remove(it->second);
                it = ridden.erase(it);
            } else {
                ++it;
            }
        }
        for (const Ridden& entry : told) {
            auto found = ridden.find(entry.rider);
            if (found == ridden.end()) {
                View view;
                view.species = entry.species;
                view.coat = entry.coat;
                view.head = entry.head;
                view.tail = entry.tail;
                view.wings = entry.wings;
                view.shiny = entry.shiny;
                view.saddled = true;
                view.position = view.target = entry.position;
                view.yaw = view.targetYaw = entry.yaw;
                view.time = static_cast<float>(entry.rider % 97);
                createParts(view);
                found = ridden.emplace(entry.rider, view).first;
            }
            // Right under its rider, where the rider is drawn (no easing: the two must not drift apart).
            View& view = found->second;
            const glm::dvec3 before = view.position;
            view.position = view.target = entry.position;
            view.yaw = view.targetYaw = entry.yaw;
            const float travelled = static_cast<float>(glm::length(glm::dvec2(view.position.x - before.x, view.position.z - before.z))) / dt;
            view.speed += (std::min(travelled, 20.0f) - view.speed) * std::min(1.0f, dt * 8.0f);
            view.time += dt;
            // On the wing the wings open and beat (about 2.5 times a second); landed, they fold.
            view.open += ((entry.flying ? 1.0f : 0.0f) - view.open) * std::min(1.0f, dt * 6.0f);
            if (view.open > 0.01f) {
                view.flapClock = std::fmod(view.flapClock + dt * 2.5f * 2.0f * Pi, 2.0f * Pi);
            }
            advance(view, dt, false);
            if (view.phase > 2000.0f * Pi) {
                view.phase = std::fmod(view.phase, 2.0f * Pi);
            }
            place(view);
        }
    }

    std::vector<Tomulo::World::Body> ChickenView::solidBodies() const {
        std::vector<Tomulo::World::Body> bodies;
        for (const auto& entry : chickens) {
            if (entry.second.state != Net::ChickenState::Dead && entry.second.state != Net::ChickenState::Flying) {
                bodies.push_back({entry.second.target, Tomulo::Chickens::bodyRadius(entry.second.species) * entry.second.size,
                                  Tomulo::Chickens::bodyHeight(entry.second.species) * entry.second.size});
            }
        }
        return bodies;
    }

    std::vector<ChickenView::Call> ChickenView::takeCalls() {
        std::vector<Call> taken;
        taken.swap(calls);
        return taken;
    }

    std::vector<ChickenView::Quake> ChickenView::takeQuakes() {
        std::vector<Quake> taken;
        taken.swap(quakes);
        return taken;
    }

    bool ChickenView::nearestBoss(const glm::dvec3& from, float range, float& health, uint8_t& state) const {
        float best = range;
        bool found = false;
        for (const auto& entry : chickens) {
            const View& view = entry.second;
            const float distance = glm::distance(view.position, from);
            if (view.species != Net::Species::Krikkenkakkelkookel || view.state == Net::BossState::Dead || view.state == Net::BossState::Asleep || distance > best) {
                continue;
            }
            best = distance;
            health = static_cast<float>(view.health) / 255.0f;
            state = view.state;
            found = true;
        }
        return found;
    }

    std::vector<glm::dvec3> ChickenView::takeDeaths() {
        std::vector<glm::dvec3> taken;
        taken.swap(deaths);
        return taken;
    }
}
