#include "wallet.hpp"

#include "wallet_internal.hpp"

#include <atomic>
#include <cstring>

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
#include <fcntl.h>
#include <pthread.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace Tomulo {
namespace {

void wipeText(std::string& text) { Htn::wipe(text); }

} // namespace

struct HtnWallet::Core {
    enum Job { JobSave, JobUnlock, JobRefresh, JobSubmit };

    std::atomic<int> phase;
    std::atomic<int> stop;
    Job job;
    std::string password;
    std::string requestWords;
    std::string submitJson;
    std::string requestReceive;
    std::string requestChange;
    std::vector<uint8_t> requestReceiveScript;
    std::vector<uint8_t> requestChangeScript;

    bool resultOk = false;
    std::string resultError;
    Htn::Account resultAccount;
    std::vector<Htn::Coin> resultCoins;
    uint64_t resultBalance = 0;
    uint64_t resultDaa = 0;
    std::string resultTxid;

    bool isUnlocked = false;
    bool known = false;
    uint64_t shownBalance = 0;
    uint64_t virtualDaa = 0;
    std::string receiveAddress;
    std::string changeAddress;
    std::vector<uint8_t> receiveScript;
    std::vector<uint8_t> changeScript;
    std::vector<Htn::Coin> coins;
    Htn::ExtendedKey secret;
    std::string words;
    std::string lastError;
    std::string lastTxid;
    // A signed parcel payment waiting for the server's word, and the coins the payment being sent spends.
    std::string preparedJson;
    std::string preparedTxid;
    std::vector<std::pair<std::string, uint32_t>> preparedSpends;
    std::vector<std::pair<std::string, uint32_t>> submittedSpends;

#ifdef _WIN32
    HANDLE thread = nullptr;
    HANDLE wake = nullptr;
    HANDLE lockHandle = INVALID_HANDLE_VALUE;
#else
    pthread_t thread;
    bool threadStarted = false;
    int wakeRead = -1;
    int wakeWrite = -1;
    int lockFd = -1;
#endif
    bool lockHeld = false;

    Core() : phase(0), stop(0) {}

    // The thread start has to be a plain function. It lives on Core so it can see this private type.
#ifdef _WIN32
    static unsigned __stdcall threadMain(void* argument) {
        static_cast<Core*>(argument)->run();
        return 0;
    }
#else
    static void* threadMain(void* argument) {
        static_cast<Core*>(argument)->run();
        return nullptr;
    }
#endif

    void signal() {
#ifdef _WIN32
        if (wake != nullptr) SetEvent(wake);
#else
        if (wakeWrite >= 0) {
            char byte = 1;
            (void)::write(wakeWrite, &byte, 1);
        }
#endif
    }

    bool acquireLock(std::string& error) {
        if (lockHeld) return true;
        std::string path = std::string(HtnWallet::fileName) + ".lock";
#ifdef _WIN32
        lockHandle = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (lockHandle == INVALID_HANDLE_VALUE) {
            error = "could not open the wallet";
            return false;
        }
        OVERLAPPED overlapped;
        std::memset(&overlapped, 0, sizeof(overlapped));
        if (!LockFileEx(lockHandle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &overlapped)) {
            CloseHandle(lockHandle);
            lockHandle = INVALID_HANDLE_VALUE;
            error = "the wallet is open in another program";
            return false;
        }
#else
        lockFd = ::open(path.c_str(), O_RDONLY | O_CREAT, 0600);
        if (lockFd < 0 || ::flock(lockFd, LOCK_EX | LOCK_NB) != 0) {
            if (lockFd >= 0) ::close(lockFd);
            lockFd = -1;
            error = "the wallet is open in another program";
            return false;
        }
#endif
        lockHeld = true;
        return true;
    }

    void releaseLock() {
        if (!lockHeld) return;
#ifdef _WIN32
        OVERLAPPED overlapped;
        std::memset(&overlapped, 0, sizeof(overlapped));
        UnlockFileEx(lockHandle, 0, 1, 0, &overlapped);
        CloseHandle(lockHandle);
        lockHandle = INVALID_HANDLE_VALUE;
#else
        ::flock(lockFd, LOCK_UN);
        ::close(lockFd);
        lockFd = -1;
#endif
        lockHeld = false;
    }

