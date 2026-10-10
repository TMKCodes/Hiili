#pragma once

#include <glm/glm.hpp>
#include <cstdint>

namespace Tomulo {
    // One-shot effects. Synthesized in the client (there are no audio files) and never sent
    // over the network: each machine plays what it sees.
    enum class Sfx : uint8_t {
        DigSoil,
        DigClay,
        DigRock,
        DigWater,
        Place,
        Dump,
        Dull,
        Footstep,
        Jump,
        Land,
        Splash,
        Stroke,
        Chop,
        FallTree,
        Build,
        Remove,
        Ui,
        Deny,
        // Animals: a chicken's cluck and squawk, a cow's moo and bellow (it charges), and the thud of a ram.
        Cluck,
        Squawk,
        Moo,
        Bellow,
        Ram,
        // A sheep's bleat, a wolf's howl and growl, and a horse's neigh (a unicorn's is higher).
        Bleat,
        Howl,
        Growl,
        Neigh,
        // A pig's grunt, and its squeal when hit.
        Oink,
        Squeal,
        // A dolphin's whistle, and a whale's long song.
        Whistle,
        WhaleSong,
        // Water boiling away on lava, or lava cooling in water: a burst of steam.
        Hiss
    };

    // Playback for the game. start() opens a device; if there is none the calls do nothing
    // and the game still runs. Safe to call stop() more than once.
    class Audio {
        public:
            static bool start();
            static void stop();
            // Where the ears are, and which way is right, so a sound off to one side is louder there.
            static void setListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& right);
            // Rain is 0..1 (the eased weather). Under water the mix is muffled.
            static void setAmbient(float rain, bool underwater);
            // How hard we are swimming, 0..1. A quiet wash, not a tick on every kick.
            static void setSwim(float amount);
            static void setMuted(bool muted);
            static bool muted();
            // volume and pitch are both around 1. A sound past about 45 m is dropped.
            static void play(Sfx sfx, const glm::vec3& position, float volume = 1.0f, float pitch = 1.0f);
            // HUD and our own body: not placed in the world, so the third-person camera does not
            // push them away. pan is -1 left to 1 right (feet alternate).
            static void playUi(Sfx sfx, float volume = 1.0f, float pitch = 1.0f, float pan = 0.0f);
    };
}
