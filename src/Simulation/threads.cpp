#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// GetActiveProcessorCount is Windows 7's.
#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0601
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#elif defined(__linux__)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "threads.hpp"

#include <algorithm>
#include <thread>

namespace Tomulo {
    int hardwareThreads() {
        int count = 0;
#ifdef _WIN32
        // (std::thread::hardware_concurrency asks GetSystemInfo, which sees one processor group: 64 at most.)
        count = static_cast<int>(GetActiveProcessorCount(0xFFFF));
#elif defined(__linux__)
        // The CPUs this process may run on, not all of the machine's.
        cpu_set_t set;
        CPU_ZERO(&set);
        if (sched_getaffinity(0, sizeof(set), &set) == 0) {
            count = CPU_COUNT(&set);
        }
#endif
        if (count <= 0) {
            count = static_cast<int>(std::thread::hardware_concurrency());
        }
        return std::max(1, count);
    }
    void lowerThreadPriority() {
#ifdef _WIN32
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__linux__)
        // (On Linux a thread has its own nice value: this one only.)
        setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 10);
#endif
    }
}
