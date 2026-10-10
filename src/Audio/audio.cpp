#include "Audio/audio.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#else
#include <dlfcn.h>
#include <pthread.h>
#endif

namespace Tomulo {
    namespace {
        constexpr int Rate = 44100;
        constexpr int Channels = 2;
        // Four buffers of this size is about 50 ms, short enough that a dig is not late.
        constexpr int FramesPerBuffer = 512;
        constexpr int BufferCount = 4;
        constexpr int MaxVoices = 48;
        constexpr float Pi = 3.14159265f;
        constexpr float TwoPi = 6.2831853f;
        // Beyond this a one-shot is too faint to be worth a voice.
        constexpr float MaxDistance = 46.0f;

        struct Layer {
            float freq;
            float freqEnd;
            float duration;
            float amplitude;
            float decay;
            float noise;
            float cutoff;
            float partial;
            float delay;
            // High-pass corner, Hz. With cutoff this is a band.
            float hip = 0.0f;
            // 0 a hit (tone and noise, fast decay). 1 grit: many soft grains under a contact.
            // 2 a swish: noise whose filter falls, loudest in the middle of the gesture.
            float texture = 0.0f;
        };

        struct Voice {
            bool on = false;
            float age = 0.0f;
            float delay = 0.0f;
            float duration = 0.0f;
            float freq = 0.0f;
            float freqEnd = 0.0f;
            float amplitude = 0.0f;
            float decay = 0.0f;
            float noise = 0.0f;
            float cutoff = 0.0f;
            float hip = 0.0f;
            float partial = 0.0f;
            float texture = 0.0f;
            float phase = 0.0f;
            float lowpass = 0.0f;
            float highpass = 0.0f;
            // Grit only: smoothed grain level, and seconds until the next grain.
            float rough = 0.0f;
            float grainIn = 0.0f;
            float left = 0.7f;
            float right = 0.7f;
            uint32_t rng = 1;
        };

