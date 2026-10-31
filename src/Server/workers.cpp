#include "workers.hpp"

#include <algorithm>
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#include <immintrin.h>
#endif

namespace Tomulo {
    namespace {
        // A thread is woken for every this many items (and the caller works too): waking all of a big machine's threads
        // for a few hundred items cost more than it saved. (Even for heavy ones taken one at a time: with a thread for each
        // of a thousand players' snapshots and steps, the threads' time went up a tenth and the tick's not down.)
        constexpr size_t ItemsPerThread = 16;
        // How long a thread looks for the next run() before it sleeps (pauses of some tens of cycles each: some tens of
        // microseconds, about what lies between the runs of one tick).
        constexpr int SpinRounds = 2048;
        void pause() {
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
            _mm_pause();
#else
            std::this_thread::yield();
#endif
        }
    }

    Workers::Workers(int threads) {
        for (int i = 0; i < threads; i++) {
            pool.emplace_back([this] { work(); });
        }
    }
    Workers::~Workers() {
        stopping.store(true);
        {
            std::lock_guard<std::mutex> lock(mutex);
        }
        wake.notify_all();
        for (std::thread& thread : pool) {
            thread.join();
        }
    }
    int Workers::threads() const {
        return static_cast<int>(pool.size());
    }
    void Workers::take() {
        while (true) {
            const size_t first = next.fetch_add(batch, std::memory_order_relaxed);
            if (first >= count) {
                return;
            }
            const size_t last = std::min(count, first + batch);
            for (size_t i = first; i < last; i++) {
                (*job)(i);
            }
        }
    }
    void Workers::run(size_t items, const std::function<void(size_t)>& work, size_t taken) {
        if (items == 0) {
            return;
        }
        const int helpers = static_cast<int>(std::min(pool.size(), items / ItemsPerThread));
        if (helpers == 0) {
            for (size_t i = 0; i < items; i++) {
                work(i);
            }
            return;
        }
        // (No thread is in take() now: the run() before waited for them all. The job first, then the places to join it.)
        job = &work;
        count = items;
        // (Items taken at once: few enough to share the work out evenly, enough not to fight over the counter.)
        batch = std::max<size_t>(1, taken);
        next.store(0, std::memory_order_relaxed);
        wanted.store(helpers);
        generation.fetch_add(1);
        // Those asleep woken (a thread counts itself asleep before it looks at generation: one not counted yet sees
        // this run when it looks).
        const int asleep = sleepers.load();
        if (asleep > 0) {
            {
                std::lock_guard<std::mutex> lock(mutex);
            }
            if (helpers >= asleep) {
                wake.notify_all();
            } else {
                for (int i = 0; i < helpers; i++) {
                    wake.notify_one();
                }
            }
        }
        take();
        // Every item is taken. No more threads join; those that did are waited for (each on its last few items). (A thread
        // counts itself in when it takes a place, not when it is woken: a wake-up that goes astray costs a helper, never
        // the tick.)
        wanted.store(0);
        for (int spin = 0; busy.load() != 0; spin++) {
            if (spin < SpinRounds) {
                pause();
            } else {
                std::this_thread::yield();
            }
        }
        job = nullptr;
    }
    void Workers::work() {
        uint64_t seen = generation.load();
        auto ready = [&] { return generation.load() != seen && wanted.load() > 0; };
        while (true) {
            bool found = false;
            for (int spin = 0; spin < SpinRounds && !found; spin++) {
                if (stopping.load(std::memory_order_relaxed)) {
                    return;
                }
                found = ready();
                if (!found) {
                    pause();
                }
            }
            if (!found) {
                std::unique_lock<std::mutex> lock(mutex);
                sleepers.fetch_add(1);
                wake.wait(lock, [&] { return stopping.load() || ready(); });
                sleepers.fetch_sub(1);
                if (stopping.load()) {
                    return;
                }
            }
            seen = generation.load();
            // In first, then a place if one is left (run() waits for busy to come to 0 only after it took the places away).
            busy.fetch_add(1);
            int places = wanted.load();
            while (places > 0 && !wanted.compare_exchange_weak(places, places - 1)) {
            }
            if (places > 0) {
                take();
            }
            busy.fetch_sub(1);
        }
    }
}
