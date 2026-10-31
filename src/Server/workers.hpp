#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace Tomulo {
    // A few threads that work through one job's items together with the thread that asks (the server's tick): run()
    // hands out the items a few at a time and returns once every one is done. Nothing runs between two run()s, so
    // what the job reads only has to stay put during one.
    class Workers {
        public:
            // threads: besides the calling thread (0: run() does everything itself).
            explicit Workers(int threads);
            ~Workers();
            Workers(const Workers&) = delete;
            Workers& operator=(const Workers&) = delete;
            // Calls job(i) once for every i in [0, count), on any of the threads. Each item must touch only its own data
            // (and read what no item writes). batch: the items a thread takes at once (1 for items of a hundred us or more:
            // four of them were the last thread's tail while the others waited).
            void run(size_t count, const std::function<void(size_t)>& job, size_t batch = 4);
            int threads() const;
        private:
            std::vector<std::thread> pool;
            // The threads look for the next run() a little while after one, then sleep on wake (sleepers counts them, so a
            // run() with none asleep goes by without the mutex: with 80 threads each waking and finishing under it, the
            // fight over that lock was a few percent of the server).
            std::mutex mutex;
            std::condition_variable wake;
            std::atomic<int> sleepers{0};
            // Which run() is on; each thread waits for one it has not seen.
            std::atomic<uint64_t> generation{0};
            std::atomic<bool> stopping{false};
            const std::function<void(size_t)>* job = nullptr;
            size_t count = 0;
            size_t batch = 4;
            std::atomic<size_t> next{0};
            // Threads in this run() (a thread counts itself in before it takes one of the places, out when done), and how
            // many more may join it (none once the caller has taken the last item).
            std::atomic<int> busy{0};
            std::atomic<int> wanted{0};
            void work();
            void take();
    };
}
