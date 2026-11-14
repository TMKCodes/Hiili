#include "Audio/audio.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <initializer_list>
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
        // Pitches, filters and envelopes move once per block (0.7 ms); samples in between are cheap.
        constexpr int Block = 32;
        constexpr int MaxVoices = 72;
        constexpr int MaxLayers = 14;
        constexpr float Dt = 1.0f / static_cast<float>(Rate);
        constexpr float Pi = 3.14159265f;
        constexpr float TwoPi = 6.2831853f;
        // Beyond this a one-shot is too faint to be worth a voice.
        constexpr float MaxDistance = 46.0f;
        // Someone's steps are not heard as far as a shout, and in a crowd they leave the voices to everything else.
        constexpr float StepDistance = 24.0f;
        constexpr int StepVoices = MaxVoices * 2 / 3;
        constexpr int SfxCount = static_cast<int>(Sfx::Fanfare) + 1;

        // A sine by table: there can be a hundred oscillators going at once.
        constexpr int SineSize = 4096;
        float SineTable[SineSize + 1];

        void fillSines() {
            for (int i = 0; i <= SineSize; i++) {
                SineTable[i] = std::sin(TwoPi * static_cast<float>(i) / static_cast<float>(SineSize));
            }
        }

        // phase in turns, any value.
        inline float sine(float phase) {
            phase -= std::floor(phase);
            float x = phase * static_cast<float>(SineSize);
            int i = static_cast<int>(x);
            if (i >= SineSize) {
                i = SineSize - 1;
            }
            float f = x - static_cast<float>(i);
            return SineTable[i] + f * (SineTable[i + 1] - SineTable[i]);
        }

        inline float smooth(float x) {
            x = std::clamp(x, 0.0f, 1.0f);
            return x * x * (3.0f - 2.0f * x);
        }

        // From a to b on a log scale, the way an ear hears a slide.
        inline float glide(float a, float b, float x) {
            if (a <= 0.0f || b <= 0.0f) {
                return a + (b - a) * x;
            }
            return a * std::pow(b / a, x);
        }

        inline float white(uint32_t& state) {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>(static_cast<int32_t>(state)) * (1.0f / 2147483648.0f);
        }

        inline float onePole(float hz) {
            return std::clamp(1.0f - std::exp(-TwoPi * hz / static_cast<float>(Rate)), 0.0f, 1.0f);
        }

        // Band-limited saw: no aliasing whine on a high voice.
        inline float polyBlep(float t, float dt) {
            if (t < dt) {
                t /= dt;
                return t + t - t * t - 1.0f;
            }
            if (t > 1.0f - dt) {
                t = (t - 1.0f) / dt;
                return t * t + t + t + 1.0f;
            }
            return 0.0f;
        }

        // Paul Kellet's pink noise: softer than white, the hiss of wind and rain and not of a radio.
        struct Pink {
            float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
            float next(float w) {
                b0 = 0.99765f * b0 + w * 0.0990460f;
                b1 = 0.96300f * b1 + w * 0.2965164f;
                b2 = 0.57000f * b2 + w * 1.0526913f;
                return (b0 + b1 + b2 + w * 0.1848f) * 0.22f;
            }
        };

        // A state-variable filter (Simper's): it can ring, so it gives formants and wind their shape.
        struct Svf {
            float ic1 = 0.0f, ic2 = 0.0f, a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 1.414f;
            void set(float hz, float q) {
                hz = std::clamp(hz, 16.0f, 0.47f * static_cast<float>(Rate));
                float g = std::tan(Pi * hz / static_cast<float>(Rate));
                k = 1.0f / std::max(q, 0.05f);
                a1 = 1.0f / (1.0f + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
            }
            void run(float x, float& low, float& band) {
                float v3 = x - ic2;
                float v1 = a1 * ic1 + a2 * v3;
                float v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2.0f * v1 - ic1;
                ic2 = 2.0f * v2 - ic2;
                low = v2;
                band = v1;
            }
            float lowpass(float x) {
                float low, band;
                run(x, low, band);
                return low;
            }
            // Peak gain 1 at the centre, whatever the q.
            float bandpass(float x) {
                float low, band;
                run(x, low, band);
                return band * k;
            }
            float highpass(float x) {
                float low, band;
                run(x, low, band);
                return x - k * band - low;
            }
            void reset() {
                ic1 = 0.0f;
                ic2 = 0.0f;
            }
        };

        // How a layer makes its sound.
        // Noise: filtered noise (a swish, a splash, steam). Grit: many soft grains (dirt, gravel, a footstep).
        // Knock: a struck body ringing in a few modes (wood, stone, a marimba bar). Tone: a sine with a
        // little FM (birds, bubbles, the music). Voice: a throat through three formants (the animals).
        enum class Kind : uint8_t { Noise, Grit, Knock, Tone, Voice };
        enum class Pass : uint8_t { Low, Band, High };
        enum Bus : uint8_t { Effects = 0, Nature = 1, Music = 2 };

        struct Layer {
            Kind kind = Kind::Noise;
            float delay = 0.0f;
            float duration = 0.2f;
            // Envelope: a smooth rise, then exp(-decay t), and a smooth fade over the last release seconds.
            float attack = 0.003f;
            float decay = 0.0f;
            float release = 0.03f;
            float gain = 0.5f;
            // Pitch (Tone, Voice, Knock) or filter corner (Noise, Grit): f0 to f2, through f1 at bend if f1 is set.
            float f0 = 440.0f;
            float f1 = 0.0f;
            float f2 = 440.0f;
            float bend = 0.5f;
            float q = 0.707f;
            Pass pass = Pass::Low;
            float hip = 0.0f;
            // 0 white, 1 pink, 2 brown.
            float color = 0.0f;
            float grains = 120.0f;
            // Grit: how much sounds between the grains, and how many grains stay silent. Low bed and many gaps is a crackle
            // of separate bits (gravel, snow), not a hiss.
            float bed = 0.22f;
            float gaps = 0.0f;
            // Amplitude wobble: wing beats, a snort, a frog's pulses. A negative rate is that times the pitch (a rough throat).
            float flutter = 0.0f;
            float flutterRate = 0.0f;
            float vibrato = 0.0f;
            float vibratoRate = 5.0f;
            float jitter = 0.0f;
            // Tone: FM (modulator at ratio, index fading at indexDecay), and one more partial.
            float ratio = 1.0f;
            float index = 0.0f;
            float indexDecay = 0.0f;
            float harmonic = 0.0f;
            float ratio2 = 2.0f;
            float harmonicDecay = 0.0f;
            // Voice: how many harmonics the throat has (times the pitch), breath noise, the plain throat under the formants.
            float bright = 8.0f;
            float breath = 0.0f;
            float body = 0.35f;
            float formantQ = 6.0f;
            float formant[3] = {0.0f, 0.0f, 0.0f};
            float formantTo[3] = {0.0f, 0.0f, 0.0f};
            float formantGain[3] = {1.0f, 0.55f, 0.28f};
            // Knock: mode ratios, decay rates (1/s) and levels. hardness is how bright the strike is.
            float mode[4] = {1.0f, 0.0f, 0.0f, 0.0f};
            float modeDecay[4] = {20.0f, 0.0f, 0.0f, 0.0f};
            float modeGain[4] = {1.0f, 0.0f, 0.0f, 0.0f};
            float hardness = 3000.0f;
            float click = 0.2f;
            // How much of it goes to the echo.
            float send = 0.12f;
            float pan = 0.0f;
        };

        Layer noise(float duration, float gain, float from, float to, Pass pass = Pass::Low, float q = 0.707f) {
            Layer l;
            l.kind = Kind::Noise;
            l.duration = duration;
            l.gain = gain;
            l.f0 = from;
            l.f2 = to;
            l.pass = pass;
            l.q = q;
            l.release = std::min(0.06f, duration * 0.35f);
            return l;
        }

        // The band low..high, grains per second.
        Layer grit(float duration, float gain, float low, float high, float grains) {
            Layer l;
            l.kind = Kind::Grit;
            l.duration = duration;
            l.gain = gain;
            l.f0 = high;
            l.f2 = high;
            l.hip = low;
            l.grains = grains;
            l.attack = 0.004f;
            l.release = std::min(0.05f, duration * 0.5f);
            return l;
        }

        Layer crackle(Layer l) {
            l.bed = 0.03f;
            l.gaps = 0.55f;
            return l;
        }

        Layer knock(float duration, float gain, float freq, std::initializer_list<float> ratios, std::initializer_list<float> decays,
                    std::initializer_list<float> gains, float hardness = 3000.0f, float click = 0.2f) {
            Layer l;
            l.kind = Kind::Knock;
            l.duration = duration;
            l.gain = gain;
            l.f0 = freq;
            l.f2 = freq;
            l.attack = 0.0f;
            l.release = std::min(0.04f, duration * 0.3f);
            l.hardness = hardness;
            l.click = click;
            int i = 0;
            for (float r : ratios) {
                if (i < 4) l.mode[i++] = r;
            }
            i = 0;
            for (float d : decays) {
                if (i < 4) l.modeDecay[i++] = d;
            }
            i = 0;
            for (float g : gains) {
                if (i < 4) l.modeGain[i++] = g;
            }
            for (; i < 4; i++) {
                l.modeGain[i] = 0.0f;
            }
            return l;
        }

        // A wooden block (a free bar's modes), stone (closer, denser), a soft body (a thud), a marimba bar.
        Layer wood(float duration, float gain, float freq, float hardness = 3200.0f, float click = 0.35f) {
            return knock(duration, gain, freq, {1.0f, 2.76f, 5.40f, 8.93f}, {22.0f, 38.0f, 60.0f, 95.0f}, {0.62f, 0.34f, 0.18f, 0.08f}, hardness, click);
        }

        Layer stone(float duration, float gain, float freq, float hardness = 6000.0f, float click = 0.45f) {
            return knock(duration, gain, freq, {1.0f, 1.59f, 2.37f, 3.31f}, {34.0f, 44.0f, 58.0f, 76.0f}, {0.5f, 0.36f, 0.24f, 0.14f}, hardness, click);
        }

        Layer thud(float duration, float gain, float freq, float hardness = 700.0f, float click = 0.2f) {
            return knock(duration, gain, freq, {1.0f, 2.25f, 3.9f}, {24.0f, 40.0f, 70.0f}, {0.7f, 0.26f, 0.1f}, hardness, click);
        }

        Layer tone(float duration, float gain, float from, float to) {
            Layer l;
            l.kind = Kind::Tone;
            l.duration = duration;
            l.gain = gain;
            l.f0 = from;
            l.f2 = to;
            l.release = std::min(0.05f, duration * 0.3f);
            return l;
        }

        // A bubble: its pitch rises as it closes.
        Layer bubble(float delay, float gain, float freq, float length = 0.06f) {
            Layer l = tone(length, gain, freq, freq * 1.8f);
            l.delay = delay;
            l.attack = 0.002f;
            l.decay = 46.0f;
            l.release = 0.012f;
            return l;
        }

        Layer vocal(float duration, float gain, float from, float peak, float to, float bend = 0.4f) {
            Layer l;
            l.kind = Kind::Voice;
            l.duration = duration;
            l.gain = gain;
            l.f0 = from;
            l.f1 = peak;
            l.f2 = to;
            l.bend = bend;
            l.attack = std::min(0.05f, duration * 0.2f);
            l.release = std::min(0.15f, duration * 0.3f);
            return l;
        }

        void vowel(Layer& l, float a, float b, float c, float a2 = 0.0f, float b2 = 0.0f, float c2 = 0.0f) {
            l.formant[0] = a;
            l.formant[1] = b;
            l.formant[2] = c;
            l.formantTo[0] = a2 > 0.0f ? a2 : a;
            l.formantTo[1] = b2 > 0.0f ? b2 : b;
            l.formantTo[2] = c2 > 0.0f ? c2 : c;
        }

        float envelope(const Layer& p, float t) {
            if (t < 0.0f || t >= p.duration) {
                return 0.0f;
            }
            float level = 1.0f;
            if (p.attack > 0.0f && t < p.attack) {
                level = smooth(t / p.attack);
            } else if (p.decay > 0.0f) {
                level = std::exp(-p.decay * (t - p.attack));
            }
            float left = p.duration - t;
            if (p.release > 0.0f && left < p.release) {
                level *= smooth(left / p.release);
            }
            return level;
        }

        float contour(const Layer& p, float u) {
            if (p.f1 > 0.0f) {
                float bend = std::clamp(p.bend, 0.02f, 0.98f);
                if (u < bend) {
                    return glide(p.f0, p.f1, smooth(u / bend));
                }
                return glide(p.f1, p.f2, smooth((u - bend) / (1.0f - bend)));
            }
            return glide(p.f0, p.f2, u);
        }

        struct Voice {
            bool on = false;
            uint8_t bus = Effects;
            Layer p;
            float age = 0.0f;
            float left = 0.7f;
            float right = 0.7f;
            float send = 0.1f;
            // Air between us and the sound eats its top: a one-pole on the way out.
            float air = 1.0f;
            float airState = 0.0f;
            float phase = 0.0f;
            float phase2 = 0.0f;
            float modPhase = 0.0f;
            float vibPhase = 0.0f;
            float flutterPhase = 0.0f;
            float jitter = 0.0f;
            Pink pink;
            float brown = 0.0f;
            float rough = 0.0f;
            float grain = 0.5f;
            float grainIn = 0.0f;
            float src1 = 0.0f;
            float src2 = 0.0f;
            float excite = 0.0f;
            float clickLeft = 0.0f;
            float modeRe[4] = {};
            float modeIm[4] = {};
            Svf filter;
            Svf hip;
            Svf formant[3];
            uint32_t rng = 1;

            float colored(float w) {
                if (p.color < 0.5f) {
                    return w;
                }
                if (p.color < 1.5f) {
                    return pink.next(w);
                }
                brown = 0.985f * brown + 0.08f * w;
                return brown * 1.8f;
            }

            float wobble(float freq) {
                if (p.flutter <= 0.0f) {
                    return 1.0f;
                }
                float rate = p.flutterRate < 0.0f ? -p.flutterRate * freq : p.flutterRate;
                flutterPhase += rate * Dt;
                if (flutterPhase > 1.0f) {
                    flutterPhase -= std::floor(flutterPhase);
                }
                return 1.0f - p.flutter * (0.5f + 0.5f * sine(flutterPhase));
            }

            // Adds n samples to out; switches itself off once the layer has finished.
            void render(float* out, int n) {
                float blockTime = static_cast<float>(n) * Dt;
                if (age + blockTime <= p.delay) {
                    age += blockTime;
                    return;
                }
                float t0 = age - p.delay;
                int start = 0;
                if (t0 < 0.0f) {
                    start = std::min(n, static_cast<int>(std::ceil(-t0 * static_cast<float>(Rate))));
                    t0 += static_cast<float>(start) * Dt;
                }
                age += blockTime;
                if (t0 >= p.duration) {
                    on = false;
                    return;
                }
                int count = n - start;
                float t1 = t0 + static_cast<float>(count) * Dt;
                float e0 = envelope(p, t0) * p.gain;
                float e1 = envelope(p, t1) * p.gain;
                float de = (e1 - e0) / static_cast<float>(std::max(count, 1));
                float u = std::clamp((t0 + 0.5f * static_cast<float>(count) * Dt) / p.duration, 0.0f, 1.0f);
                float freq = contour(p, u);
                if (p.vibrato > 0.0f) {
                    vibPhase += p.vibratoRate * blockTime;
                    freq *= 1.0f + p.vibrato * sine(vibPhase);
                }
                if (p.jitter > 0.0f) {
                    jitter += 0.08f * (white(rng) * p.jitter - jitter);
                    freq *= 1.0f + jitter;
                }
                float env = e0;
                switch (p.kind) {
                    case Kind::Noise: {
                        filter.set(freq, p.q);
                        if (p.hip > 0.0f) {
                            hip.set(p.hip, 0.707f);
                        }
                        for (int i = start; i < n; i++) {
                            float x = colored(white(rng));
                            float low, band;
                            filter.run(x, low, band);
                            float y = p.pass == Pass::Low ? low : p.pass == Pass::Band ? band * filter.k : x - filter.k * band - low;
                            if (p.hip > 0.0f) {
                                y = hip.highpass(y);
                            }
                            out[i] += y * wobble(freq) * env;
                            env += de;
                        }
                        break;
                    }
                    case Kind::Grit: {
                        filter.set(freq, p.q);
                        if (p.hip > 0.0f) {
                            hip.set(p.hip, 0.707f);
                        }
                        // About 2 ms per grain, so a grain is texture and not a click.
                        const float grainFollow = 1.0f - std::exp(-1.0f / (static_cast<float>(Rate) * 0.002f));
                        for (int i = start; i < n; i++) {
                            grainIn -= Dt;
                            if (grainIn <= 0.0f) {
                                float u01 = 0.5f + 0.5f * white(rng);
                                grainIn = (0.45f + 0.9f * u01) / std::max(24.0f, p.grains);
                                grain = 0.12f + 0.88f * (0.5f + 0.5f * white(rng));
                                if (p.gaps > 0.0f && 0.5f + 0.5f * white(rng) < p.gaps) {
                                    grain = 0.0f;
                                }
                            }
                            rough += grainFollow * (grain - rough);
                            float x = colored(white(rng));
                            float y = filter.lowpass(x);
                            if (p.hip > 0.0f) {
                                y = hip.highpass(y);
                            }
                            out[i] += y * (p.bed + (1.0f - p.bed) * rough) * 2.2f * wobble(freq) * env;
                            env += de;
                        }
                        break;
                    }
                    case Kind::Knock: {
                        float cr[4], ci[4];
                        int modes = 0;
                        for (int k = 0; k < 4; k++) {
                            if (p.modeGain[k] <= 0.0f) {
                                break;
                            }
                            float hz = std::min(freq * p.mode[k], 0.45f * static_cast<float>(Rate));
                            float w = TwoPi * hz * Dt;
                            float r = std::exp(-p.modeDecay[k] * Dt);
                            cr[k] = r * std::cos(w);
                            ci[k] = r * std::sin(w);
                            modes = k + 1;
                        }
                        const float hard = onePole(p.hardness);
                        const float clickScale = 1.0f + std::sqrt(3000.0f / std::max(p.hardness, 100.0f));
                        for (int i = start; i < n; i++) {
                            float y = 0.0f;
                            for (int k = 0; k < modes; k++) {
                                float re = modeRe[k] * cr[k] - modeIm[k] * ci[k];
                                float im = modeRe[k] * ci[k] + modeIm[k] * cr[k];
                                modeRe[k] = re;
                                modeIm[k] = im;
                                y += im;
                            }
                            if (clickLeft > 0.0f) {
                                float shape = clickLeft / 0.005f;
                                excite += hard * (white(rng) * shape * shape - excite);
                                clickLeft -= Dt;
                            } else {
                                excite *= 0.9f;
                            }
                            y += p.click * excite * clickScale;
                            out[i] += y * env;
                            env += de;
                        }
                        break;
                    }
                    case Kind::Tone: {
                        float index = p.index > 0.0f ? p.index * std::exp(-p.indexDecay * t0) / TwoPi : 0.0f;
                        float partial = p.harmonic > 0.0f ? p.harmonic * std::exp(-p.harmonicDecay * t0) : 0.0f;
                        float step = freq * Dt;
                        for (int i = start; i < n; i++) {
                            phase += step;
                            if (phase >= 1.0f) phase -= 1.0f;
                            float y;
                            if (index > 0.0f) {
                                modPhase += step * p.ratio;
                                if (modPhase >= 1.0f) modPhase -= std::floor(modPhase);
                                y = sine(phase + index * sine(modPhase));
                            } else {
                                y = sine(phase);
                            }
                            if (partial > 0.0f) {
                                phase2 += step * p.ratio2;
                                if (phase2 >= 1.0f) phase2 -= std::floor(phase2);
                                y += partial * sine(phase2);
                            }
                            out[i] += y * wobble(freq) * env;
                            env += de;
                        }
                        break;
                    }
                    case Kind::Voice: {
                        float step = std::min(freq * Dt, 0.45f);
                        float sourceCut = onePole(std::clamp(p.bright * freq, 150.0f, 15000.0f));
                        float fu = smooth(u);
                        float fg[3];
                        for (int k = 0; k < 3; k++) {
                            fg[k] = p.formant[k] > 0.0f ? p.formantGain[k] : 0.0f;
                            if (fg[k] > 0.0f) {
                                formant[k].set(glide(p.formant[k], p.formantTo[k], fu), p.formantQ * (1.0f + 0.25f * static_cast<float>(k)));
                            }
                        }
                        float voiced = 1.0f - 0.6f * std::min(p.breath, 1.0f);
                        for (int i = start; i < n; i++) {
                            phase += step;
                            if (phase >= 1.0f) phase -= 1.0f;
                            float saw = 2.0f * phase - 1.0f - polyBlep(phase, step);
                            src1 += sourceCut * (saw - src1);
                            src2 += sourceCut * (src1 - src2);
                            float throat = src2 * wobble(freq);
                            float excitation = throat * voiced + white(rng) * p.breath;
                            float y = throat * p.body;
                            for (int k = 0; k < 3; k++) {
                                if (fg[k] > 0.0f) {
                                    y += fg[k] * formant[k].bandpass(excitation);
                                }
                            }
                            out[i] += y * env;
                            env += de;
                        }
                        break;
                    }
                }
            }
        };

        // A small feedback-delay-network echo: eight lines through a Householder mix. Outdoors it is
        // only a little air round a sound; in a cave it is the cave.
        struct Reverb {
            static constexpr int Lines = 8;
            int length[Lines] = {1087, 1283, 1447, 1613, 1789, 1951, 2131, 2297};
            std::vector<float> line[Lines];
            int pos[Lines] = {};
            float damp[Lines] = {};
            float gain[Lines] = {};
            std::vector<float> pre;
            int prePos = 0;
            float dampCoef = 0.5f;
            Svf inLow;
            Svf inHigh;

            Reverb() {
                for (int k = 0; k < Lines; k++) {
                    line[k].assign(static_cast<size_t>(length[k]), 0.0f);
                }
                pre.assign(530, 0.0f);
                inLow.set(220.0f, 0.707f);
                inHigh.set(7000.0f, 0.707f);
                tune(1.2f, 5000.0f);
            }

            void tune(float seconds, float dampHz) {
                for (int k = 0; k < Lines; k++) {
                    gain[k] = std::pow(10.0f, -3.0f * static_cast<float>(length[k]) / (static_cast<float>(Rate) * seconds));
                }
                dampCoef = onePole(dampHz);
            }

            void process(float in, float& outL, float& outR) {
                // No rumble or fizz into the tail: those are what make an echo muddy or metallic.
                float x = inHigh.lowpass(inLow.highpass(in));
                float delayed = pre[static_cast<size_t>(prePos)];
                pre[static_cast<size_t>(prePos)] = x;
                prePos = (prePos + 1) % static_cast<int>(pre.size());
                float y[Lines];
                float sum = 0.0f;
                for (int k = 0; k < Lines; k++) {
                    float v = line[k][static_cast<size_t>(pos[k])];
                    damp[k] += dampCoef * (v - damp[k]);
                    y[k] = damp[k] * gain[k];
                    sum += y[k];
                }
                sum *= 2.0f / static_cast<float>(Lines);
                for (int k = 0; k < Lines; k++) {
                    line[k][static_cast<size_t>(pos[k])] = y[k] - sum + delayed * ((k & 1) ? -0.35f : 0.35f);
                    pos[k] = pos[k] + 1 >= length[k] ? 0 : pos[k] + 1;
                }
                outL = (y[0] - y[2] + y[4] - y[6]) * 0.5f;
                outR = (y[1] - y[3] + y[5] - y[7]) * 0.5f;
            }
        };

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

        // A cricket: a pure high tone in short pulses, a few pulses to a chirp.
        struct Cricket {
            float freq = 4600.0f;
            float period = 0.7f;
            float clock = 0.0f;
            float phase = 0.0f;
            float pan = 0.0f;
            float gain = 1.0f;
            int pulses = 3;
        };

        enum Instrument : uint8_t { Bell, Keys, Bass };

        struct Note {
            float time = 0.0f;
            float midi = 60.0f;
            float gain = 0.3f;
            uint8_t instrument = Bell;
        };

        // A piece of music now and then, then a long quiet, so it never becomes a loop in the head.
        struct Score {
            static constexpr int MaxNotes = 320;
            Note notes[MaxNotes];
            int count = 0;
            int next = 0;
            float clock = 0.0f;
            float end = 0.0f;
            bool playing = false;
            float wait = 35.0f;
        };

        struct Mixer {
            Lock lock;
            Voice voices[MaxVoices];
            uint32_t rng = 0xA341316Cu;
            bool audible = false;
            bool muted = false;
            // Recording (Audio::setCapture): the mix is also kept for the video, muted or not (muted, only the speakers are quiet).
            bool capturing = false;
            std::vector<int16_t> captured;
            bool silent() const { return muted && !capturing; }
            bool listenerSet = false;
            glm::dvec3 listener = glm::dvec3(0.0);
            glm::vec3 listenerForward = glm::vec3(0.0f, 0.0f, -1.0f);
            glm::vec3 listenerRight = glm::vec3(1.0f, 0.0f, 0.0f);
            float clock = 0.0f;
            float lastStart[SfxCount] = {};
            // Weather and place, each eased toward what the game last said.
            float rainTarget = 0.0f;
            float rainGain = 0.0f;
            float stormTarget = 0.0f;
            float stormGain = 0.0f;
            bool underwater = false;
            float wetMix = 0.0f;
            float day = 0.5f;
            float undergroundTarget = 0.0f;
            float underground = 0.0f;
            float volumeTarget = 0.8f;
            float masterGain = 0.0f;
            bool musicOn = true;
            bool natureOn = true;
            float busGain[3] = {1.0f, 1.0f, 1.0f};
            // Beds: wind, rain, the cave's hum, the water round a swimmer.
            Pink windPinkL, windPinkR, rainPinkL, rainPinkR;
            Svf windL, windR, rainLowL, rainLowR, rainHighL, rainHighR, rumble, waterL, waterR;
            float rumbleBrown = 0.0f;
            float gust = 0.4f;
            float gustTarget = 0.4f;
            float gustIn = 2.0f;
            float swimTarget = 0.0f;
            float swimGain = 0.0f;
            float swimLow = 0.0f;
            float swimHigh = 0.0f;
            float swimSheen = 0.0f;
            float swimLap = 0.0f;
            float swimPop = 0.5f;
            // The air going past the ears at speed.
            Pink rushPinkL, rushPinkR;
            Svf rushL, rushR;
            float rushTarget = 0.0f;
            float rushGain = 0.0f;
            // Our own heart when nearly dead.
            float pulseTarget = 0.0f;
            float pulseGain = 0.0f;
            float pulseIn = 0.0f;
            float dropletIn = 0.4f;
            float bubbleIn = 0.8f;
            float birdIn = 4.0f;
            float owlIn = 20.0f;
            float dripIn = 2.0f;
            Cricket crickets[3];
            Reverb reverb;
            float reverbReturn = 0.16f;
            Score music;
            float limit = 0.0f;
            float dcInL = 0.0f, dcInR = 0.0f, dcOutL = 0.0f, dcOutR = 0.0f;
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

            Mixer() {
                fillSines();
                masterGain = std::pow(volumeTarget, 1.7f);
                for (int i = 0; i < 3; i++) {
                    Cricket& c = crickets[i];
                    c.freq = 4300.0f + 650.0f * unit();
                    c.period = 0.55f + 0.35f * unit();
                    c.clock = c.period * unit();
                    c.pan = (static_cast<float>(i) - 1.0f) * 0.6f + 0.2f * (unit() - 0.5f);
                    c.gain = 0.7f + 0.3f * unit();
                    c.pulses = 3 + static_cast<int>(unit() * 2.0f);
                }
                for (float& t : lastStart) {
                    t = -10.0f;
                }
            }
            Mixer(const Mixer&) = delete;
            Mixer& operator=(const Mixer&) = delete;

            float unit() {
                rng = rng * 1664525u + 1013904223u;
                return static_cast<float>(rng >> 8) * (1.0f / 16777216.0f);
            }

            float range(float a, float b) {
                return a + (b - a) * unit();
            }

            int pick(int n) {
                return std::min(n - 1, static_cast<int>(unit() * static_cast<float>(n)));
            }

            float daylight() const {
                float sun = std::sin(TwoPi * (day - 0.25f));
                return smooth((sun + 0.08f) / 0.3f);
            }

            float vary(Sfx sfx) {
                float u = unit();
                switch (sfx) {
                    case Sfx::Ui:
                    case Sfx::Deny:
                    case Sfx::Chime:
                    case Sfx::Fanfare: return 1.0f;
                    case Sfx::DigSoil:
                    case Sfx::DigClay:
                    case Sfx::DigRock:
                    case Sfx::Chop:
                    case Sfx::Build:
                    case Sfx::Stroke:
                    case Sfx::Swing:
                    case Sfx::Thunk: return 0.93f + 0.14f * u;
                    case Sfx::Cluck:
                    case Sfx::Squawk:
                    case Sfx::Moo:
                    case Sfx::Bleat:
                    case Sfx::Howl:
                    case Sfx::Neigh:
                    case Sfx::Oink:
                    case Sfx::Squeal:
                    case Sfx::Quack:
                    case Sfx::Caw:
                    case Sfx::Croak: return 0.92f + 0.16f * u;
                    default: return 0.96f + 0.08f * u;
                }
            }

            static bool isStep(Sfx sfx) {
                return sfx >= Sfx::StepGrass && sfx <= Sfx::StepWater;
            }

            static bool voiced(Sfx sfx) {
                switch (sfx) {
                    case Sfx::Cluck: case Sfx::Squawk: case Sfx::Moo: case Sfx::Bellow: case Sfx::Bleat:
                    case Sfx::Howl: case Sfx::Growl: case Sfx::Neigh: case Sfx::Oink: case Sfx::Squeal:
                    case Sfx::Whistle: case Sfx::WhaleSong: case Sfx::Quack: case Sfx::Caw: case Sfx::Croak:
                    case Sfx::Cry: case Sfx::Roar: case Sfx::Hoot: case Sfx::Screech:
                        return true;
                    default:
                        return false;
                }
            }

            // How loud each effect is against the others: matched to the mix the game's volumes were
            // tuned on, and a little under it for the ones heard all the time (steps, digs, the HUD).
            static float level(Sfx sfx) {
                switch (sfx) {
                    case Sfx::DigSoil: return 0.66f;
                    case Sfx::DigClay: return 0.82f;
                    case Sfx::DigRock: return 0.80f;
                    case Sfx::DigWater: return 0.73f;
                    case Sfx::Place: return 0.54f;
                    case Sfx::Dump: return 0.55f;
                    case Sfx::Dull: return 0.38f;
                    case Sfx::StepGrass: return 0.80f;
                    case Sfx::StepSoil: return 0.80f;
                    case Sfx::StepClay: return 0.80f;
                    case Sfx::StepSand: return 0.90f;
                    case Sfx::StepGravel: return 0.80f;
                    case Sfx::StepRock: return 0.90f;
                    case Sfx::StepSnow: return 0.72f;
                    case Sfx::StepIce: return 1.00f;
                    case Sfx::StepWood: return 0.80f;
                    case Sfx::StepWater: return 0.80f;
                    case Sfx::Jump: return 0.55f;
                    case Sfx::Land: return 0.60f;
                    case Sfx::Splash: return 0.70f;
                    case Sfx::Stroke: return 0.90f;
                    case Sfx::Chop: return 0.55f;
                    case Sfx::FallTree: return 0.80f;
                    case Sfx::Build: return 0.50f;
                    case Sfx::Remove: return 0.47f;
                    case Sfx::Ui: return 0.60f;
                    case Sfx::Deny: return 0.60f;
                    case Sfx::Cluck: return 0.55f;
                    case Sfx::Squawk: return 0.42f;
                    case Sfx::Moo: return 0.90f;
                    case Sfx::Bellow: return 1.00f;
                    case Sfx::Ram: return 0.60f;
                    case Sfx::Bleat: return 0.75f;
                    case Sfx::Howl: return 0.33f;
                    case Sfx::Growl: return 0.90f;
                    case Sfx::Neigh: return 0.50f;
                    case Sfx::Oink: return 0.80f;
                    case Sfx::Squeal: return 0.48f;
                    case Sfx::Whistle: return 0.41f;
                    case Sfx::WhaleSong: return 0.45f;
                    case Sfx::Hiss: return 0.70f;
                    case Sfx::Quack: return 0.95f;
                    case Sfx::Caw: return 0.57f;
                    case Sfx::Croak: return 0.90f;
                    case Sfx::Cry: return 0.40f;
                    case Sfx::Wings: return 1.10f;
                    case Sfx::Roar: return 0.77f;
                    case Sfx::Swing: return 1.20f;
                    case Sfx::Twang: return 0.70f;
                    case Sfx::Thunk: return 0.87f;
                    case Sfx::Hit: return 0.85f;
                    case Sfx::Chime: return 0.48f;
                    case Sfx::Eat: return 0.73f;
                    case Sfx::Crackle: return 0.55f;
                    case Sfx::Thunder: return 1.0f;
                    case Sfx::ThunderRoll: return 1.0f;
                    case Sfx::Hoot: return 0.9f;
                    case Sfx::Screech: return 0.6f;
                    case Sfx::Fanfare: return 0.55f;
                }
                return 1.0f;
            }

            // A foot comes down heel first and rolls off the toe, and the ground answers in its own way. pace is how fast the
            // body goes (1 a walk, 0.45 crouched, 1.6 a sprint): the faster, the harder the heel and the sooner the toe, until a
            // sprint is nearly one blow. Weight, roll and the moment itself differ a little each time, as a gait does.
            int step(Sfx sfx, float pace, Layer* out) {
                int n = 0;
                auto add = [&](const Layer& l) -> Layer& {
                    if (n < MaxLayers) {
                        out[n++] = l;
                    }
                    return out[n - 1];
                };
                const float hard = smooth(std::clamp((pace - 0.45f) / 1.15f, 0.0f, 1.0f));
                const float w = range(0.82f, 1.08f) * (0.8f + 0.3f * hard);
                const float toe = range(0.55f, 0.8f) * (1.0f - 0.5f * hard);
                const float roll = range(0.85f, 1.15f) * glide(0.13f, 0.035f, hard);
                // How long the ground goes on giving way: less when the foot is off it again sooner.
                const float give = 1.2f - 0.45f * hard;
                switch (sfx) {
                    case Sfx::StepGrass: {
                        // A soft thump, and the blades brushing past it.
                        add(thud(0.12f, 0.34f * w, range(72.0f, 92.0f), 380.0f, 0.03f));
                        Layer& r = add(grit(0.15f * give, 0.34f * w, 1100.0f, range(4200.0f, 5200.0f), range(260.0f, 340.0f)));
                        r.attack = 0.008f;
                        r.decay = 13.0f;
                        Layer& s = add(grit(0.1f * give, 0.22f * w * toe, 700.0f, range(2800.0f, 3600.0f), 220.0f));
                        s.delay = roll;
                        s.attack = 0.01f;
                        s.decay = 16.0f;
                        break;
                    }
                    case Sfx::StepSoil: {
                        add(thud(0.11f, 0.32f * w, range(84.0f, 104.0f), 450.0f, 0.05f));
                        Layer& g = add(grit(0.11f * give, 0.55f * w, range(320.0f, 400.0f), range(2000.0f, 2500.0f), range(120.0f, 160.0f)));
                        g.decay = 12.0f;
                        Layer& t = add(grit(0.08f * give, 0.3f * w * toe, 260.0f, 1500.0f, 100.0f));
                        t.delay = roll;
                        t.decay = 18.0f;
                        break;
                    }
                    case Sfx::StepClay: {
                        // Dull and damp, and the ground lets go of the sole with a little suck.
                        add(thud(0.16f, 0.42f * w, range(60.0f, 72.0f), 320.0f, 0.03f));
                        Layer& g = add(grit(0.1f * give, 0.26f * w, 150.0f, range(800.0f, 1000.0f), range(70.0f, 90.0f)));
                        g.decay = 14.0f;
                        Layer& s = add(noise(0.09f, 0.16f * w * toe, range(320.0f, 400.0f), range(800.0f, 1000.0f), Pass::Band, 2.2f));
                        s.delay = roll + 0.015f;
                        s.attack = 0.03f;
                        s.release = 0.04f;
                        break;
                    }
                    case Sfx::StepSand: {
                        // Hardly a blow: a hush as it gives way, and fine grains sliding off the foot.
                        add(thud(0.1f, 0.16f * w, range(58.0f, 68.0f), 260.0f, 0.02f));
                        Layer& h = add(noise(0.17f * give, 0.34f * w, range(1700.0f, 2100.0f), 650.0f));
                        h.color = 1.0f;
                        h.attack = 0.012f;
                        h.decay = 11.0f;
                        Layer& g = add(grit(0.16f * give, 0.22f * w * toe, 1400.0f, range(5000.0f, 6000.0f), 460.0f));
                        g.delay = roll * 0.5f;
                        g.attack = 0.02f;
                        g.decay = 12.0f;
                        break;
                    }
                    case Sfx::StepGravel: {
                        add(thud(0.1f, 0.26f * w, range(90.0f, 110.0f), 600.0f, 0.08f));
                        Layer& g = add(crackle(grit(0.15f * give, 0.85f * w, 450.0f, range(3600.0f, 4400.0f), range(75.0f, 95.0f))));
                        g.decay = 10.0f;
                        Layer& t = add(crackle(grit(0.1f * give, 0.45f * w * toe, 600.0f, range(3000.0f, 3800.0f), 70.0f)));
                        t.delay = roll;
                        t.decay = 14.0f;
                        // Stones knocked against each other.
                        int pebbles = 2 + pick(2);
                        for (int i = 0; i < pebbles; i++) {
                            Layer& p = add(stone(0.04f, range(0.03f, 0.06f) * w, range(1700.0f, 3400.0f), 6000.0f, 0.12f));
                            p.delay = range(0.0f, roll + 0.06f);
                        }
                        break;
                    }
                    case Sfx::StepRock: {
                        // A hard heel and a tap of the toe, little of the ground in it but a scuff; a cave answers.
                        Layer& h = add(thud(0.085f, 0.4f * w, range(125.0f, 150.0f), 2400.0f, 0.4f));
                        h.send = 0.22f;
                        Layer& k = add(stone(0.05f, 0.12f * w, range(780.0f, 1050.0f), 5000.0f, 0.3f));
                        k.send = 0.22f;
                        Layer& g = add(grit(0.045f, 0.2f * w, 1800.0f, range(6000.0f, 7500.0f), 420.0f));
                        g.decay = 30.0f;
                        Layer& t = add(thud(0.05f, 0.18f * w * toe, range(170.0f, 210.0f), 2600.0f, 0.3f));
                        t.delay = roll;
                        t.send = 0.22f;
                        Layer& s = add(grit(0.06f * give, 0.12f * w * toe, 1200.0f, range(4500.0f, 5500.0f), 300.0f));
                        s.delay = roll;
                        s.decay = 26.0f;
                        break;
                    }
                    case Sfx::StepSnow: {
                        // Packed crystals breaking under the weight, a long crunch with a squeak in it.
                        add(thud(0.12f, 0.22f * w, range(62.0f, 76.0f), 300.0f, 0.02f));
                        Layer& c = add(crackle(grit(0.2f * give, 0.75f * w, 650.0f, range(3600.0f, 4400.0f), range(95.0f, 125.0f))));
                        c.attack = 0.012f;
                        c.decay = 7.0f;
                        Layer& q = add(noise(0.12f * give, 0.055f * w, range(1150.0f, 1450.0f), range(1500.0f, 1800.0f), Pass::Band, 5.0f));
                        q.delay = 0.015f;
                        q.attack = 0.02f;
                        Layer& t = add(crackle(grit(0.11f * give, 0.34f * w * toe, 900.0f, range(3200.0f, 3900.0f), 90.0f)));
                        t.delay = roll + 0.02f;
                        t.decay = 13.0f;
                        break;
                    }
                    case Sfx::StepIce: {
                        // Hard and glassy, with the sole slipping a little as it rolls.
                        add(thud(0.07f, 0.28f * w, range(150.0f, 180.0f), 2000.0f, 0.3f));
                        add(knock(0.06f, 0.1f * w, range(1500.0f, 2100.0f), {1.0f, 2.31f, 3.7f}, {90.0f, 130.0f, 180.0f}, {0.5f, 0.3f, 0.15f}, 7000.0f, 0.4f));
                        Layer& s = add(noise(0.07f * give, 0.06f * w * toe, range(3200.0f, 3800.0f), range(1900.0f, 2300.0f), Pass::Band, 1.4f));
                        s.delay = roll * 0.7f;
                        s.attack = 0.008f;
                        break;
                    }
                    case Sfx::StepWood: {
                        // A hollow board, the beam under it, the toe on another spot of the board; now and then it creaks.
                        add(wood(0.13f, 0.36f * w, range(150.0f, 185.0f), 2200.0f, 0.22f));
                        add(thud(0.1f, 0.22f * w, range(84.0f, 100.0f), 700.0f, 0.06f));
                        Layer& t = add(wood(0.08f, 0.18f * w * toe, range(205.0f, 250.0f), 1800.0f, 0.12f));
                        t.delay = roll;
                        if (unit() < 0.07f) {
                            Layer& c = add(noise(0.16f, 0.035f, range(850.0f, 1050.0f), range(1100.0f, 1300.0f), Pass::Band, 9.0f));
                            c.delay = roll * 0.5f;
                            c.flutter = 0.85f;
                            c.flutterRate = range(32.0f, 46.0f);
                            c.attack = 0.03f;
                            c.release = 0.05f;
                        }
                        break;
                    }
                    default: {
                        // A leg through shallow water: in with a rush, a bubble or two, and out again.
                        Layer& p = add(noise(0.12f, 0.3f * w, range(460.0f, 540.0f), 260.0f));
                        p.color = 1.0f;
                        p.decay = 14.0f;
                        Layer& r = add(noise(0.2f * give, 0.42f * w, range(1500.0f, 1900.0f), 520.0f, Pass::Band, 0.8f));
                        r.attack = 0.008f;
                        r.decay = 9.0f;
                        int bubbles = 1 + pick(2);
                        for (int i = 0; i < bubbles; i++) {
                            add(bubble(range(0.04f, 0.16f), range(0.06f, 0.11f), range(420.0f, 950.0f)));
                        }
                        Layer& l = add(noise(0.16f, 0.16f * w * toe, range(650.0f, 800.0f), range(1500.0f, 1800.0f), Pass::Band, 1.0f));
                        l.color = 1.0f;
                        l.delay = roll + 0.05f;
                        l.attack = 0.05f;
                        break;
                    }
                }
                const float late = range(0.0f, 0.012f);
                for (int i = 0; i < n; i++) {
                    out[i].delay += late;
                }
                return n;
            }

            // One place the recipes live, so a new effect is a case here and a call site in the game.
            // Each call rolls its own small differences: the tenth dig is not a copy of the first.
            int compose(Sfx sfx, float pitch, Layer* out) {
                int n = 0;
                auto add = [&](const Layer& l) -> Layer& {
                    if (n < MaxLayers) {
                        out[n++] = l;
                    }
                    return out[n - 1];
                };
                switch (sfx) {
                    case Sfx::DigSoil: {
                        Layer& g = add(grit(0.17f, 0.85f, range(200.0f, 260.0f), range(1500.0f, 1900.0f), range(220.0f, 300.0f)));
                        g.decay = 8.0f;
                        g.attack = 0.006f;
                        add(thud(0.22f, 0.5f, range(80.0f, 92.0f), 500.0f, 0.15f));
                        Layer& b = add(noise(0.12f, 0.35f, 700.0f, 300.0f));
                        b.color = 2.0f;
                        b.decay = 14.0f;
                        break;
                    }
                    case Sfx::DigClay: {
                        Layer& g = add(grit(0.22f, 0.6f, 160.0f, range(950.0f, 1200.0f), range(130.0f, 170.0f)));
                        g.decay = 6.0f;
                        Layer& s = add(noise(0.14f, 0.32f, range(850.0f, 1000.0f), 300.0f, Pass::Band, 2.5f));
                        s.delay = 0.01f;
                        s.attack = 0.012f;
                        add(thud(0.24f, 0.5f, range(66.0f, 74.0f), 450.0f, 0.12f));
                        break;
                    }
                    case Sfx::DigRock: {
                        // A pick on stone: a short dull tick (heard a few times a second, so no ring), the body of the
                        // rock under it, chips falling.
                        add(knock(0.12f, 0.2f, range(620.0f, 760.0f), {1.0f, 1.59f, 2.37f}, {70.0f, 90.0f, 120.0f}, {0.5f, 0.3f, 0.15f}, 3000.0f, 0.25f));
                        Layer& g = add(grit(0.13f, 0.45f, 800.0f, range(3400.0f, 4000.0f), 320.0f));
                        g.delay = 0.01f;
                        g.decay = 16.0f;
                        add(thud(0.18f, 0.5f, range(120.0f, 140.0f), 800.0f, 0.15f));
                        break;
                    }
                    case Sfx::DigWater: {
                        Layer& s = add(noise(0.24f, 0.45f, range(1700.0f, 2000.0f), 650.0f, Pass::Band, 0.9f));
                        s.attack = 0.01f;
                        s.decay = 9.0f;
                        Layer& p = add(noise(0.13f, 0.3f, 480.0f, 300.0f));
                        p.color = 1.0f;
                        p.decay = 14.0f;
                        int bubbles = 2 + pick(2);
                        for (int i = 0; i < bubbles; i++) {
                            add(bubble(range(0.02f, 0.16f), range(0.16f, 0.26f), range(420.0f, 900.0f)));
                        }
                        break;
                    }
                    case Sfx::Place: {
                        add(thud(0.22f, 0.55f, range(100.0f, 112.0f), 700.0f, 0.2f));
                        add(grit(0.11f, 0.45f, 220.0f, range(1300.0f, 1600.0f), 200.0f));
                        break;
                    }
                    case Sfx::Dump: {
                        Layer& g = add(grit(0.42f, 0.65f, 180.0f, range(1400.0f, 1700.0f), 240.0f));
                        g.attack = 0.05f;
                        g.decay = 4.0f;
                        Layer& b = add(noise(0.36f, 0.32f, 500.0f, 240.0f));
                        b.color = 2.0f;
                        b.attack = 0.03f;
                        b.decay = 5.0f;
                        Layer& t = add(thud(0.32f, 0.45f, range(58.0f, 66.0f), 500.0f, 0.15f));
                        t.delay = 0.06f;
                        break;
                    }
                    case Sfx::Dull: {
                        add(thud(0.36f, 0.6f, range(115.0f, 128.0f), 900.0f, 0.25f));
                        Layer& b = add(noise(0.08f, 0.22f, 900.0f, 300.0f));
                        b.color = 1.0f;
                        b.decay = 20.0f;
                        break;
                    }
                    case Sfx::StepGrass: case Sfx::StepSoil: case Sfx::StepClay: case Sfx::StepSand: case Sfx::StepGravel:
                    case Sfx::StepRock: case Sfx::StepSnow: case Sfx::StepIce: case Sfx::StepWood: case Sfx::StepWater:
                        n = step(sfx, pitch, out);
                        break;
                    case Sfx::Jump: {
                        Layer& w = add(noise(0.17f, 0.3f, 500.0f, 1300.0f, Pass::Band, 0.8f));
                        w.color = 1.0f;
                        w.attack = 0.05f;
                        w.release = 0.08f;
                        Layer& s = add(grit(0.05f, 0.35f, 300.0f, 1800.0f, 200.0f));
                        s.decay = 20.0f;
                        break;
                    }
                    case Sfx::Land: {
                        add(thud(0.3f, 0.7f, range(76.0f, 86.0f), 600.0f, 0.2f));
                        Layer& g = add(grit(0.12f, 0.55f, 250.0f, 1800.0f, 240.0f));
                        g.decay = 10.0f;
                        Layer& b = add(noise(0.1f, 0.22f, 600.0f, 300.0f));
                        b.color = 1.0f;
                        b.decay = 16.0f;
                        break;
                    }
                    case Sfx::Splash: {
                        // Water thrown up: a falling rush, a spray of fine drops, the plunge, then bubbles.
                        Layer& r = add(noise(0.42f, 0.55f, range(2400.0f, 2800.0f), 650.0f, Pass::Band, 0.7f));
                        r.attack = 0.008f;
                        r.decay = 6.0f;
                        Layer& s = add(grit(0.22f, 0.3f, 2500.0f, 7000.0f, 420.0f));
                        s.delay = 0.012f;
                        s.decay = 8.0f;
                        Layer& p = add(noise(0.2f, 0.38f, 450.0f, 260.0f));
                        p.color = 1.0f;
                        p.decay = 12.0f;
                        int bubbles = 3 + pick(3);
                        for (int i = 0; i < bubbles; i++) {
                            add(bubble(range(0.05f, 0.42f), range(0.1f, 0.18f), range(380.0f, 1100.0f), range(0.05f, 0.09f)));
                        }
                        break;
                    }
                    case Sfx::Stroke: {
                        // An arm through the water: loudest mid-pull, and a bubble or two after.
                        Layer& w = add(noise(0.3f, 0.5f, range(1200.0f, 1400.0f), 420.0f, Pass::Band, 0.9f));
                        w.color = 1.0f;
                        w.attack = 0.11f;
                        w.release = 0.12f;
                        int bubbles = 1 + pick(2);
                        for (int i = 0; i < bubbles; i++) {
                            add(bubble(range(0.1f, 0.22f), 0.07f, range(500.0f, 800.0f)));
                        }
                        break;
                    }
                    case Sfx::Chop: {
                        // An axe into wood: a hollow tok, splinters, and the weight behind it.
                        add(wood(0.32f, 0.55f, range(195.0f, 225.0f), 4000.0f, 0.45f));
                        Layer& g = add(grit(0.06f, 0.3f, 900.0f, 3800.0f, 350.0f));
                        g.decay = 25.0f;
                        Layer& b = add(noise(0.06f, 0.18f, 1200.0f, 400.0f));
                        b.color = 1.0f;
                        b.decay = 30.0f;
                        break;
                    }
                    case Sfx::FallTree: {
                        // It creaks as it starts to lean, rushes through the air, and lands at 2.4 s (the fall in TerrainView).
                        Layer& creak = add(vocal(1.1f, 0.32f, range(20.0f, 26.0f), range(30.0f, 36.0f), 18.0f, 0.55f));
                        creak.bright = 40.0f;
                        creak.breath = 0.08f;
                        creak.jitter = 0.1f;
                        creak.body = 0.1f;
                        creak.attack = 0.15f;
                        creak.release = 0.3f;
                        vowel(creak, 520.0f, 1150.0f, 2300.0f, 600.0f, 1250.0f, 2400.0f);
                        creak.formantQ = 5.0f;
                        Layer& creak2 = add(creak);
                        creak2.delay = 1.0f;
                        creak2.duration = 0.6f;
                        creak2.gain = 0.22f;
                        creak2.f0 = 28.0f;
                        creak2.f1 = 34.0f;
                        creak2.f2 = 22.0f;
                        Layer& rush = add(noise(0.95f, 0.36f, 300.0f, 1100.0f, Pass::Band, 0.7f));
                        rush.color = 1.0f;
                        rush.delay = 1.45f;
                        rush.attack = 0.8f;
                        rush.release = 0.12f;
                        Layer& leaves = add(grit(0.9f, 0.16f, 2400.0f, 7000.0f, 300.0f));
                        leaves.delay = 1.5f;
                        leaves.attack = 0.7f;
                        leaves.release = 0.3f;
                        Layer& land = add(knock(1.1f, 0.85f, range(48.0f, 56.0f), {1.0f, 1.9f, 3.1f}, {6.0f, 11.0f, 18.0f}, {0.8f, 0.4f, 0.2f}, 600.0f, 0.4f));
                        land.delay = 2.4f;
                        Layer& rumble = add(noise(0.8f, 0.5f, 380.0f, 150.0f));
                        rumble.color = 2.0f;
                        rumble.delay = 2.4f;
                        rumble.decay = 4.0f;
                        Layer& branches = add(grit(0.4f, 0.4f, 300.0f, 2600.0f, 220.0f));
                        branches.delay = 2.42f;
                        branches.decay = 6.0f;
                        break;
                    }
                    case Sfx::Build: {
                        // Two taps of a mallet on wood.
                        add(wood(0.34f, 0.55f, range(180.0f, 200.0f), 2500.0f, 0.35f));
                        Layer& second = add(wood(0.3f, 0.36f, range(245.0f, 270.0f), 2500.0f, 0.3f));
                        second.delay = 0.085f;
                        Layer& b = add(noise(0.07f, 0.18f, 700.0f, 300.0f));
                        b.color = 1.0f;
                        b.decay = 25.0f;
                        break;
                    }
                    case Sfx::Remove: {
                        Layer& pull = add(noise(0.16f, 0.32f, 1500.0f, 400.0f, Pass::Band, 0.8f));
                        pull.color = 1.0f;
                        pull.attack = 0.02f;
                        Layer& k = add(wood(0.26f, 0.42f, range(140.0f, 160.0f), 1500.0f, 0.25f));
                        k.delay = 0.03f;
                        Layer& g = add(grit(0.15f, 0.32f, 300.0f, 2400.0f, 220.0f));
                        g.delay = 0.04f;
                        g.decay = 9.0f;
                        break;
                    }
                    case Sfx::Ui: {
                        // A soft marimba tick, not a beep. C6, and the HUD's pitches move it by whole steps.
                        Layer& m = add(knock(0.16f, 0.36f, 1046.5f, {1.0f, 3.93f}, {40.0f, 120.0f}, {0.6f, 0.1f}, 2600.0f, 0.06f));
                        m.send = 0.06f;
                        break;
                    }
                    case Sfx::Deny: {
                        // A gentle "uh-uh": two soft wooden notes falling a minor third.
                        Layer& a = add(knock(0.2f, 0.34f, 392.0f, {1.0f, 2.92f}, {28.0f, 70.0f}, {0.6f, 0.1f}, 1200.0f, 0.1f));
                        a.send = 0.06f;
                        Layer& b = add(knock(0.24f, 0.34f, 329.6f, {1.0f, 2.92f}, {26.0f, 70.0f}, {0.6f, 0.1f}, 1200.0f, 0.1f));
                        b.delay = 0.11f;
                        b.send = 0.06f;
                        break;
                    }
                    case Sfx::Chime: {
                        // Three notes of a kalimba going up (and sometimes a fourth).
                        const float notes[4] = {1046.5f, 1318.5f, 1568.0f, 2093.0f};
                        int count = unit() < 0.35f ? 4 : 3;
                        for (int i = 0; i < count; i++) {
                            Layer& k = add(tone(1.0f, 0.24f, notes[i], notes[i]));
                            k.delay = 0.085f * static_cast<float>(i);
                            k.attack = 0.003f;
                            k.decay = 3.2f;
                            k.release = 0.3f;
                            k.index = 1.1f;
                            k.indexDecay = 10.0f;
                            k.harmonic = 0.12f;
                            k.ratio2 = 4.0f;
                            k.harmonicDecay = 14.0f;
                            k.send = 0.32f;
                        }
                        break;
                    }
                    case Sfx::Cluck: {
                        // "Buk-buk": short, bright, breathy chirps, sometimes a longer one at the end.
                        int count = 2 + (unit() < 0.4f ? 1 : 0);
                        for (int i = 0; i < count; i++) {
                            float f = range(400.0f, 450.0f) * (1.0f + 0.06f * static_cast<float>(i));
                            Layer& c = add(vocal(0.075f, 0.5f, f, f * 1.1f, f * 0.78f, 0.3f));
                            c.delay = 0.12f * static_cast<float>(i);
                            c.attack = 0.006f;
                            c.release = 0.03f;
                            c.bright = 10.0f;
                            c.breath = 0.25f;
                            c.jitter = 0.03f;
                            vowel(c, 800.0f, 1700.0f, 3000.0f);
                            c.formantQ = 5.0f;
                        }
                        if (unit() < 0.3f) {
                            Layer& c = add(vocal(0.16f, 0.42f, 500.0f, 640.0f, 420.0f, 0.3f));
                            c.delay = 0.12f * static_cast<float>(count) + 0.04f;
                            c.bright = 9.0f;
                            c.breath = 0.25f;
                            vowel(c, 850.0f, 1750.0f, 3000.0f);
                            c.formantQ = 5.0f;
                        }
                        break;
                    }
                    case Sfx::Squawk: {
                        Layer& a = add(vocal(0.32f, 0.5f, 950.0f, 1350.0f, 800.0f, 0.3f));
                        a.attack = 0.01f;
                        a.release = 0.08f;
                        a.bright = 6.0f;
                        a.breath = 0.35f;
                        a.flutter = 0.35f;
                        a.flutterRate = -0.5f;
                        a.jitter = 0.04f;
                        a.vibrato = 0.03f;
                        a.vibratoRate = 22.0f;
                        vowel(a, 1000.0f, 1900.0f, 3100.0f);
                        a.formantQ = 4.0f;
                        Layer& b = add(a);
                        b.delay = 0.27f;
                        b.duration = 0.18f;
                        b.gain = 0.34f;
                        b.f0 = 1100.0f;
                        b.f1 = 1250.0f;
                        b.f2 = 850.0f;
                        break;
                    }
                    case Sfx::Moo: {
                        // "Mmmooo": closed and nasal, opening, the pitch swelling up then sagging.
                        Layer& m = add(vocal(range(0.85f, 1.1f), 0.65f, 92.0f, 128.0f, 84.0f, 0.35f));
                        m.attack = 0.14f;
                        m.release = 0.3f;
                        m.decay = 0.4f;
                        m.bright = 5.0f;
                        m.breath = 0.06f;
                        m.body = 0.6f;
                        m.vibrato = 0.008f;
                        m.jitter = 0.01f;
                        vowel(m, 260.0f, 800.0f, 2200.0f, 400.0f, 850.0f, 2350.0f);
                        m.formantGain[1] = 0.35f;
                        m.formantGain[2] = 0.12f;
                        m.formantQ = 5.0f;
                        m.send = 0.18f;
                        break;
                    }
                    case Sfx::Bellow: {
                        Layer& b = add(vocal(1.05f, 0.7f, 120.0f, 150.0f, 88.0f, 0.3f));
                        b.attack = 0.08f;
                        b.release = 0.3f;
                        b.bright = 8.0f;
                        b.breath = 0.2f;
                        b.flutter = 0.45f;
                        b.flutterRate = -0.5f;
                        b.jitter = 0.03f;
                        vowel(b, 650.0f, 1100.0f, 2500.0f, 500.0f, 950.0f, 2400.0f);
                        b.formantQ = 4.5f;
                        b.send = 0.2f;
                        break;
                    }
                    case Sfx::Ram: {
                        add(knock(0.4f, 0.8f, range(64.0f, 72.0f), {1.0f, 2.1f}, {14.0f, 26.0f}, {0.8f, 0.3f}, 900.0f, 0.4f));
                        Layer& b = add(noise(0.09f, 0.36f, 1500.0f, 500.0f));
                        b.color = 1.0f;
                        b.decay = 18.0f;
                        Layer& huff = add(noise(0.16f, 0.22f, 900.0f, 700.0f, Pass::Band, 1.0f));
                        huff.delay = 0.03f;
                        huff.attack = 0.02f;
                        break;
                    }
                    case Sfx::Bleat: {
                        // "Baa", with the sheep's quaver in it.
                        Layer& b = add(vocal(range(0.55f, 0.7f), 0.5f, 290.0f, 320.0f, 250.0f, 0.3f));
                        b.attack = 0.04f;
                        b.release = 0.15f;
                        b.bright = 9.0f;
                        b.breath = 0.12f;
                        b.vibrato = 0.045f;
                        b.vibratoRate = range(7.5f, 9.5f);
                        b.jitter = 0.02f;
                        vowel(b, 700.0f, 1600.0f, 2600.0f, 800.0f, 1450.0f, 2500.0f);
                        if (unit() < 0.3f) {
                            Layer& c = add(b);
                            c.delay = b.duration + 0.12f;
                            c.duration = 0.35f;
                            c.gain = 0.35f;
                        }
                        break;
                    }
                    case Sfx::Howl: {
                        // Up, held, and falling away; now and then a second wolf joins a little higher.
                        Layer& h = add(vocal(range(1.7f, 2.1f), 0.48f, 330.0f, 600.0f, 400.0f, 0.3f));
                        h.attack = 0.25f;
                        h.release = 0.5f;
                        h.bright = 3.5f;
                        h.breath = 0.07f;
                        h.body = 0.7f;
                        h.vibrato = 0.012f;
                        vowel(h, 450.0f, 900.0f, 2600.0f, 550.0f, 1000.0f, 2600.0f);
                        h.formantQ = 5.0f;
                        h.send = 0.5f;
                        if (unit() < 0.4f) {
                            Layer& w = add(h);
                            w.delay = range(0.5f, 0.9f);
                            w.gain = 0.28f;
                            w.f0 *= 1.19f;
                            w.f1 *= 1.19f;
                            w.f2 *= 1.12f;
                            w.send = 0.65f;
                            w.pan = unit() < 0.5f ? -0.4f : 0.4f;
                        }
                        break;
                    }
                    case Sfx::Growl: {
                        Layer& g = add(vocal(0.7f, 0.62f, 78.0f, 88.0f, 70.0f, 0.4f));
                        g.attack = 0.06f;
                        g.release = 0.15f;
                        g.bright = 10.0f;
                        g.breath = 0.4f;
                        g.flutter = 0.8f;
                        g.flutterRate = 26.0f;
                        g.jitter = 0.06f;
                        vowel(g, 420.0f, 1150.0f, 2400.0f);
                        g.formantQ = 4.0f;
                        break;
                    }
                    case Sfx::Neigh: {
                        // A whinny: high, trembling and falling; then a snort through the lips.
                        Layer& w = add(vocal(0.95f, 0.46f, 950.0f, 1000.0f, 480.0f, 0.1f));
                        w.attack = 0.03f;
                        w.release = 0.25f;
                        w.bright = 7.0f;
                        w.breath = 0.2f;
                        w.vibrato = 0.07f;
                        w.vibratoRate = 13.0f;
                        w.jitter = 0.03f;
                        vowel(w, 850.0f, 1550.0f, 2900.0f, 700.0f, 1300.0f, 2600.0f);
                        w.formantQ = 5.0f;
                        w.send = 0.2f;
                        Layer& s = add(noise(0.22f, 0.32f, 650.0f, 550.0f, Pass::Band, 1.2f));
                        s.color = 1.0f;
                        s.delay = 1.0f;
                        s.attack = 0.01f;
                        s.flutter = 0.8f;
                        s.flutterRate = 32.0f;
                        break;
                    }
                    case Sfx::Oink: {
                        int count = 1 + pick(3);
                        for (int i = 0; i < count; i++) {
                            Layer& o = add(vocal(0.14f, 0.58f, 125.0f, 135.0f, 105.0f, 0.3f));
                            o.delay = 0.19f * static_cast<float>(i);
                            o.attack = 0.01f;
                            o.release = 0.04f;
                            o.bright = 12.0f;
                            o.breath = 0.3f;
                            o.flutter = 0.6f;
                            o.flutterRate = -0.5f;
                            vowel(o, 500.0f, 1250.0f, 2500.0f);
                            o.formantQ = 7.0f;
                        }
                        break;
                    }
                    case Sfx::Squeal: {
                        Layer& a = add(vocal(0.55f, 0.42f, 950.0f, 1500.0f, 1150.0f, 0.35f));
                        a.attack = 0.02f;
                        a.release = 0.12f;
                        a.bright = 6.0f;
                        a.breath = 0.18f;
                        a.flutter = 0.25f;
                        a.flutterRate = -0.5f;
                        a.vibrato = 0.03f;
                        a.vibratoRate = 9.0f;
                        vowel(a, 1100.0f, 2100.0f, 3300.0f);
                        a.formantQ = 4.5f;
                        Layer& b = add(a);
                        b.delay = 0.42f;
                        b.duration = 0.45f;
                        b.f0 *= 0.92f;
                        b.f1 *= 0.92f;
                        b.f2 *= 0.92f;
                        break;
                    }
                    case Sfx::Whistle: {
                        Layer& a = add(tone(0.28f, 0.3f, 2300.0f, 2900.0f));
                        a.f1 = 3600.0f;
                        a.bend = 0.6f;
                        a.attack = 0.02f;
                        a.release = 0.06f;
                        a.vibrato = 0.02f;
                        a.vibratoRate = 11.0f;
                        a.send = 0.3f;
                        Layer& b = add(tone(0.22f, 0.26f, 3400.0f, 2500.0f));
                        b.delay = 0.24f;
                        b.attack = 0.02f;
                        b.release = 0.06f;
                        b.vibrato = 0.02f;
                        b.vibratoRate = 11.0f;
                        b.send = 0.3f;
                        break;
                    }
                    case Sfx::WhaleSong: {
                        Layer& s = add(vocal(2.6f, 0.46f, 150.0f, 270.0f, 130.0f, 0.45f));
                        s.attack = 0.6f;
                        s.release = 0.8f;
                        s.bright = 3.0f;
                        s.breath = 0.04f;
                        s.body = 0.8f;
                        s.vibrato = 0.01f;
                        s.vibratoRate = 3.0f;
                        vowel(s, 350.0f, 900.0f, 2000.0f, 600.0f, 1100.0f, 2100.0f);
                        s.formantQ = 4.0f;
                        s.send = 0.7f;
                        Layer& g = add(tone(2.4f, 0.12f, 300.0f, 260.0f));
                        g.f1 = 520.0f;
                        g.delay = 0.4f;
                        g.attack = 0.5f;
                        g.release = 0.8f;
                        g.send = 0.8f;
                        break;
                    }
                    case Sfx::Hiss: {
                        Layer& h = add(noise(1.1f, 0.32f, 4200.0f, 3000.0f, Pass::Band, 0.5f));
                        h.attack = 0.02f;
                        h.decay = 2.2f;
                        h.release = 0.3f;
                        Layer& c = add(grit(0.7f, 0.18f, 900.0f, 4200.0f, 260.0f));
                        c.delay = 0.03f;
                        c.decay = 3.5f;
                        int bubbles = 2 + pick(2);
                        for (int i = 0; i < bubbles; i++) {
                            add(bubble(range(0.05f, 0.5f), 0.12f, range(240.0f, 420.0f), 0.09f));
                        }
                        break;
                    }
                    case Sfx::Quack: {
                        // Nasal and flat; now and then the three falling quacks of a laughing mallard.
                        int count = unit() < 0.3f ? 3 : 1;
                        for (int i = 0; i < count; i++) {
                            float drop = 1.0f - 0.06f * static_cast<float>(i);
                            Layer& q = add(vocal(0.17f, 0.52f, 230.0f * drop, 260.0f * drop, 200.0f * drop, 0.25f));
                            q.delay = 0.2f * static_cast<float>(i);
                            q.attack = 0.008f;
                            q.release = 0.05f;
                            q.bright = 14.0f;
                            q.breath = 0.15f;
                            q.flutter = 0.25f;
                            q.flutterRate = -0.5f;
                            vowel(q, 900.0f, 1450.0f, 2600.0f, 750.0f, 1300.0f, 2500.0f);
                            q.formantQ = 8.0f;
                        }
                        break;
                    }
                    case Sfx::Caw: {
                        int count = 1 + pick(3);
                        for (int i = 0; i < count; i++) {
                            Layer& c = add(vocal(0.3f, 0.5f, 520.0f, 560.0f, 430.0f, 0.25f));
                            c.delay = 0.42f * static_cast<float>(i);
                            c.attack = 0.015f;
                            c.release = 0.08f;
                            c.bright = 9.0f;
                            c.breath = 0.35f;
                            c.flutter = 0.5f;
                            c.flutterRate = -0.5f;
                            c.jitter = 0.04f;
                            vowel(c, 1000.0f, 1600.0f, 2700.0f, 850.0f, 1400.0f, 2500.0f);
                            c.formantQ = 5.0f;
                            c.send = 0.3f;
                        }
                        break;
                    }
                    case Sfx::Croak: {
                        // "Rib-bit": a fast train of pulses, twice.
                        for (int i = 0; i < 2; i++) {
                            Layer& c = add(vocal(i == 0 ? 0.13f : 0.15f, 0.5f, 170.0f, 180.0f, 160.0f, 0.4f));
                            c.delay = 0.17f * static_cast<float>(i);
                            c.attack = 0.01f;
                            c.release = 0.03f;
                            if (i == 1) {
                                c.f0 *= 1.15f;
                                c.f1 *= 1.15f;
                                c.f2 *= 1.15f;
                            }
                            c.bright = 12.0f;
                            c.breath = 0.15f;
                            c.flutter = 1.0f;
                            c.flutterRate = 38.0f;
                            vowel(c, 600.0f, 1400.0f, 2400.0f);
                            c.formantQ = 6.0f;
                        }
                        break;
                    }
                    case Sfx::Cry: {
                        // A hawk's "kee-eeer": thin, hoarse, falling, from high up.
                        Layer& c = add(vocal(0.85f, 0.38f, 2300.0f, 2500.0f, 1700.0f, 0.15f));
                        c.attack = 0.03f;
                        c.release = 0.3f;
                        c.bright = 4.0f;
                        c.breath = 0.55f;
                        c.body = 0.5f;
                        c.vibrato = 0.02f;
                        c.vibratoRate = 25.0f;
                        vowel(c, 2600.0f, 3400.0f, 4500.0f);
                        c.formantQ = 3.0f;
                        c.send = 0.5f;
                        break;
                    }
                    case Sfx::Wings: {
                        Layer& w = add(noise(0.7f, 0.48f, 700.0f, 450.0f, Pass::Band, 0.9f));
                        w.color = 1.0f;
                        w.attack = 0.03f;
                        w.decay = 2.5f;
                        w.release = 0.2f;
                        w.flutter = 0.85f;
                        w.flutterRate = range(10.0f, 13.0f);
                        break;
                    }
                    case Sfx::Roar: {
                        Layer& r = add(vocal(1.7f, 0.7f, 70.0f, 98.0f, 55.0f, 0.3f));
                        r.attack = 0.12f;
                        r.release = 0.45f;
                        r.bright = 9.0f;
                        r.breath = 0.35f;
                        r.flutter = 0.7f;
                        r.flutterRate = -0.5f;
                        r.jitter = 0.05f;
                        vowel(r, 550.0f, 950.0f, 2300.0f, 450.0f, 850.0f, 2200.0f);
                        r.formantQ = 4.0f;
                        r.send = 0.35f;
                        add(knock(1.2f, 0.45f, 42.0f, {1.0f, 1.8f}, {5.0f, 10.0f}, {0.8f, 0.3f}, 300.0f, 0.0f));
                        Layer& b = add(noise(1.5f, 0.38f, 300.0f, 200.0f));
                        b.color = 2.0f;
                        b.attack = 0.2f;
                        b.decay = 1.2f;
                        break;
                    }
                    case Sfx::Swing: {
                        // A blade through the air: a band of noise that rises and falls with the speed of it.
                        Layer& s = add(noise(0.22f, 0.45f, 700.0f, 900.0f, Pass::Band, 1.4f));
                        s.f1 = 2200.0f;
                        s.bend = 0.45f;
                        s.color = 1.0f;
                        s.attack = 0.08f;
                        s.release = 0.09f;
                        break;
                    }
                    case Sfx::Twang: {
                        Layer& s = add(tone(0.35f, 0.26f, 190.0f, 176.0f));
                        s.attack = 0.001f;
                        s.decay = 9.0f;
                        s.index = 2.0f;
                        s.indexDecay = 25.0f;
                        s.harmonic = 0.45f;
                        s.ratio2 = 2.01f;
                        s.harmonicDecay = 12.0f;
                        Layer& a = add(noise(0.14f, 0.22f, 1800.0f, 900.0f, Pass::Band, 1.0f));
                        a.delay = 0.01f;
                        a.color = 1.0f;
                        add(knock(0.14f, 0.18f, 330.0f, {1.0f, 2.7f}, {40.0f, 70.0f}, {0.6f, 0.2f}, 2000.0f, 0.2f));
                        break;
                    }
                    case Sfx::Thunk: {
                        // An arrow striking home, and its shaft quivering.
                        add(knock(0.24f, 0.52f, range(240.0f, 280.0f), {1.0f, 2.6f, 4.3f}, {30.0f, 50.0f, 80.0f}, {0.6f, 0.3f, 0.12f}, 3000.0f, 0.5f));
                        Layer& q = add(tone(0.22f, 0.12f, 150.0f, 145.0f));
                        q.delay = 0.01f;
                        q.decay = 14.0f;
                        q.flutter = 0.9f;
                        q.flutterRate = 42.0f;
                        q.harmonic = 0.4f;
                        break;
                    }
                    case Sfx::Hit: {
                        add(thud(0.28f, 0.7f, range(90.0f, 100.0f), 1200.0f, 0.5f));
                        Layer& b = add(noise(0.06f, 0.36f, 1800.0f, 600.0f));
                        b.color = 1.0f;
                        b.decay = 25.0f;
                        Layer& oof = add(vocal(0.16f, 0.16f, 165.0f, 178.0f, 130.0f, 0.2f));
                        oof.delay = 0.02f;
                        oof.attack = 0.012f;
                        oof.release = 0.06f;
                        oof.bright = 6.0f;
                        oof.breath = 0.4f;
                        vowel(oof, 600.0f, 1100.0f, 2500.0f);
                        break;
                    }
                    case Sfx::Eat: {
                        for (int i = 0; i < 3; i++) {
                            Layer& g = add(grit(0.07f, 0.55f, range(600.0f, 800.0f), range(3000.0f, 3800.0f), 300.0f));
                            g.delay = 0.21f * static_cast<float>(i) + range(0.0f, 0.03f);
                            g.decay = 18.0f;
                            Layer& k = add(thud(0.08f, 0.18f, range(260.0f, 320.0f), 900.0f, 0.1f));
                            k.delay = g.delay;
                        }
                        break;
                    }
                    case Sfx::Crackle: {
                        // A soft breath of burning under it, and a few sharp snaps close together.
                        Layer& breath = add(noise(0.28f, 0.1f, range(500.0f, 800.0f), range(300.0f, 500.0f), Pass::Low));
                        breath.attack = 0.04f;
                        for (int i = 0; i < 3; i++) {
                            Layer& snap = add(grit(0.035f, range(0.35f, 0.7f), range(1400.0f, 2200.0f), range(5000.0f, 8000.0f), 900.0f));
                            snap.delay = range(0.0f, 0.2f);
                            snap.decay = 40.0f;
                        }
                        break;
                    }
                    case Sfx::Thunder: {
                        // The crack of the air torn open, a blow in the chest under it, the boom, and the echoes that roll away.
                        Layer& crack = add(grit(0.16f, 0.55f, range(1400.0f, 2000.0f), range(6500.0f, 8500.0f), 2400.0f));
                        crack.decay = 16.0f;
                        crack.bed = 0.5f;
                        Layer& rip = add(noise(0.1f, 0.35f, 7000.0f, 1500.0f, Pass::Low));
                        rip.decay = 24.0f;
                        rip.delay = range(0.01f, 0.04f);
                        Layer& blow = add(tone(1.1f, 0.6f, range(62.0f, 72.0f), range(32.0f, 38.0f)));
                        blow.attack = 0.01f;
                        blow.decay = 3.2f;
                        blow.release = 0.3f;
                        Layer& boom = add(noise(2.4f, 0.8f, 420.0f, 70.0f, Pass::Low));
                        boom.color = 2.0f;
                        boom.attack = 0.015f;
                        boom.decay = 2.0f;
                        boom.release = 0.5f;
                        for (int i = 0; i < 5; i++) {
                            Layer& roll = add(noise(range(1.6f, 3.0f), range(0.22f, 0.42f) * (1.0f - 0.15f * static_cast<float>(i)), range(220.0f, 380.0f), range(60.0f, 95.0f), Pass::Low));
                            roll.color = 2.0f;
                            roll.delay = 0.45f + 0.75f * static_cast<float>(i) + range(0.0f, 0.5f);
                            roll.attack = range(0.12f, 0.3f);
                            roll.decay = 1.1f;
                            roll.release = 0.6f;
                            roll.flutter = 0.5f;
                            roll.flutterRate = range(4.0f, 11.0f);
                            roll.send = 0.3f;
                        }
                        break;
                    }
                    case Sfx::ThunderRoll: {
                        // Only what comes this far: low swells, one after the other, that never quite start or end.
                        for (int i = 0; i < 6; i++) {
                            Layer& roll = add(noise(range(2.2f, 3.8f), range(0.4f, 0.7f) * (1.0f - 0.12f * static_cast<float>(i)), range(170.0f, 280.0f), range(50.0f, 80.0f), Pass::Low));
                            roll.color = 2.0f;
                            roll.delay = 0.9f * static_cast<float>(i) + range(0.0f, 0.6f);
                            roll.attack = range(0.3f, 0.7f);
                            roll.decay = 0.7f;
                            roll.release = 0.9f;
                            roll.flutter = 0.45f;
                            roll.flutterRate = range(3.0f, 8.0f);
                            roll.send = 0.25f;
                        }
                        break;
                    }
                    case Sfx::Hoot: {
                        // A great horned owl's "hoo, hoo-hoo, hoooo": soft, round, low (this one is huge), each note sliding a
                        // little down, the last the longest.
                        const float at[4] = {0.0f, 0.5f, 0.7f, 1.12f};
                        const float length[4] = {0.34f, 0.16f, 0.3f, 0.62f};
                        const float pitch[4] = {150.0f, 158.0f, 154.0f, 146.0f};
                        for (int i = 0; i < 4; i++) {
                            Layer& h = add(vocal(length[i], 0.55f, pitch[i] * 1.03f, pitch[i] * 1.06f, pitch[i] * 0.94f, 0.3f));
                            h.delay = at[i];
                            h.attack = std::min(0.06f, length[i] * 0.3f);
                            h.release = length[i] * 0.45f;
                            h.bright = 1.5f;
                            h.breath = 0.12f;
                            h.body = 0.9f;
                            vowel(h, 300.0f, 700.0f, 2200.0f);
                            h.formantQ = 5.0f;
                            h.send = 0.55f;
                        }
                        break;
                    }
                    case Sfx::Screech: {
                        // A barn owl's shriek, of a giant: a hoarse hiss of a scream falling in pitch, ragged.
                        Layer& s = add(vocal(1.15f, 0.5f, 1500.0f, 1700.0f, 1050.0f, 0.25f));
                        s.attack = 0.04f;
                        s.release = 0.35f;
                        s.bright = 6.0f;
                        s.breath = 0.75f;
                        s.jitter = 0.06f;
                        s.flutter = 0.35f;
                        s.flutterRate = 31.0f;
                        vowel(s, 1800.0f, 2900.0f, 4200.0f, 1400.0f, 2500.0f, 3800.0f);
                        s.formantQ = 2.5f;
                        s.send = 0.5f;
                        Layer& n = add(noise(1.1f, 0.42f, 3200.0f, 2200.0f, Pass::Band, 1.1f));
                        n.attack = 0.03f;
                        n.decay = 0.6f;
                        n.release = 0.3f;
                        n.flutter = 0.4f;
                        n.flutterRate = 27.0f;
                        break;
                    }
                    case Sfx::Fanfare: {
                        // A run of bells up a major chord, then the chord itself held an octave higher over a low root.
                        const float run[4] = {523.25f, 659.25f, 783.99f, 1046.5f};
                        for (int i = 0; i < 4; i++) {
                            Layer& k = add(tone(0.9f, 0.22f, run[i], run[i]));
                            k.delay = 0.075f * static_cast<float>(i);
                            k.attack = 0.003f;
                            k.decay = 4.0f;
                            k.release = 0.3f;
                            k.index = 1.2f;
                            k.indexDecay = 9.0f;
                            k.harmonic = 0.14f;
                            k.ratio2 = 4.0f;
                            k.harmonicDecay = 12.0f;
                            k.send = 0.35f;
                        }
                        const float chord[3] = {1046.5f, 1318.5f, 1568.0f};
                        for (int i = 0; i < 3; i++) {
                            Layer& c = add(tone(1.9f, 0.2f, chord[i], chord[i]));
                            c.delay = 0.34f + 0.012f * static_cast<float>(i);
                            c.attack = 0.004f;
                            c.decay = 1.7f;
                            c.release = 0.6f;
                            c.index = 1.4f;
                            c.indexDecay = 5.0f;
                            c.harmonic = 0.16f;
                            c.ratio2 = 3.0f;
                            c.harmonicDecay = 6.0f;
                            c.send = 0.5f;
                        }
                        Layer& root = add(tone(1.9f, 0.2f, 261.63f, 261.63f));
                        root.delay = 0.34f;
                        root.attack = 0.02f;
                        root.decay = 1.4f;
                        root.release = 0.6f;
                        root.send = 0.4f;
                        break;
                    }
                }
                return n;
            }

            Voice* allocate() {
                Voice* oldest = &voices[0];
                float least = 1.0e9f;
                for (Voice& voice : voices) {
                    if (!voice.on) {
                        return &voice;
                    }
                    // The music gives way first, then whatever is nearly done.
                    float left = voice.p.delay + voice.p.duration - voice.age;
                    if (voice.bus == Music) {
                        left *= 0.25f;
                    }
                    if (left < least) {
                        least = left;
                        oldest = &voice;
                    }
                }
                return oldest;
            }

            void spawn(const Layer& layer, float gain, float pan, float air, float sendAdd, uint8_t bus = Effects) {
                if (gain * layer.gain <= 0.0004f || layer.duration <= 0.0f) {
                    return;
                }
                Voice& voice = *allocate();
                voice = Voice();
                voice.on = true;
                voice.bus = bus;
                voice.p = layer;
                voice.p.gain = layer.gain * gain;
                voice.send = std::clamp(layer.send + sendAdd, 0.0f, 1.0f);
                voice.air = air;
                voice.rng = rng ^ 0x9E3779B9u;
                unit();
                if (layer.kind == Kind::Knock) {
                    for (int k = 0; k < 4; k++) {
                        // A soft strike barely reaches the high modes.
                        float hz = layer.f0 * layer.mode[k];
                        float soft = 1.0f / (1.0f + (hz / std::max(layer.hardness, 50.0f)) * (hz / std::max(layer.hardness, 50.0f)));
                        voice.modeRe[k] = layer.modeGain[k] * (0.35f + 0.65f * soft);
                        voice.modeIm[k] = 0.0f;
                    }
                    voice.clickLeft = 0.005f;
                }
                // Hard left or right in one ear is tiring: keep a little of everything in both.
                pan = std::clamp(pan + layer.pan, -0.85f, 0.85f);
                voice.left = std::sqrt(0.5f * (1.0f - pan));
                voice.right = std::sqrt(0.5f * (1.0f + pan));
            }

            void play(Sfx sfx, float gain, float pan, float pitch, float air, float sendAdd) {
                if (!audible || silent() || gain <= 0.0008f) {
                    return;
                }
                int index = static_cast<int>(sfx);
                if (index < 0 || index >= SfxCount) {
                    return;
                }
                // The same sound twice in one moment (two clicks, a burst of digs) is one sound a little louder, not a crack.
                float since = clock - lastStart[index];
                if (since < 0.03f && (sfx == Sfx::Ui || sfx == Sfx::Deny)) {
                    return;
                }
                if (since < 0.05f) {
                    gain *= 0.55f;
                }
                lastStart[index] = clock;
                pitch = std::clamp(pitch, 0.25f, 4.0f);
                Layer layers[MaxLayers];
                int count = compose(sfx, pitch, layers);
                // (A step's pitch is its pace, and step() rolls its own differences.)
                float scale = isStep(sfx) ? 1.0f : pitch * vary(sfx);
                // Small voices are quick, big ones slow: a frog's croak is short, the boss's long.
                float time = voiced(sfx) ? std::pow(scale, -0.35f) : 1.0f;
                const float trim = level(sfx);
                for (int i = 0; i < count; i++) {
                    Layer& l = layers[i];
                    l.f0 *= scale;
                    l.f1 *= scale;
                    l.f2 *= scale;
                    if (l.kind == Kind::Noise || l.kind == Kind::Grit) {
                        l.hip *= scale;
                    }
                    if (l.kind == Kind::Voice) {
                        float shift = std::sqrt(scale);
                        for (int k = 0; k < 3; k++) {
                            l.formant[k] *= shift;
                            l.formantTo[k] *= shift;
                        }
                    }
                    l.delay *= time;
                    l.duration *= time;
                    l.attack *= time;
                    l.release *= time;
                    l.decay /= time;
                    spawn(l, gain * trim, pan, air, sendAdd);
                }
            }

            // Ears in the world. No listener yet: the sound stays centred and full volume (the UI, and tests).
            void place(Sfx sfx, const glm::dvec3& position, float volume, float pitch) {
                float gain = volume;
                float pan = 0.0f;
                float air = 1.0f;
                float sendAdd = 0.0f;
                if (listenerSet) {
                    glm::vec3 offset(position - listener);
                    float distance = glm::length(offset);
                    if (distance > MaxDistance) {
                        return;
                    }
                    if (isStep(sfx)) {
                        if (distance > StepDistance) {
                            return;
                        }
                        int busy = 0;
                        for (const Voice& voice : voices) {
                            busy += voice.on ? 1 : 0;
                        }
                        if (busy >= StepVoices) {
                            return;
                        }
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
                        // Right beside us a sound is in both ears; it pans as it moves off.
                        pan = std::clamp(glm::dot(dir, right), -1.0f, 1.0f) * std::min(1.0f, distance / 1.5f);
                        // A little quieter behind the head than in front of it.
                        glm::vec3 forward = listenerForward;
                        float forwardLength = glm::length(forward);
                        if (forwardLength > 0.001f) {
                            gain *= 0.76f + 0.24f * std::clamp(glm::dot(dir, forward / forwardLength), -1.0f, 1.0f);
                        }
                    }
                    // Far sounds lose their top, the way air eats it, and are more echo than sound.
                    air = onePole(16000.0f * std::pow(2000.0f / 16000.0f, distance / MaxDistance));
                    sendAdd = 0.3f * distance / MaxDistance;
                }
                play(sfx, gain, pan, pitch, air, sendAdd);
            }

            // Heard for kilometers (Audio::playFar).
            void placeFar(Sfx sfx, const glm::dvec3& position, float volume, float pitch) {
                float gain = volume;
                float pan = 0.0f;
                float air = 1.0f;
                float sendAdd = 0.0f;
                if (listenerSet) {
                    const glm::vec3 offset(position - listener);
                    const float distance = glm::length(offset);
                    gain *= 1.0f / (1.0f + distance / 900.0f);
                    if (distance > 0.05f) {
                        const float rightLength = glm::length(listenerRight);
                        const glm::vec3 right = rightLength > 0.001f ? listenerRight / rightLength : listenerRight;
                        // Never all in one ear: it comes from a whole side of the sky.
                        pan = std::clamp(glm::dot(offset / distance, right), -1.0f, 1.0f) * 0.6f;
                    }
                    air = onePole(9000.0f * std::pow(500.0f / 9000.0f, std::min(1.0f, distance / 5000.0f)));
                    sendAdd = 0.25f;
                }
                play(sfx, gain, pan, pitch, air, sendAdd);
            }

            // The countryside, by itself: birds by day, crickets and an owl by night, drips in a cave.
            void natureEvents(float dt) {
                if (!natureOn || silent()) {
                    return;
                }
                const float light = daylight();
                const float outside = (1.0f - underground) * (1.0f - wetMix);
                const float dry = (1.0f - rainGain) * (1.0f - rainGain);
                // Most birds at dawn, and again before dusk.
                const float dawn = std::exp(-std::pow((day - 0.28f) / 0.05f, 2.0f)) + 0.6f * std::exp(-std::pow((day - 0.72f) / 0.05f, 2.0f));
                const float birds = light * outside * dry * (0.45f + dawn);
                birdIn -= dt * std::max(birds, 0.0f);
                if (birds > 0.05f && birdIn <= 0.0f) {
                    birdIn = range(2.5f, 8.0f);
                    bird(std::min(1.0f, birds));
                }
                const float night = (1.0f - light) * outside * dry;
                owlIn -= dt;
                if (owlIn <= 0.0f) {
                    owlIn = range(25.0f, 70.0f);
                    if (night > 0.5f) {
                        owl();
                    }
                }
                dripIn -= dt;
                if (underground > 0.6f && !underwater && dripIn <= 0.0f) {
                    dripIn = range(1.4f, 4.5f);
                    float f = range(900.0f, 1700.0f);
                    Layer d = tone(0.06f, range(0.05f, 0.09f), f, f * 1.6f);
                    d.attack = 0.001f;
                    d.decay = 55.0f;
                    d.send = 0.9f;
                    spawn(d, underground, range(-0.8f, 0.8f), 1.0f, 0.0f, Nature);
                }
            }

            void bird(float level) {
                float pan = range(-0.85f, 0.85f);
                float gain = range(0.05f, 0.1f) * level;
                float p = range(0.9f, 1.15f);
                float air = onePole(range(6000.0f, 14000.0f));
                int kind = pick(day < 0.4f ? 4 : 3);
                float t = 0.0f;
                if (kind == 0) {
                    // A warble: quick notes wandering about, each sliding a little.
                    int notes = 4 + pick(5);
                    for (int i = 0; i < notes; i++) {
                        float f = range(2600.0f, 4600.0f) * p;
                        Layer l = tone(range(0.05f, 0.09f), range(0.6f, 1.0f), f, f * range(0.75f, 1.1f));
                        l.f1 = f * range(1.05f, 1.2f);
                        l.bend = 0.3f;
                        l.attack = 0.006f;
                        l.release = 0.02f;
                        l.delay = t;
                        l.send = 0.45f;
                        spawn(l, gain, pan, air, 0.0f, Nature);
                        t += l.duration + range(0.02f, 0.06f);
                    }
                } else if (kind == 1) {
                    // "Tea-cher, tea-cher": high then low, two to four times.
                    int reps = 2 + pick(3);
                    for (int i = 0; i < reps; i++) {
                        Layer hi = tone(0.11f, 1.0f, 4200.0f * p, 4000.0f * p);
                        hi.attack = 0.008f;
                        hi.release = 0.03f;
                        hi.delay = t;
                        hi.send = 0.45f;
                        spawn(hi, gain, pan, air, 0.0f, Nature);
                        Layer lo = tone(0.12f, 0.9f, 3200.0f * p, 3050.0f * p);
                        lo.attack = 0.008f;
                        lo.release = 0.03f;
                        lo.delay = t + 0.15f;
                        lo.send = 0.45f;
                        spawn(lo, gain, pan, air, 0.0f, Nature);
                        t += 0.36f;
                    }
                } else if (kind == 2) {
                    // A trill: one note shivering.
                    float f = range(3800.0f, 4400.0f) * p;
                    Layer l = tone(range(0.5f, 0.9f), 0.8f, f, f * 0.9f);
                    l.attack = 0.05f;
                    l.release = 0.1f;
                    l.flutter = 1.0f;
                    l.flutterRate = range(22.0f, 28.0f);
                    l.send = 0.45f;
                    spawn(l, gain, pan, air, 0.0f, Nature);
                } else {
                    // A wood pigeon in the morning: "hoo-HOO-hoo, hoo-hoo", low and soft.
                    const float at[5] = {0.0f, 0.35f, 0.75f, 1.25f, 1.55f};
                    const float len[5] = {0.22f, 0.3f, 0.2f, 0.2f, 0.22f};
                    const float up[5] = {1.0f, 1.08f, 1.0f, 1.0f, 0.97f};
                    float f = range(480.0f, 560.0f);
                    for (int i = 0; i < 5; i++) {
                        Layer l = tone(len[i], 0.9f, f * up[i], f * up[i] * 0.97f);
                        l.attack = 0.04f;
                        l.release = 0.08f;
                        l.harmonic = 0.1f;
                        l.delay = at[i];
                        l.send = 0.5f;
                        spawn(l, gain * 0.9f, pan, 1.0f, 0.0f, Nature);
                    }
                }
            }

            void owl() {
                // "Hoo... hoo-hoo-hooo."
                const float at[4] = {0.0f, 0.9f, 1.15f, 1.4f};
                const float len[4] = {0.35f, 0.18f, 0.18f, 0.55f};
                float f = range(340.0f, 390.0f);
                float pan = range(-0.8f, 0.8f);
                for (int i = 0; i < 4; i++) {
                    Layer l = tone(len[i], 1.0f, f, i == 3 ? f * 0.94f : f);
                    l.attack = 0.05f;
                    l.release = 0.12f;
                    l.harmonic = 0.15f;
                    l.vibrato = 0.006f;
                    l.delay = at[i];
                    l.send = 0.6f;
                    spawn(l, 0.06f, pan, 1.0f, 0.0f, Nature);
                }
            }

            static float midiHz(float midi) {
                return 440.0f * std::pow(2.0f, (midi - 69.0f) / 12.0f);
            }

            void addNote(float time, float midi, float gain, uint8_t instrument) {
                if (music.count < Score::MaxNotes) {
                    Note& note = music.notes[music.count++];
                    note.time = time;
                    note.midi = midi;
                    note.gain = gain;
                    note.instrument = instrument;
                }
            }

            // Sixteen bars: a bass note under each chord, the chord broken softly on keys, and a
            // pentatonic tune on a kalimba over it that rests now and then. Major by day; minor at night
            // and under ground, and slower there.
            void composePiece() {
                static const int majorScale[7] = {0, 2, 4, 5, 7, 9, 11};
                static const int minorScale[7] = {0, 2, 3, 5, 7, 8, 10};
                static const int majorPenta[5] = {0, 2, 4, 7, 9};
                static const int minorPenta[5] = {0, 3, 5, 7, 10};
                static const int majorProgressions[6][4] = {{0, 4, 5, 3}, {0, 3, 5, 4}, {5, 3, 0, 4}, {0, 5, 3, 4}, {3, 0, 4, 5}, {0, 2, 3, 0}};
                static const int minorProgressions[4][4] = {{0, 5, 2, 6}, {0, 3, 5, 4}, {0, 6, 5, 6}, {0, 5, 3, 4}};
                static const int tonics[5] = {60, 62, 65, 57, 55};
                static const float rhythms[6][6] = {
                    {0.0f, 1.0f, 2.0f, -1.0f}, {0.0f, 1.5f, 2.0f, 3.0f, -1.0f}, {0.0f, 2.0f, 3.0f, -1.0f},
                    {0.5f, 1.0f, 2.0f, -1.0f}, {0.0f, 2.0f, -1.0f}, {0.0f, 0.5f, 1.0f, 2.0f, 3.0f, -1.0f}};
                music.count = 0;
                music.next = 0;
                music.clock = 0.0f;
                const bool cave = underground > 0.5f;
                const bool minor = cave || daylight() < 0.5f;
                const int* scale = minor ? minorScale : majorScale;
                const int* penta = minor ? minorPenta : majorPenta;
                const int* progression = minor ? minorProgressions[pick(4)] : majorProgressions[pick(6)];
                const int tonic = tonics[pick(5)];
                const float bpm = cave ? range(54.0f, 60.0f) : minor ? range(60.0f, 68.0f) : range(68.0f, 78.0f);
                const float beat = 60.0f / bpm;
                const int arp = pick(3);
                // The tune's notes: the pentatonic from a fourth above the tonic to two octaves up.
                int tune[16];
                int tuneCount = 0;
                for (int octave = 0; octave < 3 && tuneCount < 16; octave++) {
                    for (int i = 0; i < 5 && tuneCount < 16; i++) {
                        int midi = tonic + 12 * octave + penta[i];
                        if (midi >= tonic + 5 && midi <= tonic + 27) {
                            tune[tuneCount++] = midi;
                        }
                    }
                }
                int at = 3 + pick(3);
                const float start = 0.5f;
                for (int bar = 0; bar < 16; bar++) {
                    const int degree = progression[(bar / 2) % 4];
                    int chord[3];
                    for (int j = 0; j < 3; j++) {
                        int k = degree + 2 * j;
                        chord[j] = scale[k % 7] + 12 * (k / 7);
                    }
                    const float barStart = start + static_cast<float>(bar) * 4.0f * beat;
                    if (bar % 2 == 0) {
                        int bass = tonic - 12 + chord[0];
                        while (bass > tonic - 5) bass -= 12;
                        addNote(barStart, static_cast<float>(bass), 0.42f, Bass);
                    }
                    static const float arpBeats[3][4] = {{0.0f, 1.0f, 2.0f, 3.0f}, {0.0f, 1.5f, 3.0f, -1.0f}, {0.0f, 2.0f, 2.5f, -1.0f}};
                    static const int arpTones[3][4] = {{0, 1, 2, 1}, {0, 2, 1, 0}, {0, 2, 1, 0}};
                    for (int j = 0; j < 4; j++) {
                        float b = arpBeats[arp][j];
                        if (b < 0.0f) break;
                        int midi = tonic + chord[arpTones[arp][j]];
                        if (midi > tonic + 14) midi -= 12;
                        addNote(barStart + b * beat + range(-0.01f, 0.01f), static_cast<float>(midi), range(0.19f, 0.24f), Keys);
                    }
                    // Two bars of only the chords first; then the tune, resting a bar now and then.
                    if (bar < 2 || (bar % 4 != 3 && unit() < 0.22f)) {
                        continue;
                    }
                    const float* rhythm = bar % 4 == 3 ? rhythms[4] : rhythms[pick(6)];
                    for (int j = 0; j < 6 && rhythm[j] >= 0.0f; j++) {
                        const float b = rhythm[j];
                        const bool strong = std::fmod(b, 2.0f) < 0.01f;
                        if (strong) {
                            // On the strong beats, the nearest note of the chord.
                            int best = at;
                            int bestDistance = 99;
                            for (int s = std::max(0, at - 3); s <= std::min(tuneCount - 1, at + 3); s++) {
                                int pc = ((tune[s] - tonic) % 12 + 12) % 12;
                                bool inChord = pc == chord[0] % 12 || pc == chord[1] % 12 || pc == chord[2] % 12;
                                if (inChord && std::abs(s - at) < bestDistance) {
                                    best = s;
                                    bestDistance = std::abs(s - at);
                                }
                            }
                            at = best;
                        } else {
                            static const int steps[6] = {-2, -1, -1, 1, 1, 2};
                            at = std::clamp(at + steps[pick(6)], 0, tuneCount - 1);
                        }
                        addNote(barStart + b * beat + range(-0.012f, 0.012f), static_cast<float>(tune[at]), (strong ? 0.3f : 0.24f) * range(0.9f, 1.0f), Bell);
                    }
                }
                const float end = start + 16.0f * 4.0f * beat;
                addNote(end, static_cast<float>(tonic - 12), 0.4f, Bass);
                addNote(end, static_cast<float>(tonic), 0.2f, Keys);
                addNote(end + 0.02f, static_cast<float>(tonic + 7), 0.18f, Keys);
                addNote(end + 0.04f, static_cast<float>(tonic + 12), 0.24f, Bell);
                std::sort(music.notes, music.notes + music.count, [](const Note& a, const Note& b) { return a.time < b.time; });
                music.end = end + 5.0f;
            }

            void playNote(const Note& note, float delay) {
                const float hz = midiHz(note.midi);
                Layer l = tone(2.4f, note.gain, hz, hz);
                l.delay = delay;
                float pan = 0.0f;
                if (note.instrument == Bell) {
                    // A kalimba: a bright touch that settles into a pure tone.
                    l.attack = 0.003f;
                    l.decay = 1.9f;
                    l.release = 0.4f;
                    l.index = 1.3f;
                    l.indexDecay = 9.0f;
                    l.harmonic = 0.1f;
                    l.ratio2 = 4.0f;
                    l.harmonicDecay = 14.0f;
                    l.send = 0.42f;
                    pan = range(-0.35f, 0.35f);
                } else if (note.instrument == Keys) {
                    // Soft electric-piano keys.
                    l.duration = 3.2f;
                    l.attack = 0.008f;
                    l.decay = 1.1f;
                    l.release = 0.6f;
                    l.index = 0.9f;
                    l.indexDecay = 3.5f;
                    l.harmonic = 0.1f;
                    l.ratio2 = 2.0f;
                    l.harmonicDecay = 2.0f;
                    l.send = 0.45f;
                    pan = range(-0.25f, 0.25f);
                } else {
                    l.duration = 4.0f;
                    l.attack = 0.02f;
                    l.decay = 0.55f;
                    l.release = 0.8f;
                    l.index = 0.5f;
                    l.indexDecay = 2.0f;
                    l.harmonic = 0.25f;
                    l.ratio2 = 2.0f;
                    l.harmonicDecay = 1.2f;
                    l.send = 0.25f;
                }
                spawn(l, 1.0f, pan, 1.0f, 0.0f, Music);
            }

            void musicEvents(float dt) {
                if (!musicOn || silent()) {
                    if (music.playing) {
                        music.playing = false;
                        music.wait = range(20.0f, 40.0f);
                    }
                    return;
                }
                if (!music.playing) {
                    music.wait -= dt;
                    if (music.wait <= 0.0f) {
                        composePiece();
                        music.playing = true;
                    }
                    return;
                }
                music.clock += dt;
                while (music.next < music.count && music.notes[music.next].time <= music.clock + dt) {
                    const Note& note = music.notes[music.next++];
                    playNote(note, std::max(0.0f, note.time - music.clock));
                }
                if (music.clock > music.end) {
                    music.playing = false;
                    music.wait = range(90.0f, 210.0f);
                }
            }

            void render(int16_t* destination, int frames) {
                Lock::Guard guard(lock);
                if (silent() || frames <= 0) {
                    std::fill(destination, destination + std::max(frames, 0) * Channels, static_cast<int16_t>(0));
                    return;
                }
                for (int done = 0; done < frames; done += Block) {
                    int n = std::min(Block, frames - done);
                    renderBlock(destination + done * Channels, n);
                }
                if (capturing && captured.size() < static_cast<size_t>(Rate * Channels * 10)) {
                    captured.insert(captured.end(), destination, destination + frames * Channels);
                }
                if (muted) {
                    std::fill(destination, destination + frames * Channels, static_cast<int16_t>(0));
                }
            }

            void renderBlock(int16_t* destination, int n) {
                const float dt = static_cast<float>(n) * Dt;
                clock += dt;
                // Everything that drifts is eased per block, so a change of weather or place is never a jump.
                const float follow = 1.0f - std::exp(-dt * 6.0f);
                const float slow = 1.0f - std::exp(-dt * 1.2f);
                rainGain += (rainTarget - rainGain) * follow;
                stormGain += (stormTarget - stormGain) * follow;
                swimGain += (swimTarget - swimGain) * follow;
                rushGain += (rushTarget - rushGain) * (1.0f - std::exp(-dt * 3.0f));
                wetMix += ((underwater ? 1.0f : 0.0f) - wetMix) * follow;
                underground += (undergroundTarget - underground) * slow;
                masterGain += (std::pow(volumeTarget, 1.7f) - masterGain) * follow;
                busGain[Nature] += ((natureOn ? 1.0f : 0.0f) - busGain[Nature]) * follow;
                // The music sits well under everything else: something to notice, not to listen past.
                busGain[Music] += ((musicOn ? 0.17f : 0.0f) - busGain[Music]) * follow;
                const float light = daylight();
                const float outside = (1.0f - underground) * (1.0f - wetMix);
                const float nature = busGain[Nature];

                // The echo: a little air outdoors, a big dark hall underground, a murky one under water.
                float seconds = 0.9f + 2.0f * underground;
                float dampHz = 5200.0f - 2200.0f * underground;
                float wetReturn = 0.16f + 0.34f * underground;
                seconds += (1.6f - seconds) * wetMix;
                dampHz += (900.0f - dampHz) * wetMix;
                wetReturn += (0.42f - wetReturn) * wetMix;
                reverb.tune(seconds, dampHz);
                reverbReturn = wetReturn;

                natureEvents(dt);
                musicEvents(dt);

                // Drops in the rain, and the odd bubble under the surface.
                dropletIn -= dt;
                if (rainGain > 0.08f && dropletIn <= 0.0f) {
                    dropletIn = (0.05f + 0.22f * unit()) / std::max(rainGain, 0.25f);
                    float roof = 1.0f - 0.7f * underground;
                    if (unit() < 0.8f) {
                        Layer drop = noise(0.035f, 0.1f * rainGain * roof, range(2200.0f, 4800.0f) * roof, 1500.0f * roof, Pass::Band, 3.0f);
                        drop.attack = 0.001f;
                        drop.decay = 90.0f;
                        spawn(drop, 1.0f, range(-0.8f, 0.8f), 1.0f, 0.05f);
                    } else {
                        float f = range(1100.0f, 1800.0f) * roof;
                        Layer plip = tone(0.04f, 0.05f * rainGain * roof, f, f * 2.0f);
                        plip.attack = 0.001f;
                        plip.decay = 70.0f;
                        spawn(plip, 1.0f, range(-0.8f, 0.8f), 1.0f, 0.05f);
                    }
                }
                // The heart: "lub-dub", from some 60 beats a minute up to a hundred.
                pulseGain += (pulseTarget - pulseGain) * follow;
                if (pulseGain > 0.03f) {
                    pulseIn -= dt;
                    if (pulseIn <= 0.0f) {
                        pulseIn = 1.0f - 0.4f * pulseGain;
                        const float loud = 0.3f + 0.5f * pulseGain;
                        Layer lub = tone(0.13f, 0.6f * loud, 92.0f, 54.0f);
                        lub.attack = 0.004f;
                        lub.decay = 16.0f;
                        spawn(lub, 1.0f, 0.0f, 1.0f, 0.0f);
                        Layer dub = tone(0.11f, 0.42f * loud, 108.0f, 62.0f);
                        dub.attack = 0.004f;
                        dub.decay = 20.0f;
                        dub.delay = 0.17f;
                        spawn(dub, 1.0f, 0.0f, 1.0f, 0.0f);
                    }
                } else {
                    pulseIn = 0.0f;
                }
                bubbleIn -= dt;
                if (underwater && bubbleIn <= 0.0f) {
                    bubbleIn = 0.45f + 0.7f * unit();
                    spawn(bubble(0.0f, 0.1f, range(380.0f, 620.0f), 0.1f), 1.0f, range(-0.3f, 0.3f), 1.0f, 0.1f);
                }
                // A bubble now and then while we are moving through the water. Quiet, and high, so it is not a hit.
                if (swimGain > 0.35f) {
                    swimPop -= dt;
                    if (swimPop <= 0.0f) {
                        swimPop = (0.16f + 0.40f * unit()) / std::max(swimGain, 0.45f);
                        spawn(bubble(0.0f, 0.05f * swimGain, range(280.0f, 460.0f), 0.07f), 1.0f, range(-0.35f, 0.35f), 1.0f, 0.05f);
                    }
                }

                // Wind: a slow wander of gusts, quieter at night, more in the rain, none in a cave.
                gustIn -= dt;
                if (gustIn <= 0.0f) {
                    gustIn = range(1.5f, 5.5f);
                    gustTarget = unit();
                }
                gust += (gustTarget - gust) * (1.0f - std::exp(-dt * 0.6f));
                const float windLevel = nature * outside * (0.012f + 0.006f * light + 0.03f * rainGain + 0.05f * stormGain) * (0.5f + 0.5f * gust);
                windL.set(260.0f + 380.0f * gust, 0.6f);
                windR.set(290.0f + 360.0f * gust, 0.6f);
                // The faster, the louder and the higher; it wavers a little with the gusts.
                const float rushLevel = rushGain * std::sqrt(rushGain) * (1.0f - wetMix) * (0.85f + 0.15f * gust) * 0.22f;
                rushL.set(280.0f + 820.0f * rushGain, 0.5f);
                rushR.set(310.0f + 780.0f * rushGain, 0.5f);
                const float roofCut = 5200.0f - 4400.0f * underground;
                rainLowL.set(roofCut, 0.6f);
                rainLowR.set(roofCut * 0.92f, 0.6f);
                rainHighL.set(380.0f, 0.707f);
                rainHighR.set(420.0f, 0.707f);
                const float rainLevel = rainGain * 0.085f * (1.0f + 0.4f * stormGain) * (1.0f - 0.45f * underground);
                rumble.set(140.0f, 0.707f);
                const float rumbleLevel = nature * underground * (1.0f - wetMix) * 0.018f + wetMix * 0.04f;
                const float chirp = nature * (1.0f - light) * outside * (1.0f - rainGain) * 0.011f;
                const float waterCut = 16000.0f - (16000.0f - 520.0f) * wetMix;
                waterL.set(waterCut, 0.8f);
                waterR.set(waterCut, 0.8f);
                const float swimBodyCoef = onePole(520.0f);
                const float swimHipCoef = onePole(110.0f);
                const float swimSheenCoef = onePole(1600.0f);

                float dryL[Block] = {};
                float dryR[Block] = {};
                float wet[Block] = {};
                float mono[Block];
                for (Voice& voice : voices) {
                    if (!voice.on) {
                        continue;
                    }
                    std::fill(mono, mono + n, 0.0f);
                    voice.render(mono, n);
                    const float bus = busGain[voice.bus];
                    const float l = voice.left * bus;
                    const float r = voice.right * bus;
                    const float s = voice.send * bus;
                    for (int i = 0; i < n; i++) {
                        voice.airState += voice.air * (mono[i] - voice.airState);
                        const float x = voice.airState;
                        dryL[i] += x * l;
                        dryR[i] += x * r;
                        wet[i] += x * s;
                    }
                }

                const float trim = 1.0f - 0.25f * wetMix;
                for (int i = 0; i < n; i++) {
                    float left = dryL[i];
                    float right = dryR[i];
                    if (windLevel > 0.0005f) {
                        left += windL.bandpass(windPinkL.next(white(rng))) * windLevel * 3.0f;
                        right += windR.bandpass(windPinkR.next(white(rng))) * windLevel * 3.0f;
                    }
                    if (rushLevel > 0.0005f) {
                        left += rushL.bandpass(rushPinkL.next(white(rng))) * rushLevel;
                        right += rushR.bandpass(rushPinkR.next(white(rng))) * rushLevel;
                    }
                    if (rainLevel > 0.0005f) {
                        left += rainHighL.highpass(rainLowL.lowpass(rainPinkL.next(white(rng)))) * rainLevel;
                        right += rainHighR.highpass(rainLowR.lowpass(rainPinkR.next(white(rng)))) * rainLevel;
                    }
                    if (rumbleLevel > 0.0005f) {
                        rumbleBrown = 0.985f * rumbleBrown + 0.08f * white(rng);
                        float hum = rumble.lowpass(rumbleBrown) * rumbleLevel * 2.0f;
                        left += hum;
                        right += hum;
                    }
                    if (chirp > 0.0002f) {
                        for (Cricket& c : crickets) {
                            c.clock += Dt;
                            if (c.clock >= c.period) {
                                c.clock -= c.period;
                            }
                            const int pulse = static_cast<int>(c.clock / 0.032f);
                            float gate = 0.0f;
                            if (pulse < c.pulses) {
                                const float inPulse = c.clock - static_cast<float>(pulse) * 0.032f;
                                if (inPulse < 0.018f) {
                                    gate = sine(inPulse / 0.036f);
                                }
                            }
                            c.phase += c.freq * Dt;
                            if (c.phase >= 1.0f) c.phase -= 1.0f;
                            if (gate > 0.0f) {
                                float y = sine(c.phase) * gate * chirp * c.gain;
                                left += y * (0.5f - 0.5f * c.pan);
                                right += y * (0.5f + 0.5f * c.pan);
                                wet[i] += y * 0.3f;
                            }
                        }
                    }
                    if (swimGain > 0.004f) {
                        float w = white(rng);
                        // Two slow laps, so the water around the body is not a steady hiss.
                        swimLap += TwoPi * 0.85f * Dt;
                        if (swimLap > TwoPi) {
                            swimLap -= TwoPi;
                        }
                        float lap = 0.68f + 0.32f * std::sin(swimLap);
                        float lap2 = 0.80f + 0.20f * std::sin(swimLap * 2.3f + 0.7f);
                        swimLow += swimBodyCoef * (w - swimLow);
                        swimHigh += swimHipCoef * (w - swimHigh);
                        swimSheen += swimSheenCoef * (w - swimSheen);
                        float body = swimLow - swimHigh;
                        float sheen = w - swimSheen;
                        float wash = swimGain * lap * (0.075f * body + 0.012f * sheen * lap2);
                        left += wash;
                        right += wash * 0.9f;
                    }
                    float echoL, echoR;
                    reverb.process(wet[i], echoL, echoR);
                    left += echoL * reverbReturn;
                    right += echoR * reverbReturn;
                    // Under water everything is muffled.
                    if (wetMix > 0.001f) {
                        left = waterL.lowpass(left);
                        right = waterR.lowpass(right);
                    }
                    left *= masterGain * trim;
                    right *= masterGain * trim;
                    // DC off, then a limiter that rides the peaks down instead of clipping them.
                    dcOutL = left - dcInL + 0.9995f * dcOutL;
                    dcInL = left;
                    dcOutR = right - dcInR + 0.9995f * dcOutR;
                    dcInR = right;
                    left = dcOutL;
                    right = dcOutR;
                    const float peak = std::max(std::fabs(left), std::fabs(right));
                    limit += (peak > limit ? 0.35f : 0.00012f) * (peak - limit);
                    const float threshold = 0.55f;
                    const float squeeze = limit > threshold ? threshold / limit : 1.0f;
                    left *= squeeze;
                    right *= squeeze;
                    left = std::clamp(left, -3.0f, 3.0f);
                    right = std::clamp(right, -3.0f, 3.0f);
                    left = left * (27.0f + left * left) / (27.0f + 9.0f * left * left);
                    right = right * (27.0f + right * right) / (27.0f + 9.0f * right * right);
                    destination[i * 2] = static_cast<int16_t>(std::clamp(left, -1.0f, 1.0f) * 30000.0f);
                    destination[i * 2 + 1] = static_cast<int16_t>(std::clamp(right, -1.0f, 1.0f) * 30000.0f);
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

    void Audio::setListener(const glm::dvec3& position, const glm::vec3& forward, const glm::vec3& right) {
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

    void Audio::setStorm(float storm) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.stormTarget = std::clamp(storm, 0.0f, 1.0f);
    }

    void Audio::setEnvironment(float day, float underground) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.day = day - std::floor(day);
        mix.undergroundTarget = std::clamp(underground, 0.0f, 1.0f);
    }

    void Audio::setSwim(float amount) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.swimTarget = std::clamp(amount, 0.0f, 1.0f);
    }

    void Audio::setRush(float amount) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.rushTarget = std::clamp(amount, 0.0f, 1.0f);
    }

    void Audio::setPulse(float danger) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.pulseTarget = std::clamp(danger, 0.0f, 1.0f);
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
            mix.rushGain = 0.0f;
            mix.rushTarget = 0.0f;
            mix.pulseGain = 0.0f;
            mix.pulseTarget = 0.0f;
            mix.swimLow = 0.0f;
            mix.swimHigh = 0.0f;
            mix.swimSheen = 0.0f;
        }
    }

    void Audio::setCapture(bool on) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.capturing = on && mix.audible;
        mix.captured.clear();
    }

    bool Audio::capturing() {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        return mix.capturing;
    }

    void Audio::takeCaptured(std::vector<int16_t>& samples) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        samples.insert(samples.end(), mix.captured.begin(), mix.captured.end());
        mix.captured.clear();
    }

    int Audio::sampleRate() {
        return Rate;
    }

    bool Audio::muted() {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        return mix.muted;
    }

    void Audio::setVolume(float volume) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.volumeTarget = std::clamp(volume, 0.0f, 1.0f);
    }

    float Audio::volume() {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        return mix.volumeTarget;
    }

    void Audio::setMusic(bool on) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.musicOn = on;
    }

    bool Audio::music() {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        return mix.musicOn;
    }

    void Audio::setNature(bool on) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.natureOn = on;
    }

    bool Audio::nature() {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        return mix.natureOn;
    }

    void Audio::play(Sfx sfx, const glm::dvec3& position, float volume, float pitch) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.place(sfx, position, volume, pitch);
    }

    void Audio::playFar(Sfx sfx, const glm::dvec3& position, float volume, float pitch) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        mix.placeFar(sfx, position, volume, pitch);
    }

    void Audio::playUi(Sfx sfx, float volume, float pitch, float pan) {
        Mixer& mix = mixer();
        Lock::Guard guard(mix.lock);
        // Not placed in the world, so the camera distance does not thin it out.
        mix.play(sfx, volume, pan, pitch, 1.0f, 0.0f);
    }

