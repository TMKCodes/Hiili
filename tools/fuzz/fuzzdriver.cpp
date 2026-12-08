// A small coverage guided fuzzer for LLVMFuzzerTestOneInput, for a compiler without libFuzzer (GCC, MinGW on Windows).
//
// The code under test is compiled with -fsanitize-coverage=trace-pc,trace-cmp: GCC then calls __sanitizer_cov_trace_pc
// in every basic block and __sanitizer_cov_trace_cmp* at every comparison, and this file has those. The blocks are
// counted as edges (the block and the one before it, as AFL does) in a map; an input that reaches an edge not reached
// before, or one as many more times as no input before it did (counts in buckets 1, 2, 3, 4-7, 8-15 ...), is kept in
// the corpus and mutated further. The comparisons add two things: how many bits the two sides differ in, at each
// comparison, counts as coverage too (so an input one bit nearer a magic value is kept), and the constants compared
// against go to a dictionary that the mutations write into inputs.
//
// A crash (SIGSEGV, SIGILL from -fsanitize-undefined-trap-on-error or a _GLIBCXX_ASSERTIONS abort, SIGABRT, SIGFPE), an
// exception, an allocation over --malloc-limit-mb or an input that takes longer than --timeout writes the input to
// crash-<hash> (or timeout-, oom-) in the current directory and exits 1.
//
//   hiili_protocolfuzz [options] [file or directory ...]
//     with files or directories and no --runs/--seconds: runs each input once (to reproduce a crash), exits
//     --seconds N         fuzz for N seconds (default 60)
//     --runs N            or for N inputs
//     --corpus DIR        start from the inputs in DIR as well, and write every input kept there
//     --write-seeds DIR   write the built-in seeds to DIR (a corpus for libFuzzer) and exit
//     --seed N            random seed (default: from the clock)
//     --max-len N         the longest input a mutation makes (default 4096; longer start inputs are mutated, not grown)
//     --timeout S         seconds one input may take (default 5)
//     --malloc-limit-mb N the biggest allocation allowed (default 256)
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <new>
#include <random>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);
extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv);
std::vector<std::vector<uint8_t>> hiiliFuzzSeeds();
// How many inputs have decoded so far (protocolfuzz.cpp).
size_t hiiliFuzzDecodedCount();

namespace {
    // ---- Coverage -------------------------------------------------------------------------------------------------
    constexpr size_t MapSize = 1 << 17;
    // Edges in the low half, comparison distances in the high half.
    uint8_t counters[MapSize];
    // For each map slot, the count buckets any input has reached (a bit each).
    uint8_t seen[MapSize];
    thread_local uintptr_t previousBlock = 0;
    std::atomic<bool> tracing{false};

    inline uintptr_t mix(uintptr_t pc) {
        pc ^= pc >> 17;
        pc *= static_cast<uintptr_t>(0xed5ad4bbu);
        pc ^= pc >> 11;
        return pc;
    }

    // The dictionary: values compared against in the code under test.
    struct Dictionary {
        std::vector<uint64_t> values;
        std::unordered_set<uint64_t> known;
        void add(uint64_t value) {
            if (values.size() >= 8192 || value == 0) return;
            if (known.insert(value).second) values.push_back(value);
        }
    };
    Dictionary* dictionary = nullptr;

    inline void compare(uintptr_t pc, uint64_t a, uint64_t b, int width, bool constant) {
        if (!tracing.load(std::memory_order_relaxed)) return;
        const uintptr_t slot = (MapSize / 2) + ((mix(pc) * 65 + static_cast<uintptr_t>(__builtin_popcountll(a ^ b))) & (MapSize / 2 - 1));
        counters[slot]++;
        if (dictionary != nullptr && a != b) {
            // The constant side (GCC puts it first).
            if (constant) dictionary->add(a);
            (void)width;
        }
    }
}