        // One place the recipes live, so a new effect is a row here and a call site in the game.
        const Layer* recipe(Sfx sfx, int& count) {
            static const Layer digSoil[] = {
                {78.0f, 40.0f, 0.16f, 0.55f, 9.0f, 0.08f, 480.0f, 0.35f, 0.0f},
                {0.0f, 0.0f, 0.20f, 0.38f, 13.0f, 1.0f, 1100.0f, 0.0f, 0.0f},
            };
            static const Layer digClay[] = {
                {54.0f, 32.0f, 0.22f, 0.50f, 6.5f, 0.22f, 340.0f, 0.25f, 0.0f},
                {170.0f, 70.0f, 0.13f, 0.26f, 15.0f, 0.40f, 720.0f, 0.0f, 0.012f},
                {0.0f, 0.0f, 0.26f, 0.30f, 9.0f, 1.0f, 640.0f, 0.0f, 0.0f},
            };
            static const Layer digRock[] = {
                {1100.0f, 260.0f, 0.045f, 0.46f, 38.0f, 0.30f, 5200.0f, 0.15f, 0.0f},
                {0.0f, 0.0f, 0.08f, 0.40f, 30.0f, 1.0f, 4400.0f, 0.0f, 0.0f},
                {170.0f, 75.0f, 0.12f, 0.42f, 15.0f, 0.08f, 900.0f, 0.45f, 0.0f},
            };
            static const Layer digWater[] = {
                {0.0f, 0.0f, 0.28f, 0.40f, 7.0f, 1.0f, 2100.0f, 0.0f, 0.0f},
                {620.0f, 180.0f, 0.16f, 0.20f, 11.0f, 0.12f, 1800.0f, 0.0f, 0.02f},
                {400.0f, 130.0f, 0.18f, 0.14f, 9.0f, 0.10f, 1500.0f, 0.0f, 0.07f},
            };
            static const Layer place[] = {
                {96.0f, 50.0f, 0.15f, 0.42f, 10.0f, 0.22f, 860.0f, 0.30f, 0.0f},
                {0.0f, 0.0f, 0.17f, 0.26f, 12.0f, 1.0f, 1300.0f, 0.0f, 0.0f},
            };
            static const Layer dump[] = {
                {52.0f, 28.0f, 0.30f, 0.52f, 5.0f, 0.38f, 480.0f, 0.22f, 0.0f},
                {0.0f, 0.0f, 0.36f, 0.36f, 4.5f, 1.0f, 860.0f, 0.0f, 0.02f},
            };
            static const Layer dull[] = {
                {140.0f, 70.0f, 0.07f, 0.30f, 24.0f, 0.55f, 700.0f, 0.0f, 0.0f},
            };
            // A shoe in dirt. Grains under a soft contact, not a hit. decay is grains per second.
            // hip..cutoff is the band. Pitch (the ground) slides it: rock brighter and shorter, clay duller and longer.
            static const Layer footstep[] = {
                {0.0f, 0.0f, 0.10f, 0.92f, 150.0f, 1.0f, 2600.0f, 0.0f, 0.0f, 420.0f, 1.0f},
                {0.0f, 0.0f, 0.08f, 0.30f, 80.0f, 1.0f, 1100.0f, 0.0f, 0.010f, 200.0f, 1.0f},
            };
            static const Layer jump[] = {
                {220.0f, 640.0f, 0.11f, 0.28f, 11.0f, 0.78f, 3200.0f, 0.0f, 0.0f},
            };
            static const Layer land[] = {
                {82.0f, 36.0f, 0.15f, 0.58f, 10.0f, 0.28f, 520.0f, 0.30f, 0.0f},
                {0.0f, 0.0f, 0.11f, 0.26f, 18.0f, 1.0f, 900.0f, 0.0f, 0.0f},
            };
            // Water thrown up: a falling swish, a spray of fine grains, then two bubbles.
            static const Layer splash[] = {
                {340.0f, 0.0f, 0.34f, 0.50f, 0.0f, 1.0f, 1900.0f, 3.2f, 0.0f, 150.0f, 2.0f},
                {0.0f, 0.0f, 0.11f, 0.22f, 180.0f, 1.0f, 4600.0f, 0.0f, 0.015f, 1100.0f, 1.0f},
                {480.0f, 760.0f, 0.07f, 0.09f, 12.0f, 0.22f, 2200.0f, 0.0f, 0.06f, 280.0f},
                {320.0f, 540.0f, 0.09f, 0.07f, 10.0f, 0.30f, 1800.0f, 0.0f, 0.13f, 240.0f},
            };
            // One arm through the water. The swish is loudest mid-pull. The later layers are bubbles, not a knock.
            static const Layer stroke[] = {
                {300.0f, 0.0f, 0.26f, 0.58f, 0.0f, 1.0f, 1500.0f, 4.5f, 0.0f, 170.0f, 2.0f},
                {380.0f, 640.0f, 0.06f, 0.07f, 14.0f, 0.28f, 2000.0f, 0.0f, 0.05f, 260.0f},
                {260.0f, 480.0f, 0.08f, 0.06f, 11.0f, 0.35f, 1600.0f, 0.0f, 0.12f, 200.0f},
            };
            static const Layer chop[] = {
                {210.0f, 130.0f, 0.09f, 0.50f, 16.0f, 0.18f, 2100.0f, 0.75f, 0.0f},
                {520.0f, 280.0f, 0.03f, 0.26f, 42.0f, 0.25f, 3600.0f, 0.0f, 0.0f},
            };
            static const Layer fallTree[] = {
                {155.0f, 58.0f, 0.48f, 0.26f, 3.2f, 0.16f, 880.0f, 0.85f, 0.0f},
                {46.0f, 26.0f, 0.26f, 0.60f, 6.0f, 0.32f, 380.0f, 0.25f, 0.34f},
            };
            static const Layer build[] = {
                {290.0f, 170.0f, 0.08f, 0.42f, 18.0f, 0.14f, 2300.0f, 0.65f, 0.0f},
                {180.0f, 110.0f, 0.08f, 0.30f, 18.0f, 0.14f, 1800.0f, 0.45f, 0.055f},
            };
            static const Layer remove[] = {
                {340.0f, 90.0f, 0.10f, 0.40f, 14.0f, 0.42f, 2600.0f, 0.28f, 0.0f},
                {0.0f, 0.0f, 0.12f, 0.30f, 16.0f, 1.0f, 3200.0f, 0.0f, 0.0f},
            };
            static const Layer ui[] = {
                {880.0f, 880.0f, 0.040f, 0.20f, 30.0f, 0.0f, 14000.0f, 0.0f, 0.0f},
                {1320.0f, 1320.0f, 0.032f, 0.11f, 32.0f, 0.0f, 14000.0f, 0.0f, 0.026f},
            };
            static const Layer deny[] = {
                {246.0f, 246.0f, 0.09f, 0.22f, 12.0f, 0.0f, 4000.0f, 0.0f, 0.0f},
                {174.0f, 174.0f, 0.12f, 0.20f, 10.0f, 0.0f, 4000.0f, 0.0f, 0.07f},
            };
            // A short "buk": two quick falling chirps.
            static const Layer cluck[] = {
                {760.0f, 470.0f, 0.075f, 0.50f, 14.0f, 0.10f, 2600.0f, 0.9f, 0.0f},
                {900.0f, 560.0f, 0.085f, 0.42f, 13.0f, 0.10f, 2600.0f, 0.9f, 0.11f},
            };
            // Hurt: a harsh, rising then falling shriek.
            static const Layer squawk[] = {
                {1050.0f, 1500.0f, 0.10f, 0.50f, 5.0f, 0.30f, 3800.0f, 1.2f, 0.0f},
                {1500.0f, 720.0f, 0.22f, 0.50f, 6.0f, 0.38f, 3800.0f, 1.3f, 0.09f},
            };
            // A long low "mooo": the pitch swells up, then sags.
            static const Layer moo[] = {
                {96.0f, 138.0f, 0.42f, 0.78f, 1.2f, 0.05f, 820.0f, 1.6f, 0.0f},
                {138.0f, 88.0f, 0.62f, 0.78f, 1.6f, 0.06f, 760.0f, 1.6f, 0.36f},
            };
            // An angry, rougher and lower bellow, with a growl under it.
            static const Layer bellow[] = {
                {120.0f, 86.0f, 0.70f, 0.80f, 1.4f, 0.22f, 1200.0f, 2.2f, 0.0f},
                {62.0f, 52.0f, 0.60f, 0.55f, 1.8f, 0.30f, 420.0f, 1.0f, 0.04f},
            };
            // A nasal "baa": a wavering tone that sags, a second bleat on top of it.
            static const Layer bleat[] = {
                {390.0f, 330.0f, 0.55f, 0.55f, 2.2f, 0.08f, 2600.0f, 1.9f, 0.0f},
                {430.0f, 350.0f, 0.42f, 0.30f, 2.6f, 0.10f, 2800.0f, 2.1f, 0.06f},
            };
            // A long howl at the night: up, held, and falling away.
            static const Layer howl[] = {
                {300.0f, 540.0f, 1.10f, 0.50f, 0.5f, 0.02f, 1900.0f, 0.6f, 0.0f},
                {540.0f, 280.0f, 1.30f, 0.45f, 0.9f, 0.02f, 1700.0f, 0.6f, 1.0f},
            };
            // A low, rough snarl.
            static const Layer growl[] = {
                {96.0f, 82.0f, 0.55f, 0.70f, 1.6f, 0.45f, 760.0f, 2.0f, 0.0f},
                {70.0f, 60.0f, 0.50f, 0.50f, 1.8f, 0.50f, 520.0f, 1.5f, 0.05f},
            };
            // A whinny: high and falling, then a second, lower one, and a snort at the end.
            static const Layer neigh[] = {
                {880.0f, 620.0f, 0.45f, 0.48f, 2.0f, 0.12f, 3200.0f, 1.4f, 0.0f},
                {700.0f, 430.0f, 0.55f, 0.42f, 2.4f, 0.15f, 2600.0f, 1.6f, 0.32f},
                {0.0f, 0.0f, 0.18f, 0.25f, 9.0f, 1.0f, 1400.0f, 0.0f, 0.82f},
            };
            // Two short nasal grunts through the snout.
            static const Layer oink[] = {
                {150.0f, 120.0f, 0.13f, 0.60f, 6.0f, 0.30f, 1300.0f, 2.2f, 0.0f},
                {170.0f, 130.0f, 0.15f, 0.55f, 6.0f, 0.30f, 1300.0f, 2.2f, 0.19f},
            };
            // A shrill squeal, rising and breaking.
            static const Layer squeal[] = {
                {900.0f, 1700.0f, 0.30f, 0.50f, 2.5f, 0.25f, 4200.0f, 1.8f, 0.0f},
                {1700.0f, 1100.0f, 0.35f, 0.45f, 3.0f, 0.30f, 4000.0f, 1.8f, 0.26f},
            };
            // A dolphin: two quick bright whistles, up and down.
            static const Layer whistle[] = {
                {2200.0f, 3400.0f, 0.18f, 0.32f, 4.0f, 0.02f, 8000.0f, 0.3f, 0.0f},
                {3400.0f, 2500.0f, 0.16f, 0.28f, 4.0f, 0.02f, 8000.0f, 0.3f, 0.21f},
            };
            // A whale: a long low moan that rises, then a falling one.
            static const Layer whaleSong[] = {
                {170.0f, 260.0f, 1.60f, 0.50f, 0.4f, 0.03f, 900.0f, 0.8f, 0.0f},
                {260.0f, 140.0f, 1.80f, 0.45f, 0.5f, 0.03f, 800.0f, 0.8f, 1.4f},
            };
            // A heavy body hitting a player: a deep thump and a burst of cloth and breath.
            static const Layer ram[] = {
                {78.0f, 34.0f, 0.26f, 0.85f, 9.0f, 0.30f, 420.0f, 0.4f, 0.0f},
                {0.0f, 0.0f, 0.12f, 0.45f, 22.0f, 1.0f, 1000.0f, 0.0f, 0.0f},
            };
            // Steam: a bright rush of noise that dies away slowly, and a crackle of bubbles under it.
            static const Layer hiss[] = {
                {0.0f, 0.0f, 1.10f, 0.34f, 2.4f, 1.0f, 9500.0f, 0.0f, 0.0f, 2400.0f, 0.0f},
                {0.0f, 0.0f, 0.70f, 0.20f, 3.5f, 1.0f, 4200.0f, 0.0f, 0.03f, 900.0f, 1.0f},
            };
            switch (sfx) {
                case Sfx::Hiss: count = 2; return hiss;
                case Sfx::Cluck: count = 2; return cluck;
                case Sfx::Squawk: count = 2; return squawk;
                case Sfx::Moo: count = 2; return moo;
                case Sfx::Bellow: count = 2; return bellow;
                case Sfx::Ram: count = 2; return ram;
                case Sfx::Bleat: count = 2; return bleat;
                case Sfx::Howl: count = 2; return howl;
                case Sfx::Growl: count = 2; return growl;
                case Sfx::Neigh: count = 3; return neigh;
                case Sfx::Oink: count = 2; return oink;
                case Sfx::Squeal: count = 2; return squeal;
                case Sfx::Whistle: count = 2; return whistle;
                case Sfx::WhaleSong: count = 2; return whaleSong;
                case Sfx::DigSoil: count = 2; return digSoil;
                case Sfx::DigClay: count = 3; return digClay;
                case Sfx::DigRock: count = 3; return digRock;
                case Sfx::DigWater: count = 3; return digWater;
                case Sfx::Place: count = 2; return place;
                case Sfx::Dump: count = 2; return dump;
                case Sfx::Dull: count = 1; return dull;
                case Sfx::Footstep: count = 2; return footstep;
                case Sfx::Jump: count = 1; return jump;
                case Sfx::Land: count = 2; return land;
                case Sfx::Splash: count = 4; return splash;
                case Sfx::Stroke: count = 3; return stroke;
                case Sfx::Chop: count = 2; return chop;
                case Sfx::FallTree: count = 2; return fallTree;
                case Sfx::Build: count = 2; return build;
                case Sfx::Remove: count = 2; return remove;
                case Sfx::Ui: count = 2; return ui;
                case Sfx::Deny: count = 2; return deny;
            }
            count = 0;
            return nullptr;
        }

