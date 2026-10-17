#include "workers.hpp"

#include <algorithm>

namespace Tomulo {
    namespace {
        // Items taken at once: few enough to share the work out evenly, enough not to fight over the counter.
        constexpr size_t Batch = 4;
        // A thread is woken for every this many items (and the caller works too): waking all of a big machine's threads
        // for a few hundred items cost more than it saved.
        constexpr size_t ItemsPerThread = 16;
    }

    Workers::Workers(int threads) {
        for (int i = 0; i < threads; i++) {
            pool.emplace_back([this] { work(); });
        }
    }
    Workers::~Workers() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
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
            const size_t first = next.fetch_add(Batch, std::memory_order_relaxed);
            if (first >= count) {
                return;
            }
            const size_t last = std::min(count, first + Batch);
            for (size_t i = first; i < last; i++) {
                (*job)(i);
            }
        }
    }
    void Workers::run(size_t items, const std::function<void(size_t)>& work) {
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
        {
            std::lock_guard<std::mutex> lock(mutex);
            job = &work;
            count = items;
            next.store(0, std::memory_order_relaxed);
            busy = 0;
            wanted = helpers;
            generation++;
        }
        if (helpers == static_cast<int>(pool.size())) {
            wake.notify_all();
        } else {
            for (int i = 0; i < helpers; i++) {
                wake.notify_one();
            }
        }
        take();
        // Every item is taken. No more threads join; those that did are waited for. (A thread counts itself in when it
        // takes the job, not when it is woken: a wake-up that goes astray, or one taken by a thread already on its way to
        // wait, costs a helper, never the tick. The old count of the helpers woken waited forever for one that missed it.)
        std::unique_lock<std::mutex> lock(mutex);
        wanted = 0;
        finished.wait(lock, [this] { return busy == 0; });
        job = nullptr;
    }
    void Workers::work() {
        uint64_t seen = 0;
        while (true) {
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [&] { return stopping || (generation != seen && wanted > 0); });
                if (stopping) {
                    return;
                }
                seen = generation;
                wanted--;
                busy++;
            }
            take();
            std::lock_guard<std::mutex> lock(mutex);
            if (--busy == 0) {
                finished.notify_one();
            }
        }
    }
}
