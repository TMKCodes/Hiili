// The beasts' looks (Game/beasts.hpp), included by chickenview.cpp inside its unnamed namespace: the boxes of each standing
// facing +X (as the other animals' Parts), and its SpeciesLook, in the order of Beasts::List. (The last, empty one ends the list.)
        const SpeciesLook BeastLooks[] = {
            {nullptr, 0, 0.5f, 0.2f, 0.0f, 0.0f, 0.0f, 0.5f, 0.5f, 0.5f, 0.5f}
        };
        static_assert(sizeof(BeastLooks) / sizeof(BeastLooks[0]) == static_cast<size_t>(Tomulo::Beasts::Count) + 1, "a look for every beast");
