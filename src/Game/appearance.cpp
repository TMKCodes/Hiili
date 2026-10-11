#include "appearance.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Tomulo {
    namespace Appearance {
        namespace {
            struct Entry {
                const char* name;
                uint8_t r, g, b;
            };
            const char* const BodyNames[Bodies] = {"MALE", "FEMALE"};
            const Entry Skins[SkinTones] = {
                {"PORCELAIN", 247, 220, 200}, {"LIGHT", 236, 190, 152}, {"FAIR", 222, 168, 120}, {"GOLDEN", 200, 140, 90},
                {"BRONZE", 165, 105, 66}, {"BROWN", 125, 78, 48}, {"DEEP", 92, 58, 36}, {"EBONY", 66, 42, 30}};
            const char* const Styles[HairStyles] = {"SHORT", "LONG", "CROP", "BALD", "PONYTAIL", "BUN"};
            const Entry Hairs[HairColors] = {
                {"BLACK", 28, 26, 30}, {"BROWN", 92, 58, 36}, {"CHESTNUT", 130, 76, 40}, {"AUBURN", 150, 60, 36}, {"BLONDE", 214, 170, 70},
                {"PLATINUM", 235, 222, 170}, {"GINGER", 200, 100, 40}, {"GREY", 150, 150, 155}, {"WHITE", 235, 235, 235}, {"BLUE", 60, 100, 200}};
            const Entry Shirts[ShirtColors] = {
                {"RED", 214, 62, 58}, {"ORANGE", 230, 128, 48}, {"YELLOW", 232, 196, 48}, {"LIME", 140, 196, 60}, {"GREEN", 52, 150, 80}, {"TEAL", 40, 160, 160},
                {"BLUE", 58, 112, 224}, {"NAVY", 40, 56, 120}, {"PURPLE", 156, 78, 206}, {"PINK", 224, 110, 170}, {"WHITE", 235, 235, 235}, {"BLACK", 40, 40, 46}};
            const Entry Trousers[TrouserColors] = {
                {"JEANS", 52, 72, 120}, {"NAVY", 32, 40, 80}, {"BLACK", 36, 36, 40}, {"GREY", 110, 110, 116},
                {"BROWN", 106, 76, 50}, {"KHAKI", 176, 160, 110}, {"GREEN", 58, 90, 52}, {"RED", 150, 50, 50}};
            // sRGB to linear: the vertex colour multiplies the (already linear) sampled texture.
            glm::vec3 linear(const Entry& entry) {
                auto channel = [](uint8_t value) { return std::pow(static_cast<float>(value) / 255.0f, 2.2f); };
                return glm::vec3(channel(entry.r), channel(entry.g), channel(entry.b));
            }
            template <size_t N>
            const Entry& pick(const Entry (&table)[N], int index) {
                const int count = static_cast<int>(N);
                return table[((index % count) + count) % count];
            }
        }

        const char* partName(Part part) {
            switch (part) {
                case Part::Body: return "BODY";
                case Part::Skin: return "SKIN";
                case Part::HairStyle: return "HAIR STYLE";
                case Part::Hair: return "HAIR COLOR";
                case Part::Shirt: return "SHIRT";
                case Part::Trousers: return "TROUSERS";
            }
            return "";
        }
        int choices(Part part) {
            switch (part) {
                case Part::Body: return Bodies;
                case Part::Skin: return SkinTones;
                case Part::HairStyle: return HairStyles;
                case Part::Hair: return HairColors;
                case Part::Shirt: return ShirtColors;
                case Part::Trousers: return TrouserColors;
            }
            return 1;
        }
        const char* choiceName(Part part, int index) {
            index = ((index % choices(part)) + choices(part)) % choices(part);
            switch (part) {
                case Part::Body: return BodyNames[index];
                case Part::Skin: return Skins[index].name;
                case Part::HairStyle: return Styles[index];
                case Part::Hair: return Hairs[index].name;
                case Part::Shirt: return Shirts[index].name;
                case Part::Trousers: return Trousers[index].name;
            }
            return "";
        }
        int get(const Look& look, Part part) {
            switch (part) {
                case Part::Body: return look.body;
                case Part::Skin: return look.skin;
                case Part::HairStyle: return look.hairStyle;
                case Part::Hair: return look.hair;
                case Part::Shirt: return look.shirt;
                case Part::Trousers: return look.trousers;
            }
            return 0;
        }
        void set(Look& look, Part part, int index) {
            const int count = choices(part);
            const uint8_t value = static_cast<uint8_t>(((index % count) + count) % count);
            switch (part) {
                case Part::Body: look.body = value; break;
                case Part::Skin: look.skin = value; break;
                case Part::HairStyle: look.hairStyle = value; break;
                case Part::Hair: look.hair = value; break;
                case Part::Shirt: look.shirt = value; break;
                case Part::Trousers: look.trousers = value; break;
            }
        }

        bool valid(const Look& look) {
            return look.body < Bodies && look.skin < SkinTones && look.hairStyle < HairStyles && look.hair < HairColors && look.shirt < ShirtColors && look.trousers < TrouserColors;
        }
        Look defaultLook(int slot) {
            static const uint8_t shirts[4] = {0, 6, 2, 8};
            static const uint8_t hairs[4] = {1, 0, 4, 3};
            const int index = ((slot % 4) + 4) % 4;
            Look look;
            look.skin = 1;
            look.hairStyle = 0;
            look.hair = hairs[index];
            look.shirt = shirts[index];
            look.trousers = 0;
            return look;
        }
        Look randomLook(uint32_t seed) {
            auto next = [&seed]() {
                seed = seed * 1664525u + 1013904223u;
                return seed >> 8;
            };
            Look look;
            look.skin = static_cast<uint8_t>(next() % SkinTones);
            look.hairStyle = static_cast<uint8_t>(next() % HairStyles);
            look.hair = static_cast<uint8_t>(next() % HairColors);
            look.shirt = static_cast<uint8_t>(next() % ShirtColors);
            look.trousers = static_cast<uint8_t>(next() % TrouserColors);
            look.body = static_cast<uint8_t>(next() % Bodies);
            return look;
        }

        glm::vec3 skinColor(int index) { return linear(pick(Skins, index)); }
        glm::vec3 hairColor(int index) { return linear(pick(Hairs, index)); }
        glm::vec3 shirtColor(int index) { return linear(pick(Shirts, index)); }
        glm::vec3 trouserColor(int index) { return linear(pick(Trousers, index)); }

        uint32_t pack(const Look& look) {
            return static_cast<uint32_t>(look.skin) | (static_cast<uint32_t>(look.hairStyle) << 8) | (static_cast<uint32_t>(look.hair) << 12)
                 | (static_cast<uint32_t>(look.shirt) << 16) | (static_cast<uint32_t>(look.trousers) << 20) | (static_cast<uint32_t>(look.body) << 24);
        }
        Look unpack(uint32_t packed) {
            Look look;
            look.skin = static_cast<uint8_t>(packed & 0xFF);
            look.hairStyle = static_cast<uint8_t>((packed >> 8) & 0xF);
            look.hair = static_cast<uint8_t>((packed >> 12) & 0xF);
            look.shirt = static_cast<uint8_t>((packed >> 16) & 0xF);
            look.trousers = static_cast<uint8_t>((packed >> 20) & 0xF);
            look.body = static_cast<uint8_t>((packed >> 24) & 0xF);
            return look;
        }
        std::string code(const Look& look) {
            char text[16];
            std::snprintf(text, sizeof(text), "%06x", pack(look));
            return text;
        }
    }
}
