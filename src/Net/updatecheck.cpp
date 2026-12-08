#include "Net/updatecheck.hpp"

#include "Net/http.hpp"
#include "tinygltf/json.hpp"

#include <atomic>
#include <cctype>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

namespace Tomulo {
    namespace Net {
        namespace {
            // The leading dotted numbers of a version: "1.7.1-cd402e6" -> 1, 7, 1. Empty when it does not start with a digit.
            std::vector<unsigned long> versionParts(const std::string& text) {
                std::vector<unsigned long> parts;
                size_t i = 0;
                while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
                    unsigned long part = 0;
                    size_t digits = 0;
                    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
                        if (++digits > 9) {
                            return {};
                        }
                        part = part * 10 + static_cast<unsigned long>(text[i] - '0');
                        i++;
                    }
                    parts.push_back(part);
                    if (i + 1 < text.size() && text[i] == '.' && std::isdigit(static_cast<unsigned char>(text[i + 1]))) {
                        i++;
                    } else {
                        break;
                    }
                }
                return parts;
            }
            std::string printable(const std::string& text, size_t most) {
                std::string out;
                for (unsigned char c : text) {
                    if (out.size() >= most) {
                        break;
                    }
                    if (c >= 32 && c < 127) {
                        out += static_cast<char>(c);
                    }
                }
                return out;
            }
        }

        int compareVersions(const std::string& a, const std::string& b, bool* valid) {
            const std::vector<unsigned long> pa = versionParts(a), pb = versionParts(b);
            if (valid != nullptr) {
                *valid = !pa.empty() && !pb.empty();
            }
            for (size_t i = 0; i < pa.size() || i < pb.size(); i++) {
                const unsigned long x = i < pa.size() ? pa[i] : 0, y = i < pb.size() ? pb[i] : 0;
                if (x != y) {
                    return x < y ? -1 : 1;
                }
            }
            return 0;
        }

        bool parseUpdateManifest(const std::string& json, const std::string& product, UpdateInfo& out) {
            const nlohmann::json root = nlohmann::json::parse(json, nullptr, false);
            if (root.is_discarded() || !root.is_object()) {
                return false;
            }
            const auto entry = root.find(product);
            if (entry == root.end() || !entry->is_object()) {
                return false;
            }
            const auto version = entry->find("version");
            if (version == entry->end() || !version->is_string()) {
                return false;
            }
            UpdateInfo info;
            info.version = printable(version->get<std::string>(), 32);
            if (versionParts(info.version).empty()) {
                return false;
            }
            const auto security = entry->find("security");
            info.security = security != entry->end() && security->is_boolean() && security->get<bool>();
            const auto notes = entry->find("notes");
            if (notes != entry->end() && notes->is_string()) {
                info.notes = printable(notes->get<std::string>(), MaxUpdateNotes);
            }
            out = info;
            return true;
        }

        struct UpdateCheck::State {
            std::atomic<bool> stopped{false};
            std::atomic<bool> running{false};
            mutable std::mutex mutex;
            bool found = false;
            UpdateInfo info;
        };

        void UpdateCheck::start(const std::string& product, const std::string& current, int repeatHours,
                                std::function<void(const UpdateInfo&)> onNewer) {
            stop();
            state = std::make_shared<State>();
            state->running = true;
            std::shared_ptr<State> shared = state;
            std::thread([shared, product, current, repeatHours, onNewer]() {
                std::string told;
                while (!shared->stopped) {
                    int status = 0;
                    std::string response, error;
                    UpdateInfo info;
                    bool valid = false;
                    if (httpRequest("GET", UpdateManifestUrl, nullptr, 10, status, response, error) && status == 200 &&
                        parseUpdateManifest(response, product, info) && compareVersions(info.version, current, &valid) > 0 && valid &&
                        !shared->stopped) {
                        {
                            std::lock_guard<std::mutex> lock(shared->mutex);
                            shared->found = true;
                            shared->info = info;
                        }
                        if (onNewer && info.version != told) {
                            told = info.version;
                            onNewer(info);
                        }
                    }
                    if (repeatHours <= 0) {
                        break;
                    }
                    // (A minute at a time, so a stopped check ends within one.)
                    for (int minute = 0; minute < repeatHours * 60 && !shared->stopped; minute++) {
                        std::this_thread::sleep_for(std::chrono::minutes(1));
                    }
                }
                shared->running = false;
            }).detach();
        }

        void UpdateCheck::stop() {
            if (state) {
                state->stopped = true;
                std::lock_guard<std::mutex> lock(state->mutex);
                state->found = false;
            }
            state.reset();
        }

        bool UpdateCheck::newer(UpdateInfo& out) const {
            if (!state) {
                return false;
            }
            std::lock_guard<std::mutex> lock(state->mutex);
            if (!state->found) {
                return false;
            }
            out = state->info;
            return true;
        }

        bool UpdateCheck::running() const {
            return state && state->running;
        }
    }
}
