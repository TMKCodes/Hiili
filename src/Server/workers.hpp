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
            // (and read what no item writes).
            void run(size_t count, const std::function<void(size_t)>& job);
            int threads() const;
        private:
            std::vector<std::thread> pool;
            std::mutex mutex;
            std::condition_variable wake;
            std::condition_variable finished;
            // Which run() the threads are on; they wait for the next one.
            uint64_t generation = 0;
            bool stopping = false;
            const std::function<void(size_t)>* job = nullptr;
            size_t count = 0;
            std::atomic<size_t> next{0};
            // Threads working on this run() (each counts itself in when it takes the job), and how many more may join it
            // (the others sleep on; none once the caller has taken the last item).
            int busy = 0;
            int wanted = 0;
            void work();
            void take();
    };
}