        // Win32 threads and a critical section, not std::thread: this MinGW build does not link pthread.
        struct Lock {
#ifdef _WIN32
            CRITICAL_SECTION cs;
            Lock() { InitializeCriticalSection(&cs); }
            ~Lock() { DeleteCriticalSection(&cs); }
            void enter() { EnterCriticalSection(&cs); }
            void leave() { LeaveCriticalSection(&cs); }
#else
            pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
            void enter() { pthread_mutex_lock(&mu); }
            void leave() { pthread_mutex_unlock(&mu); }
#endif
            struct Guard {
                Lock& lock;
                explicit Guard(Lock& lock) : lock(lock) { lock.enter(); }
                ~Guard() { lock.leave(); }
            };
        };

        struct Mixer {
            Lock lock;
            Voice voices[MaxVoices];
            uint32_t rng = 0xA341316Cu;
            bool audible = false;
            bool muted = false;
            bool listenerSet = false;
            glm::vec3 listener = glm::vec3(0.0f);
            glm::vec3 listenerForward = glm::vec3(0.0f, 0.0f, -1.0f);
            glm::vec3 listenerRight = glm::vec3(1.0f, 0.0f, 0.0f);
            float rainTarget = 0.0f;
            float rainGain = 0.0f;
            bool underwater = false;
            float waterCut = 16000.0f;
            float waterLeft = 0.0f;
            float waterRight = 0.0f;
            float wetMix = 0.0f;
            float rainLow = 0.0f;
            float rainHigh = 0.0f;
            float swimTarget = 0.0f;
            float swimGain = 0.0f;
            float swimLow = 0.0f;
            float swimHigh = 0.0f;
            float swimSheen = 0.0f;
            float swimLap = 0.0f;
            float swimPop = 0.5f;
            float dropletIn = 0.4f;
            float bubbleIn = 0.8f;
            std::atomic<bool> running{false};
            bool deviceOpen = false;
#ifdef _WIN32
            HWAVEOUT wave = nullptr;
            HANDLE doneEvent = nullptr;
            HANDLE thread = nullptr;
            WAVEHDR headers[BufferCount] = {};
            int16_t buffers[BufferCount][FramesPerBuffer * Channels] = {};
#else
            void* alsa = nullptr;
            void* pcm = nullptr;
            pthread_t thread{};
            bool threadStarted = false;
            using OpenFn = int (*)(void**, const char*, int, int);
            using SetParamsFn = int (*)(void*, int, int, unsigned int, unsigned int, int, unsigned int);
            using WriteFn = long (*)(void*, const void*, unsigned long);
            using RecoverFn = int (*)(void*, int, int);
            using CloseFn = int (*)(void*);
            OpenFn pcmOpen = nullptr;
            SetParamsFn pcmSetParams = nullptr;
            WriteFn pcmWrite = nullptr;
            RecoverFn pcmRecover = nullptr;
            CloseFn pcmClose = nullptr;
#endif

