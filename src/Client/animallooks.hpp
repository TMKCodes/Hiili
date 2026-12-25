#pragma once
#include <cstring>
// The animals' looks: the parts each is made of (standing facing +X), its details, its saddle, a hybrid's make-up, and the
// rig (gait.hpp) worked out from them. No scene, so tools/beastsheet.cpp can draw them with no window; ChickenView places them.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Client/beastshapes.hpp"
#include "Game/beasts.hpp"
#include "Game/breeding.hpp"
#include "Game/chickens.hpp"
#include "Game/npc.hpp"
#include "Game/world.hpp"
#include "Net/protocol.hpp"
#include "gait.hpp"
#include "hybrid.hpp"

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
            // A leg's thigh (1) or shin (2), split by BeastShapes::withDetails to bend at the knee, or the neck rod (Gait::RodSegment:
            // addNeckRod), 0 the rest.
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
            // How far legs swing, the length of a step (m), and the speed that counts as walking.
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
            // A long deep body (its back where a saddle sits), and a neck going forward from the shoulder.
            {{0.00f, 0.95f, 0.00f}, {1.55f, 0.70f, 0.62f}, Hide, false, 0},
            {{0.80f, 1.14f, 0.00f}, {0.30f, 0.44f, 0.34f}, Hide, false, 0},
            // A long head, wet nose, short horns out to the sides, ears below them.
            {{1.05f, 1.24f, 0.00f}, {0.36f, 0.28f, 0.26f}, Hide, true, 0},
            {{1.27f, 1.17f, 0.00f}, {0.16f, 0.19f, 0.21f}, Pink, true, 0},
            {{1.345f, 1.185f, 0.05f}, {0.01f, 0.03f, 0.03f}, Dark, true, 0},
            {{1.345f, 1.185f, -0.05f}, {0.01f, 0.03f, 0.03f}, Dark, true, 0},
            {{0.95f, 1.38f, 0.11f}, {0.05f, 0.14f, 0.05f}, Horn, true, 0},
            {{0.95f, 1.38f, -0.11f}, {0.05f, 0.14f, 0.05f}, Horn, true, 0},
            {{0.90f, 1.27f, 0.19f}, {0.09f, 0.05f, 0.16f}, Dark, true, 0},
            {{0.90f, 1.27f, -0.19f}, {0.09f, 0.05f, 0.16f}, Dark, true, 0},
            {{1.12f, 1.29f, 0.125f}, {0.03f, 0.05f, 0.04f}, Eye, true, 0},
            {{1.12f, 1.29f, -0.125f}, {0.03f, 0.05f, 0.04f}, Eye, true, 0},
            // The udder between the hind legs and its teats, and the tail hanging from the rump.
            {{-0.34f, 0.53f, 0.00f}, {0.34f, 0.20f, 0.30f}, Pink, false, 0},
            {{-0.27f, 0.41f, 0.06f}, {0.03f, 0.06f, 0.03f}, Pink, false, 0},
            {{-0.27f, 0.41f, -0.06f}, {0.03f, 0.06f, 0.03f}, Pink, false, 0},
            {{-0.41f, 0.41f, 0.06f}, {0.03f, 0.06f, 0.03f}, Pink, false, 0},
            {{-0.41f, 0.41f, -0.06f}, {0.03f, 0.06f, 0.03f}, Pink, false, 0},
            {{-0.79f, 0.84f, 0.00f}, {0.05f, 0.64f, 0.05f}, Dark, false, 0},
            {{-0.79f, 0.47f, 0.00f}, {0.11f, 0.26f, 0.11f}, Dark, false, 0},
            {{0.56f, 0.30f, 0.20f}, {0.15f, 0.60f, 0.15f}, "textures/beast_white.png", false, 1},
            {{0.56f, 0.30f, -0.20f}, {0.15f, 0.60f, 0.15f}, "textures/beast_white.png", false, -1},
            {{-0.58f, 0.30f, 0.20f}, {0.15f, 0.60f, 0.15f}, "textures/beast_white.png", false, -1},
            {{-0.58f, 0.30f, -0.20f}, {0.15f, 0.60f, 0.15f}, "textures/beast_white.png", false, 1},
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
            {{0.46f, 0.93f, 0.00f}, {0.22f, 0.14f, 0.23f}, Wool, true, 0},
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
            {{0.26f, 0.58f, 0.00f}, {0.30f, 0.33f, 0.30f}, WolfFur, false, 0},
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
            {{0.66f, 1.45f, 0.00f}, {0.30f, 0.56f, 0.30f}, COAT, false, 0}, \
            {{0.60f, 1.62f, 0.00f}, {0.32f, 0.48f, 0.08f}, MANE, false, 0}, \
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
            {{-1.20f, 0.18f, 0.00f}, {1.40f, 0.17f, 0.26f}, CrocSkin, false, 0},
            {{0.78f, 0.22f, 0.00f}, {0.36f, 0.18f, 0.32f}, CrocSkin, true, 0},
            {{1.15f, 0.18f, 0.00f}, {0.42f, 0.10f, 0.22f}, CrocSkin, true, 0},
            {{1.15f, 0.125f, 0.00f}, {0.38f, 0.02f, 0.23f}, Horn, true, 0},
            {{0.70f, 0.34f, 0.10f}, {0.06f, 0.06f, 0.06f}, "textures/wolf_eye.png", true, 0},
            {{0.70f, 0.34f, -0.10f}, {0.06f, 0.06f, 0.06f}, "textures/wolf_eye.png", true, 0},
            {{0.40f, 0.12f, 0.15f}, {0.14f, 0.24f, 0.12f}, CrocSkin, false, 1},
            {{0.40f, 0.12f, -0.15f}, {0.14f, 0.24f, 0.12f}, CrocSkin, false, -1},
            {{-0.40f, 0.12f, 0.15f}, {0.14f, 0.24f, 0.12f}, CrocSkin, false, -1},
            {{-0.40f, 0.12f, -0.15f}, {0.14f, 0.24f, 0.12f}, CrocSkin, false, 1}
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
        // An owl (a tawny one): upright and round, tawny barred feathers, a big round head with a rusty facial disc, amber eyes and
        // little ear tufts, a pale barred breast, a small dark hooked beak and feathered legs; in the Majestic Owl's colours
        // (owllook.hpp), half a meter tall. The first twelve parts as a crow's (placeBird); then the disc, the tufts and the
        // breast, on the head or the body.
        const Part OwlBirdParts[] = {
            {{0.00f, 0.21f, 0.00f}, {0.22f, 0.27f, 0.22f}, "textures/owl_feather.png", false, 0},
            {{-0.15f, 0.12f, 0.00f}, {0.12f, 0.03f, 0.10f}, "textures/owl_primary.png", false, 0},
            {{0.04f, 0.39f, 0.00f}, {0.17f, 0.16f, 0.19f}, "textures/owl_feather.png", true, 0},
            {{0.145f, 0.365f, 0.00f}, {0.03f, 0.045f, 0.025f}, "textures/owl_beak.png", true, 0},
            {{0.14f, 0.405f, -0.043f}, {0.03f, 0.042f, 0.042f}, "textures/owl_eye.png", true, 0},
            {{0.14f, 0.405f, 0.043f}, {0.03f, 0.042f, 0.042f}, "textures/owl_eye.png", true, 0},
            {{-0.01f, 0.23f, -0.105f}, {0.22f, 0.17f, 0.025f}, "textures/owl_covert.png", false, 0},
            {{-0.01f, 0.23f, 0.105f}, {0.22f, 0.17f, 0.025f}, "textures/owl_covert.png", false, 0},
            {{-0.11f, 0.16f, -0.088f}, {0.12f, 0.10f, 0.02f}, "textures/owl_primary.png", false, 0},
            {{-0.11f, 0.16f, 0.088f}, {0.12f, 0.10f, 0.02f}, "textures/owl_primary.png", false, 0},
            {{0.02f, 0.05f, -0.045f}, {0.035f, 0.10f, 0.035f}, "textures/owl_toe.png", false, 1},
            {{0.02f, 0.05f, 0.045f}, {0.035f, 0.10f, 0.035f}, "textures/owl_toe.png", false, -1},
            {{0.115f, 0.39f, 0.00f}, {0.035f, 0.14f, 0.165f}, "textures/owl_face.png", true, 0},
            {{0.05f, 0.475f, -0.06f}, {0.035f, 0.06f, 0.03f}, "textures/owl_tuft.png", true, 0},
            {{0.05f, 0.475f, 0.06f}, {0.035f, 0.06f, 0.03f}, "textures/owl_tuft.png", true, 0},
            {{0.085f, 0.2f, 0.00f}, {0.07f, 0.2f, 0.16f}, "textures/owl_breast.png", false, 0}
        };
        // A koi, a fish put back in a pond: it swims just under the top of the water, its back at it (Chickens::KoiDraft), white with
        // orange and red patches, the tail wagging as it goes (leg 1). Half a metre long, facing +X.
        // A koi's parts take their pictures from its kind (view.coat, 0 to 9: partTexture): the body's, the two patches on its
        // back, the head's, the spot on the head and the fins' and tail's.
        const char* KoiBase = "koi:base";
        const char* KoiPatchA = "koi:a";
        const char* KoiPatchB = "koi:b";
        const char* KoiHead = "koi:head";
        const char* KoiSpot = "koi:spot";
        const char* KoiFin = "koi:fin";
        const Part KoiParts[] = {
            {{0.00f, 0.07f, 0.00f}, {0.40f, 0.12f, 0.16f}, KoiBase, false, 0},
            {{0.07f, 0.13f, 0.00f}, {0.16f, 0.03f, 0.12f}, KoiPatchA, false, 0},
            {{-0.10f, 0.13f, 0.00f}, {0.12f, 0.03f, 0.11f}, KoiPatchB, false, 0},
            {{0.24f, 0.07f, 0.00f}, {0.12f, 0.10f, 0.12f}, KoiHead, true, 0},
            {{0.25f, 0.125f, 0.00f}, {0.05f, 0.02f, 0.05f}, KoiSpot, true, 0},
            {{-0.28f, 0.07f, 0.00f}, {0.16f, 0.09f, 0.02f}, KoiFin, false, 1},
            {{-0.02f, 0.15f, 0.00f}, {0.14f, 0.05f, 0.015f}, KoiFin, false, 0},
            {{0.10f, 0.03f, 0.10f}, {0.08f, 0.015f, 0.05f}, KoiFin, false, 0},
            {{0.10f, 0.03f, -0.10f}, {0.08f, 0.015f, 0.05f}, KoiFin, false, 0},
            {{0.29f, 0.09f, 0.055f}, {0.02f, 0.02f, 0.01f}, Eye, true, 0},
            {{0.29f, 0.09f, -0.055f}, {0.02f, 0.02f, 0.01f}, Eye, true, 0}
        };
        // By kind: base, patch a, patch b, head, spot, fins (textures/beast_*.png).
        struct KoiColours {
            const char* base;
            const char* a;
            const char* b;
            const char* head;
            const char* spot;
            const char* fin;
        };
        inline const KoiColours& koiColours(int kind) {
            static const KoiColours kinds[] = {
                // kohaku: white with red patches
                {"white", "red", "red", "white", "red", "white"},
                // sanke: white with red and black
                {"white", "red", "black", "white", "white", "white"},
                // showa: black with red and white
                {"black", "red", "white", "black", "red", "black"},
                // ogon: one gold
                {"golden", "golden", "golden", "golden", "golden", "golden"},
                // utsuri: black with white
                {"black", "white", "white", "black", "black", "black"},
                // asagi: blue-grey back, orange fins
                {"blue", "grey", "blue", "blue", "blue", "orange"},
                // tancho: white with the one red spot on the head
                {"white", "white", "white", "white", "red", "white"},
                // benigoi: all red
                {"red", "red", "red", "red", "red", "orange"},
                // chagoi: brown
                {"brown", "brown", "brown", "brown", "brown", "darkbrown"},
                // bekko: white with black spots
                {"white", "black", "black", "white", "white", "white"}
            };
            return kinds[kind < 0 || kind >= 10 ? 0 : kind];
        }
        const SpeciesLook KoiLook = {KoiParts, sizeof(KoiParts) / sizeof(KoiParts[0]), 0.07f, 0.08f, 0.05f, 0.3f, 0.15f, 0.08f, 0.22f};
        const SpeciesLook OwlBirdLook = {OwlBirdParts, sizeof(OwlBirdParts) / sizeof(OwlBirdParts[0]), 0.2f, 0.11f, 0.05f, 0.22f, 0.25f, 0.28f, 0.3f};
        // A chimera: a lion's body and dark mane, a goat's neck and head with horns up on its back, a snake for a tail and a bat's
        // wings. (The last number of a part: its shape, BeastShapes::shapeFor.)
        const char* ChimeraFur = "textures/beast_golden.png";
        const char* ChimeraMane = "textures/beast_shaggy.png";
        const char* ChimeraGoat = "textures/beast_cream.png";
        const char* ChimeraHorn = "textures/cow_horn.png";
        const char* ChimeraEye = "textures/boss_eye.png";
        const char* ChimeraSnake = "textures/frog_skin.png";
        const char* ChimeraWing = "textures/boss_wing.png";
        const Part ChimeraParts[] = {
            {{0.00f, 0.80f, 0.00f}, {1.20f, 0.54f, 0.48f}, ChimeraFur, false, 0},
            {{0.46f, 0.90f, 0.00f}, {0.24f, 0.70f, 0.62f}, ChimeraMane, false, 0},
            {{0.74f, 0.98f, 0.00f}, {0.36f, 0.34f, 0.34f}, ChimeraFur, true, 0},
            {{0.96f, 0.92f, 0.00f}, {0.20f, 0.17f, 0.21f}, ChimeraFur, true, 0},
            {{0.88f, 1.04f, 0.09f}, {0.04f, 0.04f, 0.05f}, ChimeraEye, true, 0},
            {{0.88f, 1.04f, -0.09f}, {0.04f, 0.04f, 0.05f}, ChimeraEye, true, 0},
            {{0.66f, 1.18f, 0.12f}, {0.05f, 0.12f, 0.09f}, ChimeraFur, true, 0},
            {{0.66f, 1.18f, -0.12f}, {0.05f, 0.12f, 0.09f}, ChimeraFur, true, 0},
            {{0.06f, 1.28f, 0.00f}, {0.24f, 0.52f, 0.20f}, ChimeraGoat, false, 0, false, 6},
            {{0.16f, 1.58f, 0.00f}, {0.26f, 0.20f, 0.18f}, ChimeraGoat, false, 0, false, 5},
            {{0.33f, 1.54f, 0.00f}, {0.16f, 0.12f, 0.12f}, ChimeraGoat, false, 0, false, 12},
            {{0.29f, 1.44f, 0.00f}, {0.05f, 0.16f, 0.05f}, ChimeraMane, false, 0, false, 24},
            {{0.23f, 1.62f, 0.085f}, {0.04f, 0.04f, 0.03f}, ChimeraEye, false, 0},
            {{0.23f, 1.62f, -0.085f}, {0.04f, 0.04f, 0.03f}, ChimeraEye, false, 0},
            {{0.09f, 1.60f, 0.14f}, {0.08f, 0.04f, 0.14f}, ChimeraGoat, false, 0, false, 13},
            {{0.09f, 1.60f, -0.14f}, {0.08f, 0.04f, 0.14f}, ChimeraGoat, false, 0, false, 13},
            {{0.02f, 1.78f, 0.09f}, {0.30f, 0.28f, 0.14f}, ChimeraHorn, false, 0, false, BeastShapes::segmentOf(BeastShapes::HornLeft)},
            {{0.02f, 1.78f, -0.09f}, {0.30f, 0.28f, 0.14f}, ChimeraHorn, false, 0, false, BeastShapes::segmentOf(BeastShapes::HornRight)},
            {{-0.20f, 1.12f, 0.36f}, {0.40f, 0.04f, 0.34f}, ChimeraWing, false, 0},
            {{-0.20f, 1.12f, -0.36f}, {0.40f, 0.04f, 0.34f}, ChimeraWing, false, 0},
            {{-1.05f, 0.84f, 0.00f}, {1.00f, 0.12f, 0.12f}, ChimeraSnake, false, 0},
            {{-1.59f, 0.84f, 0.00f}, {0.18f, 0.11f, 0.14f}, ChimeraSnake, false, 0},
            {{-1.64f, 0.88f, 0.05f}, {0.03f, 0.03f, 0.03f}, ChimeraEye, false, 0},
            {{-1.64f, 0.88f, -0.05f}, {0.03f, 0.03f, 0.03f}, ChimeraEye, false, 0},
            {{0.40f, 0.30f, 0.17f}, {0.17f, 0.60f, 0.17f}, ChimeraFur, false, 1},
            {{0.40f, 0.30f, -0.17f}, {0.17f, 0.60f, 0.17f}, ChimeraFur, false, -1},
            {{-0.40f, 0.30f, 0.17f}, {0.17f, 0.60f, 0.17f}, ChimeraFur, false, -1},
            {{-0.40f, 0.30f, -0.17f}, {0.17f, 0.60f, 0.17f}, ChimeraFur, false, 1}
        };
        // A manticore: a lion's body, rust red, a bearded face in a black mane, horns, bat wings and a scorpion's tail with a sting.
        const char* ManticoreHide = "textures/beast_rust.png";
        const char* ManticoreFace = "textures/beast_tan.png";
        const char* ManticoreBeard = "textures/beast_black.png";
        const char* ManticoreWing = "textures/boss_wing.png";
        const char* ManticoreTail = "textures/beast_chitin.png";
        const char* ManticoreSting = "textures/boss_quill.png";
        const char* ManticoreHorn = "textures/cow_horn.png";
        const char* ManticoreEye = "textures/boss_eye.png";
        const Part ManticoreParts[] = {
            {{0.00f, 0.86f, 0.00f}, {1.24f, 0.58f, 0.54f}, ManticoreHide, false, 0},
            {{0.48f, 0.98f, 0.00f}, {0.24f, 0.74f, 0.68f}, ManticoreBeard, false, 0},
            {{0.76f, 1.06f, 0.00f}, {0.36f, 0.38f, 0.36f}, ManticoreFace, true, 0},
            {{0.96f, 0.98f, 0.00f}, {0.14f, 0.18f, 0.22f}, ManticoreFace, true, 0},
            {{0.92f, 0.78f, 0.00f}, {0.12f, 0.24f, 0.20f}, ManticoreBeard, true, 0, false, 24},
            {{0.90f, 1.12f, 0.09f}, {0.04f, 0.04f, 0.05f}, ManticoreEye, true, 0},
            {{0.90f, 1.12f, -0.09f}, {0.04f, 0.04f, 0.05f}, ManticoreEye, true, 0},
            {{0.74f, 1.32f, 0.14f}, {0.07f, 0.26f, 0.07f}, ManticoreHorn, true, 0},
            {{0.74f, 1.32f, -0.14f}, {0.07f, 0.26f, 0.07f}, ManticoreHorn, true, 0},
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
        // Scylla: a long dark green sea body with three dogs' heads rearing on bent necks, snarling, tentacles curling round them, a spiked back
        // and a finned tail.
        // (A sea animal's parts stand on the bottom of its body in the water: the back breaks the surface.)
        const char* ScyllaSkin = "textures/croc_skin.png";
        const char* ScyllaBelly = "textures/croc_belly.png";
        const char* ScyllaTentacle = "textures/boss_tentacle.png";
        const char* ScyllaEye = "textures/boss_eye.png";
        const char* ScyllaFin = "textures/boss_scales.png";
        const char* ScyllaTooth = "textures/beast_ivory.png";
        const Part ScyllaParts[] = {
            {{0.00f, 0.32f, 0.00f}, {1.70f, 0.66f, 0.68f}, ScyllaSkin, false, 0, false, BeastShapes::segmentOf(BeastShapes::BeastTorso)},
            {{0.00f, 0.05f, 0.00f}, {1.30f, 0.14f, 0.46f}, ScyllaBelly, false, 0, false, 11},
            {{-0.10f, 0.76f, 0.00f}, {1.30f, 0.42f, 0.08f}, ScyllaFin, false, 0, false, BeastShapes::segmentOf(BeastShapes::Ridge)},
            {{0.72f, 0.64f, 0.00f}, {0.62f, 0.86f, 0.34f}, ScyllaSkin, true, 0, false, BeastShapes::segmentOf(BeastShapes::HydraNeck)},
            {{1.10f, 1.02f, 0.00f}, {0.42f, 0.30f, 0.32f}, ScyllaSkin, true, 0, false, 5},
            {{1.36f, 0.97f, 0.00f}, {0.34f, 0.18f, 0.22f}, ScyllaSkin, true, 0, false, 12},
            {{1.31f, 0.86f, 0.00f}, {0.42f, 0.12f, 0.20f}, ScyllaBelly, true, 0, false, BeastShapes::segmentOf(BeastShapes::Jaw)},
            {{1.38f, 0.88f, 0.00f}, {0.30f, 0.11f, 0.20f}, ScyllaTooth, true, 0, false, BeastShapes::segmentOf(BeastShapes::Teeth)},
            {{1.20f, 1.07f, 0.13f}, {0.07f, 0.07f, 0.07f}, ScyllaEye, true, 0, false, 0},
            {{1.20f, 1.07f, -0.13f}, {0.07f, 0.07f, 0.07f}, ScyllaEye, true, 0, false, 0},
            {{1.18f, 1.13f, 0.12f}, {0.24f, 0.11f, 0.12f}, ScyllaSkin, true, 0, false, BeastShapes::segmentOf(BeastShapes::BrowLeft)},
            {{1.18f, 1.13f, -0.12f}, {0.24f, 0.11f, 0.12f}, ScyllaSkin, true, 0, false, BeastShapes::segmentOf(BeastShapes::BrowRight)},
            {{0.96f, 1.20f, 0.11f}, {0.05f, 0.18f, 0.09f}, ScyllaFin, true, 0, false, 13},
            {{0.96f, 1.20f, -0.11f}, {0.05f, 0.18f, 0.09f}, ScyllaFin, true, 0, false, 13},
            {{0.64f, 0.59f, 0.36f}, {0.53f, 0.74f, 0.29f}, ScyllaSkin, true, 0, false, BeastShapes::segmentOf(BeastShapes::HydraNeck)},
            {{0.97f, 0.91f, 0.36f}, {0.36f, 0.26f, 0.28f}, ScyllaSkin, true, 0, false, 5},
            {{1.19f, 0.87f, 0.36f}, {0.29f, 0.15f, 0.19f}, ScyllaSkin, true, 0, false, 12},
            {{1.15f, 0.78f, 0.36f}, {0.36f, 0.10f, 0.17f}, ScyllaBelly, true, 0, false, BeastShapes::segmentOf(BeastShapes::Jaw)},
            {{1.21f, 0.79f, 0.36f}, {0.26f, 0.09f, 0.17f}, ScyllaTooth, true, 0, false, BeastShapes::segmentOf(BeastShapes::Teeth)},
            {{1.05f, 0.96f, 0.47f}, {0.06f, 0.06f, 0.06f}, ScyllaEye, true, 0, false, 0},
            {{1.05f, 0.96f, 0.25f}, {0.06f, 0.06f, 0.06f}, ScyllaEye, true, 0, false, 0},
            {{1.04f, 1.01f, 0.46f}, {0.21f, 0.09f, 0.10f}, ScyllaSkin, true, 0, false, BeastShapes::segmentOf(BeastShapes::BrowLeft)},
            {{1.04f, 1.01f, 0.26f}, {0.21f, 0.09f, 0.10f}, ScyllaSkin, true, 0, false, BeastShapes::segmentOf(BeastShapes::BrowRight)},
            {{0.85f, 1.07f, 0.45f}, {0.04f, 0.15f, 0.08f}, ScyllaFin, true, 0, false, 13},
            {{0.85f, 1.07f, 0.27f}, {0.04f, 0.15f, 0.08f}, ScyllaFin, true, 0, false, 13},
            {{0.64f, 0.59f, -0.36f}, {0.53f, 0.74f, 0.29f}, ScyllaSkin, true, 0, false, BeastShapes::segmentOf(BeastShapes::HydraNeck)},
            {{0.97f, 0.91f, -0.36f}, {0.36f, 0.26f, 0.28f}, ScyllaSkin, true, 0, false, 5},
            {{1.19f, 0.87f, -0.36f}, {0.29f, 0.15f, 0.19f}, ScyllaSkin, true, 0, false, 12},
            {{1.15f, 0.78f, -0.36f}, {0.36f, 0.10f, 0.17f}, ScyllaBelly, true, 0, false, BeastShapes::segmentOf(BeastShapes::Jaw)},
            {{1.21f, 0.79f, -0.36f}, {0.26f, 0.09f, 0.17f}, ScyllaTooth, true, 0, false, BeastShapes::segmentOf(BeastShapes::Teeth)},
            {{1.05f, 0.96f, -0.25f}, {0.06f, 0.06f, 0.06f}, ScyllaEye, true, 0, false, 0},
            {{1.05f, 0.96f, -0.47f}, {0.06f, 0.06f, 0.06f}, ScyllaEye, true, 0, false, 0},
            {{1.04f, 1.01f, -0.26f}, {0.21f, 0.09f, 0.10f}, ScyllaSkin, true, 0, false, BeastShapes::segmentOf(BeastShapes::BrowLeft)},
            {{1.04f, 1.01f, -0.46f}, {0.21f, 0.09f, 0.10f}, ScyllaSkin, true, 0, false, BeastShapes::segmentOf(BeastShapes::BrowRight)},
            {{0.85f, 1.07f, -0.27f}, {0.04f, 0.15f, 0.08f}, ScyllaFin, true, 0, false, 13},
            {{0.85f, 1.07f, -0.45f}, {0.04f, 0.15f, 0.08f}, ScyllaFin, true, 0, false, 13},
            {{0.62f, 0.02f, 0.34f}, {0.80f, 0.50f, 0.34f}, ScyllaTentacle, false, 1, false, BeastShapes::segmentOf(BeastShapes::Trunk)},
            {{0.62f, 0.02f, -0.34f}, {0.80f, 0.50f, 0.34f}, ScyllaTentacle, false, -1, false, BeastShapes::segmentOf(BeastShapes::Trunk)},
            {{0.20f, 0.02f, 0.40f}, {0.80f, 0.50f, 0.34f}, ScyllaTentacle, false, -1, false, BeastShapes::segmentOf(BeastShapes::Trunk)},
            {{0.20f, 0.02f, -0.40f}, {0.80f, 0.50f, 0.34f}, ScyllaTentacle, false, 1, false, BeastShapes::segmentOf(BeastShapes::Trunk)},
            {{-0.25f, 0.02f, 0.37f}, {0.80f, 0.50f, 0.34f}, ScyllaTentacle, false, 1, false, BeastShapes::segmentOf(BeastShapes::Trunk)},
            {{-0.25f, 0.02f, -0.37f}, {0.80f, 0.50f, 0.34f}, ScyllaTentacle, false, -1, false, BeastShapes::segmentOf(BeastShapes::Trunk)},
            {{-1.10f, 0.34f, 0.00f}, {0.90f, 0.34f, 0.30f}, ScyllaSkin, false, 0},
            {{-1.62f, 0.46f, 0.00f}, {0.34f, 0.72f, 0.06f}, ScyllaFin, false, 1}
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
            {{-0.16f, 0.90f, 0.28f}, {0.92f, 0.46f, 0.05f}, GriffinFeather, false, 0},
            {{-0.16f, 0.90f, -0.28f}, {0.92f, 0.46f, 0.05f}, GriffinFeather, false, 0},
            {{-0.92f, 0.82f, 0.00f}, {0.76f, 0.09f, 0.09f}, GriffinFur, false, 0},
            {{-1.32f, 0.82f, 0.00f}, {0.16f, 0.14f, 0.14f}, GriffinWhite, false, 0},
            {{0.26f, 0.34f, 0.15f}, {0.10f, 0.66f, 0.10f}, GriffinBeak, false, 1},
            {{0.26f, 0.34f, -0.15f}, {0.10f, 0.66f, 0.10f}, GriffinBeak, false, -1},
            {{-0.42f, 0.34f, 0.15f}, {0.16f, 0.66f, 0.16f}, GriffinFur, false, -1},
            {{-0.42f, 0.34f, -0.15f}, {0.16f, 0.66f, 0.16f}, GriffinFur, false, 1}
        };
        const SpeciesLook Looks[] = {
            {ChickenParts, sizeof(ChickenParts) / sizeof(ChickenParts[0]), 0.30f, 0.14f, 0.07f, 0.28f, 0.6f, 0.3f, 0.4f},
            {CowParts, sizeof(CowParts) / sizeof(CowParts[0]), 0.95f, 0.33f, 0.20f, 0.8f, 0.5f, 0.95f, 0.85f},
            {DuckParts, sizeof(DuckParts) / sizeof(DuckParts[0]), 0.08f, 0.10f, 0.0f, 0.3f, 0.3f, 0.12f, 0.3f},
            {FrogParts, sizeof(FrogParts) / sizeof(FrogParts[0]), 0.05f, 0.05f, 0.06f, 0.4f, 0.5f, 0.06f, 0.22f},
            // The boss has parts of its own (bossview.cpp); this is its stride and where it is struck.
            {nullptr, 0, 1.4f, 0.65f, 0.0f, 1.8f, 2.0f, 1.5f, 1.5f},
            {SheepParts, sizeof(SheepParts) / sizeof(SheepParts[0]), 0.62f, 0.28f, 0.16f, 0.6f, 0.4f, 0.65f, 0.55f},
            {WolfParts, sizeof(WolfParts) / sizeof(WolfParts[0]), 0.56f, 0.16f, 0.22f, 0.9f, 0.6f, 0.55f, 0.5f},
            {HorseParts, sizeof(HorseParts) / sizeof(HorseParts[0]), 1.15f, 0.28f, 0.30f, 1.5f, 0.6f, 1.2f, 0.9f},
            {UnicornParts, sizeof(UnicornParts) / sizeof(UnicornParts[0]), 1.15f, 0.28f, 0.30f, 1.5f, 0.6f, 1.25f, 0.95f},
            {PigParts, sizeof(PigParts) / sizeof(PigParts[0]), 0.50f, 0.26f, 0.12f, 0.5f, 0.4f, 0.5f, 0.5f},
            {CrocodileParts, sizeof(CrocodileParts) / sizeof(CrocodileParts[0]), 0.22f, 0.21f, 0.15f, 0.5f, 0.3f, 0.25f, 0.65f},
            {DolphinParts, sizeof(DolphinParts) / sizeof(DolphinParts[0]), 0.25f, 0.21f, 0.12f, 1.5f, 1.0f, 0.25f, 0.55f},
            {SharkParts, sizeof(SharkParts) / sizeof(SharkParts[0]), 0.30f, 0.25f, 0.15f, 1.5f, 1.0f, 0.3f, 0.65f},
            {WhaleParts, sizeof(WhaleParts) / sizeof(WhaleParts[0]), 0.80f, 0.80f, 0.4f, 3.0f, 0.8f, 0.8f, 1.6f},
            {OctopusParts, sizeof(OctopusParts) / sizeof(OctopusParts[0]), 0.30f, 0.25f, 0.12f, 0.4f, 0.15f, 0.4f, 0.55f},
            {CrowParts, sizeof(CrowParts) / sizeof(CrowParts[0]), 0.17f, 0.07f, 0.05f, 0.25f, 0.3f, 0.18f, 0.25f},
            {EagleParts, sizeof(EagleParts) / sizeof(EagleParts[0]), 0.374f, 0.155f, 0.1f, 0.45f, 0.3f, 0.4f, 0.45f},
            {ChimeraParts, sizeof(ChimeraParts) / sizeof(ChimeraParts[0]), 0.80f, 0.23f, 0.30f, 1.2f, 0.6f, 0.9f, 0.7f},
            {ManticoreParts, sizeof(ManticoreParts) / sizeof(ManticoreParts[0]), 0.86f, 0.26f, 0.32f, 1.2f, 0.6f, 1.0f, 0.75f},
            {ScyllaParts, sizeof(ScyllaParts) / sizeof(ScyllaParts[0]), 0.30f, 0.30f, 0.15f, 1.5f, 1.0f, 0.4f, 0.8f},
            {GriffinParts, sizeof(GriffinParts) / sizeof(GriffinParts[0]), 0.80f, 0.22f, 0.30f, 1.2f, 0.6f, 0.9f, 0.8f}
        };
        // The beasts' parts and looks (BeastLooks, by species from Beasts::FirstSpecies).
#include "beastlooks.inl"
        // The people are drawn as the players are (the application: ChickenView::people); this is their stride and where they
        // are struck.
        const SpeciesLook PersonLook = {nullptr, 0, 0.9f, 0.25f, 0.0f, 0.8f, 1.1f, 1.0f, 0.45f};
        const SpeciesLook& baseLookOf(uint8_t species) {
            if (Tomulo::Npc::person(species)) {
                return PersonLook;
            }
            if (species >= Tomulo::Beasts::FirstSpecies && species < Tomulo::Beasts::FirstSpecies + Tomulo::Beasts::Count) {
                return BeastLooks[species - Tomulo::Beasts::FirstSpecies];
            }
            if (species == Net::Species::Owl) {
                return OwlBirdLook;
            }
            if (species == Net::Species::Koi) {
                return KoiLook;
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
        // Whether a kind is a monster (two animals in one, spines on its back) and whether it hunts (fangs, and claws for hooves).
        bool monsterKind(uint8_t species) {
            if (species == Net::Species::Chimera || species == Net::Species::Manticore || species == Net::Species::Griffin) {
                return true;
            }
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
            return beast != nullptr && beast->chimera;
        }
        bool huntingKind(uint8_t species) {
            if (monsterKind(species) || species == Net::Species::Wolf || species == Net::Species::Crocodile) {
                return true;
            }
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
            return beast != nullptr && beast->temper == Tomulo::Beasts::Temper::Aggressive;
        }
        // What a kind does with its head standing still (Gait::dip).
        Tomulo::Gait::Idle idleOf(uint8_t species) {
            using Tomulo::Gait::Idle;
            switch (species) {
                case Net::Species::Chicken: return Idle::Peck;
                case Net::Species::Crocodile: return Idle::Snap;
                case Net::Species::Wolf:
                case Net::Species::Chimera:
                case Net::Species::Manticore:
                case Net::Species::Griffin: return Idle::Sniff;
                default: break;
            }
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
            if (beast == nullptr) {
                return Idle::Graze;
            }
            if (beast->temper == Tomulo::Beasts::Temper::Aggressive) {
                return Idle::Sniff;
            }
            for (const char* bird : {"wild turkey", "peacock", "emu", "ostrich", "cassowary"}) {
                if (std::string(beast->name) == bird) {
                    return Idle::Peck;
                }
            }
            return Idle::Graze;
        }
        // A walker's legs go on up into its body, to its middle: the body is round and may be drawn up underneath, and they would
        // hang under its curve from where its underside was flat. Each turns at the hip, up there.
        void legsIntoBody(std::vector<Part>& parts) {
            const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
            if (fit.torso < 0 || !fit.walks) {
                return;
            }
            const Part torso = parts[fit.torso];
            const float underside = torso.offset.y - 0.5f * torso.size.y, hip = torso.offset.y;
            // (Four legs stand a little farther forward than they were laid out: a foreleg comes down near the front of the chest, and
            // a hind leg leans back from its hip.)
            if (fit.hip.size() == 4) {
                for (Part& p : parts) {
                    if (p.leg != 0 && !p.saddle) p.offset.x += 0.05f * torso.size.x;
                }
            }
            for (Part& p : parts) {
                // (A foot that is a flat plate has some height to it.)
                if (p.leg != 0 && !p.saddle && p.size.y < 0.3f * p.size.x) {
                    const float low = p.offset.y - 0.5f * p.size.y;
                    p.size.y = 0.34f * p.size.x;
                    p.offset.y = low + 0.5f * p.size.y;
                }
                const float top = p.offset.y + 0.5f * p.size.y, bottom = p.offset.y - 0.5f * p.size.y;
                if (p.leg == 0 || p.saddle || top >= hip || top < underside - 0.05f * torso.size.y || p.size.y < 1.5f * std::max(p.size.x, p.size.z)
                    || std::fabs(p.offset.x - torso.offset.x) > 0.5f * torso.size.x || std::fabs(p.offset.z) > 0.5f * torso.size.z) {
                    continue;
                }
                p.offset.y = 0.5f * (bottom + hip);
                p.size.y = hip - bottom;
            }
        }
        // Whether a tail part becomes a chain (shapeTail): long and straight, round, leaving the rump along the middle. Not a sting.
        bool chainTail(const Part& tail, const Part& torso) {
            const float back = torso.offset.x - 0.5f * torso.size.x;
            return tail.offset.x + 0.5f * tail.size.x > back - 0.05f * torso.size.x && std::fabs(tail.offset.z) < 0.01f && tail.size.x >= 3.0f * std::max(tail.size.y, tail.size.z)
                   && tail.size.y >= 0.4f * tail.size.z && tail.texture != nullptr && std::string(tail.texture).find("chitin") == std::string::npos;
        }
        // Nothing floats: the parts are drawn round now, and what was set just off a box stands off a curve. Whatever does not reach
        // the body by way of other parts is slid, with all that touches it, the shortest way till it does (not up or down if a leg
        // goes with it: its feet stay on the ground).
        void closeGaps(std::vector<Part>& parts) {
            const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
            if (fit.torso < 0) {
                return;
            }
            const size_t count = parts.size();
            const auto gapTo = [&](size_t a, size_t b, bool hair = false) {
                // (How far to move a to overlap b; zero along an axis where they already do. By a good part of the thinner one's
                // size, not by a hair: the shapes are rounder than their boxes, and boxes touching at a corner leave the shapes apart.)
                glm::vec3 move(0.0f);
                for (int axis = 0; axis < 3; axis++) {
                    // (The sections of a leg only meet, and are moved by nothing here.)
                    const float deep = hair || (parts[a].leg != 0 && parts[b].leg != 0) ? 0.002f : std::min(0.3f * std::min(parts[a].size[axis], parts[b].size[axis]), 0.08f);
                    // (The torso by what it fills: it closes in at its ends and edges, and a box's corner is empty air.)
                    const float sizeA = parts[a].size[axis] * (static_cast<int>(a) == fit.torso ? 0.7f : 1.0f), sizeB = parts[b].size[axis] * (static_cast<int>(b) == fit.torso ? 0.7f : 1.0f);
                    const float lowA = parts[a].offset[axis] - 0.5f * sizeA, highA = parts[a].offset[axis] + 0.5f * sizeA;
                    const float lowB = parts[b].offset[axis] - 0.5f * sizeB, highB = parts[b].offset[axis] + 0.5f * sizeB;
                    if (highA < lowB + deep) move[axis] = lowB + deep - highA;
                    else if (lowA > highB - deep) move[axis] = highB - deep - lowA;
                }
                return move;
            };
            std::vector<char> joined(count, 0), wing(count, 0);
            joined[fit.torso] = 1;
            for (size_t i = 0; i < count; i++) {
                // (A tail that meets the rump stays: shapeTail roots it there, and slid forward now it would stop being a tail, hidden in
                // the body but for what hangs out under it.)
                const Part& body = parts[fit.torso];
                const bool meetsRump = parts[i].offset.x + 0.5f * parts[i].size.x > body.offset.x - 0.5f * body.size.x - 0.03f;
                joined[i] = joined[i] || parts[i].saddle || (fit.role[i] == Tomulo::Gait::Tail && (chainTail(parts[i], body) || meetsRump));
                // (Wings too: seatWings seats them next, and pushed in now they would stop being wings.)
                wing[i] = Tomulo::Hybrid::wing(parts[i], body, fit.role[i]) ? 1 : 0;
                joined[i] = joined[i] || wing[i];
            }
            const auto spread = [&]() {
                for (bool grew = true; grew;) {
                    grew = false;
                    for (size_t i = 0; i < count; i++) {
                        if (joined[i]) continue;
                        for (size_t j = 0; j < count && !joined[i]; j++) {
                            // (Nothing is held on by a wing, which is about to move.)
                            if (joined[j] && !parts[j].saddle && !wing[j] && glm::length(gapTo(i, j)) < 0.001f) {
                                joined[i] = 1;
                                grew = true;
                            }
                        }
                    }
                }
            };
            spread();
            while (true) {
                // The floating part nearest to what is joined.
                int nearest = -1, to = -1;
                float best = 1.0e9f;
                for (size_t i = 0; i < count; i++) {
                    if (joined[i]) continue;
                    for (size_t j = 0; j < count; j++) {
                        // (Not toward a leg, unless it is one: a tail or a horn belongs on the body, not pulled aside to the nearest leg.)
                        if (!joined[j] || parts[j].saddle || wing[j] || (parts[j].leg != 0 && parts[i].leg == 0)) continue;
                        const float gap = glm::length(gapTo(i, j));
                        if (gap < best) {
                            best = gap;
                            nearest = static_cast<int>(i);
                            to = static_cast<int>(j);
                        }
                    }
                }
                if (nearest < 0) {
                    return;
                }
                // It and what hangs on it move together.
                std::vector<char> group(count, 0);
                group[nearest] = 1;
                for (bool grew = true; grew;) {
                    grew = false;
                    for (size_t i = 0; i < count; i++) {
                        if (joined[i] || group[i]) continue;
                        for (size_t j = 0; j < count && !group[i]; j++) {
                            if (group[j] && glm::length(gapTo(i, j, true)) < 0.02f) {
                                group[i] = 1;
                                grew = true;
                            }
                        }
                    }
                }
                glm::vec3 move = gapTo(static_cast<size_t>(nearest), static_cast<size_t>(to));
                for (size_t i = 0; i < count; i++) {
                    if (group[i] && parts[i].leg != 0) move.y = 0.0f;
                    // (What is on the animal's middle stays on it: it would stand lopsided.)
                    if (group[i] && std::fabs(parts[i].offset.z) < 0.01f) move.z = 0.0f;
                }
                for (size_t i = 0; i < count; i++) {
                    if (group[i]) {
                        parts[i].offset += move;
                        joined[i] = 1;
                    }
                }
                spread();
            }
        }
        // A scorpion's tail on a walker, however it was laid out in sticks: taken up and made again as one tail, six pieces from inside
        // the rump (Gait's arch), rising and curling forward over the back, with a bulb at its end and the sting hanging from that.
        void stingTail(std::vector<Part>& parts) {
            const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
            if (fit.torso < 0 || !fit.walks) {
                return;
            }
            const Part torso = parts[fit.torso];
            const auto has = [](const Part& q, const char* word) { return q.texture != nullptr && std::string(q.texture).find(word) != std::string::npos; };
            const float back = torso.offset.x - 0.5f * torso.size.x;
            std::vector<size_t> old;
            float length = 0.0f, thick = 0.0f, mostAlong = 0.0f;
            const char* body = nullptr;
            const char* point = nullptr;
            for (size_t i = 0; i < parts.size(); i++) {
                const Part& p = parts[i];
                const bool behind = p.offset.x < torso.offset.x - 0.2f * torso.size.x;
                if (p.head || p.leg != 0 || p.saddle || !behind || std::fabs(p.offset.z) > 0.01f || static_cast<int>(i) == fit.torso) continue;
                const float along = std::max({p.size.x, p.size.y, p.size.z});
                if (has(p, "chitin") || has(p, "tail") || has(p, "croc_dark")) {
                    old.push_back(i);
                    length += along;
                    if (along > mostAlong) {
                        mostAlong = along;
                        body = p.texture;
                        thick = std::max(0.08f, std::min({p.size.x, p.size.y, p.size.z}));
                    }
                } else if (has(p, "sting") || has(p, "boss_quill") || has(p, "beast_red")) {
                    old.push_back(i);
                    point = p.texture;
                }
            }
            // (Only what has a sting, or a tail of chitin: a crocodile's dark scales are not a scorpion's.)
            const bool chitin = body != nullptr && std::string(body).find("chitin") != std::string::npos;
            if (body == nullptr || length < 0.35f || (!chitin && point == nullptr)) {
                return;
            }
            length = std::max(length, 0.8f * torso.size.y + 0.4f);
            const float root = back + 0.16f * torso.size.x;
            const float height = torso.offset.y + 0.28f * torso.size.y;
            std::sort(old.begin(), old.end(), std::greater<size_t>());
            Part like = parts[old.back()];
            for (const size_t i : old) {
                parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(i));
            }
            like.head = false;
            like.leg = 0;
            like.bare = false;
            like.saddle = false;
            const int pieces = Tomulo::Gait::MostTailPieces;
            const float each = length / static_cast<float>(pieces);
            for (int k = 0; k < pieces; k++) {
                Part piece = like;
                const float scale = 1.0f - 0.45f * static_cast<float>(k) / static_cast<float>(pieces - 1);
                piece.texture = body;
                piece.size = glm::vec3(1.16f * each, thick * scale, thick * scale);
                piece.offset = glm::vec3(root - each * (static_cast<float>(k) + 0.5f), height, 0.0f);
                piece.segment = static_cast<unsigned char>(Tomulo::Gait::ArchPiece + k);
                parts.push_back(piece);
            }
            // (The bulb and the sting, on the last piece: as it lies curled over, its up is down.)
            const float end = root - each * static_cast<float>(pieces);
            Part bulb = like;
            bulb.texture = body;
            bulb.size = glm::vec3(1.5f * thick, 1.2f * thick, 1.2f * thick);
            bulb.offset = glm::vec3(end - 0.2f * thick, height, 0.0f);
            bulb.segment = 11;
            parts.push_back(bulb);
            Part sting = like;
            sting.texture = point != nullptr ? point : body;
            sting.size = glm::vec3(0.55f * thick, 2.2f * thick, 0.55f * thick);
            sting.offset = glm::vec3(end - 0.5f * thick, height + 0.5f * sting.size.y + 0.3f * thick, 0.0f);
            sting.segment = 43;
            parts.push_back(sting);
        }
        // A walker's tail. A long one sticking straight out, all one part, goes in three pieces from inside the rump (Gait's chain),
        // and hangs in a curve; a long one hanging down is a tail of hair, broader, from the top of the rump.
        void shapeTail(std::vector<Part>& parts) {
            const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
            if (fit.torso < 0 || !fit.walks) {
                return;
            }
            const Part torso = parts[fit.torso];
            const float back = torso.offset.x - 0.5f * torso.size.x;
            const size_t count = parts.size();
            bool split = false;
            for (size_t i = 0; i < count; i++) {
                if (fit.role[i] != Tomulo::Gait::Tail || parts[i].segment != 0) continue;
                const Part tail = parts[i];
                // (The tail itself: not a thin strip along a thicker one.)
                bool thickest = true;
                for (size_t j = 0; j < count; j++) {
                    if (j != i && fit.role[j] == Tomulo::Gait::Tail && parts[j].size.x >= 0.5f * tail.size.x && std::max(parts[j].size.y, parts[j].size.z) > 1.3f * std::max(tail.size.y, tail.size.z)) thickest = false;
                }
                if (!split && thickest && chainTail(tail, torso)) {
                    split = true;
                    const float end = tail.offset.x - 0.5f * tail.size.x;
                    const float root = std::max(tail.offset.x + 0.5f * tail.size.x, back + 0.16f * torso.size.x);
                    // (Three pieces, more the longer it is for its thickness, so it bends smoothly.)
                    const int pieces = std::clamp(static_cast<int>((root - end) / (1.4f * std::max(tail.size.y, tail.size.z))), 3, Tomulo::Gait::MostTailPieces);
                    const float each = (root - end) / static_cast<float>(pieces);
                    const bool bushy = std::max(tail.size.y, tail.size.z) >= 0.3f * torso.size.y;
                    // (What is on its end, a tuft: no ball on a stick, but a soft end to it, a little thicker than the tail there.)
                    const float tipThick = std::max(tail.size.y, tail.size.z) * (bushy ? 0.75f : 0.45f);
                    for (size_t j = 0; j < count; j++) {
                        if (j == i || fit.role[j] != Tomulo::Gait::Tail || parts[j].offset.x > end + each) continue;
                        Part& tuft = parts[j];
                        const float wide = std::min(std::max(tuft.size.y, tuft.size.z), 1.5f * tipThick);
                        tuft.size = glm::vec3(std::max(1.7f * wide, tuft.size.x), wide, wide);
                        tuft.offset.x = end - 0.32f * tuft.size.x;
                        tuft.segment = 11;
                    }
                    // (Its root in the rump, which closes in behind: not above or below what there is of it there.)
                    const float height = std::clamp(tail.offset.y, torso.offset.y - 0.15f * torso.size.y, torso.offset.y + 0.28f * torso.size.y);
                    // (What is on it, a tuft or rings, comes down with it.)
                    for (size_t j = 0; j < count; j++) {
                        if (j != i && fit.role[j] == Tomulo::Gait::Tail) parts[j].offset.y += height - tail.offset.y;
                    }
                    for (int k = 0; k < pieces; k++) {
                        Part piece = tail;
                        // (A thick one, fur, is full in the middle and narrower at both ends; a thin one tapers all the way.)
                        const float along = static_cast<float>(k) / static_cast<float>(pieces - 1);
                        const float scale = bushy ? (along < 0.5f ? 0.72f + 0.56f * along : 1.0f - 0.5f * (along - 0.5f)) : 1.0f - 0.55f * along;
                        piece.size = glm::vec3(1.16f * each, tail.size.y * scale, tail.size.z * scale);
                        piece.offset.x = root - each * (static_cast<float>(k) + 0.5f);
                        piece.offset.y = height;
                        piece.segment = static_cast<unsigned char>(Tomulo::Gait::TailPiece + k);
                        if (k == 0) {
                            parts[i] = piece;
                        } else {
                            parts.push_back(piece);
                        }
                    }
                } else if (tail.size.y >= 3.0f * std::max(tail.size.x, tail.size.z) && tail.size.y >= 0.2f && tail.offset.y < torso.offset.y
                           && tail.texture != nullptr && std::string(tail.texture).find("chitin") == std::string::npos) {
                    // (Hanging down, that is: a scorpion's sting stands up.)
                    // A chain of four from the top of the rump (Gait's falling tail), fuller in the middle if it is hair, a rope if thin.
                    const bool hair = std::max(tail.size.x, tail.size.z) >= 0.09f;
                    const float across = std::max(tail.size.x, tail.size.z) * (hair ? 1.5f : 1.0f);
                    const float root = back + 0.08f * torso.size.x;
                    const float top = torso.offset.y + 0.3f * torso.size.y;
                    const float each = tail.size.y / 4.0f;
                    // (What was on it, a brush, comes to its end.)
                    for (size_t j = 0; j < count; j++) {
                        if (j == i || fit.role[j] != Tomulo::Gait::Tail || std::fabs(parts[j].offset.x - tail.offset.x) > 0.12f) continue;
                        Part& brush = parts[j];
                        const float wide = std::max(brush.size.x, brush.size.z);
                        brush.size = glm::vec3(std::max(brush.size.y, 1.7f * wide), wide, wide);
                        brush.offset = glm::vec3(root - 4.0f * each - 0.2f * brush.size.x, top, 0.0f);
                        brush.segment = 11;
                    }
                    for (int k = 0; k < 4; k++) {
                        Part piece = tail;
                        const float scale = hair ? (k == 0 ? 0.55f : k == 1 ? 0.95f : k == 2 ? 1.0f : 0.7f) : (k == 0 ? 1.0f : 0.9f - 0.1f * static_cast<float>(k));
                        piece.size = glm::vec3(1.16f * each, across * scale, across * scale);
                        piece.offset = glm::vec3(root - each * (static_cast<float>(k) + 0.5f), top, 0.0f);
                        piece.segment = static_cast<unsigned char>(Tomulo::Gait::TailHair + k);
                        if (k == 0) {
                            parts[i] = piece;
                        } else {
                            parts.push_back(piece);
                        }
                    }
                } else if (const float most = std::max({tail.size.x, tail.size.y, tail.size.z}), least = std::min({tail.size.x, tail.size.y, tail.size.z});
                           (most >= 0.14f && least >= 0.3f * most) || (least >= 0.6f * most && tail.texture != nullptr && std::string(tail.texture).find("chitin") == std::string::npos)) {
                    // (A bushy one, a plume or a hare's stub: soft and egg shaped, no box.)
                    parts[i].segment = 11;
                }
            }
        }
        // A bat's wing, up over the back of this body.
        bool batWing(const Part& p) {
            return p.segment == Tomulo::BeastShapes::segmentOf(Tomulo::BeastShapes::BatLeft) || p.segment == Tomulo::BeastShapes::segmentOf(Tomulo::BeastShapes::BatRight);
        }
        void raiseWing(Part& p, const Part& torso) {
            const float side = p.offset.z < 0.0f ? -1.0f : 1.0f;
            p.size = glm::vec3(0.82f * torso.size.x, std::max(1.7f * torso.size.y, 0.62f * torso.size.x), std::max(1.5f * torso.size.z, 0.6f * torso.size.x));
            p.offset = glm::vec3(torso.offset.x - 0.08f * torso.size.x, torso.offset.y + 0.18f * torso.size.y + 0.2f * p.size.y, side * (0.2f * torso.size.z + 0.5f * p.size.z));
            p.segment = Tomulo::BeastShapes::segmentOf(side > 0.0f ? Tomulo::BeastShapes::BatLeft : Tomulo::BeastShapes::BatRight);
        }
        // Wings on a round body (its shape marked: after shapeBody). Folded ones lie against its flank where the flank is, measured on
        // the body's own mesh at their middle; spread ones go in through its back, their inner edge well inside, not over it.
        // A monster's bat wings, given to a hybrid, are raised over its back too, or folded on one that is ridden.
        void seatWings(std::vector<Part>& parts, bool blades, bool ridden = false) {
            const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
            if (fit.torso < 0) {
                return;
            }
            const Part torso = parts[fit.torso];
            const Tomulo::BeastShapes::Mesh mesh = Tomulo::BeastShapes::build(Tomulo::BeastShapes::shapeFor(torso.size, false, torso.texture != nullptr ? torso.texture : "", torso.segment));
            for (size_t i = 0; i < parts.size(); i++) {
                Part& p = parts[i];
                if (!Tomulo::Hybrid::wing(p, torso, fit.role[i])) continue;
                const float side = p.offset.z < 0.0f ? -1.0f : 1.0f;
                if (batWing(p)) {
                    if (!ridden) {
                        raiseWing(p, torso);
                        continue;
                    }
                    p.size = glm::vec3(0.8f * torso.size.x, 0.7f * torso.size.y, std::max(0.08f * torso.size.z, 0.04f));
                    p.offset = torso.offset + glm::vec3(-0.08f * torso.size.x, 0.18f * torso.size.y, side * 0.5f * torso.size.z);
                }
                // (Feathers, or a membrane.)
                const bool feathers = p.texture != nullptr && std::string(p.texture).find("feather") != std::string::npos;
                if (p.size.z <= p.size.y) {
                    // (No higher than the body's flank goes.)
                    p.offset.y = std::min(p.offset.y, torso.offset.y + 0.18f * torso.size.y);
                    // (Measured over its height, down to its lower part, where the flank is wider: it must lie outside all that, or sink in.)
                    const float x = (p.offset.x - torso.offset.x) / torso.size.x, y = (p.offset.y - 0.2f * p.size.y - torso.offset.y) / torso.size.y;
                    float flank = 0.0f, reach = 0.08f;
                    // (The mesh's points nearest the wing's middle: the nearer ones, if any are that near.)
                    for (const glm::vec3& v : mesh.positions) {
                        if (std::fabs(v.x - x) < reach && std::fabs(v.y - y) < 2.0f * reach) flank = std::max(flank, v.z);
                    }
                    p.offset.z = side * (flank * torso.size.z + 0.5f * p.size.z);
                    if (blades) p.segment = feathers ? 44 : 40;
                } else {
                    p.offset.z = side * (0.22f * torso.size.z + 0.5f * p.size.z);
                    p.offset.y = std::min(p.offset.y, torso.offset.y + 0.36f * torso.size.y);
                    if (blades) p.segment = feathers ? (side > 0.0f ? 45 : 46) : (side > 0.0f ? 41 : 42);
                }
            }
        }
        // The parts that give it its shape marked for theirs (BeastShapes::shapeFor): the torso, the skull and its own neck. What is
        // laid over the torso follows its curve: a pale belly brought in to its width there and set flush under it, and a slab or
        // a hump on the back sunk into it.
        void shapeBody(std::vector<Part>& parts, uint8_t species) {
            const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
            if (fit.torso < 0) {
                return;
            }
            const Part torso = parts[fit.torso];
            for (size_t i = 0; i < parts.size(); i++) {
                Part& p = parts[i];
                if (static_cast<int>(i) == fit.torso || p.saddle || p.head || p.leg != 0 || std::fabs(p.offset.z) > 0.01f || p.segment != 0 || fit.role[i] != Tomulo::Gait::Body) {
                    continue;
                }
                const float underside = torso.offset.y - 0.5f * torso.size.y, back = torso.offset.y + 0.5f * torso.size.y;
                if (p.size.z >= 0.7f * torso.size.z && p.size.x >= 0.6f * torso.size.x && p.size.y <= 0.4f * torso.size.y && p.offset.y < torso.offset.y) {
                    p.size.z = 0.8f * torso.size.z;
                    p.size.y = std::max(p.size.y, 0.25f * torso.size.y);
                    p.offset.y = underside - 0.012f * torso.size.y + 0.5f * p.size.y;
                    p.size.x = std::min(p.size.x, 0.85f * torso.size.x);
                    p.segment = 4;
                } else if (p.size.z >= 0.5f * torso.size.z && p.size.x >= 0.3f * torso.size.x && p.size.y <= 1.2f * torso.size.y && p.offset.y > back - 0.1f * torso.size.y) {
                    const float top = p.offset.y + 0.5f * p.size.y;
                    p.size.y += 0.4f * torso.size.y;
                    p.offset.y = top - 0.5f * p.size.y;
                    p.segment = 4;
                }
            }
            // What the look calls head but hangs far off it, out at the sides and well below (claws on the arms), does not turn with it.
            if (fit.neck.has) {
                const Part& skull = parts[fit.neck.skull];
                for (size_t i = 0; i < parts.size(); i++) {
                    Part& p = parts[i];
                    if (fit.role[i] == Tomulo::Gait::Head && std::fabs(p.offset.z) > 0.5f * skull.size.z + 0.1f && p.offset.y < skull.offset.y - 0.5f * skull.size.y - 0.1f) {
                        p.head = false;
                    }
                }
            }
            // A ruff or a mane is a plate across the chest or round the head: thick and round, a collar of fur, not a disc. (Thin as a
            // cobra's hood it stays thin, but round.)
            for (size_t i = 0; i < parts.size(); i++) {
                Part& p = parts[i];
                if (p.saddle || p.leg != 0 || p.segment != 0 || std::fabs(p.offset.z) > 0.01f || p.size.x >= 0.5f * std::max(p.size.y, p.size.z) || std::max(p.size.y, p.size.z) < 0.3f) continue;
                if (fit.role[i] == Tomulo::Gait::Head) {
                    const bool thin = p.size.x < 0.1f;
                    if (!thin) {
                        p.offset.x -= 0.2f * p.size.x;
                        p.size.x *= 1.5f;
                    }
                    p.segment = 11;
                } else if (fit.role[i] == Tomulo::Gait::Body && p.offset.x > torso.offset.x + 0.25f * torso.size.x && p.size.z >= 0.6f * torso.size.z) {
                    p.offset.x -= 0.3f * p.size.x;
                    p.size.x *= 2.0f;
                    p.segment = 11;
                }
            }
            // The build of its body, from what it is and how it stands.
            const float longer = torso.size.x / std::max(torso.size.y, 0.01f);
            unsigned char build = 10;
            if (Tomulo::Chickens::bird(species) || idleOf(species) == Tomulo::Gait::Peck) {
                build = 11;
            } else if (species == Net::Species::Cow) {
                build = 10;
            } else if (fit.walks && fit.crawls) {
                build = 4;
            } else if (fit.neck.own >= 0) {
                build = 8;
            } else if (huntingKind(species) && fit.legHeight > 0.9f * torso.size.y) {
                build = 9;
            } else if (longer < 1.8f) {
                build = 11;
            }
            parts[fit.torso].segment = build;
            for (Part& p : parts) {
                if (p.segment == 4) {
                    p.segment = build;
                    // (A body's underside is drawn up behind, the lean most: its belly goes with it, inside it but for the bottom.)
                    if (p.offset.y < torso.offset.y && &p != &parts[fit.torso]) {
                        p.offset.y += (build == 9 ? 0.13f : build == 8 ? 0.09f : 0.06f) * torso.size.y;
                        p.offset.x += 0.12f * torso.size.x;
                        p.size.x = 0.6f * torso.size.x;
                        p.size.z = 0.74f * torso.size.z;
                    }
                }
            }
            if (fit.neck.has) {
                const Part skull = parts[fit.neck.skull];
                parts[fit.neck.skull].segment = 5;
                // The muzzle: the head part reaching farthest forward (not an eye, not a sliver, not the skull). And the ears: pairs up
                // top or at the sides that are not horns already.
                int muzzle = -1;
                float front = skull.offset.x + 0.5f * skull.size.x - 0.01f;
                const auto has = [](const Part& q, const char* word) { return q.texture != nullptr && std::string(q.texture).find(word) != std::string::npos; };
                for (size_t i = 0; i < parts.size(); i++) {
                    const Part& q = parts[i];
                    if (fit.role[i] != Tomulo::Gait::Head || static_cast<int>(i) == fit.neck.skull || has(q, "eye") || q.size.y < 0.05f || q.size.z < 0.05f || std::fabs(q.offset.z) > 0.01f) continue;
                    if (q.offset.x + 0.5f * q.size.x > front && q.size.x >= 0.03f) {
                        front = q.offset.x + 0.5f * q.size.x;
                        muzzle = static_cast<int>(i);
                    }
                }
                if (muzzle >= 0) parts[static_cast<size_t>(muzzle)].segment = 12;
                // Teeth point down from the jaw. One standing below the skull's middle hangs (a boar's tusks, at the jaw, rise); a long
                // thin stick along the jaw is a row of them, each its own tooth.
                const size_t before = parts.size();
                for (size_t i = 0; i < before; i++) {
                    if (fit.role[i] != Tomulo::Gait::Head || parts[i].segment != 0 || !has(parts[i], "ivory")) continue;
                    const Part tooth = parts[i];
                    const bool below = tooth.offset.y < skull.offset.y - 0.2f * skull.size.y;
                    if (tooth.size.y >= 2.0f * std::max(tooth.size.x, tooth.size.z) && below) {
                        parts[i].segment = 24;
                    } else if (tooth.size.x >= 4.0f * std::max(tooth.size.y, tooth.size.z) && std::max(tooth.size.y, tooth.size.z) <= 0.05f && tooth.offset.y < skull.offset.y) {
                        const float tall = std::clamp(0.3f * tooth.size.x, 0.05f, 0.1f);
                        for (int k = 0; k < 3; k++) {
                            Part one = tooth;
                            one.size = glm::vec3(0.3f * tall + 0.01f, tall, 0.3f * tall + 0.01f);
                            one.offset.x = tooth.offset.x + (0.3f * static_cast<float>(k) - 0.15f) * tooth.size.x;
                            one.offset.y = tooth.offset.y + 0.5f * tooth.size.y - 0.5f * tall;
                            one.segment = 24;
                            if (k == 0) {
                                parts[i] = one;
                            } else {
                                parts.push_back(one);
                            }
                        }
                    }
                }
                for (size_t i = 0; i < parts.size(); i++) {
                    Part& q = parts[i];
                    if (fit.role[i] != Tomulo::Gait::Head || q.segment != 0 || has(q, "eye") || has(q, "horn") || has(q, "ivory") || std::fabs(q.offset.z) < 0.01f) continue;
                    const int shape = Tomulo::BeastShapes::shapeFor(q.size, false, q.texture != nullptr ? q.texture : "");
                    if (shape != Tomulo::BeastShapes::Box && shape != Tomulo::BeastShapes::Rounded) continue;
                    const bool above = q.offset.y > skull.offset.y + 0.2f * skull.size.y, beside = std::fabs(q.offset.z) > 0.4f * skull.size.z;
                    if (!above && !beside) continue;
                    if (q.size.y >= q.size.z && q.size.y >= q.size.x) q.segment = 13;
                    else if (q.size.z >= q.size.x && q.size.z > q.size.y) q.segment = 14;
                }
            }
            // A walker's own neck (an upright box) becomes a neck: a slanting rod in its coat, from the shoulder to the back of the
            // skull (Gait's), and a mane, a plate along its top or a neck of another colour, a crest along that.
            if (fit.walks && fit.neck.own >= 0) {
                const Part own = parts[fit.neck.own];
                const char* mane = own.texture != torso.texture ? own.texture : nullptr;
                glm::vec3 crestSize(1.0f, 0.3f * own.size.x, std::min(0.3f * own.size.z, 0.08f));
                for (size_t i = 0; i < parts.size(); i++) {
                    if (fit.role[i] == Tomulo::Gait::Neck && static_cast<int>(i) != fit.neck.own && parts[i].size.z < 0.5f * own.size.z && mane == nullptr) {
                        mane = parts[i].texture;
                        crestSize.z = parts[i].size.z;
                        parts[i].segment = Tomulo::Gait::CrestSegment;
                    }
                }
                Part& rod = parts[fit.neck.own];
                rod.size = glm::vec3(1.0f, std::clamp(own.size.x * 1.15f, 0.9f * parts[fit.neck.skull].size.y, 0.8f * torso.size.y), std::max(own.size.z, 0.85f * parts[fit.neck.skull].size.z));
                rod.texture = torso.texture;
                rod.segment = Tomulo::Gait::RodSegment;
                crestSize.y = 0.32f * rod.size.y;
                int crest = -1;
                for (size_t i = 0; i < parts.size(); i++) {
                    if (parts[i].segment == Tomulo::Gait::CrestSegment) crest = static_cast<int>(i);
                }
                if (crest < 0 && mane != nullptr) {
                    Part made = own;
                    made.texture = mane;
                    made.segment = Tomulo::Gait::CrestSegment;
                    parts.push_back(made);
                    crest = static_cast<int>(parts.size()) - 1;
                }
                // (Lengths and places as the rig finds them with the rod in.)
                const Tomulo::Gait::Rig after = Tomulo::Gait::rig(parts.data(), parts.size());
                if (after.neck.has) {
                    parts[fit.neck.own].size.x = after.neck.length;
                    parts[fit.neck.own].offset = 0.5f * (after.neck.shoulder + after.neck.poll);
                    if (crest >= 0) {
                        parts[crest].size = glm::vec3(0.95f * after.neck.length, crestSize.y, crestSize.z);
                    }
                }
            }
        }
        // A neck for a head on none (one that would come off the body going down) or on one too short to reach the ground
        // (Gait::fitNeck): a rod of its coat from the shoulder to the back of the skull, inside the two while the head is up, that
        // shows and gets longer as the head goes down.
        void addNeckRod(std::vector<Part>& parts) {
            const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
            if (!fit.walks || !fit.neck.has || fit.neck.rod >= 0 || (fit.neck.wanted < 0.03f && (fit.neck.own >= 0 || fit.neck.neckTurn > glm::radians(-15.0f)))) {
                return;
            }
            const Part& torso = parts[fit.torso];
            glm::vec3 thick = glm::min(torso.size, parts[fit.neck.skull].size);
            if (fit.neck.own >= 0) {
                // (Inside its own neck.)
                thick.z = std::min(thick.z, parts[fit.neck.own].size.z);
            }
            Part rod{0.5f * (fit.neck.shoulder + fit.neck.poll), glm::vec3(fit.neck.length, 0.92f * thick.y, 0.92f * thick.z),
                     fit.neck.own >= 0 ? parts[fit.neck.own].texture : torso.texture, false, 0};
            rod.segment = Tomulo::Gait::RodSegment;
            parts.push_back(rod);
        }
        // An elephant's trunk and tusks, drawn as straight bars, curved.
        bool textured(const Part& p, const char* word) { return p.texture != nullptr && std::string(p.texture).find(word) != std::string::npos; }
        bool straightTrunk(const Part& p, const Part& skull) {
            return p.head && std::fabs(p.offset.z) < 0.01f && p.offset.x > skull.offset.x && p.size.y > 2.2f * p.size.x && p.size.y > 0.8f * skull.size.y && p.offset.y < skull.offset.y && p.size.x >= 0.15f;
        }
        bool straightTusk(const Part& p, const Part& skull) {
            return p.head && std::fabs(p.offset.z) > 0.01f && textured(p, "ivory") && p.offset.y < skull.offset.y && p.size.x >= 4.0f * p.size.y && p.size.x <= 10.0f * p.size.y && p.size.x >= 0.3f;
        }
        void curveTrunk(Part& p, const Part& skull) {
            // (Out of the middle of the face and down, its end curled.)
            const float top = skull.offset.y + 0.12f * skull.size.y, end = p.offset.y - 0.5f * p.size.y, tall = top - end;
            p.size = glm::vec3(0.62f * tall, tall, 0.32f * tall);
            p.offset = glm::vec3(skull.offset.x + 0.26f * skull.size.x + 0.5f * p.size.x, 0.5f * (top + end), 0.0f);
            p.segment = Tomulo::BeastShapes::segmentOf(Tomulo::BeastShapes::Trunk);
        }
        void curveTusk(Part& p, const Part& skull) {
            // (From the corner of the mouth down and up again.)
            const float tall = 0.6f * p.size.x, from = p.offset.x - 0.5f * p.size.x;
            p.size = glm::vec3(1.1f * p.size.x, tall, 0.28f * p.size.x);
            p.offset = glm::vec3(std::min(from, skull.offset.x + 0.3f * skull.size.x) + 0.5f * p.size.x, std::max(p.offset.y, skull.offset.y - 0.35f * skull.size.y) - 0.3f * tall, p.offset.z);
            p.segment = Tomulo::BeastShapes::segmentOf(Tomulo::BeastShapes::Tusk);
        }
        void trunkAndTusks(std::vector<Part>& parts) {
            const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
            if (fit.torso < 0 || !fit.neck.has) {
                return;
            }
            const Part skull = parts[fit.neck.skull];
            if (std::none_of(parts.begin(), parts.end(), [&](const Part& p) { return straightTrunk(p, skull); })) {
                return;
            }
            for (Part& p : parts) {
                if (straightTrunk(p, skull)) curveTrunk(p, skull);
                // (An elephant's are longer than the table's stubs.)
                else if (straightTusk(p, skull)) { p.size *= glm::vec3(1.5f, 1.2f, 1.2f); curveTusk(p, skull); }
            }
        }
        // Antlers and long horns, drawn as posts with bars across, each made one part that branches or curves: a stag's from a post and
        // its bars, a moose's from a slab held out, an antelope's or an ibex's swept back.
        void growHorns(std::vector<Part>& parts) {
            using namespace Tomulo::BeastShapes;
            int most = -1;
            for (size_t i = 0; i < parts.size(); i++) {
                const auto volume = [](const Part& p) { return p.size.x * p.size.y * p.size.z; };
                if (parts[i].head && (most < 0 || volume(parts[i]) > volume(parts[static_cast<size_t>(most)]))) most = static_cast<int>(i);
            }
            if (most < 0) {
                return;
            }
            const Part skull = parts[static_cast<size_t>(most)];
            const float crown = skull.offset.y + 0.4f * skull.size.y;
            std::vector<char> gone(parts.size(), 0);
            for (size_t i = 0; i < parts.size(); i++) {
                Part& p = parts[i];
                const auto onTop = [&](const Part& q) { return q.head && q.segment == 0 && std::fabs(q.offset.z) > 0.01f && q.offset.y > crown; };
                if (gone[i] || !onTop(p) || !(textured(p, "ivory") || textured(p, "antler") || textured(p, "cream") || textured(p, "black") || textured(p, "bark") || textured(p, "beast_darkbrown"))) continue;
                const float side = p.offset.z < 0.0f ? -1.0f : 1.0f;
                // What else of it there is on this side.
                std::vector<size_t> rest;
                for (size_t j = 0; j < parts.size(); j++) {
                    if (j != i && !gone[j] && onTop(parts[j]) && parts[j].texture == p.texture && parts[j].offset.z * side > 0.0f) rest.push_back(j);
                }
                const bool post = p.size.y >= 2.5f * p.size.x && p.size.y >= (textured(p, "antler") ? 0.1f : 0.17f);
                const bool palm = textured(p, "cream") && p.size.x >= 0.25f && p.size.z >= 0.3f && p.size.y <= 0.08f;
                float tall = 0.0f;
                glm::vec3 share(1.0f);
                Shape shape = Box;
                float inner = 0.25f * skull.size.z;
                if (palm) {
                    tall = 1.25f * std::max(p.size.x, p.size.z);
                    share = glm::vec3(1.05f, 1.0f, 1.15f);
                    shape = side > 0.0f ? PalmLeft : PalmRight;
                } else if (post && !rest.empty() && (textured(p, "antler") || (textured(p, "ivory") && p.size.y >= skull.size.y))) {
                    tall = 1.45f * p.size.y;
                    share = glm::vec3(0.85f, 1.0f, 0.7f);
                    shape = side > 0.0f ? AntlerLeft : AntlerRight;
                } else if (post && !rest.empty() && (textured(p, "bark") || textured(p, "ivory"))) {
                    tall = 2.1f * p.size.y;
                    share = glm::vec3(1.15f, 1.0f, 0.4f);
                    shape = side > 0.0f ? HornLeft : HornRight;
                } else if (post && p.size.y >= 6.0f * p.size.x && (textured(p, "black") || textured(p, "beast_darkbrown"))) {
                    tall = p.size.y;
                    share = glm::vec3(0.45f, 1.0f, 0.3f);
                    shape = side > 0.0f ? HornLeft : HornRight;
                } else {
                    continue;
                }
                p.size = tall * share;
                p.offset = glm::vec3(skull.offset.x - 0.08f * skull.size.x - (shape == HornLeft || shape == HornRight ? 0.26f * p.size.x : 0.0f), crown - 0.04f * tall + 0.5f * p.size.y, side * (inner + 0.46f * p.size.z));
                if (shape == HornLeft || shape == HornRight) p.offset.z = side * (inner + 0.3f * p.size.z);
                p.segment = segmentOf(shape);
                for (const size_t j : rest) gone[j] = 1;
            }
            for (size_t i = gone.size(); i-- > 0;) {
                if (gone[i]) parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
        // A monster is dressed last, over its finished shape: a hunter's or a brute's body, a ridge of spikes down the back (where nothing
        // else sits on it), a mane of locks for a ruff, horns that curve, a shell in bands, glaring eyes under a frown, a jaw that hangs
        // open, teeth, and bat's wings half raised. Most of it one part each: every part is an object of the scene.
        void dressMonster(std::vector<Part>& parts, uint8_t species) {
            using namespace Tomulo::BeastShapes;
            const auto has = [](const Part& q, const char* word) { return q.texture != nullptr && std::string(q.texture).find(word) != std::string::npos; };
            // Arms of its own first, each made of two sticks or lumps and now one part (what is left over goes): a crab's pincers, from
            // the chest (they were stuck to its face), and a spider's legs.
            {
                const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
                if (fit.torso < 0 || !fit.neck.has) {
                    return;
                }
                const Part torso = parts[fit.torso];
                const float front = torso.offset.x + 0.5f * torso.size.x;
                const auto hard = [&](const Part& p) { return has(p, "chitin") || has(p, "beast_red") || has(p, "beast_black"); };
                std::vector<char> gone(parts.size(), 0);
                for (size_t i = 0; i < gone.size(); i++) {
                    Part& p = parts[i];
                    if (p.saddle || p.leg != 0 || std::fabs(p.offset.z) < 0.05f || !hard(p) || p.segment >= MonsterSegment) continue;
                    const float side = p.offset.z < 0.0f ? -1.0f : 1.0f;
                    // (A mantis's: a bar with a green blade hanging from the end of it.)
                    int blade = -1;
                    for (size_t j = 0; j < gone.size() && p.offset.x > front && p.size.x >= 4.0f * p.size.y; j++) {
                        const Part& q = parts[j];
                        if (q.leg == 0 && has(q, "green") && q.offset.z * side > 0.0f && q.offset.x > p.offset.x && q.offset.y < p.offset.y && q.size.y >= 3.0f * q.size.x) blade = static_cast<int>(j);
                    }
                    if (blade >= 0) {
                        gone[static_cast<size_t>(blade)] = 1;
                        const float reach = 0.62f * torso.size.x;
                        p.size = glm::vec3(reach, 0.9f * reach, 0.6f * reach);
                        p.offset = glm::vec3(front - 0.12f * torso.size.x + 0.5f * reach, torso.offset.y + 0.04f * torso.size.y, side * (0.24f * torso.size.z + 0.24f * reach));
                        p.head = false;
                        p.segment = segmentOf(side > 0.0f ? ScytheLeft : ScytheRight);
                    } else if (p.offset.x > front && p.size.x >= 0.3f && p.size.y >= 0.1f && p.size.x >= 2.0f * p.size.y) {
                        for (size_t j = 0; j < gone.size(); j++) {
                            const Part& q = parts[j];
                            if (j != i && q.leg == 0 && q.offset.z * side > 0.0f && std::fabs(q.offset.z - p.offset.z) < 0.1f && q.offset.x > p.offset.x && (has(q, "chitin") || (has(q, "ivory") && q.segment == 24))) gone[j] = 1;
                        }
                        const float reach = std::max(1.5f * p.size.x, 0.42f * torso.size.x);
                        p.size = glm::vec3(reach, 0.62f * reach, 0.62f * reach);
                        p.offset = glm::vec3(front - 0.08f * torso.size.x + 0.4f * reach, torso.offset.y - 0.06f * torso.size.y, side * (0.26f * torso.size.z + 0.2f * p.size.z));
                        p.head = false;
                        p.segment = segmentOf(side > 0.0f ? PincerLeft : PincerRight);
                    } else if (!p.head && std::fabs(p.offset.x - torso.offset.x) < 0.4f * torso.size.x && p.size.z >= 3.0f * std::max(p.size.x, p.size.y) && p.size.z >= 0.5f) {
                        for (size_t j = 0; j < gone.size(); j++) {
                            const Part& q = parts[j];
                            if (j != i && q.leg == 0 && !q.head && q.offset.z * side > 0.0f && std::fabs(q.offset.x - p.offset.x) < 0.02f && q.texture == p.texture && q.size.y >= 3.0f * q.size.x) gone[j] = 1;
                        }
                        const float tall = 1.18f * torso.offset.y, out = 1.15f * torso.size.z;
                        p.size = glm::vec3(0.75f * out, tall, out);
                        p.offset = glm::vec3(p.offset.x, 0.5f * tall, side * (0.3f * torso.size.z + 0.5f * out));
                        p.segment = segmentOf(side > 0.0f ? SpiderLegLeft : SpiderLegRight);
                    }
                }
                for (size_t i = gone.size(); i-- > 0;) {
                    if (gone[i]) parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(i));
                }
            }
            const Tomulo::Gait::Rig fit = Tomulo::Gait::rig(parts.data(), parts.size());
            if (fit.torso < 0 || !fit.neck.has) {
                return;
            }
            const bool ridden = Tomulo::Chickens::rideable(species);
            const unsigned char build = parts[fit.torso].segment;
            const Part torso = parts[fit.torso], skull = parts[fit.neck.skull];
            const float back = torso.offset.y + 0.5f * torso.size.y;
            const auto add = [&](const Part& like, const glm::vec3& offset, const glm::vec3& size, const char* texture, Shape shape) {
                Part made = like;
                made.offset = offset;
                made.size = size;
                made.texture = texture;
                made.leg = 0;
                made.saddle = false;
                made.bare = false;
                made.segment = segmentOf(shape);
                parts.push_back(made);
            };
            if (build == 9) parts[fit.torso].segment = segmentOf(BeastTorso);
            else if (build == 8 || build == 10) parts[fit.torso].segment = segmentOf(BruteTorso);
            // (Its foot well inside the back, which falls away toward the waist.)
            const auto ridge = [&](Part& p) {
                const float thick = std::min(torso.size.y, torso.size.z), foot = 0.33f * torso.size.y, tip = 0.44f * torso.size.y + 0.34f * thick;
                p.size = glm::vec3(0.74f * torso.size.x, tip - foot, 0.12f * thick);
                p.offset = torso.offset + glm::vec3(-0.02f * torso.size.x, 0.5f * (tip + foot), 0.0f);
                p.segment = segmentOf(Ridge);
                p.bare = ridden;
            };
            const size_t count = parts.size();
            bool covered = false;
            int muzzle = -1;
            std::vector<size_t> eyes;
            // (An owl's: two discs of pale feathers round eyes that look straight on. They stay in front.)
            bool discs = false;
            for (size_t i = 0; i < count; i++) {
                Part& p = parts[i];
                if (p.saddle || p.leg != 0 || static_cast<int>(i) == fit.torso || static_cast<int>(i) == fit.neck.skull || p.segment >= MonsterSegment) continue;
                const bool head = fit.role[i] == Tomulo::Gait::Head, body = fit.role[i] == Tomulo::Gait::Body, middle = std::fabs(p.offset.z) < 0.01f;
                const float side = p.offset.z < 0.0f ? -1.0f : 1.0f;
                if (head && p.segment == 12 && !has(p, "ivory")) muzzle = static_cast<int>(i);
                if (head && has(p, "eye") && std::fabs(p.offset.z) <= 0.5f * skull.size.z + 0.02f && std::fabs(p.offset.y - skull.offset.y) < 0.6f * skull.size.y) eyes.push_back(i);
                // A thin bar laid along the back: that is its ridge.
                if (body && middle && !covered && p.size.x >= 0.5f * torso.size.x && p.size.z <= 0.3f * torso.size.z && p.size.y <= 0.3f * torso.size.y && p.offset.y > back) {
                    ridge(p);
                    covered = true;
                    continue;
                }
                // A slab on the back: hard ones are shells, the rest (a hump, a saddle of fur) stay as they are.
                if (body && middle && p.offset.y + 0.5f * p.size.y > back + 0.02f * torso.size.y && p.size.x > 0.2f * torso.size.x) {
                    covered = covered || p.offset.x - 0.5f * p.size.x < torso.offset.x + 0.3f * torso.size.x;
                    if (p.size.x >= 0.6f * torso.size.x && p.size.z >= 0.5f * torso.size.z
                        && (has(p, "scales") || has(p, "chitin") || has(p, "moss") || has(p, "bark") || has(p, "grey") || has(p, "ivory") || has(p, "red") || has(p, "blue"))) {
                        p.segment = segmentOf(Shell);
                        p.size.z = std::max(p.size.z, 0.96f * torso.size.z);
                    }
                }
                discs = discs || (head && !middle && has(p, "ivory") && p.size.x <= 0.05f && p.size.y >= 2.0f * p.size.x && p.size.z >= 2.0f * p.size.x);
                // Plates of bone standing on its back.
                if (body && middle && has(p, "ivory") && p.size.y > p.size.x && p.offset.y > back) {
                    const float root = p.offset.y - 0.5f * p.size.y;
                    p.size = glm::vec3(1.5f * p.size.x, 1.35f * p.size.y, 1.6f * p.size.z);
                    p.offset.y = root + 0.5f * p.size.y;
                    p.segment = segmentOf(NoseHorn);
                    continue;
                }
                // Snakes: a gorgon's on its head, a hydra's necks.
                if ((has(p, "green") || (head && has(p, "scales"))) && (head || body) && p.size.y >= 2.5f * std::max(p.size.x, p.size.z) && p.offset.y > skull.offset.y) {
                    if (head) {
                        const float tall = 1.35f * p.size.y, root = p.offset.y - 0.4f * p.size.y;
                        p.size = glm::vec3(0.8f * tall, tall, 0.5f * tall);
                        p.offset.y = root + 0.42f * tall;
                        p.segment = segmentOf(Serpent);
                    } else {
                        // (From inside the shoulders to the back of the head it carries.)
                        const float top = p.offset.y + 0.55f * p.size.y, root = p.offset.y - 0.8f * p.size.y, tall = top - root;
                        p.size = glm::vec3(0.7f * tall, tall, 0.3f * tall);
                        p.offset = glm::vec3(p.offset.x - 0.12f * tall, 0.5f * (top + root), side * std::min(std::fabs(p.offset.z), 0.3f * torso.size.z));
                        p.segment = segmentOf(HydraNeck);
                    }
                    continue;
                }
                // A ruff.
                if (middle && p.segment == 11 && !has(p, "green") && (head || (body && p.offset.x > torso.offset.x + 0.2f * torso.size.x)) && std::max(p.size.y, p.size.z) >= 1.1f * p.size.x && p.size.x >= 0.12f
                    && std::min(p.size.y, p.size.z) >= 0.3f && !has(p, "ivory") && !has(p, "hippo")) {
                    p.segment = segmentOf(Mane);
                    p.size *= glm::vec3(1.15f, 1.12f, 1.16f);
                    continue;
                }
                if (head && (has(p, "horn") || has(p, "ivory") || (has(p, "quill") && !middle))) {
                    const bool above = p.offset.y > skull.offset.y + 0.2f * skull.size.y;
                    if (straightTusk(p, skull)) {
                        curveTusk(p, skull);
                        continue;
                    }
                    if (middle && above && p.size.y >= 1.3f * p.size.x) {
                        // On the nose, or the brow.
                        const float root = p.offset.y - 0.5f * p.size.y;
                        p.size = glm::vec3(std::max(0.42f * p.size.y, p.size.x), 1.15f * p.size.y, std::max(0.3f * p.size.y, p.size.z));
                        p.offset.y = root + 0.44f * p.size.y;
                        p.segment = segmentOf(NoseHorn);
                    } else if (!middle && above && p.size.x >= 0.8f * p.size.y && p.size.z < p.size.x) {
                        // A block at the side of the head: a ram's horn.
                        const float across = 1.7f * std::max(p.size.x, p.size.y);
                        p.size = glm::vec3(across, across, 0.75f * across);
                        p.offset = glm::vec3(skull.offset.x - 0.12f * skull.size.x, skull.offset.y + 0.22f * skull.size.y, side * (0.42f * skull.size.z + 0.3f * p.size.z));
                        p.segment = segmentOf(side > 0.0f ? RamLeft : RamRight);
                    } else if (!middle && above && p.size.y >= 1.4f * p.size.x) {
                        const float tall = 1.15f * p.size.y, root = std::min(p.offset.y - 0.5f * p.size.y, skull.offset.y + 0.4f * skull.size.y);
                        p.size = glm::vec3(1.1f * tall, tall, 0.6f * tall);
                        p.offset = glm::vec3(skull.offset.x - 0.32f * p.size.x, root + 0.5f * tall, side * (0.26f * skull.size.z + 0.3f * p.size.z));
                        p.segment = segmentOf(side > 0.0f ? HornLeft : HornRight);
                    }
                }
                // More heads beside its own, on necks.
                if (head && !middle && p.segment == 0 && p.texture == skull.texture && p.size.x >= 0.7f * skull.size.x && p.size.y >= 0.6f * skull.size.y) {
                    p.segment = 5;
                    for (const float z : {-1.0f, 1.0f}) {
                        parts.push_back({p.offset + glm::vec3(0.3f * p.size.x, 0.18f * p.size.y, z * 0.42f * p.size.z), glm::vec3(0.2f * p.size.y), "textures/boss_eye.png", true, 0});
                    }
                } else if (body && !middle && p.segment == 0 && has(p, "scales") && p.offset.y > back && p.size.x >= 1.3f * p.size.y) {
                    p.segment = 5;
                    for (const float z : {-1.0f, 1.0f}) {
                        parts.push_back({p.offset + glm::vec3(0.3f * p.size.x, 0.2f * p.size.y, z * 0.42f * p.size.z), glm::vec3(0.24f * p.size.y), "textures/boss_eye.png", false, 0});
                    }
                }
            }
            // The wings: a bat's, up over the back. (One that is ridden keeps its own folded, out of the rider's way.)
            for (size_t i = 0; i < count && !ridden; i++) {
                Part& p = parts[i];
                if (!has(p, "boss_wing") || !Tomulo::Hybrid::wing(p, torso, fit.role[i])) continue;
                raiseWing(p, torso);
            }
            // The eyes, out on the sides of the skull and looking forward, each under a frown.
            if (eyes.size() == 2 && !discs) {
                const float across = std::clamp(0.2f * skull.size.y, 0.035f, 0.16f);
                for (const size_t i : eyes) {
                    const float side = parts[i].offset.z < 0.0f ? -1.0f : 1.0f;
                    parts[i].size = glm::vec3(across);
                    parts[i].offset = skull.offset + glm::vec3(0.31f * skull.size.x, 0.14f * skull.size.y, side * 0.41f * skull.size.z);
                    parts[i].texture = "textures/boss_eye.png";
                    parts[i].segment = 0;
                    add(skull, parts[i].offset + glm::vec3(-0.04f * skull.size.x, 0.75f * across, -side * 0.02f * skull.size.z), glm::vec3(0.52f * skull.size.x, 1.5f * across, 1.7f * across), skull.texture,
                        side > 0.0f ? BrowLeft : BrowRight);
                }
            }
            // The mouth. (A beak has neither jaw nor teeth; a trunk hangs in front of its own.)
            if (muzzle >= 0) {
                const Part m = parts[static_cast<size_t>(muzzle)];
                const bool trunk = straightTrunk(m, skull);
                if (trunk) {
                    curveTrunk(parts[static_cast<size_t>(muzzle)], skull);
                }
                if (!has(m, "beak") && !trunk) {
                    const float from = skull.offset.x + 0.1f * skull.size.x, front = m.offset.x + 0.5f * m.size.x, under = m.offset.y - 0.5f * m.size.y;
                    const float length = std::max(front - from, 0.08f), tall = 0.34f * std::max(m.size.y, 0.4f * skull.size.y), wide = std::min(m.size.z, skull.size.z);
                    // (No lower than it was clear of the ground before.)
                    add(skull, glm::vec3(from + 0.47f * length, std::max(under - 0.1f * tall, 0.7f * tall), 0.0f), glm::vec3(0.96f * length, 1.3f * tall, 0.84f * wide), skull.texture, Jaw);
                    const float inMouth = std::min(length, 1.25f * m.size.x);
                    add(skull, glm::vec3(front - 0.52f * inMouth, under + 0.1f * tall - 0.35f * tall, 0.0f), glm::vec3(0.92f * inMouth, 0.95f * tall, 0.9f * m.size.z), "textures/beast_ivory.png", Teeth);
                }
            }
            if (!covered) {
                Part made = torso;
                ridge(made);
                parts.push_back(made);
            }
        }
        // Its look with the details added (BeastShapes::withDetails: feet, fangs, horn tips, tail tufts; a monster's dressMonster) and,
        // on a mount, its saddle (saddleUp), made once a species. Birds (placed part by part) and the boss
        // (bossview.cpp) keep their own.
        const SpeciesLook& lookOf(uint8_t species) {
            const SpeciesLook& base = baseLookOf(species);
            if (base.parts == nullptr) return base;
            static std::map<uint8_t, std::pair<std::vector<Part>, SpeciesLook>> detailed;
            auto found = detailed.find(species);
            if (found == detailed.end()) {
                // (A bird's parts stay as placeBird has them, only shaped.)
                std::vector<Part> own(base.parts, base.parts + base.count);
                legsIntoBody(own);
                if (!Tomulo::Chickens::bird(species) && !Tomulo::Chickens::seaAnimal(species)) {
                    growHorns(own);
                }
                std::vector<Part> parts = Tomulo::Chickens::bird(species) ? own : Tomulo::BeastShapes::withDetails(own.data(), own.size(), huntingKind(species), monsterKind(species));
                if (!Tomulo::Chickens::bird(species) && Tomulo::Chickens::rideable(species)) {
                    saddleUp(parts, base.count, species);
                }
                shapeBody(parts, species);
                // (After the neck and the humps have their shapes: something may have been hanging on the box a neck was.)
                if (!Tomulo::Chickens::bird(species)) {
                    closeGaps(parts);
                }
                seatWings(parts, !Tomulo::Chickens::bird(species));
                stingTail(parts);
                shapeTail(parts);
                if (!Tomulo::Chickens::bird(species) && !Tomulo::Chickens::seaAnimal(species) && species != Net::Species::Frog && !Tomulo::Chickens::koi(species)) {
                    addNeckRod(parts);
                }
                if (monsterKind(species)) {
                    dressMonster(parts, species);
                } else if (!Tomulo::Chickens::bird(species) && !Tomulo::Chickens::seaAnimal(species)) {
                    trunkAndTusks(parts);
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
                if (look.parts != nullptr && !Tomulo::Chickens::bird(species) && !Tomulo::Chickens::seaAnimal(species) && species != Net::Species::Frog && !Tomulo::Chickens::koi(species)) {
                    rig = Tomulo::Gait::rig(look.parts, look.count);
                    Tomulo::Gait::setIdle(rig, idleOf(species));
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
        // A wing's turn in flight (open 0 folded to 1 beating, clock where in the beat, radians), in the animal's own space. A wing folded
        // along the flank (root at +X, tip at -X) opens from the shoulder as a bird's does: it sweeps out to the side and flattens, its
        // leading edge coming forward, and beats from there. One held out already beats from its root.
        glm::mat4 wingBeat(const Part& part, float open, float clock) {
            const auto about = [](const glm::vec3& joint, const glm::mat4& turn) {
                return glm::translate(glm::mat4(1.0f), joint) * turn * glm::translate(glm::mat4(1.0f), -joint);
            };
            const auto turn = [](float degrees, const glm::vec3& axis) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), axis); };
            const glm::vec3 X(1.0f, 0.0f, 0.0f), Y(0.0f, 1.0f, 0.0f);
            const float side = part.offset.z < 0.0f ? -1.0f : 1.0f;
            const float stroke = std::sin(clock);
            if (batWing(part)) {
                // (Half raised as it is: it comes down level and beats about that, from its root.)
                return about(glm::vec3(part.offset.x, part.offset.y - 0.26f * part.size.y, side * (std::fabs(part.offset.z) - 0.5f * part.size.z)), turn(-side * open * (-22.0f + 38.0f * stroke), X));
            }
            if (part.size.z <= part.size.y) {
                const glm::vec3 shoulder(part.offset.x + 0.42f * part.size.x, part.offset.y + 0.3f * part.size.y, part.offset.z);
                return about(shoulder, turn(-side * open * (14.0f + 30.0f * stroke), X) * turn(side * open * 86.0f, Y) * turn(side * open * 90.0f, X));
            }
            return about(glm::vec3(part.offset.x, part.offset.y, side * (std::fabs(part.offset.z) - 0.5f * part.size.z)), turn(-side * open * 40.0f * stroke, X));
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
                // (Its wings against its own flank, not where another kind's body had them.)
                if (wings != body) {
                    seatWings(parts, true, Tomulo::Chickens::rideable(body));
                }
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
                if (look.parts != nullptr && !Tomulo::Chickens::bird(species) && !Tomulo::Chickens::seaAnimal(species) && species != Net::Species::Frog && !Tomulo::Chickens::koi(species)) {
                    rig = Tomulo::Gait::rig(look.parts, look.count);
                    Tomulo::Gait::setIdle(rig, idleOf(headIs));
                }
                found = rigs.emplace(key, std::move(rig)).first;
            }
            return found->second;
        }
        // The picture of a part of this animal: its own coat, a black fleece.
        std::string partTexture(const Part& part, int coat, bool black) {
            if (part.texture != nullptr && std::strncmp(part.texture, "koi:", 4) == 0) {
                const KoiColours& colours = koiColours(coat);
                const char* name = part.texture == KoiBase ? colours.base : part.texture == KoiPatchA ? colours.a : part.texture == KoiPatchB ? colours.b
                                   : part.texture == KoiHead ? colours.head : part.texture == KoiSpot ? colours.spot : colours.fin;
                return std::string("textures/beast_") + name + ".png";
            }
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
    }
}