    void clearRequest() {
        wipeText(password);
        wipeText(requestWords);
        submitJson.clear();
    }

    void finishUnlocked(Htn::Account& account) {
        secret.wipeSecret();
        secret = account.key;
        receiveAddress = account.receive;
        changeAddress = account.change;
        receiveScript = account.receiveScript;
        changeScript = account.changeScript;
        isUnlocked = true;
        account.wipe();
    }

    void runJob() {
        resultOk = false;
        resultError.clear();
        resultAccount.wipe();
        resultCoins.clear();
        resultTxid.clear();
        if (job == JobSave) {
            if (Htn::fileExists(fileName)) resultError = "a wallet file is already on this computer";
            else if (!acquireLock(resultError)) {
            } else if (!Htn::deriveAccount(requestWords, resultAccount, resultError)) {
                releaseLock();
            } else {
                Htn::KeysDocument document;
                document.version = 1;
                document.threads = 8;
                document.xpub = resultAccount.xpub;
                document.lastUsedExternal = 1;
                document.lastUsedInternal = 1;
                if (!Htn::encryptMnemonic(requestWords, password, document.cipher, document.salt, resultError) ||
                    !Htn::writeKeysDocument(fileName, document, resultError)) {
                    resultAccount.wipe();
                    releaseLock();
                } else resultOk = true;
            }
        } else if (job == JobUnlock) {
            Htn::KeysDocument document;
            std::string opened;
            if (!Htn::fileExists(fileName)) resultError = "there is no wallet on this computer";
            else if (!acquireLock(resultError)) {
            } else if (!Htn::readKeysDocument(fileName, document, resultError)) {
                releaseLock();
            } else if (!Htn::decryptMnemonic(document, password, opened, resultError)) {
                releaseLock();
            } else if (!Htn::deriveAccount(opened, resultAccount, resultError)) {
                wipeText(opened);
                releaseLock();
            } else if (resultAccount.xpub != document.xpub) {
                resultError = "the wallet file does not match this phrase";
                resultAccount.wipe();
                wipeText(opened);
                releaseLock();
            } else {
                wipeText(opened);
                resultOk = true;
            }
        } else if (job == JobRefresh) {
            resultOk = Htn::fetchCoins(requestReceive, requestChange, requestReceiveScript, requestChangeScript, resultCoins,
                                       resultBalance, resultDaa, resultError);
        } else if (job == JobSubmit) {
            resultOk = Htn::submitTransaction(submitJson, resultTxid, resultError);
        }
        clearRequest();
    }

    void run() {
        while (stop.load(std::memory_order_acquire) == 0) {
#ifdef _WIN32
            WaitForSingleObject(wake, INFINITE);
#else
            char byte = 0;
            if (::read(wakeRead, &byte, 1) != 1) break;
#endif
            if (stop.load(std::memory_order_acquire) != 0) break;
            if (phase.load(std::memory_order_acquire) != 1) continue;
            runJob();
            phase.store(2, std::memory_order_release);
        }
    }

    std::string post(Job next) {
        if (phase.load(std::memory_order_acquire) != 0) return "still working";
        job = next;
        phase.store(1, std::memory_order_release);
        signal();
        return std::string();
    }
};

HtnWallet::HtnWallet() : core(new Core()) {
    Htn::initSecp();
#ifdef _WIN32
    core->wake = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    core->thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, Core::threadMain, core, 0, nullptr));
#else
    int pipes[2] = {-1, -1};
    if (::pipe(pipes) == 0) {
        core->wakeRead = pipes[0];
        core->wakeWrite = pipes[1];
        core->threadStarted = ::pthread_create(&core->thread, nullptr, Core::threadMain, core) == 0;
    }
#endif
}