            Mixer() = default;
            Mixer(const Mixer&) = delete;
            Mixer& operator=(const Mixer&) = delete;

            float unit() {
                rng = rng * 1664525u + 1013904223u;
                return (rng >> 8) * (1.0f / 16777216.0f);
            }

            float vary(Sfx sfx) {
                float u = unit();
                switch (sfx) {
                    case Sfx::Footstep: return 0.97f + 0.06f * u;
                    case Sfx::DigSoil:
                    case Sfx::DigClay:
                    case Sfx::DigRock:
                    case Sfx::Chop:
                    case Sfx::Stroke: return 0.94f + 0.12f * u;
                    case Sfx::Cluck:
                    case Sfx::Squawk:
                    case Sfx::Moo:
                    case Sfx::Bleat:
                    case Sfx::Howl:
                    case Sfx::Neigh:
                    case Sfx::Oink:
                    case Sfx::Squeal: return 0.93f + 0.14f * u;
                    default: return 0.98f + 0.04f * u;
                }
            }

            Voice* allocate() {
                Voice* oldest = &voices[0];
                float least = 1.0e9f;
                for (Voice& voice : voices) {
                    if (!voice.on) {
                        return &voice;
                    }
                    float left = voice.delay + voice.duration - voice.age;
                    if (left < least) {
                        least = left;
                        oldest = &voice;
                    }
                }
                return oldest;
            }

            void spawn(const Layer& layer, float gain, float pan, float pitch, float cutoffScale) {
                if (gain <= 0.0008f || layer.duration <= 0.0f) {
                    return;
                }
                Voice& voice = *allocate();
                voice.on = true;
                voice.age = 0.0f;
                voice.delay = layer.delay;
                voice.duration = layer.duration;
                voice.freq = layer.freq * pitch;
                voice.freqEnd = layer.freqEnd * pitch;
                voice.amplitude = layer.amplitude * gain;
                voice.decay = layer.decay;
                voice.noise = std::clamp(layer.noise, 0.0f, 1.0f);
                voice.cutoff = std::max(40.0f, layer.cutoff * cutoffScale);
                voice.hip = layer.hip > 1.0f ? std::max(20.0f, layer.hip * cutoffScale) : 0.0f;
                voice.partial = layer.partial;
                voice.texture = layer.texture;
                voice.phase = voice.noise > 0.5f ? unit() : 0.0f;
                voice.lowpass = 0.0f;
                voice.highpass = 0.0f;
                voice.rough = 0.0f;
                voice.grainIn = 0.0f;
                // A swish sweeps from cutoff down to freq. freq is already scaled by pitch; move the top with it.
                if (voice.texture >= 1.5f) {
                    float spread = std::clamp(pitch, 0.5f, 2.0f);
                    voice.cutoff = std::max(80.0f, voice.cutoff * spread);
                    voice.freq = std::max(40.0f, voice.freq);
                } else if (voice.texture >= 0.5f) {
                    // Faster grains on a brighter step. phase holds the current grain until the clock fires.
                    voice.decay = std::max(24.0f, layer.decay * std::clamp(pitch, 0.55f, 1.8f));
                    voice.phase = 0.55f;
                }
                voice.rng = rng ^ 0x9E3779B9u;
                unit();
                pan = std::clamp(pan, -1.0f, 1.0f);
                voice.left = std::sqrt(0.5f * (1.0f - pan));
                voice.right = std::sqrt(0.5f * (1.0f + pan));
            }

            void play(Sfx sfx, float gain, float pan, float pitch, float cutoffScale) {
                if (!audible || muted || gain <= 0.0008f) {
                    return;
                }
                pitch = std::clamp(pitch, 0.25f, 4.0f) * vary(sfx);
                // Pitch is the ground, not a note: rock opens the band and shortens the step, clay does the opposite.
                float durationScale = 1.0f;
                if (sfx == Sfx::Footstep) {
                    float ground = std::clamp(pitch, 0.6f, 1.8f);
                    cutoffScale *= ground;
                    durationScale = 1.0f / ground;
                }
                int count = 0;
                const Layer* layers = recipe(sfx, count);
                for (int i = 0; i < count; i++) {
                    Layer layer = layers[i];
                    if (sfx == Sfx::Footstep && layer.texture >= 0.5f && layer.texture < 1.5f) {
                        layer.duration *= durationScale;
                    }
                    spawn(layer, gain, pan, pitch, cutoffScale);
                }
            }

            // Ears in the world. No listener yet: the sound stays centred and full volume (the UI, and tests).
            void place(Sfx sfx, const glm::vec3& position, float volume, float pitch) {
                float gain = volume;
                float pan = 0.0f;
                float cutoffScale = 1.0f;
                if (listenerSet) {
                    glm::vec3 offset = position - listener;
                    float distance = glm::length(offset);
                    if (distance > MaxDistance) {
                        return;
                    }
                    gain *= 1.0f / (1.0f + distance * 0.16f);
                    if (distance > 30.0f) {
                        gain *= (MaxDistance - distance) / (MaxDistance - 30.0f);
                    }
                    if (distance > 0.05f) {
                        glm::vec3 dir = offset / distance;
                        glm::vec3 right = listenerRight;
                        float rightLength = glm::length(right);
                        if (rightLength > 0.001f) {
                            right /= rightLength;
                        }
                        pan = std::clamp(glm::dot(dir, right), -1.0f, 1.0f);
                        // A little quieter behind the head than in front of it.
                        glm::vec3 forward = listenerForward;
                        float forwardLength = glm::length(forward);
                        if (forwardLength > 0.001f) {
                            gain *= 0.72f + 0.28f * std::clamp(glm::dot(dir, forward / forwardLength), -1.0f, 1.0f);
                        }
                    }
                    // Far sounds lose their crack, the way air eats the high end.
                    cutoffScale = std::clamp(1.15f - distance / 36.0f, 0.4f, 1.0f);
                }
                play(sfx, gain, pan, pitch, cutoffScale);
            }

