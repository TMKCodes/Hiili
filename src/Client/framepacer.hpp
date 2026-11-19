#pragma once

#include <chrono>

namespace Tomulo {
    // Holds the frame rate to a limit (the options' MAX FPS): wait() before a frame starts sleeps out what is left of the
    // frame's share of a second. Without a limit the game draws as fast as the graphics card can, its fans howling for
    // frames the display never shows. Waiting at the start of the frame (before input is read) adds no lag to what is
    // drawn. The sleep is precise to a fraction of a millisecond (a high resolution timer on Windows, then a short spin).
    class FramePacer {
        public:
            FramePacer();
            ~FramePacer();
            FramePacer(const FramePacer&) = delete;
            FramePacer& operator=(const FramePacer&) = delete;
            // fps 0 or less: no limit (returns at once).
            void wait(double fps);
        private:
            using Clock = std::chrono::steady_clock;
            Clock::time_point next{};
            bool started = false;
            void* timer = nullptr;
            void sleepUntil(Clock::time_point when);
    };
}