#ifdef TOMULO_AUDIO_TEST
    Mixer& audioTestMixer() {
        return mixer();
    }
#endif
}

#ifdef TOMULO_AUDIO_TEST
#include <cstdlib>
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
    double energy = 0.0;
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
        if (i >= 2) {
            double d = static_cast<double>(value - samples[i - 2]);
            diff += d < 0.0 ? -d : d;
        }
    }
    stats.rms = std::sqrt(sum / static_cast<double>(samples.size()));
    // As loud as a second of sound would be, however long the clip: the energy, not the average.
    stats.energy = std::sqrt(sum / (44100.0 * 2.0));
    stats.bright = diff / static_cast<double>(samples.size());
    return stats;
}

// Renders every effect to its own file (and a run of them all) so they can be listened to, and checks
// levels, distance, the underwater muffle, mute, and that the beds and music make sound at all.
// Usage: audio_test [folder for the wav files]
int main(int argc, char** argv) {
    using Tomulo::Audio;
    using Tomulo::Sfx;
    std::string folder = argc > 1 ? argv[1] : ".";
    auto& mix = Tomulo::audioTestMixer();
    // Mix straight into memory: this build does not open a device. The beds and music stay off
    // while the effects are measured.
    mix.audible = true;
    Audio::setNature(false);
    Audio::setMusic(false);
    Audio::setVolume(1.0f);
    std::vector<int16_t> settle(static_cast<size_t>(4410) * 2);
    mix.render(settle.data(), 4410);
    const char* names[] = {
        "dig-soil", "dig-clay", "dig-rock", "dig-water", "place", "dump", "dull", "step-grass", "step-soil", "step-clay", "step-sand", "step-gravel", "step-rock", "step-snow", "step-ice",
        "step-wood", "step-water", "jump", "land",
        "splash", "stroke", "chop", "tree", "build", "remove", "ui", "deny", "cluck", "squawk", "moo", "bellow",
        "ram", "bleat", "howl", "growl", "neigh", "oink", "squeal", "whistle", "whale", "hiss", "quack", "caw",
        "croak", "cry", "wings", "roar", "swing", "twang", "thunk", "hit", "chime", "eat", "crackle", "thunder", "thunder-roll", "hoot", "screech", "fanfare"};
    static_assert(sizeof(names) / sizeof(names[0]) == static_cast<size_t>(Tomulo::SfxCount), "a name for every effect");
    bool ok = true;
    const int frames = 44100 * 4;
    std::vector<int16_t> clip(static_cast<size_t>(frames) * 2);
    std::vector<int16_t> demo;
    ClipStats soil{};
    ClipStats rock{};
    for (int i = 0; i < Tomulo::SfxCount; i++) {
        const Sfx sfx = static_cast<Sfx>(i);
        // (Thunder goes on for longer than the others, and must not ring on into what is tested next.)
        const int length = sfx == Sfx::Thunder || sfx == Sfx::ThunderRoll ? frames * 3 : frames;
        clip.assign(static_cast<size_t>(length) * 2, static_cast<int16_t>(0));
        Audio::playUi(sfx, 1.0f);
        mix.render(clip.data(), length);
        ClipStats stats = measure(clip);
        // Trim the silence at the end for the files.
        size_t last = 0;
        for (size_t s = 0; s < clip.size(); s++) {
            if (clip[s] > 40 || clip[s] < -40) last = s;
        }
        std::vector<int16_t> trimmed(clip.begin(), clip.begin() + static_cast<long>(std::min(clip.size(), (last / 2 + 4410) * 2)));
        writeWav(folder + "/sfx-" + names[i] + ".wav", trimmed);
        std::cout << names[i] << " peak " << stats.peak << " level " << static_cast<int>(stats.energy)
                  << " bright " << static_cast<int>(stats.bright) << " length " << trimmed.size() / 2 / 441 << "cs" << std::endl;
        if (stats.peak < 800 || stats.peak > 30000) {
            std::cout << "  FAIL range" << std::endl;
            ok = false;
        }
        if (sfx == Sfx::DigSoil) soil = stats;
        if (sfx == Sfx::DigRock) rock = stats;
        demo.insert(demo.end(), trimmed.begin(), trimmed.end());
    }
    if (!(rock.bright > soil.bright)) {
        std::cout << "FAIL rock should be brighter than soil" << std::endl;
        ok = false;
    }
    writeWav(folder + "/sfx-all.wav", demo);
    clip.assign(static_cast<size_t>(frames) * 2, static_cast<int16_t>(0));

    // Walking on every ground, as the game plays it: two seconds each crouched, walking and sprinting, a file a ground and
    // all of them in one. A harder pace must be louder, and no two steps the same.
    {
        const float paces[] = {0.45f, 1.0f, 1.6f};
        std::vector<int16_t> walks;
        std::vector<int16_t> slice(static_cast<size_t>(441) * 2);
        for (int ground = static_cast<int>(Sfx::StepGrass); ground <= static_cast<int>(Sfx::StepWater); ground++) {
            const Sfx sfx = static_cast<Sfx>(ground);
            std::vector<int16_t> walk;
            double loud[3] = {};
            for (int p = 0; p < 3; p++) {
                // One stride (two steps) every 2.4 m, at 4 m/s for a walk.
                const float pace = paces[p];
                const float spacing = 1.2f / (4.0f * pace);
                const float volume = 0.3f * std::pow(pace, 0.6f);
                std::vector<int16_t> part;
                float next = 0.0f;
                bool left = false;
                for (int cs = 0; cs < 200; cs++) {
                    if (static_cast<float>(cs) * 0.01f >= next) {
                        Audio::playUi(sfx, volume, pace, left ? -0.12f : 0.12f);
                        left = !left;
                        next += spacing;
                    }
                    mix.render(slice.data(), 441);
                    part.insert(part.end(), slice.begin(), slice.end());
                }
                // What one step puts out, however many a second there are.
                loud[p] = measure(part).rms * std::sqrt(static_cast<double>(spacing));
                walk.insert(walk.end(), part.begin(), part.end());
            }
            std::cout << names[ground] << " a step crouched " << static_cast<int>(loud[0]) << " walking " << static_cast<int>(loud[1])
                      << " sprinting " << static_cast<int>(loud[2]) << std::endl;
            if (!(loud[0] < loud[1] && loud[1] < loud[2])) {
                std::cout << "  FAIL a harder pace should be louder" << std::endl;
                ok = false;
            }
            writeWav(folder + "/walk-" + (names[ground] + 5) + ".wav", walk);
            walks.insert(walks.end(), walk.begin(), walk.end());
        }
        writeWav(folder + "/walk-all.wav", walks);
        std::vector<int16_t> first(static_cast<size_t>(11025) * 2);
        std::vector<int16_t> again(first.size());
        Audio::playUi(Sfx::StepGrass, 1.0f);
        mix.render(first.data(), 11025);
        Audio::playUi(Sfx::StepGrass, 1.0f);
        mix.render(again.data(), 11025);
        if (first == again) {
            std::cout << "FAIL two steps the same" << std::endl;
            ok = false;
        }
    }

    Audio::setListener(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Audio::play(Sfx::DigRock, glm::vec3(0.0f), 1.0f);
    mix.render(clip.data(), frames / 4);
    int closePeak = measure(clip).peak;
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Audio::play(Sfx::DigRock, glm::vec3(30.0f, 0.0f, 0.0f), 1.0f);
    mix.render(clip.data(), frames / 4);
    int farPeak = measure(clip).peak;
    std::cout << "close " << closePeak << " far " << farPeak << std::endl;
    if (!(farPeak > 0 && farPeak < closePeak * 0.45f)) {
        std::cout << "FAIL distance" << std::endl;
        ok = false;
    }
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    mix.render(clip.data(), frames / 2);
    Audio::play(Sfx::DigRock, glm::vec3(80.0f, 0.0f, 0.0f), 1.0f);
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    mix.render(clip.data(), frames / 4);
    if (measure(clip).peak > 30) {
        std::cout << "FAIL cull" << std::endl;
        ok = false;
    }

    // Others' steps: not from far off, and a crowd of them leaves voices free.
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    Audio::play(Sfx::StepRock, glm::vec3(30.0f, 0.0f, 0.0f), 1.0f);
    mix.render(clip.data(), frames / 4);
    if (measure(clip).peak > 30) {
        std::cout << "FAIL a step heard from too far" << std::endl;
        ok = false;
    }
    for (int i = 0; i < 300; i++) {
        Audio::play(Sfx::StepGravel, glm::vec3(2.0f, 0.0f, 0.0f), 0.3f);
    }
    int taken = 0;
    for (const auto& voice : mix.voices) {
        taken += voice.on ? 1 : 0;
    }
    std::cout << "a crowd's steps take " << taken << " voices of " << Tomulo::MaxVoices << std::endl;
    if (taken >= Tomulo::MaxVoices) {
        std::cout << "FAIL a crowd's steps took every voice" << std::endl;
        ok = false;
    }
    mix.render(clip.data(), frames / 2);

    // A busy moment: digging four times a second while walking, with animals and splashes about.
    // The limiter should hold it under full scale without flattening it.
    const int second = 44100;
    std::vector<int16_t> scene(static_cast<size_t>(second) * 2);
    {
        std::vector<int16_t> take;
        std::vector<int16_t> slice(static_cast<size_t>(4410) * 2);
        for (int tick = 0; tick < 100; tick++) {
            if (tick % 2 == 0) Audio::play(Sfx::DigRock, glm::vec3(1.0f, 0.0f, -1.0f), 1.0f, 1.0f);
            if (tick % 2 == 1) Audio::play(Sfx::DigSoil, glm::vec3(1.0f, 0.0f, -1.0f), 1.0f, 1.0f);
            if (tick % 4 == 0) Audio::playUi(Sfx::StepGrass, 0.3f, 1.0f, -0.12f);
            if (tick % 4 == 2) Audio::playUi(Sfx::StepGrass, 0.3f, 1.0f, 0.12f);
            if (tick % 17 == 3) Audio::play(Sfx::Moo, glm::vec3(-4.0f, 0.0f, 2.0f), 0.8f);
            if (tick % 23 == 5) Audio::play(Sfx::Splash, glm::vec3(3.0f, 0.0f, 3.0f), 1.0f);
            if (tick % 9 == 4) Audio::playUi(Sfx::Ui, 0.3f);
            mix.render(slice.data(), 4410);
            take.insert(take.end(), slice.begin(), slice.end());
        }
        ClipStats stats = measure(take);
        int pinned = 0;
        for (int16_t v : take) {
            if (v >= 29900 || v <= -29900) pinned++;
        }
        std::cout << "busy peak " << stats.peak << " rms " << static_cast<int>(stats.rms) << " pinned " << pinned << std::endl;
        if (stats.peak > 29000 || stats.rms < 300.0) {
            std::cout << "FAIL busy mix" << std::endl;
            ok = false;
        }
        writeWav(folder + "/busy.wav", take);
    }

    // Rain in the open, then under water.
    Audio::setAmbient(1.0f, false);
    for (int s = 0; s < 2; s++) mix.render(scene.data(), second);
    ClipStats dryRain = measure(scene);
    Audio::setAmbient(1.0f, true);
    for (int s = 0; s < 2; s++) mix.render(scene.data(), second);
    ClipStats wetRain = measure(scene);
    std::cout << "rain dry rms " << static_cast<int>(dryRain.rms) << " bright " << static_cast<int>(dryRain.bright)
              << " wet bright " << static_cast<int>(wetRain.bright) << std::endl;
    if (dryRain.rms < 150.0 || !(wetRain.bright < dryRain.bright * 0.75)) {
        std::cout << "FAIL rain or underwater" << std::endl;
        ok = false;
    }
    Audio::setAmbient(0.0f, false);

    // Ten seconds of each place, with the beds on: a morning, a night, a cave, rain.
    struct Place { const char* name; float day; float underground; float rain; };
    const Place places[] = {{"morning", 0.29f, 0.0f, 0.0f}, {"noon", 0.5f, 0.0f, 0.0f}, {"night", 0.9f, 0.0f, 0.0f},
                            {"cave", 0.5f, 1.0f, 0.0f}, {"rain", 0.5f, 0.0f, 0.8f}};
    Audio::setNature(true);
    for (const Place& place : places) {
        Audio::setEnvironment(place.day, place.underground);
        Audio::setAmbient(place.rain, false);
        mix.underground = place.underground;
        mix.birdIn = 0.5f;
        mix.owlIn = 3.0f;
        std::vector<int16_t> take;
        for (int s = 0; s < 12; s++) {
            mix.render(scene.data(), second);
            take.insert(take.end(), scene.begin(), scene.end());
        }
        ClipStats stats = measure(take);
        std::cout << "bed " << place.name << " peak " << stats.peak << " rms " << static_cast<int>(stats.rms) << std::endl;
        if (stats.rms < 20.0 || stats.peak > 20000) {
            std::cout << "  FAIL bed level" << std::endl;
            ok = false;
        }
        writeWav(folder + "/bed-" + place.name + ".wav", take);
    }
    Audio::setAmbient(0.0f, false);
    Audio::setNature(false);

    // A piece of music, by day and by night.
    for (int piece = 0; piece < 2; piece++) {
        Audio::setEnvironment(piece == 0 ? 0.45f : 0.95f, 0.0f);
        Audio::setMusic(true);
        mix.music.playing = false;
        mix.music.wait = 0.0f;
        std::vector<int16_t> take;
        for (int s = 0; s < 70; s++) {
            mix.render(scene.data(), second);
            take.insert(take.end(), scene.begin(), scene.end());
        }
        ClipStats stats = measure(take);
        std::cout << "music " << (piece == 0 ? "day" : "night") << " notes " << mix.music.count << " peak " << stats.peak
                  << " rms " << static_cast<int>(stats.rms) << std::endl;
        if (mix.music.count < 30 || stats.rms < 100.0 || stats.peak > 24000) {
            std::cout << "  FAIL music" << std::endl;
            ok = false;
        }
        writeWav(folder + std::string("/music-") + (piece == 0 ? "day" : "night") + ".wav", take);
        Audio::setMusic(false);
    }

    Audio::setMuted(true);
    Audio::playUi(Sfx::DigRock, 1.0f);
    std::fill(clip.begin(), clip.end(), static_cast<int16_t>(0));
    mix.render(clip.data(), frames / 8);
    if (measure(clip).peak != 0) {
        std::cout << "FAIL mute" << std::endl;
        ok = false;
    }

    std::cout << (ok ? "OK" : "FAILED") << std::endl;
    return ok ? 0 : 1;
}
#endif
