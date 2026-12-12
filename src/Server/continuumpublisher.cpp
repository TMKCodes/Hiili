#include "continuumpublisher.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <set>
#include <sstream>

#include <monocypher.h>

#include "Game/continuum.hpp"
#include "Net/http.hpp"
#include "tinygltf/json.hpp"

namespace Tomulo {
    namespace {
        using Json = nlohmann::json;

        // 128 bits of BLAKE2b as hex: what a file or a record's content is, to tell whether it was stored already.
        std::string hashOf(const std::string& bytes) {
            uint8_t hash[16];
            crypto_blake2b(hash, sizeof(hash), reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
            static const char digits[] = "0123456789abcdef";
            std::string out;
            for (uint8_t b : hash) {
                out += digits[b >> 4];
                out += digits[b & 15];
            }
            return out;
        }
        bool readText(const std::string& path, std::string& out) {
            std::ifstream in(path, std::ios::binary);
            if (!in) return false;
            std::ostringstream text;
            text << in.rdbuf();
            out = text.str();
            return true;
        }
        bool writeText(const std::string& path, const std::string& bytes) {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            return static_cast<bool>(out);
        }
    }

    ContinuumPublisher::~ContinuumPublisher() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        if (thread.joinable()) {
            thread.join();
        }
    }
    void ContinuumPublisher::start(const std::string& publisherUrl, const std::string& folderPath, const std::string& mobsFolder) {
        publisher = publisherUrl;
        while (!publisher.empty() && publisher.back() == '/') publisher.pop_back();
        folder = folderPath;
        mobs = mobsFolder;
        // What was stored before (for /continuum world before the first update).
        std::string text;
        if (readText(folder + "/state.json", text)) {
            const Json state = Json::parse(text, nullptr, false);
            if (state.is_object() && state.contains("world") && state["world"].is_object()) {
                latestBlob = state["world"].value("blob", std::string());
                latestPublished = state["world"].value("published", std::string());
                const Json& stored = state["world"]["stored"];
                if (stored.is_number()) latestStored = stored.get<int64_t>();
            }
        }
        if (!thread.joinable()) {
            thread = std::thread([this] { loop(); });
        }
    }
    bool ContinuumPublisher::update(Snapshot snapshot) {
        if (!thread.joinable()) {
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            pending = std::move(snapshot);
            waiting = true;
        }
        wake.notify_one();
        return true;
    }
    bool ContinuumPublisher::busy() const {
        std::lock_guard<std::mutex> lock(mutex);
        return waiting || running;
    }
    std::vector<ContinuumPublisher::Done> ContinuumPublisher::take() {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<Done> out;
        out.swap(done);
        return out;
    }
    void ContinuumPublisher::latest(std::string& blob, std::string& published) const {
        std::lock_guard<std::mutex> lock(mutex);
        blob = latestBlob;
        published = latestPublished;
    }
    int64_t ContinuumPublisher::latestStoredAt() const {
        std::lock_guard<std::mutex> lock(mutex);
        return latestStored;
    }
    void ContinuumPublisher::loop() {
        for (;;) {
            Snapshot snapshot;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this] { return stopping || waiting; });
                if (stopping) {
                    return;
                }
                snapshot = std::move(pending);
                waiting = false;
                running = true;
            }
            Done result = run(snapshot);
            std::lock_guard<std::mutex> lock(mutex);
            running = false;
            if (result.ok && !result.blob.empty()) {
                latestBlob = result.blob;
            }
            done.push_back(std::move(result));
        }
    }

    bool ContinuumPublisher::putBlob(const std::string& publisher, const std::string& bytes, const std::string& contentType, std::string& blobId, std::string& error) {
        int status = 0;
        std::string response;
        if (!Net::httpRequest("PUT", publisher + "/v1/blobs?epochs=" + std::to_string(Epochs), &bytes, contentType, 60, status, response, error)) {
            error = "the publisher did not answer (" + error + ")";
            return false;
        }
        // {"newlyCreated": {"blobObject": {"blobId": ...}}} or {"alreadyCertified": {"blobId": ...}}.
        const Json answer = Json::parse(response, nullptr, false);
        std::string id;
        if (answer.is_object()) {
            if (answer.contains("newlyCreated") && answer["newlyCreated"].is_object() && answer["newlyCreated"].contains("blobObject")
                && answer["newlyCreated"]["blobObject"].is_object()) {
                id = answer["newlyCreated"]["blobObject"].value("blobId", std::string());
            } else if (answer.contains("alreadyCertified") && answer["alreadyCertified"].is_object()) {
                id = answer["alreadyCertified"].value("blobId", std::string());
            }
        }
        if (status < 200 || status > 299 || id.empty()) {
            error = "the publisher said no (HTTP " + std::to_string(status) + ")";
            return false;
        }
        // A blob id is URL-safe base64 (43 characters today): anything else is not taken into a record.
        bool sound = id.size() >= 20 && id.size() <= 64;
        for (char c : id) sound = sound && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_');
        if (!sound) {
            error = "the publisher gave a strange blob id";
            return false;
        }
        blobId = id;
        return true;
    }

    ContinuumPublisher::Done ContinuumPublisher::run(const Snapshot& snapshot) {
        Done result;
        result.askedBy = snapshot.askedBy;
        result.statues = snapshot.statues.size();
        const bool store = !publisher.empty();
        const int64_t now = snapshot.unixNow;
        const std::string published = Continuum::rfc3339(now);
        std::error_code failed;
        std::filesystem::create_directories(folder + "/sculptures", failed);
        std::filesystem::create_directories(folder + "/chunks", failed);
        std::filesystem::create_directories(folder + "/things", failed);
        if (!failed) std::filesystem::create_directories(folder + "/mobs", failed);
        if (failed) {
            result.error = "could not make " + folder;
            return result;
        }

        // What was stored before. Saved whatever happens below, so a failed update keeps what it did store.
        Json state;
        {
            std::string text;
            if (readText(folder + "/state.json", text)) state = Json::parse(text, nullptr, false);
            if (!state.is_object()) state = Json::object();
            for (const char* key : {"files", "chunks", "local", "things", "beasts"}) {
                if (!state.contains(key) || !state[key].is_object()) state[key] = Json::object();
            }
            if (!state.contains("world") || !state["world"].is_object()) state["world"] = Json::object();
            if (!state.contains("versions") || !state["versions"].is_array()) state["versions"] = Json::array();
        }
        auto saveState = [&]() { writeText(folder + "/state.json", state.dump(1) + "\n"); };
        auto fresh = [&](const Json& entry) {
            return entry.is_object() && entry.contains("blob") && entry.value("stored", int64_t(0)) > now - static_cast<int64_t>(RestoreDays * 86400.0);
        };
        // A blob, from what was stored before when the same bytes were (and recently enough), else stored now.
        auto storeFile = [&](const std::string& bytes, const char* type, std::string& blob) {
            const std::string hash = hashOf(bytes);
            Json& entry = state["files"][hash];
            if (fresh(entry)) {
                blob = entry["blob"].get<std::string>();
                return true;
            }
            if (!putBlob(publisher, bytes, type, blob, result.error)) return false;
            entry = {{"blob", blob}, {"stored", now}};
            result.filesStored++;
            return true;
        };
        // A record (a statue's own, a gallery chunk) kept in entry: stored again when what it says changed or it is getting
        // old, as a new version that supersedes the one before. make(supersedes) writes it; storedText: what was stored, empty
        // when nothing needed to be. False when it could not be stored.
        auto storeRecord = [&](Json& entry, const std::function<std::string(const std::string&)>& make, int& count, std::string& storedText) {
            storedText.clear();
            const std::string previous = entry.is_object() ? entry.value("blob", std::string()) : std::string();
            const std::string content = hashOf(Continuum::recordContent(make(std::string())));
            if (fresh(entry) && entry.value("content", std::string()) == content) return true;
            const std::string text = make(previous.empty() ? std::string() : "walrus:" + previous);
            std::string blob;
            if (!putBlob(publisher, text, "application/json", blob, result.error)) return false;
            entry = {{"blob", blob}, {"content", content}, {"stored", now}};
            storedText = text;
            count++;
            return true;
        };

        // The statues' files: stored, and kept in <folder>/sculptures.
        std::map<uint64_t, Continuum::StatueBlobs> blobs;
        std::set<std::string> keep;
        for (const Continuum::Statue& statue : snapshot.statues) {
            const std::string glb = Continuum::sculptureGlb(statue.sculpture.block, Continuum::sculptureName(statue.sculpture));
            const std::string vox = Continuum::sculptureVox(statue.sculpture.block);
            const std::string glbName = "statue-" + std::to_string(statue.uid) + ".glb", voxName = "statue-" + std::to_string(statue.uid) + ".vox";
            keep.insert(glbName);
            keep.insert(voxName);
            const std::string local = hashOf(glb + vox);
            Json& written = state["local"][std::to_string(statue.uid)];
            if (!written.is_string() || written.get<std::string>() != local || !std::filesystem::exists(folder + "/sculptures/" + glbName)) {
                writeText(folder + "/sculptures/" + glbName, glb);
                writeText(folder + "/sculptures/" + voxName, vox);
                written = local;
            }
            // Its own record (kind "thing"), checked, then stored once its files are.
            Continuum::StatueBlobs& b = blobs[statue.uid];
            if (store && (!storeFile(glb, "model/gltf-binary", b.glb) || !storeFile(vox, "application/octet-stream", b.vox))) {
                saveState();
                return result;
            }
            auto make = [&](const std::string& supersedes) { return Continuum::statueRecord(statue, b, supersedes, published); };
            const Continuum::Validation thingCheck = Continuum::validateThingRecord(make(std::string()));
            if (!thingCheck.ok) {
                result.error = "statue " + std::to_string(statue.uid) + "'s record did not pass Continuum's checks (" + thingCheck.errors.front().path + " "
                               + thingCheck.errors.front().message + ")";
                saveState();
                return result;
            }
            const std::string thingFile = folder + "/things/statue-" + std::to_string(statue.uid) + ".json";
            if (!store) {
                writeText(thingFile, make(std::string()));
                continue;
            }
            std::string storedText;
            if (!storeRecord(state["things"][std::to_string(statue.uid)], make, result.recordsStored, storedText)) {
                saveState();
                return result;
            }
            if (!storedText.empty() || !std::filesystem::exists(thingFile)) writeText(thingFile, storedText.empty() ? make(std::string()) : storedText);
            b.record = state["things"][std::to_string(statue.uid)]["blob"].get<std::string>();
        }
        for (const auto& entry : std::filesystem::directory_iterator(folder + "/sculptures", failed)) {
            if (keep.count(entry.path().filename().string()) == 0) std::filesystem::remove(entry.path(), failed);
        }
        for (const auto& entry : std::filesystem::directory_iterator(folder + "/things", failed)) {
            if (keep.count(entry.path().stem().string() + ".glb") == 0) std::filesystem::remove(entry.path(), failed);
        }
        for (const char* key : {"local", "things"}) {
            for (auto it = state[key].begin(); it != state[key].end();) {
                if (keep.count("statue-" + it.key() + ".glb") == 0) it = state[key].erase(it);
                else ++it;
            }
        }

        // The beasts, as hiili_continuummobs exported them (in id order): each its own record and model, like a statue's.
        std::set<std::string> beasts;
        if (!mobs.empty() && std::filesystem::is_directory(mobs)) {
            std::vector<std::string> ids;
            for (const auto& entry : std::filesystem::directory_iterator(mobs, failed)) {
                const std::string id = entry.path().filename().string();
                // Only what the tool names its beasts ("mob-" and a-z, 0-9, -): the id is a folder name here and in the record.
                bool sound = id.size() > 4 && id.size() <= 64 && id.compare(0, 4, "mob-") == 0;
                for (char c : id) sound = sound && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-');
                if (sound && entry.is_directory()) ids.push_back(id);
            }
            std::sort(ids.begin(), ids.end());
            for (const std::string& id : ids) {
                std::string exported, glb;
                if (!readText(mobs + "/" + id + "/record.json", exported) || !readText(mobs + "/" + id + "/mob.glb", glb)) continue;
                const Json base = Json::parse(exported, nullptr, false);
                if (!base.is_object() || base.value("id", std::string()) != id || base.value("game", std::string()) != "hiili") {
                    result.error = "beast " + id + "'s exported record is not Hiili's " + id;
                    saveState();
                    return result;
                }
                beasts.insert(id);
                const std::string dir = folder + "/mobs/" + id;
                std::filesystem::create_directories(dir, failed);
                std::string old;
                if (!readText(dir + "/mob.glb", old) || old != glb) writeText(dir + "/mob.glb", glb);
                std::string glbBlob;
                if (store && !storeFile(glb, "model/gltf-binary", glbBlob)) {
                    saveState();
                    return result;
                }
                // The exported record, published now, its model where it was stored, naming the version before it.
                auto make = [&](const std::string& supersedes) {
                    Json record = base;
                    record["published"] = published;
                    if (!record.contains("origin") || !record["origin"].is_object()) record["origin"] = Json::object();
                    record["origin"].erase("supersedes");
                    if (!supersedes.empty()) record["origin"]["supersedes"] = supersedes;
                    if (!glbBlob.empty()) record["assets"]["mob.glb"] = glbBlob;
                    return record.dump() + "\n";
                };
                const Continuum::Validation check = Continuum::validateThingRecord(make(std::string()));
                if (!check.ok) {
                    result.error = "beast " + id + "'s record did not pass Continuum's checks ("
                                   + (check.errors.empty() ? std::string() : check.errors.front().path + " " + check.errors.front().message) + ")";
                    saveState();
                    return result;
                }
                const std::string recordFile = dir + "/record.json";
                if (!store) {
                    writeText(recordFile, make(std::string()));
                    continue;
                }
                std::string storedText;
                if (!storeRecord(state["beasts"][id], make, result.beastsStored, storedText)) {
                    saveState();
                    return result;
                }
                if (!storedText.empty() || !std::filesystem::exists(recordFile)) writeText(recordFile, storedText.empty() ? make(std::string()) : storedText);
            }
        }
        result.beasts = beasts.size();
        for (const auto& entry : std::filesystem::directory_iterator(folder + "/mobs", failed)) {
            if (beasts.count(entry.path().filename().string()) == 0) std::filesystem::remove_all(entry.path(), failed);
        }
        for (auto it = state["beasts"].begin(); it != state["beasts"].end();) {
            if (beasts.count(it.key()) == 0) it = state["beasts"].erase(it);
            else ++it;
        }

        // The chunks, checked against the main record as it will be (its chunk refs are not known yet; a ref is not checked).
        static const std::vector<Continuum::ItemEntry> items = Continuum::hiiliItems();
        result.items = items.size();
        const std::vector<std::string> chunkIds = Continuum::galleryChunks(snapshot.statues.size());
        std::vector<std::string> refs;
        for (const std::string& id : chunkIds) refs.push_back("chunks/" + id + ".json");
        std::shared_ptr<const Continuum::Record> provisional;
        const Continuum::Validation mainCheck = Continuum::validate(Continuum::worldRecord(items, snapshot.statues.size(), refs, std::string(), published), &provisional);
        if (!mainCheck.ok) {
            result.error = "the world record did not pass Continuum's checks (" + mainCheck.errors.front().path + " " + mainCheck.errors.front().message + ")";
            saveState();
            return result;
        }
        for (size_t i = 0; i < chunkIds.size(); i++) {
            auto make = [&](const std::string& supersedes) { return Continuum::galleryChunk(snapshot.statues, i, blobs, supersedes, published); };
            const std::string text = make(std::string());
            const Continuum::Validation check = Continuum::validateChunk(text, *provisional);
            if (!check.ok) {
                result.error = "gallery chunk " + chunkIds[i] + " did not pass Continuum's checks (" + check.errors.front().path + " " + check.errors.front().message + ")";
                saveState();
                return result;
            }
            if (!store) {
                writeText(folder + "/chunks/" + chunkIds[i] + ".json", text);
                continue;
            }
            Json& entry = state["chunks"][chunkIds[i]];
            std::string storedText;
            if (!storeRecord(entry, make, result.chunksStored, storedText)) {
                saveState();
                return result;
            }
            if (!storedText.empty()) writeText(folder + "/chunks/" + chunkIds[i] + ".json", storedText);
            refs[i] = "walrus:" + entry["blob"].get<std::string>();
        }
        for (auto it = state["chunks"].begin(); it != state["chunks"].end();) {
            if (std::find(chunkIds.begin(), chunkIds.end(), it.key()) == chunkIds.end()) it = state["chunks"].erase(it);
            else ++it;
        }
        for (const auto& entry : std::filesystem::directory_iterator(folder + "/chunks", failed)) {
            const std::string name = entry.path().stem().string();
            if (std::find(chunkIds.begin(), chunkIds.end(), name) == chunkIds.end()) std::filesystem::remove(entry.path(), failed);
        }

        // The main record: a new version when anything in it changed (or the last one is getting old).
        Json& world = state["world"];
        const std::string previous = world.value("blob", std::string());
        const std::string content = hashOf(Continuum::recordContent(Continuum::worldRecord(items, snapshot.statues.size(), refs, std::string(), published)));
        if (store && fresh(world) && world.value("content", std::string()) == content) {
            result.ok = true;
            // (The beasts are not in the world record: one stored is still news.)
            result.changed = result.beastsStored > 0;
            result.blob = previous;
            saveState();
            return result;
        }
        // The version before it is the one it supersedes (origin.parent stays null: a new version is no remix).
        const std::string record = Continuum::worldRecord(items, snapshot.statues.size(), refs, store && !previous.empty() ? "walrus:" + previous : std::string(), published);
        const Continuum::Validation check = Continuum::validate(record);
        if (!check.ok) {
            result.error = "the world record did not pass Continuum's checks (" + check.errors.front().path + " " + check.errors.front().message + ")";
            saveState();
            return result;
        }
        writeText(folder + "/world.json", record);
        result.ok = true;
        result.changed = true;
        if (store) {
            std::string blob;
            if (!putBlob(publisher, record, "application/json", blob, result.error)) {
                result.ok = false;
                saveState();
                return result;
            }
            world = {{"blob", blob}, {"content", content}, {"published", published}, {"stored", now}};
            state["versions"].push_back({{"blob", blob}, {"published", published}, {"statues", snapshot.statues.size()}});
            result.blob = blob;
            writeText(folder + "/latest.txt", "walrus:" + blob + "\n");
            std::lock_guard<std::mutex> lock(mutex);
            latestPublished = published;
            latestStored = now;
        }
        saveState();
        return result;
    }
}
