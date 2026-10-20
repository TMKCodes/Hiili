// The beasts' looks (Game/beasts.hpp), included by chickenview.cpp inside its unnamed namespace: the boxes of each standing
// facing +X (as the other animals' Parts), and its SpeciesLook, in the order of Beasts::List. (The last, empty one ends the list.)
        // The rabbit: grey rabbit, long ears, white scut.
        const Part BeastParts_rabbit[] = {
            {{0.0f, 0.15f, 0.0f}, {0.28f, 0.18f, 0.16f}, "textures/beast_grey.png", false, 0},
            {{0.185f, 0.224f, 0.0f}, {0.13f, 0.13f, 0.11f}, "textures/beast_grey.png", true, 0},
            {{0.238f, 0.247f, 0.033f}, {0.03f, 0.025f, 0.025f}, "textures/chicken_eye.png", true, 0},
            {{0.238f, 0.247f, -0.033f}, {0.03f, 0.025f, 0.025f}, "textures/chicken_eye.png", true, 0},
            {{0.166f, 0.349f, 0.035f}, {0.04f, 0.14f, 0.03f}, "textures/beast_grey.png", true, 0},
            {{0.166f, 0.349f, -0.035f}, {0.04f, 0.14f, 0.03f}, "textures/beast_grey.png", true, 0},
            {{-0.145f, 0.206f, 0.0f}, {0.05f, 0.06f, 0.06f}, "textures/beast_white.png", false, 0},
            {{0.095f, 0.057f, 0.051f}, {0.05f, 0.114f, 0.05f}, "textures/beast_grey.png", false, 1},
            {{0.095f, 0.057f, -0.051f}, {0.05f, 0.114f, 0.05f}, "textures/beast_grey.png", false, -1},
            {{-0.095f, 0.057f, 0.051f}, {0.05f, 0.114f, 0.05f}, "textures/beast_grey.png", false, -1},
            {{-0.095f, 0.057f, -0.051f}, {0.05f, 0.114f, 0.05f}, "textures/beast_grey.png", false, 1},
        };
        // The wild turkey: bronze bird, blue head, red wattle, fanned tail.
        const Part BeastParts_turkey[] = {
            {{0.0f, 0.455f, 0.0f}, {0.45f, 0.35f, 0.3f}, "textures/beast_darkbrown.png", false, 0},
            {{0.245f, 0.598f, 0.0f}, {0.22f, 0.338f, 0.135f}, "textures/beast_darkbrown.png", false, 0},
            {{0.337f, 0.82f, 0.0f}, {0.09f, 0.1f, 0.08f}, "textures/beast_blue.png", true, 0},
            {{0.397f, 0.802f, 0.0f}, {0.05f, 0.03f, 0.04f}, "textures/eagle_beak.png", true, 0},
            {{0.369f, 0.838f, 0.024f}, {0.03f, 0.025f, 0.025f}, "textures/chicken_eye.png", true, 0},
            {{0.369f, 0.838f, -0.024f}, {0.03f, 0.025f, 0.025f}, "textures/chicken_eye.png", true, 0},
            {{0.371f, 0.74f, 0.0f}, {0.03f, 0.09f, 0.03f}, "textures/beast_red.png", true, 0},
            {{-0.245f, 0.675f, 0.0f}, {0.08f, 0.4f, 0.4f}, "textures/beast_brown.png", false, 0},
            {{0.0f, 0.193f, 0.066f}, {0.04f, 0.385f, 0.04f}, "textures/beast_pink.png", false, 1},
            {{0.0f, 0.193f, -0.066f}, {0.04f, 0.385f, 0.04f}, "textures/beast_pink.png", false, -1},
        };
        // The arctic hare: white hare, black ear tips.
        const Part BeastParts_hare[] = {
            {{0.0f, 0.19f, 0.0f}, {0.36f, 0.22f, 0.18f}, "textures/beast_white.png", false, 0},
            {{0.232f, 0.286f, 0.0f}, {0.15f, 0.15f, 0.12f}, "textures/beast_white.png", true, 0},
            {{0.295f, 0.313f, 0.036f}, {0.03f, 0.025f, 0.025f}, "textures/chicken_eye.png", true, 0},
            {{0.295f, 0.313f, -0.036f}, {0.03f, 0.025f, 0.025f}, "textures/chicken_eye.png", true, 0},
            {{0.21f, 0.431f, 0.038f}, {0.04f, 0.16f, 0.03f}, "textures/beast_white.png", true, 0},
            {{0.21f, 0.431f, -0.038f}, {0.04f, 0.16f, 0.03f}, "textures/beast_white.png", true, 0},
            {{0.212f, 0.516f, 0.04f}, {0.045f, 0.03f, 0.035f}, "textures/beast_black.png", true, 0},
            {{0.212f, 0.516f, -0.04f}, {0.045f, 0.03f, 0.035f}, "textures/beast_black.png", true, 0},
            {{-0.185f, 0.254f, 0.0f}, {0.05f, 0.06f, 0.06f}, "textures/beast_white.png", false, 0},
            {{0.122f, 0.073f, 0.058f}, {0.06f, 0.146f, 0.06f}, "textures/beast_white.png", false, 1},
            {{0.122f, 0.073f, -0.058f}, {0.06f, 0.146f, 0.06f}, "textures/beast_white.png", false, -1},
            {{-0.122f, 0.073f, 0.058f}, {0.06f, 0.146f, 0.06f}, "textures/beast_white.png", false, -1},
            {{-0.122f, 0.073f, -0.058f}, {0.06f, 0.146f, 0.06f}, "textures/beast_white.png", false, 1},
        };
        // The armadillo: banded grey shell, pink snout.
        const Part BeastParts_armadillo[] = {
            {{0.0f, 0.18f, 0.0f}, {0.45f, 0.22f, 0.26f}, "textures/beast_bark.png", false, 0},
            {{0.0f, 0.096f, 0.0f}, {0.36f, 0.055f, 0.265f}, "textures/beast_pink.png", false, 0},
            {{0.267f, 0.326f, 0.0f}, {0.12f, 0.1f, 0.1f}, "textures/beast_pink.png", true, 0},
            {{0.357f, 0.308f, 0.0f}, {0.08f, 0.05f, 0.05f}, "textures/beast_pink.png", true, 0},
            {{0.315f, 0.344f, 0.03f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{0.315f, 0.344f, -0.03f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{0.249f, 0.396f, 0.032f}, {0.03f, 0.06f, 0.02f}, "textures/beast_pink.png", true, 0},
            {{0.249f, 0.396f, -0.032f}, {0.03f, 0.06f, 0.02f}, "textures/beast_pink.png", true, 0},
            {{0.0f, 0.3f, 0.0f}, {0.4f, 0.04f, 0.27f}, "textures/beast_grey.png", false, 0},
            {{-0.33f, 0.174f, 0.0f}, {0.25f, 0.05f, 0.05f}, "textures/beast_bark.png", false, 0},
            {{0.153f, 0.068f, 0.083f}, {0.06f, 0.136f, 0.06f}, "textures/beast_bark.png", false, 1},
            {{0.153f, 0.068f, -0.083f}, {0.06f, 0.136f, 0.06f}, "textures/beast_bark.png", false, -1},
            {{-0.153f, 0.068f, 0.083f}, {0.06f, 0.136f, 0.06f}, "textures/beast_bark.png", false, -1},
            {{-0.153f, 0.068f, -0.083f}, {0.06f, 0.136f, 0.06f}, "textures/beast_bark.png", false, 1},
        };
        // The red fox: orange, black socks, white-tipped brush.
        const Part BeastParts_fox[] = {
            {{0.0f, 0.35f, 0.0f}, {0.55f, 0.26f, 0.2f}, "textures/beast_orange.png", false, 0},
            {{0.0f, 0.251f, 0.0f}, {0.44f, 0.065f, 0.204f}, "textures/beast_white.png", false, 0},
            {{0.338f, 0.508f, 0.0f}, {0.18f, 0.16f, 0.16f}, "textures/beast_orange.png", true, 0},
            {{0.478f, 0.479f, 0.0f}, {0.12f, 0.07f, 0.08f}, "textures/beast_white.png", true, 0},
            {{0.416f, 0.537f, 0.048f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{0.416f, 0.537f, -0.048f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{0.311f, 0.623f, 0.051f}, {0.05f, 0.09f, 0.03f}, "textures/beast_black.png", true, 0},
            {{0.311f, 0.623f, -0.051f}, {0.05f, 0.09f, 0.03f}, "textures/beast_black.png", true, 0},
            {{-0.7f, 0.45f, 0.0f}, {0.1f, 0.1f, 0.1f}, "textures/beast_white.png", false, 0},
            {{-0.455f, 0.452f, 0.0f}, {0.4f, 0.12f, 0.12f}, "textures/beast_orange.png", false, 0},
            {{0.187f, 0.149f, 0.064f}, {0.06f, 0.298f, 0.06f}, "textures/beast_black.png", false, 1},
            {{0.187f, 0.149f, -0.064f}, {0.06f, 0.298f, 0.06f}, "textures/beast_black.png", false, -1},
            {{-0.187f, 0.149f, 0.064f}, {0.06f, 0.298f, 0.06f}, "textures/beast_black.png", false, -1},
            {{-0.187f, 0.149f, -0.064f}, {0.06f, 0.298f, 0.06f}, "textures/beast_black.png", false, 1},
        };
        // The roe deer: russet, slender legs, short spike antlers.
        const Part BeastParts_roedeer[] = {
            {{0.0f, 0.69f, 0.0f}, {0.85f, 0.38f, 0.3f}, "textures/beast_rust.png", false, 0},
            {{0.0f, 0.546f, 0.0f}, {0.68f, 0.095f, 0.306f}, "textures/beast_cream.png", false, 0},
            {{0.465f, 0.872f, 0.0f}, {0.24f, 0.421f, 0.135f}, "textures/beast_rust.png", false, 0},
            {{0.622f, 1.134f, 0.0f}, {0.22f, 0.2f, 0.17f}, "textures/beast_rust.png", true, 0},
            {{0.762f, 1.098f, 0.0f}, {0.08f, 0.09f, 0.1f}, "textures/beast_darkbrown.png", true, 0},
            {{0.72f, 1.17f, 0.051f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{0.72f, 1.17f, -0.051f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{0.589f, 1.284f, 0.054f}, {0.05f, 0.12f, 0.03f}, "textures/beast_rust.png", true, 0},
            {{0.589f, 1.284f, -0.054f}, {0.05f, 0.12f, 0.03f}, "textures/beast_rust.png", true, 0},
            {{0.602f, 1.304f, 0.06f}, {0.03f, 0.16f, 0.03f}, "textures/beast_ivory.png", true, 0},
            {{0.602f, 1.304f, -0.06f}, {0.03f, 0.16f, 0.03f}, "textures/beast_ivory.png", true, 0},
            {{-0.43f, 0.846f, 0.0f}, {0.05f, 0.08f, 0.08f}, "textures/beast_white.png", false, 0},
            {{0.289f, 0.307f, 0.096f}, {0.07f, 0.614f, 0.07f}, "textures/beast_rust.png", false, 1},
            {{0.289f, 0.307f, -0.096f}, {0.07f, 0.614f, 0.07f}, "textures/beast_rust.png", false, -1},
            {{-0.289f, 0.307f, 0.096f}, {0.07f, 0.614f, 0.07f}, "textures/beast_rust.png", false, -1},
            {{-0.289f, 0.307f, -0.096f}, {0.07f, 0.614f, 0.07f}, "textures/beast_rust.png", false, 1},
            {{0.289f, 0.03f, 0.096f}, {0.076f, 0.06f, 0.076f}, "textures/beast_hoof.png", false, 1},
            {{0.289f, 0.03f, -0.096f}, {0.076f, 0.06f, 0.076f}, "textures/beast_hoof.png", false, -1},
            {{-0.289f, 0.03f, 0.096f}, {0.076f, 0.06f, 0.076f}, "textures/beast_hoof.png", false, -1},
            {{-0.289f, 0.03f, -0.096f}, {0.076f, 0.06f, 0.076f}, "textures/beast_hoof.png", false, 1},
        };
        // The porcupine: low brown body under a banded quill coat.
        const Part BeastParts_porcupine[] = {
            {{0.0f, 0.22f, 0.0f}, {0.5f, 0.28f, 0.3f}, "textures/beast_darkbrown.png", false, 0},
            {{0.302f, 0.384f, 0.0f}, {0.15f, 0.14f, 0.14f}, "textures/beast_darkbrown.png", true, 0},
            {{0.397f, 0.359f, 0.0f}, {0.06f, 0.07f, 0.07f}, "textures/beast_darkgrey.png", true, 0},
            {{0.365f, 0.409f, 0.042f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{0.365f, 0.409f, -0.042f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{-0.05f, 0.4f, 0.0f}, {0.55f, 0.2f, 0.36f}, "textures/beast_quill.png", false, 0},
            {{-0.2f, 0.52f, 0.0f}, {0.3f, 0.12f, 0.24f}, "textures/beast_quill.png", false, 0},
            {{-0.29f, 0.276f, 0.0f}, {0.12f, 0.1f, 0.1f}, "textures/beast_quill.png", false, 0},
            {{0.17f, 0.082f, 0.096f}, {0.07f, 0.164f, 0.07f}, "textures/beast_darkbrown.png", false, 1},
            {{0.17f, 0.082f, -0.096f}, {0.07f, 0.164f, 0.07f}, "textures/beast_darkbrown.png", false, -1},
            {{-0.17f, 0.082f, 0.096f}, {0.07f, 0.164f, 0.07f}, "textures/beast_darkbrown.png", false, -1},
            {{-0.17f, 0.082f, -0.096f}, {0.07f, 0.164f, 0.07f}, "textures/beast_darkbrown.png", false, 1},
        };
        // The peacock: blue body, crest, green train and teal fan.
        const Part BeastParts_peacock[] = {
            {{0.0f, 0.5f, 0.0f}, {0.45f, 0.3f, 0.25f}, "textures/beast_blue.png", false, 0},
            {{0.23f, 0.67f, 0.0f}, {0.22f, 0.385f, 0.113f}, "textures/beast_blue.png", false, 0},
            {{0.306f, 0.92f, 0.0f}, {0.09f, 0.09f, 0.08f}, "textures/beast_blue.png", true, 0},
            {{0.366f, 0.904f, 0.0f}, {0.05f, 0.03f, 0.03f}, "textures/eagle_beak.png", true, 0},
            {{0.339f, 0.936f, 0.024f}, {0.03f, 0.025f, 0.025f}, "textures/chicken_eye.png", true, 0},
            {{0.339f, 0.936f, -0.024f}, {0.03f, 0.025f, 0.025f}, "textures/chicken_eye.png", true, 0},
            {{0.306f, 1.01f, 0.0f}, {0.02f, 0.08f, 0.04f}, "textures/beast_blue.png", true, 0},
            {{-0.6f, 0.42f, 0.0f}, {0.8f, 0.05f, 0.4f}, "textures/beast_green.png", false, 0},
            {{-0.32f, 0.82f, 0.0f}, {0.06f, 0.6f, 0.75f}, "textures/beast_teal.png", false, 0},
            {{0.0f, 0.22f, 0.055f}, {0.035f, 0.44f, 0.035f}, "textures/beast_grey.png", false, 1},
            {{0.0f, 0.22f, -0.055f}, {0.035f, 0.44f, 0.035f}, "textures/beast_grey.png", false, -1},
        };
        // The tarpan: dun wild horse, dark mane, legs and tail.
        const Part BeastParts_tarpan[] = {
            {{0.0f, 1.025f, 0.0f}, {1.3f, 0.55f, 0.45f}, "textures/beast_tan.png", false, 0},
            {{0.0f, 0.816f, 0.0f}, {1.04f, 0.138f, 0.459f}, "textures/beast_cream.png", false, 0},
            {{0.78f, 1.282f, 0.0f}, {0.42f, 0.598f, 0.203f}, "textures/beast_darkbrown.png", false, 0},
            {{1.097f, 1.59f, 0.0f}, {0.42f, 0.24f, 0.22f}, "textures/beast_tan.png", true, 0},
            {{1.347f, 1.547f, 0.0f}, {0.1f, 0.16f, 0.18f}, "textures/beast_darkgrey.png", true, 0},
            {{1.295f, 1.633f, 0.066f}, {0.03f, 0.029f, 0.029f}, "textures/wolf_eye.png", true, 0},
            {{1.295f, 1.633f, -0.066f}, {0.03f, 0.029f, 0.029f}, "textures/wolf_eye.png", true, 0},
            {{1.034f, 1.75f, 0.07f}, {0.05f, 0.1f, 0.04f}, "textures/beast_tan.png", true, 0},
            {{1.034f, 1.75f, -0.07f}, {0.05f, 0.1f, 0.04f}, "textures/beast_tan.png", true, 0},
            {{-0.69f, 0.985f, 0.0f}, {0.12f, 0.5f, 0.12f}, "textures/beast_darkbrown.png", false, 0},
            {{0.442f, 0.458f, 0.144f}, {0.12f, 0.915f, 0.12f}, "textures/beast_darkbrown.png", false, 1},
            {{0.442f, 0.458f, -0.144f}, {0.12f, 0.915f, 0.12f}, "textures/beast_darkbrown.png", false, -1},
            {{-0.442f, 0.458f, 0.144f}, {0.12f, 0.915f, 0.12f}, "textures/beast_darkbrown.png", false, -1},
            {{-0.442f, 0.458f, -0.144f}, {0.12f, 0.915f, 0.12f}, "textures/beast_darkbrown.png", false, 1},
            {{0.442f, 0.03f, 0.144f}, {0.13f, 0.06f, 0.13f}, "textures/beast_hoof.png", false, 1},
            {{0.442f, 0.03f, -0.144f}, {0.13f, 0.06f, 0.13f}, "textures/beast_hoof.png", false, -1},
            {{-0.442f, 0.03f, 0.144f}, {0.13f, 0.06f, 0.13f}, "textures/beast_hoof.png", false, -1},
            {{-0.442f, 0.03f, -0.144f}, {0.13f, 0.06f, 0.13f}, "textures/beast_hoof.png", false, 1},
        };
        // The jackal: sandy, big ears, dark saddle.
        const Part BeastParts_jackal[] = {
            {{0.0f, 0.46f, 0.0f}, {0.65f, 0.28f, 0.2f}, "textures/beast_sand.png", false, 0},
            {{0.0f, 0.354f, 0.0f}, {0.52f, 0.07f, 0.204f}, "textures/beast_cream.png", false, 0},
            {{0.395f, 0.624f, 0.0f}, {0.2f, 0.16f, 0.15f}, "textures/beast_sand.png", true, 0},
            {{0.55f, 0.595f, 0.0f}, {0.13f, 0.07f, 0.08f}, "textures/beast_tan.png", true, 0},
            {{0.483f, 0.653f, 0.045f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{0.483f, 0.653f, -0.045f}, {0.03f, 0.025f, 0.025f}, "textures/wolf_eye.png", true, 0},
            {{0.365f, 0.759f, 0.048f}, {0.05f, 0.13f, 0.03f}, "textures/beast_tan.png", true, 0},
            {{0.365f, 0.759f, -0.048f}, {0.05f, 0.13f, 0.03f}, "textures/beast_tan.png", true, 0},
            {{0.0f, 0.61f, 0.0f}, {0.5f, 0.06f, 0.18f}, "textures/beast_darkgrey.png", false, 0},
            {{-0.455f, 0.466f, 0.0f}, {0.3f, 0.08f, 0.08f}, "textures/beast_darkgrey.png", false, 0},
            {{0.221f, 0.202f, 0.064f}, {0.06f, 0.404f, 0.06f}, "textures/beast_tan.png", false, 1},
            {{0.221f, 0.202f, -0.064f}, {0.06f, 0.404f, 0.06f}, "textures/beast_tan.png", false, -1},
            {{-0.221f, 0.202f, 0.064f}, {0.06f, 0.404f, 0.06f}, "textures/beast_tan.png", false, -1},
            {{-0.221f, 0.202f, -0.064f}, {0.06f, 0.404f, 0.06f}, "textures/beast_tan.png", false, 1},
        };
        const SpeciesLook BeastLooks[] = {
            {BeastParts_rabbit, sizeof(BeastParts_rabbit) / sizeof(BeastParts_rabbit[0]), 0.15f, 0.08f, 0.036f, 0.083f, 0.04f, 0.2f, 0.3f, 0.2f, 0.25f},
            {BeastParts_turkey, sizeof(BeastParts_turkey) / sizeof(BeastParts_turkey[0]), 0.455f, 0.15f, 0.24f, 0.073f, 0.098f, 0.392f, 0.36f, 0.505f, 0.298f},
            {BeastParts_hare, sizeof(BeastParts_hare) / sizeof(BeastParts_hare[0]), 0.19f, 0.09f, 0.048f, 0.087f, 0.04f, 0.2f, 0.33f, 0.24f, 0.25f},
            {BeastParts_armadillo, sizeof(BeastParts_armadillo) / sizeof(BeastParts_armadillo[0]), 0.18f, 0.13f, 0.042f, 0.08f, 0.04f, 0.2f, 0.24f, 0.23f, 0.298f},
            {BeastParts_fox, sizeof(BeastParts_fox) / sizeof(BeastParts_fox[0]), 0.35f, 0.1f, 0.132f, 0.095f, 0.077f, 0.308f, 0.42f, 0.4f, 0.353f},
            {BeastParts_roedeer, sizeof(BeastParts_roedeer) / sizeof(BeastParts_roedeer[0]), 0.69f, 0.15f, 0.4f, 0.105f, 0.175f, 0.7f, 0.42f, 0.74f, 0.518f},
            {BeastParts_porcupine, sizeof(BeastParts_porcupine) / sizeof(BeastParts_porcupine[0]), 0.22f, 0.15f, 0.048f, 0.087f, 0.04f, 0.2f, 0.24f, 0.27f, 0.325f},
            {BeastParts_peacock, sizeof(BeastParts_peacock) / sizeof(BeastParts_peacock[0]), 0.5f, 0.125f, 0.31f, 0.073f, 0.122f, 0.49f, 0.36f, 0.55f, 0.298f},
            {BeastParts_tarpan, sizeof(BeastParts_tarpan) / sizeof(BeastParts_tarpan[0]), 1.025f, 0.225f, 0.5f, 0.155f, 0.262f, 1.05f, 0.6f, 1.075f, 0.765f},
            {BeastParts_jackal, sizeof(BeastParts_jackal) / sizeof(BeastParts_jackal[0]), 0.46f, 0.1f, 0.192f, 0.1f, 0.112f, 0.448f, 0.48f, 0.51f, 0.408f},
            {nullptr, 0, 0.5f, 0.2f, 0.0f, 0.0f, 0.0f, 0.5f, 0.5f, 0.5f, 0.5f}
        };
        static_assert(sizeof(BeastLooks) / sizeof(BeastLooks[0]) == static_cast<size_t>(Tomulo::Beasts::Count) + 1, "a look for every beast");
