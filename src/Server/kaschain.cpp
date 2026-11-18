#include "kaschain.hpp"

#include "Net/http.hpp"
#include "Wallet/wallet_internal.hpp"

#include <atomic>
#include <cctype>
#include <cstdlib>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#include <time.h>
#endif

namespace Tomulo {
namespace Chain {
namespace {

bool parseU64(const std::string& text, uint64_t& value) {
    if (text.empty() || text.size() > 20) return false;
    uint64_t result = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        uint64_t digit = static_cast<uint64_t>(c - '0');
        if (result > (UINT64_MAX - digit) / 10) return false;
        result = result * 10 + digit;
    }
    value = result;
    return true;
}

std::string lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// The API wraps answers as {"success": true, "data": ...}. False (and the error) when it says no.
bool succeeded(const Kas::Json& json, std::string& error) {
    const Kas::Json* success = json.find("success");
    if (success != nullptr && success->kind == Kas::Json::Bool && !success->boolean) {
        error = json.fieldText("error");
        if (error.empty()) error = json.fieldText("message");
        if (error.empty()) error = "refused";
        return false;
    }
    return true;
}

const Kas::Json& data(const Kas::Json& json) {
    const Kas::Json* inner = json.find("data");
    return inner != nullptr ? *inner : json;
}

class RestBackend : public Backend {
    public:
        explicit RestBackend(const std::string& base) : base(base) {
            while (!this->base.empty() && this->base.back() == '/') this->base.pop_back();
        }
        bool virtualDaa(uint64_t& daa, std::string& error) override {
            int status = 0;
            std::string body;
            if (!Net::httpRequest("GET", base + "/info/network", nullptr, Timeout, status, body, error)) return false;
            if (status < 200 || status >= 300) {
                error = "the node answered " + std::to_string(status);
                return false;
            }
            return parseDaa(body, daa, error);
        }
        Lookup lookup(const std::string& txid, const std::string& address) override {
            Lookup result;
            if (!virtualDaa(result.virtualDaa, result.error)) return result;
            int status = 0;
            std::string body;
            if (!Net::httpRequest("GET", base + "/addresses/" + address + "/utxos", nullptr, Timeout, status, body, result.error)) return result;
            if (status == 404) body = "[]";
            else if (status < 200 || status >= 300) {
                result.error = "the node answered " + std::to_string(status);
                return result;
            }
            result.answer = parseUtxos(body, txid, address, result.outputs, result.error);
            if (result.answer != Answer::NotFound) return result;
            // The Kaspa REST API has no mempool lookup: a transaction it already knows (but whose outputs to address are not
            // listed yet) counts as seen and is asked again; 404 is not there.
            if (!Net::httpRequest("GET", base + "/transactions/" + txid + "?resolve_previous_outpoints=no", nullptr, Timeout, status, body,
                                  result.error)) {
                result.answer = Answer::Error;
                return result;
            }
            if (status == 404) {
                result.answer = Answer::NotFound;
                return result;
            }
            result.answer = parseMempool(body, status, result.error);
            return result;
        }
    private:
        static constexpr int Timeout = 20;
        std::string base;
};

} // namespace

std::unique_ptr<Backend> makeRestBackend(const std::string& baseUrl) { return std::unique_ptr<Backend>(new RestBackend(baseUrl)); }

bool parseDaa(const std::string& body, uint64_t& daa, std::string& error) {
    Kas::Json json;
    if (!Kas::parseJson(body, json, error)) return false;
    if (!succeeded(json, error)) return false;
    const Kas::Json& inner = data(json);
    std::string text = inner.fieldText("virtualDaaScore");
    if (text.empty()) text = inner.fieldText("virtualDAAScore");
    if (!parseU64(text, daa) || daa == 0) {
        error = "no DAA score in the answer";
        return false;
    }
    return true;
}

Answer parseUtxos(const std::string& body, const std::string& txid, const std::string& address, std::vector<Output>& outputs,
                  std::string& error) {
    outputs.clear();
    Kas::Json json;
    if (!Kas::parseJson(body, json, error)) return Answer::Error;
    if (!succeeded(json, error)) return Answer::Error;
    const Kas::Json& inner = data(json);
    const Kas::Json* list = inner.kind == Kas::Json::Array ? &inner : inner.find("utxos");
    if (list == nullptr || list->kind != Kas::Json::Array) {
        error = "no utxo list in the answer";
        return Answer::Error;
    }
    std::vector<uint8_t> script;
    uint16_t scriptVersion = 0;
    if (!Kas::addressScript(address, script, scriptVersion, error)) return Answer::Error;
    const std::string scriptHex = Kas::hexEncode(script.data(), script.size());
    const std::string wanted = lower(txid);
    for (const Kas::Json& entry : list->array) {
        if (entry.kind != Kas::Json::Object) continue;
        const Kas::Json* outpoint = entry.find("outpoint");
        const Kas::Json* utxo = entry.find("utxoEntry");
        if (outpoint == nullptr || utxo == nullptr || outpoint->kind != Kas::Json::Object || utxo->kind != Kas::Json::Object) continue;
        if (lower(outpoint->fieldText("transactionId")) != wanted) continue;
        // Only outputs that really pay the address (the script says so; the address field too when there is one).
        const std::string entryAddress = entry.fieldText("address");
        if (!entryAddress.empty() && lower(entryAddress) != lower(address)) continue;
        const Kas::Json* key = utxo->find("scriptPublicKey");
        if (key == nullptr || key->kind != Kas::Json::Object) continue;
        if (lower(key->fieldText("scriptPublicKey")) != scriptHex) continue;
        uint64_t keyVersion = 0;
        if (!parseU64(key->fieldText("version"), keyVersion) || keyVersion != scriptVersion) continue;
        Output output;
        uint64_t index = 0;
        if (!parseU64(outpoint->fieldText("index"), index) || index > 0xffffffffull) continue;
        if (!parseU64(utxo->fieldText("amount"), output.amount)) continue;
        if (!parseU64(utxo->fieldText("blockDaaScore"), output.daa)) continue;
        const Kas::Json* coinbase = utxo->find("isCoinbase");
        if (coinbase != nullptr && coinbase->kind == Kas::Json::Bool && coinbase->boolean) continue;
        output.index = static_cast<uint32_t>(index);
        outputs.push_back(output);
    }
    return outputs.empty() ? Answer::NotFound : Answer::Found;
}

Answer parseMempool(const std::string& body, int status, std::string& error) {
    Kas::Json json;
    std::string parseError;
    if (!Kas::parseJson(body, json, parseError)) {
        error = "broken mempool answer (" + std::to_string(status) + ")";
        return Answer::Error;
    }
    std::string refusal;
    if (!succeeded(json, refusal)) {
        // Only a plain "not found" counts as not there; anything else (busy, limits, errors) is asked again.
        if (lower(refusal).find("not found") != std::string::npos) return Answer::NotFound;
        error = refusal;
        return Answer::Error;
    }
    if (status < 200 || status >= 300) {
        error = "the node answered " + std::to_string(status);
        return Answer::Error;
    }
    return Answer::Mempool;
}

// ---- Worker -------------------------------------------------------------------------------------------------------------

struct Worker::Shared {
    std::unique_ptr<Backend> backend;
    std::deque<Job> jobs;
    std::vector<Result> results;
    std::atomic<bool> stopping{false};
    // Questions taken but not answered yet (for deduplication).
    std::vector<Job> busy;
#ifdef _WIN32
    CRITICAL_SECTION lock;
    HANDLE thread = nullptr;
    void enter() { EnterCriticalSection(&lock); }
    void leave() { LeaveCriticalSection(&lock); }
    static void nap() { Sleep(40); }
    static unsigned __stdcall threadMain(void* self) {
        static_cast<Shared*>(self)->loop();
        return 0;
    }
#else
    pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_t thread;
    bool started = false;
    void enter() { pthread_mutex_lock(&lock); }
    void leave() { pthread_mutex_unlock(&lock); }
    static void nap() {
        timespec pause{0, 40 * 1000 * 1000};
        nanosleep(&pause, nullptr);
    }
    static void* threadMain(void* self) {
        static_cast<Shared*>(self)->loop();
        return nullptr;
    }
#endif
    static bool same(const Job& a, const Job& b) { return a.tag == b.tag && a.txid == b.txid && a.address == b.address; }
    void loop() {
        while (!stopping.load()) {
            Job job;
            bool have = false;
            enter();
            if (!jobs.empty()) {
                job = jobs.front();
                jobs.pop_front();
                busy.push_back(job);
                have = true;
            }
            leave();
            if (!have) {
                nap();
                continue;
            }
            Result result;
            result.job = job;
            if (job.tag == 0) {
                if (backend->virtualDaa(result.lookup.virtualDaa, result.lookup.error)) result.lookup.answer = Answer::NotFound;
                else result.lookup.virtualDaa = 0;
            } else {
                result.lookup = backend->lookup(job.txid, job.address);
            }
            enter();
            for (size_t i = 0; i < busy.size(); i++) {
                if (same(busy[i], job)) {
                    busy.erase(busy.begin() + static_cast<std::ptrdiff_t>(i));
                    break;
                }
            }
            results.push_back(result);
            leave();
        }
    }
};

Worker::Worker(std::unique_ptr<Backend> backend) : shared(new Shared()) {
    shared->backend = std::move(backend);
#ifdef _WIN32
    InitializeCriticalSection(&shared->lock);
    shared->thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, Shared::threadMain, shared.get(), 0, nullptr));
