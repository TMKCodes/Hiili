#pragma once

namespace Tomulo {
    // How many threads this process can run at once: the processors it is allowed on (Linux: its affinity, so taskset and
    // container limits count; Windows: every processor group, not only the first 64), at least 1. Thread pools size
    // themselves from this, never with a fixed cap: a big server should use all of itself.
    int hardwareThreads();
    // Lowers the calling thread below the others (Linux: nice 10, Windows: below normal), for work that can wait a few
    // milliseconds: with every processor busy making terrain, the kernel's own work of taking packets off the network
    // card (on the same processors) fell so far behind that the card dropped them.
    void lowerThreadPriority();
}
