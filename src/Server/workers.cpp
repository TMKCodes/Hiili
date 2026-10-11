#include "workers.hpp"

#include <algorithm>

namespace Tomulo {
    namespace {
        // Items taken at once: few enough to share the work out evenly, enough not to fight over the counter.
        constexpr size_t Batch = 4;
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
        {
            std::lock_guard<std::mutex> lock(mutex);
            job = &work;
            count = items;
            next.store(0, std::memory_order_relaxed);
            busy = static_cast<int>(pool.size());
            generation++;
        }
        wake.notify_all();
        take();
        std::unique_lock<std::mutex> lock(mutex);
        finished.wait(lock, [this] { return busy == 0; });
        job = nullptr;
    }
    void Workers::work() {
        uint64_t seen = 0;
        while (true) {
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [&] { return stopping || generation != seen; });
                if (stopping) {
                    return;
                }
                seen = generation;
            }
            take();
            std::lock_guard<std::mutex> lock(mutex);
            if (--busy == 0) {
                finished.notify_one();
            }
        }
    }
}