            float sampleVoice(Voice& voice) {
                if (!voice.on) {
                    return 0.0f;
                }
                voice.age += 1.0f / static_cast<float>(Rate);
                if (voice.age < voice.delay) {
                    return 0.0f;
                }
                float t = voice.age - voice.delay;
                if (t >= voice.duration) {
                    voice.on = false;
                    return 0.0f;
                }
                float u = voice.duration > 0.0f ? t / voice.duration : 1.0f;
                uint32_t bits = voice.rng * 1664525u + 1013904223u;
                voice.rng = bits;
                float white = (static_cast<int32_t>(bits & 0xFFFFFFu) - 0x800000) * (1.0f / 8388608.0f);

                // Swish: no attack spike. The level rises and falls, and the band falls with it.
                if (voice.texture >= 1.5f) {
                    float env = std::sin(Pi * u);
                    env = std::pow(std::max(env, 0.0f), 1.35f);
                    if (voice.partial > 0.4f) {
                        env *= 0.84f + 0.16f * std::sin(TwoPi * voice.partial * t);
                    }
                    float ratio = voice.freq / std::max(voice.cutoff, 40.0f);
                    ratio = std::clamp(ratio, 0.05f, 8.0f);
                    float cutNow = std::max(40.0f, voice.cutoff * std::pow(ratio, u));
                    float coef = 1.0f - std::exp(-TwoPi * cutNow / static_cast<float>(Rate));
                    coef = std::clamp(coef, 0.0f, 1.0f);
                    voice.lowpass += coef * (white - voice.lowpass);
                    float band = voice.lowpass;
                    if (voice.hip > 20.0f) {
                        float highCoef = 1.0f - std::exp(-TwoPi * voice.hip / static_cast<float>(Rate));
                        highCoef = std::clamp(highCoef, 0.0f, 1.0f);
                        voice.highpass += highCoef * (band - voice.highpass);
                        band -= voice.highpass;
                    }
                    return band * env * voice.amplitude * 1.8f;
                }

                // Grit: a contact envelope full of soft grains. A single decaying burst is a drum.
                if (voice.texture >= 0.5f) {
                    float rise = std::min(1.0f, t / 0.016f);
                    float env = rise * std::pow(1.0f - u, 0.5f);
                    voice.grainIn -= 1.0f / static_cast<float>(Rate);
                    if (voice.grainIn <= 0.0f) {
                        float rateHz = std::max(24.0f, voice.decay);
                        voice.grainIn = (0.45f + 0.9f * unit()) / rateHz;
                        voice.phase = 0.12f + 0.88f * unit();
                    }
                    // About 2 ms, so a grain is texture and not a click.
                    float grainFollow = 1.0f - std::exp(-1.0f / (static_cast<float>(Rate) * 0.002f));
                    voice.rough += grainFollow * (voice.phase - voice.rough);
                    float crackle = 0.22f + 0.78f * voice.rough;
                    float coef = 1.0f - std::exp(-TwoPi * voice.cutoff / static_cast<float>(Rate));
                    coef = std::clamp(coef, 0.0f, 1.0f);
                    voice.lowpass += coef * (white - voice.lowpass);
                    float band = voice.lowpass;
                    if (voice.hip > 20.0f) {
                        float highCoef = 1.0f - std::exp(-TwoPi * voice.hip / static_cast<float>(Rate));
                        highCoef = std::clamp(highCoef, 0.0f, 1.0f);
                        voice.highpass += highCoef * (band - voice.highpass);
                        band -= voice.highpass;
                    }
                    return band * env * crackle * voice.amplitude * 2.2f;
                }

                float attackTime = std::min(0.004f, voice.duration * 0.25f);
                float attack = attackTime > 0.0f ? std::min(1.0f, t / attackTime) : 1.0f;
                float env = std::exp(-voice.decay * t) * (1.0f - t / voice.duration) * attack;
                float freq = voice.freq + (voice.freqEnd - voice.freq) * u;
                voice.phase += freq / static_cast<float>(Rate);
                voice.phase -= std::floor(voice.phase);
                float tone = std::sin(voice.phase * TwoPi);
                if (voice.partial > 0.001f && voice.partial < 4.0f) {
                    tone += voice.partial * std::sin(voice.phase * TwoPi * 2.02f);
                    tone /= 1.0f + voice.partial;
                }
                float src = tone * (1.0f - voice.noise) + white * voice.noise;
                float coef = 1.0f - std::exp(-TwoPi * voice.cutoff / static_cast<float>(Rate));
                coef = std::clamp(coef, 0.0f, 1.0f);
                voice.lowpass += coef * (src - voice.lowpass);
                float band = voice.lowpass;
                if (voice.hip > 20.0f) {
                    float highCoef = 1.0f - std::exp(-TwoPi * voice.hip / static_cast<float>(Rate));
                    highCoef = std::clamp(highCoef, 0.0f, 1.0f);
                    voice.highpass += highCoef * (band - voice.highpass);
                    band -= voice.highpass;
                }
                return band * env * voice.amplitude;
            }

