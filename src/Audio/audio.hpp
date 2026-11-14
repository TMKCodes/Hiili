#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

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
        // A foot coming down, one per ground. Their pitch is the pace, not a note: how fast the body goes against a walk
        // (0.45 crouched, 1 walking, 1.6 sprinting).
        StepGrass,
        StepSoil,
        StepClay,
        StepSand,
        StepGravel,
        StepRock,
        StepSnow,
        StepIce,
        StepWood,
        StepWater,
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
        Hiss,
        // A duck's quack, a crow's caw, a frog's ribbit, an eagle's cry, wings beating as a bird takes off,
        // and the boss's roar.
        Quack,
        Caw,
        Croak,
        Cry,
        Wings,
        Roar,
        // Combat: a blade through the air, a bow let go, an arrow striking home, and a blow taken.
        Swing,
        Twang,
        Thunk,
        Hit,
        // Something good happened (a level, a catch, a kill): three rising notes. And a bite of food.
        Chime,
        Eat,
        // A fire: a pop and a spit of burning wood (Client/fireview.hpp plays them one after another).
        Crackle,
        // Thunder (Client/stormview.hpp): a bolt close by, that cracks first and then booms and rolls, and one far off, only a long
        // low roll.
        Thunder,
        ThunderRoll,
        // The Majestic Owl (Game/owl.cpp): its deep hoot, "hoo, hoo-hoo, hoooo", and the hoarse shriek of its screech.
        Hoot,
        Screech,
        // A level gained: a rising run of bells that ends on a held chord. Longer and fuller than the chime, which is for the
        // small good things.
        Fanfare
    };

    // Playback for the game. start() opens a device; if there is none the calls do nothing
    // and the game still runs. Safe to call stop() more than once.
    class Audio {
        public:
            static bool start();
            static void stop();
            // Where the ears are, and which way is right, so a sound off to one side is louder there.
            static void setListener(const glm::dvec3& position, const glm::vec3& forward, const glm::vec3& right);
            // Rain is 0..1 (the eased weather). Under water the mix is muffled.
            static void setAmbient(float rain, bool underwater);
            // How hard the storm is (0..1, eased): more wind, harder rain.
            static void setStorm(float storm);
            // The time of day (0..1, noon at 0.5) picks birds or crickets; underground (0..1, ground
            // overhead) swaps the wind for a cave, with its echo.
            static void setEnvironment(float day, float underground);
            // How hard we are swimming, 0..1. A quiet wash, not a tick on every kick.
            static void setSwim(float amount);
            // How fast we are going through the air, 0..1 (a sprint is nearly none, a dive on a flying mount all of it): the
            // air rushing past the ears. None under water.
            static void setRush(float amount);
            // How near death we are, 0..1 (0 above about a third of our health): our own heart, a double thump that comes
            // faster and louder the nearer it is.
            static void setPulse(float danger);
            static void setMuted(bool muted);
            static bool muted();
            // The finished mix, for a recording: while on, what the mixer sends to the speakers is kept (stereo, interleaved,
            // sampleRate() a second) until taken, also while muted (then only the speakers are quiet). Off when there is no
            // sound device (nothing is mixed).
            static void setCapture(bool on);
            static bool capturing();
            static void takeCaptured(std::vector<int16_t>& samples);
            static int sampleRate();
            // Everything together, 0..1.
            static void setVolume(float volume);
            static float volume();
            // The quiet music now and then, and the wind, birds and crickets. Both on by default.
            static void setMusic(bool on);
            static bool music();
            static void setNature(bool on);
            static bool nature();
            // volume and pitch are both around 1. A sound past about 45 m is dropped.
            static void play(Sfx sfx, const glm::dvec3& position, float volume = 1.0f, float pitch = 1.0f);
            // Something heard for kilometers (thunder): not dropped past 45 m, it fades much more slowly, and the air takes all but
            // its low end. It comes from where it is, as a sound in the world does.
            static void playFar(Sfx sfx, const glm::dvec3& position, float volume = 1.0f, float pitch = 1.0f);
            // HUD and our own body: not placed in the world, so the third-person camera does not
            // push them away. pan is -1 left to 1 right (feet alternate).
            static void playUi(Sfx sfx, float volume = 1.0f, float pitch = 1.0f, float pan = 0.0f);
    };
}