extern "C" {
void __sanitizer_cov_trace_pc() {
    if (!tracing.load(std::memory_order_relaxed)) return;
    const uintptr_t block = mix(reinterpret_cast<uintptr_t>(__builtin_return_address(0)));
    counters[(block ^ previousBlock) & (MapSize / 2 - 1)]++;
    previousBlock = block >> 1;
}
void __sanitizer_cov_trace_cmp1(uint8_t a, uint8_t b) { compare(reinterpret_cast<uintptr_t>(__builtin_return_address(0)), a, b, 1, false); }
void __sanitizer_cov_trace_cmp2(uint16_t a, uint16_t b) { compare(reinterpret_cast<uintptr_t>(__builtin_return_address(0)), a, b, 2, false); }
void __sanitizer_cov_trace_cmp4(uint32_t a, uint32_t b) { compare(reinterpret_cast<uintptr_t>(__builtin_return_address(0)), a, b, 4, false); }
void __sanitizer_cov_trace_cmp8(uint64_t a, uint64_t b) { compare(reinterpret_cast<uintptr_t>(__builtin_return_address(0)), a, b, 8, false); }
void __sanitizer_cov_trace_const_cmp1(uint8_t a, uint8_t b) { compare(reinterpret_cast<uintptr_t>(__builtin_return_address(0)), a, b, 1, true); }
void __sanitizer_cov_trace_const_cmp2(uint16_t a, uint16_t b) { compare(reinterpret_cast<uintptr_t>(__builtin_return_address(0)), a, b, 2, true); }
void __sanitizer_cov_trace_const_cmp4(uint32_t a, uint32_t b) { compare(reinterpret_cast<uintptr_t>(__builtin_return_address(0)), a, b, 4, true); }
void __sanitizer_cov_trace_const_cmp8(uint64_t a, uint64_t b) { compare(reinterpret_cast<uintptr_t>(__builtin_return_address(0)), a, b, 8, true); }
void __sanitizer_cov_trace_cmpf(float, float) {}
void __sanitizer_cov_trace_cmpd(double, double) {}
// cases[0]: how many cases, cases[1]: their width in bits, then the case values.
void __sanitizer_cov_trace_switch(uint64_t value, uint64_t* cases) {
    if (!tracing.load(std::memory_order_relaxed)) return;
    const uintptr_t pc = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
    for (uint64_t i = 0; i < cases[0]; i++) {
        if (cases[2 + i] == value) {
            counters[(mix(pc) + i) & (MapSize / 2 - 1)]++;
            return;
        }
    }
    if (dictionary != nullptr) {
        for (uint64_t i = 0; i < cases[0] && i < 64; i++) dictionary->add(cases[2 + i]);
    }
}
}

namespace {
    // ---- Limits and crashes ---------------------------------------------------------------------------------------
    size_t mallocLimit = 256u << 20;
    const uint8_t* currentData = nullptr;
    size_t currentSize = 0;
    std::atomic<int64_t> runStartedMs{0};
    double timeoutSeconds = 5.0;

    int64_t nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    uint64_t hashOf(const uint8_t* data, size_t size) {
        uint64_t h = 1469598103934665603ull;
        for (size_t i = 0; i < size; i++) {
            h ^= data[i];
            h *= 1099511628211ull;
        }
        return h;
    }

    // Writes the input that is running and exits. (From a signal handler: not async-signal-safe, which is as libFuzzer
    // does it too; good enough for a process that ends here.)
    [[noreturn]] void dieWithInput(const char* kind, const char* why) {
        tracing.store(false);
        char name[64];
        std::snprintf(name, sizeof(name), "%s-%016llx", kind, static_cast<unsigned long long>(hashOf(currentData, currentSize)));
        if (currentData != nullptr) {
            if (FILE* file = std::fopen(name, "wb")) {
                std::fwrite(currentData, 1, currentSize, file);
                std::fclose(file);
            }
        }
        std::fprintf(stderr, "\n==== %s: %s\n  input (%zu bytes) written to %s\n  reproduce: hiili_protocolfuzz %s\n", kind, why, currentSize, name, name);
        std::fflush(stderr);
        std::_Exit(1);
    }

    void onSignal(int signal) {
        const char* why = signal == SIGSEGV ? "SIGSEGV (bad memory access)"
                          : signal == SIGILL ? "SIGILL (undefined behaviour trapped, or a failed library assertion)"
                          : signal == SIGFPE ? "SIGFPE (arithmetic)"
                          : signal == SIGABRT ? "SIGABRT (abort: an assertion or a failed check)"
                                              : "signal";
        dieWithInput("crash", why);
    }

#ifdef _WIN32
    LONG WINAPI onException(EXCEPTION_POINTERS* info) {
        char why[96];
        std::snprintf(why, sizeof(why), "Windows exception 0x%08lx", static_cast<unsigned long>(info->ExceptionRecord->ExceptionCode));
        dieWithInput("crash", why);
    }
#endif