            void render(int16_t* destination, int frames) {
                Lock::Guard guard(lock);
                if (muted || frames <= 0) {
                    std::fill(destination, destination + frames * Channels, static_cast<int16_t>(0));
                    return;
                }
                float dt = static_cast<float>(frames) / static_cast<float>(Rate);
                float follow = 1.0f - std::exp(-dt * 25.0f);
                rainGain += (rainTarget - rainGain) * follow;
                swimGain += (swimTarget - swimGain) * follow;
                float cutTarget = underwater ? 480.0f : 16000.0f;
                waterCut += (cutTarget - waterCut) * follow;
                wetMix += ((underwater ? 1.0f : 0.0f) - wetMix) * follow;

                // Drops in the rain, and the odd bubble under the surface. One-shots, so they pan a little.
                dropletIn -= dt;
                if (rainGain > 0.08f && dropletIn <= 0.0f) {
                    dropletIn = (0.07f + 0.28f * unit()) / std::max(rainGain, 0.25f);
                    Layer drop{1800.0f, 700.0f, 0.03f, 0.16f * rainGain, 40.0f, 0.85f, 6000.0f, 0.0f, 0.0f};
                    spawn(drop, 1.0f, unit() * 1.6f - 0.8f, 0.85f + 0.3f * unit(), 1.0f);
                }
                bubbleIn -= dt;
                if (underwater && bubbleIn <= 0.0f) {
                    bubbleIn = 0.45f + 0.7f * unit();
                    Layer bubble{520.0f, 180.0f, 0.12f, 0.08f, 12.0f, 0.15f, 1600.0f, 0.0f, 0.0f};
                    spawn(bubble, 1.0f, unit() * 0.6f - 0.3f, 0.9f + 0.2f * unit(), 1.0f);
                }
                // A bubble now and then while we are moving through the water. Quiet, and high, so it is not a hit.
                if (swimGain > 0.35f) {
                    swimPop -= dt;
                    if (swimPop <= 0.0f) {
                        swimPop = (0.16f + 0.40f * unit()) / std::max(swimGain, 0.45f);
                        float start = 280.0f + 180.0f * unit();
                        Layer bubble{start, start + 220.0f + 160.0f * unit(), 0.07f, 0.045f * swimGain, 13.0f, 0.25f, 1900.0f, 0.0f, 0.0f, 240.0f};
                        spawn(bubble, 1.0f, unit() * 0.7f - 0.35f, 0.92f + 0.16f * unit(), 1.0f);
                    }
                }

                float masterCut = 1.0f - std::exp(-TwoPi * waterCut / static_cast<float>(Rate));
                masterCut = std::clamp(masterCut, 0.0f, 1.0f);
                float lowCoef = 1.0f - std::exp(-TwoPi * 420.0f / static_cast<float>(Rate));
                float highCoef = 1.0f - std::exp(-TwoPi * 2400.0f / static_cast<float>(Rate));
                float swimBodyCoef = 1.0f - std::exp(-TwoPi * 520.0f / static_cast<float>(Rate));
                float swimHipCoef = 1.0f - std::exp(-TwoPi * 110.0f / static_cast<float>(Rate));
                float swimSheenCoef = 1.0f - std::exp(-TwoPi * 1600.0f / static_cast<float>(Rate));
                float gainTrim = 1.0f - 0.30f * wetMix;

                for (int frame = 0; frame < frames; frame++) {
                    float left = 0.0f;
                    float right = 0.0f;
                    for (Voice& voice : voices) {
                        float sample = sampleVoice(voice);
                        left += sample * voice.left;
                        right += sample * voice.right;
                    }
                    if (rainGain > 0.004f) {
                        uint32_t bits = rng * 1664525u + 1013904223u;
                        rng = bits;
                        float white = (static_cast<int32_t>(bits & 0xFFFFFFu) - 0x800000) * (1.0f / 8388608.0f);
                        rainLow += lowCoef * (white - rainLow);
                        rainHigh += highCoef * (white - rainHigh);
                        float hiss = white - rainHigh;
                        float bed = rainGain * (0.11f * rainLow + 0.05f * hiss);
                        left += bed;
                        right += bed * 0.82f + rainGain * 0.04f * hiss;
                    }
                    if (swimGain > 0.004f) {
                        uint32_t bits = rng * 1664525u + 1013904223u;
                        rng = bits;
                        float white = (static_cast<int32_t>(bits & 0xFFFFFFu) - 0x800000) * (1.0f / 8388608.0f);
                        // Two slow laps, so the water around the body is not a steady hiss.
                        swimLap += TwoPi * 0.85f / static_cast<float>(Rate);
                        if (swimLap > TwoPi) {
                            swimLap -= TwoPi;
                        }
                        float lap = 0.68f + 0.32f * std::sin(swimLap);
                        float lap2 = 0.80f + 0.20f * std::sin(swimLap * 2.3f + 0.7f);
                        swimLow += swimBodyCoef * (white - swimLow);
                        swimHigh += swimHipCoef * (white - swimHigh);
                        swimSheen += swimSheenCoef * (white - swimSheen);
                        float body = swimLow - swimHigh;
                        float sheen = white - swimSheen;
                        float wash = swimGain * lap * (0.075f * body + 0.014f * sheen * lap2);
                        left += wash;
                        right += wash * 0.9f;
                    }
                    waterLeft += masterCut * (left - waterLeft);
                    waterRight += masterCut * (right - waterRight);
                    // A soft knee, so two effects at once squash instead of cracking.
                    float shapedL = waterLeft / (1.0f + std::fabs(waterLeft) * 0.35f);
                    float shapedR = waterRight / (1.0f + std::fabs(waterRight) * 0.35f);
                    shapedL = std::clamp(shapedL, -1.0f, 1.0f) * gainTrim;
                    shapedR = std::clamp(shapedR, -1.0f, 1.0f) * gainTrim;
                    destination[frame * 2] = static_cast<int16_t>(shapedL * 28000.0f);
                    destination[frame * 2 + 1] = static_cast<int16_t>(shapedR * 28000.0f);
                }
            }

#ifdef _WIN32
            static DWORD WINAPI threadMain(LPVOID self) {
                static_cast<Mixer*>(self)->deviceLoop();
                return 0;
            }

            void deviceLoop() {
                while (running.load(std::memory_order_acquire)) {
                    WaitForSingleObject(doneEvent, 40);
                    if (!running.load(std::memory_order_acquire)) {
                        break;
                    }
                    for (int i = 0; i < BufferCount; i++) {
                        if ((headers[i].dwFlags & WHDR_DONE) == 0) {
                            continue;
                        }
                        render(buffers[i], FramesPerBuffer);
                        waveOutWrite(wave, &headers[i], sizeof(WAVEHDR));
                    }
                }
            }