HtnWallet::~HtnWallet() {
    if (core == nullptr) return;
    core->stop.store(1, std::memory_order_release);
    core->signal();
#ifdef _WIN32
    if (core->thread != nullptr) {
        WaitForSingleObject(core->thread, INFINITE);
        CloseHandle(core->thread);
    }
    if (core->wake != nullptr) CloseHandle(core->wake);
#else
    if (core->threadStarted) pthread_join(core->thread, nullptr);
    if (core->wakeRead >= 0) ::close(core->wakeRead);
    if (core->wakeWrite >= 0) ::close(core->wakeWrite);
#endif
    core->releaseLock();
    core->secret.wipeSecret();
    wipeText(core->words);
    wipeText(core->password);
    wipeText(core->requestWords);
    core->resultAccount.wipe();
    Htn::shutdownSecp();
    delete core;
    core = nullptr;
}

bool HtnWallet::fileExists() const { return Htn::fileExists(fileName); }
bool HtnWallet::unlocked() const { return core->isUnlocked; }
bool HtnWallet::busy() const { return core->phase.load(std::memory_order_acquire) != 0; }
bool HtnWallet::balanceKnown() const { return core->known; }
uint64_t HtnWallet::balanceSompi() const { return core->shownBalance; }
std::string HtnWallet::balanceText() const { return Htn::formatSompi(core->shownBalance); }
const std::string& HtnWallet::address() const { return core->receiveAddress; }
const std::string& HtnWallet::mnemonic() const { return core->words; }
const std::string& HtnWallet::status() const { return core->lastError; }
const std::string& HtnWallet::txid() const { return core->lastTxid; }

std::string HtnWallet::makeMnemonic() {
    std::string words;
    std::string error;
    if (!Htn::makeMnemonic(words, error)) {
        core->lastError = error;
        return std::string();
    }
    wipeText(core->words);
    core->words.swap(words);
    return core->words;
}

void HtnWallet::discardMnemonic() { wipeText(core->words); }

std::string HtnWallet::startSave(const std::string& words, const std::string& password) {
    if (core->phase.load(std::memory_order_acquire) != 0) return "still working";
    if (fileExists()) return "a wallet file is already on this computer";
    if (password.size() < 8) return "password must be at least 8 characters";
    std::string phrase = words;
    std::string error;
    if (!Htn::normalizeMnemonic(phrase, error)) return error.empty() ? "those words are not a Hoosat recovery phrase" : error;
    core->requestWords.swap(phrase);
    core->password = password;
    return core->post(Core::JobSave);
}

std::string HtnWallet::startUnlock(const std::string& password) {
    if (core->phase.load(std::memory_order_acquire) != 0) return "still working";
    if (password.size() < 8) return "password must be at least 8 characters";
    core->password = password;
    return core->post(Core::JobUnlock);
}

void HtnWallet::lock() {
    if (core->phase.load(std::memory_order_acquire) != 0) {
        core->lastError = "still working";
        return;
    }
    core->secret.wipeSecret();
    core->isUnlocked = false;
    core->receiveAddress.clear();
    core->changeAddress.clear();
    core->receiveScript.clear();
    core->changeScript.clear();
    core->coins.clear();
    core->known = false;
    core->shownBalance = 0;
    core->preparedJson.clear();
    core->preparedTxid.clear();
    core->preparedSpends.clear();
    wipeText(core->words);
    core->releaseLock();
}

std::string HtnWallet::startRefresh() {
    if (!core->isUnlocked) return "the wallet is locked";
    if (core->phase.load(std::memory_order_acquire) != 0) return "still working";
    core->requestReceive = core->receiveAddress;
    core->requestChange = core->changeAddress;
    core->requestReceiveScript = core->receiveScript;
    core->requestChangeScript = core->changeScript;
    return core->post(Core::JobRefresh);
}

std::string HtnWallet::send(const std::string& toAddress, const std::string& amountText) {
    if (!core->isUnlocked) return "the wallet is locked";
    if (core->phase.load(std::memory_order_acquire) != 0) return "still working";
    bool sendAll = false;
    uint64_t amount = 0;
    std::string error;
    if (!Htn::parseHtnAmount(amountText, sendAll, amount, error)) return error;
    Htn::SignedTransaction transaction;
    if (!Htn::signPayment(core->secret, core->coins, core->virtualDaa, toAddress, sendAll, amount, transaction, error)) return error;
    core->submitJson = transaction.json;
    core->lastTxid = transaction.txid;
    core->submittedSpends.clear();
    return core->post(Core::JobSubmit);
}

