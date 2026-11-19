#pragma once

#include <chrono>
#include <cstdio>
#include <string>

namespace Tomulo {
    // Where a frame's time goes, by named parts, summed over a second and printed with --stats (Application::printStats).
    // One thread (the game's); a part is named by a string literal, so names compare by address.
    namespace FrameProfile {
        struct Part {
            const char* name = nullptr;
            double ms = 0.0;
        };
        constexpr int MaxParts = 80;
        inline Part parts[MaxParts];
        inline int partCount = 0;
        inline void add(const char* name, double ms) {
            for (int i = 0; i < partCount; i++) {
                if (parts[i].name == name) {
                    parts[i].ms += ms;
                    return;
                }
            }
            if (partCount < MaxParts) {
                parts[partCount++] = Part{name, ms};
            }
        }
        // Things counted (not timed): printed as they add up over the second, after the times.
        inline Part counts[MaxParts];
        inline int countCount = 0;
        inline void count(const char* name, double amount = 1.0) {
            for (int i = 0; i < countCount; i++) {
                if (counts[i].name == name) {
                    counts[i].ms += amount;
                    return;
                }
            }
            if (countCount < MaxParts) {
                counts[countCount++] = Part{name, amount};
            }
        }
        // Milliseconds a frame, each part over frames, those of at least 0.05 ms; then all cleared.
        inline std::string take(unsigned frames) {
            std::string line;
            char buffer[96];
            for (int i = 0; i < partCount; i++) {
                const double each = frames > 0 ? parts[i].ms / frames : 0.0;
                if (each >= 0.05) {
                    std::snprintf(buffer, sizeof(buffer), "%s%s %.2f", line.empty() ? "" : ", ", parts[i].name, each);
                    line += buffer;
                }
                parts[i].ms = 0.0;
            }
            for (int i = 0; i < countCount; i++) {
                if (counts[i].ms != 0.0) {
                    std::snprintf(buffer, sizeof(buffer), "%s%s %.0f/s", line.empty() ? "" : ", ", counts[i].name, counts[i].ms);
                    line += buffer;
                }
                counts[i].ms = 0.0;
            }
            return line;
        }
        // Times from one lap to the next: lap("name") adds the time since the last lap (or since made) to that part.
        class Laps {
            public:
                Laps() : last(std::chrono::steady_clock::now()) {}
                void lap(const char* name) {
                    const auto now = std::chrono::steady_clock::now();
                    add(name, std::chrono::duration<double, std::milli>(now - last).count());
                    last = now;
                }
            private:
                std::chrono::steady_clock::time_point last;
        };
    }
}