            bool startDevice() {
                WAVEFORMATEX format{};
                format.wFormatTag = WAVE_FORMAT_PCM;
                format.nChannels = Channels;
                format.nSamplesPerSec = Rate;
                format.wBitsPerSample = 16;
                format.nBlockAlign = Channels * 2;
                format.nAvgBytesPerSec = Rate * format.nBlockAlign;
                doneEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
                if (doneEvent == nullptr) {
                    return false;
                }
                if (waveOutOpen(&wave, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(doneEvent), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
                    CloseHandle(doneEvent);
                    doneEvent = nullptr;
                    wave = nullptr;
                    return false;
                }
                for (int i = 0; i < BufferCount; i++) {
                    headers[i] = WAVEHDR{};
                    headers[i].lpData = reinterpret_cast<LPSTR>(buffers[i]);
                    headers[i].dwBufferLength = sizeof(buffers[i]);
                    waveOutPrepareHeader(wave, &headers[i], sizeof(WAVEHDR));
                    // Prime with silence so the device has something to play before the first mix.
                    render(buffers[i], FramesPerBuffer);
                    waveOutWrite(wave, &headers[i], sizeof(WAVEHDR));
                }
                running.store(true, std::memory_order_release);
                thread = CreateThread(nullptr, 0, threadMain, this, 0, nullptr);
                if (thread == nullptr) {
                    running.store(false, std::memory_order_release);
                    waveOutReset(wave);
                    for (int i = 0; i < BufferCount; i++) {
                        waveOutUnprepareHeader(wave, &headers[i], sizeof(WAVEHDR));
                    }
                    waveOutClose(wave);
                    wave = nullptr;
                    CloseHandle(doneEvent);
                    doneEvent = nullptr;
                    return false;
                }
                return true;
            }

            void stopDevice() {
                if (!deviceOpen && wave == nullptr) {
                    return;
                }
                running.store(false, std::memory_order_release);
                if (doneEvent != nullptr) {
                    SetEvent(doneEvent);
                }
                if (thread != nullptr) {
                    WaitForSingleObject(thread, 2000);
                    CloseHandle(thread);
                    thread = nullptr;
                }
                if (wave != nullptr) {
                    waveOutReset(wave);
                    for (int i = 0; i < BufferCount; i++) {
                        waveOutUnprepareHeader(wave, &headers[i], sizeof(WAVEHDR));
                    }
                    waveOutClose(wave);
                    wave = nullptr;
                }
                if (doneEvent != nullptr) {
                    CloseHandle(doneEvent);
                    doneEvent = nullptr;
                }
            }
#else
            static void* threadMain(void* self) {
                static_cast<Mixer*>(self)->deviceLoop();
                return nullptr;
            }

            void deviceLoop() {
                std::vector<int16_t> block(static_cast<size_t>(FramesPerBuffer * Channels));
                while (running.load(std::memory_order_acquire)) {
                    render(block.data(), FramesPerBuffer);
                    int16_t* at = block.data();
                    int left = FramesPerBuffer;
                    while (left > 0 && running.load(std::memory_order_acquire)) {
                        long wrote = pcmWrite(pcm, at, static_cast<unsigned long>(left));
                        if (wrote < 0) {
                            if (pcmRecover(pcm, static_cast<int>(wrote), 1) < 0) {
                                return;
                            }
                            continue;
                        }
                        left -= static_cast<int>(wrote);
                        at += wrote * Channels;
                    }
                }
            }

            bool startDevice() {
                // Loaded at runtime so a machine without ALSA still builds and just stays silent.
                alsa = dlopen("libasound.so.1", RTLD_LAZY);
                if (alsa == nullptr) {
                    return false;
                }
                pcmOpen = reinterpret_cast<OpenFn>(dlsym(alsa, "snd_pcm_open"));
                pcmSetParams = reinterpret_cast<SetParamsFn>(dlsym(alsa, "snd_pcm_set_params"));
                pcmWrite = reinterpret_cast<WriteFn>(dlsym(alsa, "snd_pcm_writei"));
                pcmRecover = reinterpret_cast<RecoverFn>(dlsym(alsa, "snd_pcm_recover"));
                pcmClose = reinterpret_cast<CloseFn>(dlsym(alsa, "snd_pcm_close"));
                if (pcmOpen == nullptr || pcmSetParams == nullptr || pcmWrite == nullptr || pcmRecover == nullptr || pcmClose == nullptr) {
                    dlclose(alsa);
                    alsa = nullptr;
                    return false;
                }
                // SND_PCM_STREAM_PLAYBACK = 0, SND_PCM_FORMAT_S16_LE = 2, SND_PCM_ACCESS_RW_INTERLEAVED = 3.
                if (pcmOpen(&pcm, "default", 0, 0) < 0 || pcmSetParams(pcm, 2, 3, Channels, Rate, 1, 60000) < 0) {
                    if (pcm != nullptr) {
                        pcmClose(pcm);
                        pcm = nullptr;
                    }
                    dlclose(alsa);
                    alsa = nullptr;
                    return false;
                }
                running.store(true, std::memory_order_release);
                if (pthread_create(&thread, nullptr, threadMain, this) != 0) {
                    running.store(false, std::memory_order_release);
                    pcmClose(pcm);
                    pcm = nullptr;
                    dlclose(alsa);
                    alsa = nullptr;
                    return false;
                }
                threadStarted = true;
                return true;
            }

            void stopDevice() {
                running.store(false, std::memory_order_release);
                if (threadStarted) {
                    pthread_join(thread, nullptr);
                    threadStarted = false;
                }
                if (pcm != nullptr && pcmClose != nullptr) {
                    pcmClose(pcm);
                    pcm = nullptr;
                }
                if (alsa != nullptr) {
                    dlclose(alsa);
                    alsa = nullptr;
                }
            }
#endif
            bool open() {
                if (deviceOpen) {
                    return true;
                }
                if (!startDevice()) {
                    return false;
                }
                audible = true;
                deviceOpen = true;
                return true;
            }

            void close() {
                stopDevice();
                deviceOpen = false;
                audible = false;
                Lock::Guard guard(lock);
                for (Voice& voice : voices) {
                    voice.on = false;
                }
            }
        };

        Mixer& mixer() {
            static Mixer instance;
            return instance;
        }
    }

    bool Audio::start() {
        return mixer().open();
    }

    void Audio::stop() {
        mixer().close();
    }

    void Audio::setListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& right) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.listener = position;
        mix.listenerForward = forward;
        mix.listenerRight = right;
        mix.listenerSet = true;
    }

    void Audio::setAmbient(float rain, bool underwater) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.rainTarget = std::clamp(rain, 0.0f, 1.0f);
        mix.underwater = underwater;
    }

    void Audio::setSwim(float amount) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.swimTarget = std::clamp(amount, 0.0f, 1.0f);
    }

    void Audio::setMuted(bool muted) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.muted = muted;
        if (muted) {
            for (Voice& voice : mix.voices) {
                voice.on = false;
            }
            mix.rainGain = 0.0f;
            mix.swimGain = 0.0f;
            mix.swimTarget = 0.0f;
            mix.swimLow = 0.0f;
            mix.swimHigh = 0.0f;
            mix.swimSheen = 0.0f;
        }
    }

    bool Audio::muted() {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        return mix.muted;
    }

    void Audio::play(Sfx sfx, const glm::vec3& position, float volume, float pitch) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.place(sfx, position, volume, pitch);
    }

    void Audio::playUi(Sfx sfx, float volume, float pitch, float pan) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        // Not placed in the world, so the camera distance does not thin it out.
        mix.play(sfx, volume, pan, pitch, 1.0f);
    }

#ifdef TOMULO_AUDIO_TEST
    Mixer& audioTestMixer() {
        return mixer();
    }
#endif
}

#ifdef TOMULO_AUDIO_TEST
#include <fstream>
#include <string>