    void onTerminate() {
        std::string why = "uncaught exception";
        if (std::exception_ptr error = std::current_exception()) {
            try {
                std::rethrow_exception(error);
            } catch (const std::exception& e) {
                why += std::string(": ") + e.what();
            } catch (...) {
            }
        }
        dieWithInput("crash", why.c_str());
    }

    void watchdog() {
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            const int64_t started = runStartedMs.load();
            if (started != 0 && static_cast<double>(nowMs() - started) > timeoutSeconds * 1000.0) {
                dieWithInput("timeout", "one input ran longer than --timeout");
            }
        }
    }

    // ---- Running one input ------------------------------------------------------------------------------------------
    bool runOne(const std::vector<uint8_t>& input) {
        std::memset(counters, 0, sizeof(counters));
        previousBlock = 0;
        // (A copy of exactly its size, so reading one byte past the end reads past the allocation.)
        std::vector<uint8_t> copy(input);
        currentData = copy.data();
        currentSize = copy.size();
        runStartedMs.store(nowMs());
        tracing.store(true, std::memory_order_relaxed);
        LLVMFuzzerTestOneInput(copy.empty() ? nullptr : copy.data(), copy.size());
        tracing.store(false, std::memory_order_relaxed);
        runStartedMs.store(0);
        currentData = input.data();
        currentSize = input.size();
        // New coverage?
        bool fresh = false;
        const uint64_t* words = reinterpret_cast<const uint64_t*>(counters);
        for (size_t w = 0; w < MapSize / 8; w++) {
            if (words[w] == 0) continue;
            for (size_t i = w * 8; i < w * 8 + 8; i++) {
                const uint8_t count = counters[i];
                if (count == 0) continue;
                const uint8_t bucket = count == 1 ? 1 : count == 2 ? 2 : count == 3 ? 4 : count < 8 ? 8 : count < 16 ? 16 : count < 32 ? 32 : count < 128 ? 64 : 128;
                if ((seen[i] & bucket) == 0) {
                    seen[i] |= bucket;
                    fresh = true;
                }
            }
        }
        return fresh;
    }

    size_t coverage() {
        size_t edges = 0;
        for (size_t i = 0; i < MapSize; i++) edges += seen[i] != 0;
        return edges;
    }

    // ---- Mutations ----------------------------------------------------------------------------------------------------
    std::mt19937_64 rng;
    size_t below(size_t n) {
        return n == 0 ? 0 : static_cast<size_t>(rng() % n);
    }

    void putLittle(std::vector<uint8_t>& data, size_t at, uint64_t value, size_t width) {
        for (size_t i = 0; i < width && at + i < data.size(); i++) data[at + i] = static_cast<uint8_t>(value >> (8 * i));
    }
    void putVar(std::vector<uint8_t>& out, uint64_t value) {
        while (value >= 0x80) {
            out.push_back(static_cast<uint8_t>(value | 0x80));
            value >>= 7;
        }
        out.push_back(static_cast<uint8_t>(value));
    }

    const uint64_t interesting[] = {0, 1, 2, 7, 8, 15, 16, 31, 32, 63, 64, 100, 127, 128, 255, 256, 511, 512, 1000, 1023, 1024, 4095, 4096,
                                    32767, 32768, 65535, 65536, 0x7FFFFFFFull, 0x80000000ull, 0xFFFFFFFFull, 0x100000000ull,
                                    0x7FFFFFFFFFFFFFFFull, 0x8000000000000000ull, 0xFFFFFFFFFFFFFFFFull,
                                    // float NaN, inf, -0, 1.0, huge; double NaN, inf
                                    0x7FC00000ull, 0x7F800000ull, 0x80000000ull, 0x3F800000ull, 0x7F7FFFFFull, 0x7FF8000000000000ull,
                                    0x7FF0000000000000ull, 0x4415AF1D78B58C40ull};

    void mutate(std::vector<uint8_t>& data, const std::vector<std::vector<uint8_t>>& corpus, size_t maxLen) {
        const size_t steps = 1 + below(2) + (below(4) == 0 ? below(8) : 0);
        for (size_t step = 0; step < steps; step++) {
            const size_t kind = below(15);
            switch (kind) {
                case 0: // flip a bit
                    if (!data.empty()) data[below(data.size())] ^= static_cast<uint8_t>(1u << below(8));
                    break;
                case 1: // a random byte
                    if (!data.empty()) data[below(data.size())] = static_cast<uint8_t>(rng());
                    break;
                case 2: // a byte up or down a little
                    if (!data.empty()) data[below(data.size())] += static_cast<uint8_t>(below(35)) - 17;
                    break;
                case 3: { // insert bytes
                    if (data.size() >= maxLen) break;
                    const size_t at = below(data.size() + 1);
                    const size_t count = 1 + below(std::min<size_t>(16, maxLen - data.size()));
                    const uint8_t fill = below(2) ? static_cast<uint8_t>(rng()) : 0;
                    data.insert(data.begin() + static_cast<std::ptrdiff_t>(at), count, fill);
                    if (below(2)) for (size_t i = 0; i < count; i++) data[at + i] = static_cast<uint8_t>(rng());
                    break;
                }
                case 4: { // delete bytes
                    if (data.size() < 2) break;
                    const size_t at = below(data.size());
                    const size_t count = 1 + below(std::min<size_t>(16, data.size() - at));
                    data.erase(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(at + count));
                    break;
                }
                case 5: { // duplicate a block
                    if (data.empty() || data.size() >= maxLen) break;
                    const size_t from = below(data.size());
                    const size_t count = 1 + below(std::min<size_t>({32, data.size() - from, maxLen - data.size()}));
                    const std::vector<uint8_t> block(data.begin() + static_cast<std::ptrdiff_t>(from), data.begin() + static_cast<std::ptrdiff_t>(from + count));
                    data.insert(data.begin() + static_cast<std::ptrdiff_t>(below(data.size() + 1)), block.begin(), block.end());
                    break;
                }
                case 6: { // an interesting value, 1, 2, 4 or 8 bytes
                    if (data.empty()) break;
                    const size_t width = size_t{1} << below(4);
                    putLittle(data, below(data.size()), interesting[below(sizeof(interesting) / sizeof(interesting[0]))], width);
                    break;
                }
                case 7:
                case 8: { // a dictionary value over the bytes there, as 1, 2, 4 or 8 bytes
                    if (data.empty() || dictionary == nullptr || dictionary->values.empty()) break;
                    const uint64_t value = dictionary->values[below(dictionary->values.size())];
                    const size_t width = value < 0x100 ? 1 : value < 0x10000 ? 2 : value < 0x100000000ull ? 4 : 8;
                    putLittle(data, below(data.size()), value, below(3) ? width : size_t{1} << below(4));
                    break;
                }
                case 9: { // a dictionary or interesting value as a var (7 bits a byte), inserted
                    if (data.size() + 10 > maxLen) break;
                    uint64_t value = interesting[below(sizeof(interesting) / sizeof(interesting[0]))];
                    if (dictionary != nullptr && !dictionary->values.empty() && below(2)) value = dictionary->values[below(dictionary->values.size())];
                    std::vector<uint8_t> bytes;
                    putVar(bytes, value);
                    data.insert(data.begin() + static_cast<std::ptrdiff_t>(below(data.size() + 1)), bytes.begin(), bytes.end());
                    break;
                }
                case 10: { // splice: the start of this one, the end of another
                    if (corpus.empty()) break;
                    const std::vector<uint8_t>& other = corpus[below(corpus.size())];
                    if (other.empty()) break;
                    const size_t keep = below(data.size() + 1);
                    const size_t from = below(other.size());
                    data.resize(keep);
                    data.insert(data.end(), other.begin() + static_cast<std::ptrdiff_t>(from), other.end());
                    if (data.size() > maxLen) data.resize(maxLen);
                    break;
                }
                case 11: { // a block copied from another input over this one
                    if (corpus.empty() || data.empty()) break;
                    const std::vector<uint8_t>& other = corpus[below(corpus.size())];
                    if (other.size() < 2) break;
                    const size_t from = 1 + below(other.size() - 1);
                    const size_t count = 1 + below(std::min<size_t>(32, other.size() - from));
                    const size_t to = below(data.size());
                    for (size_t i = 0; i < count && to + i < data.size(); i++) data[to + i] = other[from + i];
                    break;
                }
                case 12: // cut the end off
                    if (data.size() > 1) data.resize(1 + below(data.size() - 1));
                    break;
                case 13: { // a length byte: set a byte to how many bytes follow it
                    if (data.size() < 2) break;
                    const size_t at = below(data.size() - 1);
                    data[at] = static_cast<uint8_t>(std::min<size_t>(255, data.size() - at - 1 - below(3)));
                    break;
                }
                default: { // shuffle a few bytes
                    if (data.size() < 2) break;
                    const size_t at = below(data.size() - 1);
                    const size_t count = 2 + below(std::min<size_t>(6, data.size() - at - 1));
                    std::shuffle(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(std::min(data.size(), at + count)), rng);
                    break;
                }
            }
        }
        if (data.empty()) data.push_back(static_cast<uint8_t>(rng()));
    }

    // ---- Files --------------------------------------------------------------------------------------------------------
    std::vector<uint8_t> readFile(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    void writeInput(const std::filesystem::path& directory, const std::vector<uint8_t>& data) {
        char name[32];
        std::snprintf(name, sizeof(name), "%016llx", static_cast<unsigned long long>(hashOf(data.data(), data.size())));
        std::ofstream out(directory / name, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    void collect(const std::filesystem::path& path, std::vector<std::vector<uint8_t>>& out, std::vector<std::string>* names = nullptr) {
        if (std::filesystem::is_directory(path)) {
            std::vector<std::filesystem::path> files;
            for (const auto& entry : std::filesystem::directory_iterator(path)) {
                if (entry.is_regular_file()) files.push_back(entry.path());
            }
            std::sort(files.begin(), files.end());
            for (const auto& file : files) {
                out.push_back(readFile(file));
                if (names != nullptr) names->push_back(file.string());
            }
        } else if (std::filesystem::exists(path)) {
            out.push_back(readFile(path));
            if (names != nullptr) names->push_back(path.string());
        } else {
            std::fprintf(stderr, "no such file or directory: %s\n", path.string().c_str());
            std::exit(2);
        }
    }
}

// Allocations over the limit are a finding (a count in a message that makes a decoder reserve far too much).
void* operator new(size_t size) {
    if (size > mallocLimit && tracing.load(std::memory_order_relaxed)) {
        char why[96];
        std::snprintf(why, sizeof(why), "an allocation of %zu bytes (over --malloc-limit-mb)", size);
        dieWithInput("oom", why);
    }
    if (void* p = std::malloc(size == 0 ? 1 : size)) return p;
    throw std::bad_alloc();
}
void* operator new[](size_t size) {
    return operator new(size);
}
void operator delete(void* p) noexcept {
    std::free(p);
}
void operator delete[](void* p) noexcept {
    std::free(p);
}
void operator delete(void* p, size_t) noexcept {
    std::free(p);
}
void operator delete[](void* p, size_t) noexcept {
    std::free(p);
}

int main(int argc, char** argv) {
    double seconds = -1.0;
    long long runs = -1;
    std::string corpusDir;
    std::string seedsDir;
    unsigned long long seed = static_cast<unsigned long long>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    size_t maxLen = 0;
    std::vector<std::string> paths;
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s needs a value\n", arg.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "--seconds") seconds = std::atof(value().c_str());
        else if (arg == "--runs") runs = std::atoll(value().c_str());
        else if (arg == "--corpus") corpusDir = value();
        else if (arg == "--write-seeds") seedsDir = value();
        else if (arg == "--seed") seed = std::strtoull(value().c_str(), nullptr, 10);
        else if (arg == "--max-len") maxLen = static_cast<size_t>(std::atoll(value().c_str()));
        else if (arg == "--timeout") timeoutSeconds = std::atof(value().c_str());
        else if (arg == "--malloc-limit-mb") mallocLimit = static_cast<size_t>(std::atoll(value().c_str())) << 20;
        else if (arg == "--help" || arg == "-h") {
            std::printf("hiili_protocolfuzz [--seconds N | --runs N] [--corpus DIR] [--seed N] [--max-len N] [--timeout S]\n"
                        "                   [--malloc-limit-mb N] [--write-seeds DIR] [file or directory ...]\n");
            return 0;
        } else if (!arg.empty() && arg[0] == '-') {
            std::fprintf(stderr, "unknown option %s\n", arg.c_str());
            return 2;
        } else {
            paths.push_back(arg);
        }
    }

    std::signal(SIGSEGV, onSignal);
    std::signal(SIGILL, onSignal);
    std::signal(SIGFPE, onSignal);
    std::signal(SIGABRT, onSignal);
    std::set_terminate(onTerminate);
#ifdef _WIN32
    SetUnhandledExceptionFilter(onException);
#endif
    LLVMFuzzerInitialize(&argc, &argv);
    std::thread(watchdog).detach();

    const std::vector<std::vector<uint8_t>> seeds = hiiliFuzzSeeds();
    if (!seedsDir.empty()) {
        std::filesystem::create_directories(seedsDir);
        for (const auto& s : seeds) writeInput(seedsDir, s);
        std::printf("wrote %zu seeds to %s\n", seeds.size(), seedsDir.c_str());
        return 0;
    }

    // Reproduce: run the inputs given, once each.
    if (!paths.empty() && seconds < 0 && runs < 0) {
        std::vector<std::vector<uint8_t>> inputs;
        std::vector<std::string> names;
        for (const auto& p : paths) collect(p, inputs, &names);
        for (size_t i = 0; i < inputs.size(); i++) {
            std::printf("running %s (%zu bytes)\n", names[i].c_str(), inputs[i].size());
            std::fflush(stdout);
            runOne(inputs[i]);
        }
        std::printf("%zu inputs ran, no failure\n", inputs.size());
        return 0;
    }
    if (seconds < 0 && runs < 0) seconds = 60.0;

    rng.seed(seed);
    dictionary = new Dictionary();
    std::vector<std::vector<uint8_t>> start = seeds;
    for (const auto& p : paths) collect(p, start);
    if (!corpusDir.empty()) {
        std::filesystem::create_directories(corpusDir);
        collect(corpusDir, start);
    }
    if (maxLen == 0) maxLen = 4096;

    // Every start input runs (a seed that crashes is a finding too); those that add coverage are the corpus.
    std::vector<std::vector<uint8_t>> corpus;
    std::string undecoded;
    for (size_t i = 0; i < start.size(); i++) {
        const size_t before = hiiliFuzzDecodedCount();
        if (runOne(start[i]) || corpus.empty()) corpus.push_back(start[i]);
        if (i < seeds.size() && hiiliFuzzDecodedCount() == before) undecoded += " " + std::to_string(start[i].empty() ? 0 : start[i][0]);
    }
    if (!undecoded.empty()) std::printf("seeds that do not decode (type byte):%s\n", undecoded.c_str());
    std::printf("seed %llu, %zu start inputs, corpus %zu, coverage %zu, max-len %zu\n", seed, start.size(), corpus.size(), coverage(), maxLen);
    std::fflush(stdout);

    const auto begin = std::chrono::steady_clock::now();
    auto lastReport = begin;
    long long executed = 0;
    std::vector<uint8_t> input;
    for (;;) {
        if (runs >= 0 && executed >= runs) break;
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(now - begin).count();
        if (seconds >= 0 && elapsed >= seconds) break;
        if (std::chrono::duration<double>(now - lastReport).count() >= 10.0) {
            lastReport = now;
            std::printf("#%lld  %.0fs  %.0f exec/s  corpus %zu  coverage %zu  dictionary %zu\n", executed, elapsed, executed / std::max(elapsed, 1e-9),
                        corpus.size(), coverage(), dictionary->values.size());
            std::fflush(stdout);
        }
        // Newer corpus entries a little more often (they are where the fuzzing has got to).
        const size_t pick = below(4) == 0 ? corpus.size() - 1 - below(std::min<size_t>(corpus.size(), 16)) : below(corpus.size());
        input = corpus[pick];
        mutate(input, corpus, maxLen);
        executed++;
        if (runOne(input)) {
            corpus.push_back(input);
            if (!corpusDir.empty()) writeInput(corpusDir, input);
        }
    }
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    std::printf("done: %lld inputs in %.0fs (%.0f exec/s), corpus %zu, coverage %zu, no failure\n", executed, elapsed, executed / std::max(elapsed, 1e-9),
                corpus.size(), coverage());
    return 0;
}