#else
    shared->started = pthread_create(&shared->thread, nullptr, Shared::threadMain, shared.get()) == 0;
#endif
}

Worker::~Worker() {
    shared->stopping.store(true);
#ifdef _WIN32
    if (shared->thread != nullptr) {
        WaitForSingleObject(shared->thread, INFINITE);
        CloseHandle(shared->thread);
    }
    DeleteCriticalSection(&shared->lock);
#else
    if (shared->started) pthread_join(shared->thread, nullptr);
    pthread_mutex_destroy(&shared->lock);
#endif
}

bool Worker::ask(const Job& job) {
    shared->enter();
    bool queued = false;
    bool known = false;
    for (const Job& waiting : shared->jobs) known = known || Shared::same(waiting, job);
    for (const Job& waiting : shared->busy) known = known || Shared::same(waiting, job);
    if (!known && shared->jobs.size() < 256) {
        shared->jobs.push_back(job);
        queued = true;
    }
    shared->leave();
    return queued;
}

std::vector<Worker::Result> Worker::poll() {
    std::vector<Result> taken;
    shared->enter();
    taken.swap(shared->results);
    shared->leave();
    return taken;
}

size_t Worker::waiting() const {
    shared->enter();
    size_t count = shared->jobs.size() + shared->busy.size();
    shared->leave();
    return count;
}

} // namespace Chain
} // namespace Tomulo