static void writeWav(const std::string& path, const std::vector<int16_t>& interleaved) {
    uint32_t dataBytes = static_cast<uint32_t>(interleaved.size() * sizeof(int16_t));
    uint32_t riffSize = 36 + dataBytes;
    uint16_t channels = 2;
    uint32_t rate = 44100;
    uint16_t bits = 16;
    uint32_t byteRate = rate * channels * bits / 8;
    uint16_t block = channels * bits / 8;
    std::ofstream out(path, std::ios::binary);
    out.write("RIFF", 4);
    out.write(reinterpret_cast<const char*>(&riffSize), 4);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    uint32_t fmtSize = 16;
    uint16_t pcm = 1;
    out.write(reinterpret_cast<const char*>(&fmtSize), 4);
    out.write(reinterpret_cast<const char*>(&pcm), 2);
    out.write(reinterpret_cast<const char*>(&channels), 2);
    out.write(reinterpret_cast<const char*>(&rate), 4);
    out.write(reinterpret_cast<const char*>(&byteRate), 4);
    out.write(reinterpret_cast<const char*>(&block), 2);
    out.write(reinterpret_cast<const char*>(&bits), 2);
    out.write("data", 4);
    out.write(reinterpret_cast<const char*>(&dataBytes), 4);
    out.write(reinterpret_cast<const char*>(interleaved.data()), dataBytes);
}

struct ClipStats {
    int peak = 0;
    double rms = 0.0;
    double bright = 0.0;
};

static ClipStats measure(const std::vector<int16_t>& samples) {
    ClipStats stats;
    double sum = 0.0;
    double diff = 0.0;
    for (size_t i = 0; i < samples.size(); i++) {
        int value = samples[i];
        int absValue = value < 0 ? -value : value;
        if (absValue > stats.peak) {
            stats.peak = absValue;
        }
        sum += static_cast<double>(value) * static_cast<double>(value);
        if (i > 0) {
            double d = static_cast<double>(value - samples[i - 1]);
            diff += d < 0.0 ? -d : d;
        }
    }
    stats.rms = std::sqrt(sum / static_cast<double>(samples.size()));
    stats.bright = diff / static_cast<double>(samples.size());
    return stats;
}

int main() {
    using Tomulo::Audio;
    using Tomulo::Sfx;
    // Mix straight into memory: this build does not open a device.
    Tomulo::audioTestMixer().audible = true;
    const Tomulo::Sfx effects[] = {
        Sfx::DigSoil, Sfx::DigClay, Sfx::DigRock, Sfx::DigWater, Sfx::Place, Sfx::Dump, Sfx::Dull,
        Sfx::Footstep, Sfx::Jump, Sfx::Land, Sfx::Splash, Sfx::Stroke, Sfx::Chop, Sfx::FallTree,
        Sfx::Build, Sfx::Remove, Sfx::Ui, Sfx::Deny, Sfx::Cluck, Sfx::Squawk, Sfx::Moo, Sfx::Bellow, Sfx::Ram
    };
    const char* names[] = {
        "dig-soil", "dig-clay", "dig-rock", "dig-water", "place", "dump", "dull",
        "footstep", "jump", "land", "splash", "stroke", "chop", "tree",
        "build", "remove", "ui", "deny", "cluck", "squawk", "moo", "bellow", "ram"
    };
    bool ok = true;
    const int frames = 44100;
    std::vector<int16_t> clip(static_cast<size_t>(frames) * 2);
    std::vector<int16_t> demo;
    ClipStats soil{};
    ClipStats rock{};
    for (int i = 0; i < 23; i++) {
        std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
        Audio::playUi(effects[i], 1.0f);
        Tomulo::audioTestMixer().render(clip.data(), frames);
        ClipStats stats = measure(clip);
        std::cout << names[i] << " peak " << stats.peak << " rms " << static_cast<int>(stats.rms)
                  << " bright " << static_cast<int>(stats.bright) << std::endl;
        if (stats.peak < 800 || stats.peak > 30000) {
            std::cout << "  FAIL range" << std::endl;
            ok = false;
        }
        if (effects[i] == Sfx::DigSoil) soil = stats;
        if (effects[i] == Sfx::DigRock) rock = stats;
        demo.insert(demo.end(), clip.begin(), clip.begin() + 22050);
    }
    if (!(rock.bright > soil.bright)) {
        std::cout << "FAIL rock should be brighter than soil" << std::endl;
        ok = false;
    }

    Audio::setListener(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Audio::play(Sfx::DigRock, glm::vec3(0.0f), 1.0f);
    Tomulo::audioTestMixer().render(clip.data(), frames);
    int closePeak = measure(clip).peak;
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Audio::play(Sfx::DigRock, glm::vec3(30.0f, 0.0f, 0.0f), 1.0f);
    Tomulo::audioTestMixer().render(clip.data(), frames);
    int farPeak = measure(clip).peak;
    std::cout << "close " << closePeak << " far " << farPeak << std::endl;
    if (!(farPeak > 0 && farPeak < closePeak * 0.45f)) {
        std::cout << "FAIL distance" << std::endl;
        ok = false;
    }
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Audio::play(Sfx::DigRock, glm::vec3(80.0f, 0.0f, 0.0f), 1.0f);
    Tomulo::audioTestMixer().render(clip.data(), frames);
    if (measure(clip).peak != 0) {
        std::cout << "FAIL cull" << std::endl;
        ok = false;
    }

    Audio::setAmbient(1.0f, false);
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Tomulo::audioTestMixer().render(clip.data(), frames / 2);
    ClipStats dryRain = measure(clip);
    Audio::setAmbient(1.0f, true);
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Tomulo::audioTestMixer().render(clip.data(), frames / 2);
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Tomulo::audioTestMixer().render(clip.data(), frames / 2);
    ClipStats wetRain = measure(clip);
    std::cout << "rain dry rms " << static_cast<int>(dryRain.rms) << " bright " << static_cast<int>(dryRain.bright)
              << " wet bright " << static_cast<int>(wetRain.bright) << std::endl;
    if (dryRain.rms < 150.0 || !(wetRain.bright < dryRain.bright * 0.75)) {
        std::cout << "FAIL rain or underwater" << std::endl;
        ok = false;
    }

    Audio::setMuted(true);
    Audio::playUi(Sfx::DigRock, 1.0f);
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Tomulo::audioTestMixer().render(clip.data(), frames / 8);
    if (measure(clip).peak != 0) {
        std::cout << "FAIL mute" << std::endl;
        ok = false;
    }

    writeWav("C:/Users/tonil/AppData/Local/Temp/tomulo-sfx-demo.wav", demo);
    std::cout << (ok ? "OK" : "FAILED") << std::endl;
    return ok ? 0 : 1;
}
#endif