std::string HtnWallet::signLink(const uint8_t challenge[32], const std::string& playerName, std::string& receive, std::string& change,
                                uint8_t receiveSignature[64], uint8_t changeSignature[64]) {
    if (!core->isUnlocked) return "the wallet is locked";
    std::string error;
    if (!Htn::signParcelLink(core->secret, challenge, playerName, receive, change, receiveSignature, changeSignature, error)) return error;
    return std::string();
}

std::string HtnWallet::prepareParcelPayment(const std::string& address, uint64_t sompi, uint64_t minChange, uint64_t uniqueSompi,
                                            std::string& txid, Net::ParcelTx& parts) {
    if (!core->isUnlocked) return "the wallet is locked";
    if (core->phase.load(std::memory_order_acquire) != 0) return "still working";
    if (!core->known) return "the balance is not known yet (refresh)";
    Htn::SignedTransaction transaction;
    std::string error;
    if (!Htn::signParcelPayment(core->secret, core->coins, core->virtualDaa, address, sompi, minChange, uniqueSompi, transaction, parts, error))
        return error;
    core->preparedJson = transaction.json;
    core->preparedTxid = transaction.txid;
    core->preparedSpends.clear();
    for (const Net::ParcelTx::Input& input : parts.inputs) {
        core->preparedSpends.emplace_back(Htn::hexEncode(input.txid.data(), 32), input.index);
    }
    txid = transaction.txid;
    return std::string();
}

std::string HtnWallet::submitPrepared() {
    if (core->preparedJson.empty()) return "no payment is waiting";
    if (core->phase.load(std::memory_order_acquire) != 0) return "still working";
    core->submitJson = core->preparedJson;
    core->lastTxid = core->preparedTxid;
    core->submittedSpends = core->preparedSpends;
    core->preparedJson.clear();
    core->preparedTxid.clear();
    core->preparedSpends.clear();
    return core->post(Core::JobSubmit);
}

void HtnWallet::discardPrepared() {
    core->preparedJson.clear();
    core->preparedTxid.clear();
    core->preparedSpends.clear();
}

bool HtnWallet::hasPrepared() const { return !core->preparedJson.empty(); }

HtnWallet::Event HtnWallet::tick() {
    if (core->phase.load(std::memory_order_acquire) != 2) return None;
    const bool ok = core->resultOk;
    const Core::Job job = core->job;
    core->lastError = core->resultError;
    if (ok && (job == Core::JobSave || job == Core::JobUnlock)) {
        core->finishUnlocked(core->resultAccount);
        wipeText(core->words);
        core->known = false;
        core->shownBalance = 0;
        core->coins.clear();
    } else if (ok && job == Core::JobRefresh) {
        core->coins.swap(core->resultCoins);
        core->shownBalance = core->resultBalance;
        core->virtualDaa = core->resultDaa;
        core->known = true;
        core->lastError.clear();
    } else if (ok && job == Core::JobSubmit) {
        if (!core->resultTxid.empty()) core->lastTxid = core->resultTxid;
        // Those coins are spent now: not offered again before the next refresh.
        std::vector<Htn::Coin> left;
        for (Htn::Coin& coin : core->coins) {
            const std::string id = Htn::hexEncode(coin.txid, 32);
            bool spent = false;
            for (const auto& spend : core->submittedSpends) spent = spent || (spend.first == id && spend.second == coin.index);
            if (!spent) left.push_back(coin);
        }
        core->coins.swap(left);
        core->submittedSpends.clear();
    } else {
        core->resultAccount.wipe();
    }
    core->resultError.clear();
    core->resultTxid.clear();
    core->phase.store(0, std::memory_order_release);
    if (!ok) return Failed;
    if (job == Core::JobSave) return Saved;
    if (job == Core::JobUnlock) return Unlocked;
    if (job == Core::JobRefresh) return Refreshed;
    return Sent;
}

} // namespace Tomulo
