#include "framepacer.hpp"

#include <algorithm>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
// (CreateWaitableTimerExW is Vista's: older MinGW headers declare it only when asked for that.)
#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0600
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace Tomulo {
    FramePacer::FramePacer() {
#ifdef _WIN32
        // (Windows 10 1803 and later; without it a plain waitable timer, as coarse as the system's timer resolution.)
        timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (timer == nullptr) {
            timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
        }
#endif
    }

    FramePacer::~FramePacer() {
#ifdef _WIN32
        if (timer != nullptr) {
            CloseHandle(static_cast<HANDLE>(timer));
        }
#endif
    }

    void FramePacer::sleepUntil(Clock::time_point when) {
        // Most of it asleep, the last fifth of a millisecond spinning. (The high resolution timer wakes 0.04 ms late as a
        // rule and up to half a millisecond now and then: a frame that starts that much late doesn't push the next ones,
        // which keep to the plan, and spinning the whole half millisecond burned a tenth of a core at 180 frames a second.)
        constexpr auto Spin = std::chrono::microseconds(200);
        auto left = when - Clock::now();
        if (left > Spin) {
            const auto sleep = std::chrono::duration_cast<std::chrono::microseconds>(left - Spin);
#ifdef _WIN32
            if (timer != nullptr) {
                LARGE_INTEGER due;
                // (Relative, in 100 ns units.)
                due.QuadPart = -static_cast<LONGLONG>(sleep.count()) * 10;
                if (SetWaitableTimer(static_cast<HANDLE>(timer), &due, 0, nullptr, nullptr, FALSE)) {
                    WaitForSingleObject(static_cast<HANDLE>(timer), INFINITE);
                } else {
                    std::this_thread::sleep_for(sleep);
                }
            } else {
                std::this_thread::sleep_for(sleep);
            }
#else
            std::this_thread::sleep_for(sleep);
#endif
        }
        while (Clock::now() < when) {
            std::this_thread::yield();
        }
    }

    void FramePacer::wait(double fps) {
        if (!(fps > 0.0)) {
            started = false;
            return;
        }
        const auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / fps));
        const auto now = Clock::now();
        if (!started || now - next > period * 4) {
            // (First frame, or a long one, a hitch or a load: from now on, no catching up with a burst of frames.)
            next = now;
            started = true;
            return;
        }
        if (now < next) {
            sleepUntil(next);
        }
        // The next frame's start a period after this one's planned start, so the frames keep an even rhythm (one that
        // came a little late doesn't push the rest late), but not before now.
        next = std::max(next + period, Clock::now() - period);
    }
}
