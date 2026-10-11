#pragma once

#include <array>
#include <cstdint>
#include <string>

#include <glm/glm.hpp>

namespace Tomulo {
    // How a player looks: chosen once on the character creation screen after the first login, kept by the server
    // with the player (world file) and sent to everyone. Palettes and names are shared so the server can check a
    // choice and the client can show it. No rendering code.
    namespace Appearance {
        constexpr int Bodies = 2;
        constexpr int SkinTones = 8;
        constexpr int HairStyles = 6;
        constexpr int HairColors = 10;
        constexpr int ShirtColors = 12;
        constexpr int TrouserColors = 8;

        // The body shapes (Look::body).
        enum Body : uint8_t { Male = 0, Female = 1 };

        // Indices into the palettes below.
        struct Look {
            uint8_t body = Male;
            uint8_t skin = 1;
            uint8_t hairStyle = 0;
            uint8_t hair = 1;
            uint8_t shirt = 0;
            uint8_t trousers = 0;
            bool operator==(const Look& other) const {
                return body == other.body && skin == other.skin && hairStyle == other.hairStyle && hair == other.hair && shirt == other.shirt && trousers == other.trousers;
            }
            bool operator!=(const Look& other) const { return !(*this == other); }
        };

        // The things that can be chosen, in the order of the creation screen.
        enum class Part : int { Body = 0, Skin, HairStyle, Hair, Shirt, Trousers };
        constexpr int PartCount = 6;
        const char* partName(Part part);
        // How many choices a part has, and the name of one (capitals: it is shown in the HUD font).
        int choices(Part part);
        const char* choiceName(Part part, int index);
        int get(const Look& look, Part part);
        void set(Look& look, Part part, int index);

        // Every index is within its palette.
        bool valid(const Look& look);
        // The look a player gets before choosing: the shirt colour follows the slot (4 colours), so players that
        // have not chosen yet can still be told apart.
        Look defaultLook(int slot);
        // A random one (the same seed gives the same look).
        Look randomLook(uint32_t seed);

        // The colours (linear RGB, to multiply with the texture). Out of range indices are wrapped.
        glm::vec3 skinColor(int index);
        glm::vec3 hairColor(int index);
        glm::vec3 shirtColor(int index);
        glm::vec3 trouserColor(int index);

        // The look in one number (and back), for names of models and the world file.
        uint32_t pack(const Look& look);
        Look unpack(uint32_t packed);
        std::string code(const Look& look);
    }
}
