#include "Game/continuum.hpp"
#include "Game/continuumshapes.hpp"
#include "Game/dyeing.hpp"

#include "tinygltf/json.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <map>
#include <set>
#include <utility>

// The validator follows packages/world/src/validate.ts line for line (the same checks in the same order, so the first error's
// path is the reference's too), the roll packages/world/src/roll.ts. Text lengths count UTF-16 units, as JavaScript's do.

namespace Tomulo {
    namespace Continuum {
        // The record's own key order is kept: a table's entries roll in it, and errors come in it.
        using Json = nlohmann::ordered_json;

        struct Record {
            Json json;
        };

        uint32_t fnv1a32(const std::string& text) {
            uint32_t h = 0x811c9dc5u;
            for (unsigned char byte : text) {
                h ^= byte;
                h *= 0x01000193u;
            }
            return h;
        }

        namespace {
            // packages/world/src/validate.ts LIMITS.
            constexpr size_t LimitPlaces = 256, LimitThingsPerPlace = 256, LimitExitsPerPlace = 32, LimitDoors = 64, LimitEntries = 64;
            constexpr size_t LimitDescription = 2000, LimitName = 120, LimitComponents = 32, LimitComponentBytes = 4096;
            constexpr size_t LimitId = 128, LimitAuthor = 128, LimitRef = 256, LimitAssets = 64, LimitAssetName = 128;

            // The vocabulary (packages/world/vocab/continuum.vocab.0.json).
            const std::set<std::string>& nouns() {
                static const std::set<std::string> words = {"place", "exit", "door", "ground", "water", "path", "structure", "plant", "rock",
                                                            "item", "creature", "npc", "container", "seat", "light", "sign"};
                return words;
            }
            const std::set<std::string>& verbs() {
                static const std::set<std::string> words = {"go", "look", "talk", "say", "give", "take", "drop", "use", "open", "sit", "fish",
                                                            "fight", "trade", "wave", "enter"};
                return words;
            }
            const std::set<std::string>& sharedComponents() {
                static const std::set<std::string> words = {"size", "holdable", "owner", "model"};
                return words;
            }

            // JavaScript's String.length: UTF-16 units (a character past U+FFFF is two).
            size_t jsLength(const std::string& text) {
                size_t units = 0;
                for (unsigned char byte : text) {
                    if ((byte & 0xC0) != 0x80) {
                        units += byte >= 0xF0 ? 2 : 1;
                    }
                }
                return units;
            }

            bool lowerDigit(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }
            bool alnum(char c) { return lowerDigit(c) || (c >= 'A' && c <= 'Z'); }
            bool hexDigit(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
            // [a-z0-9][a-z0-9-]{0,tail}
            bool slugPart(const std::string& s, size_t from, size_t to, size_t tail) {
                if (to <= from || to - from > tail + 1 || !lowerDigit(s[from])) {
                    return false;
                }
                for (size_t i = from + 1; i < to; i++) {
                    if (!lowerDigit(s[i]) && s[i] != '-') {
                        return false;
                    }
                }
                return true;
            }
            // SLUG
            bool isSlug(const std::string& s) { return slugPart(s, 0, s.size(), 63); }
            // EXIT_TO: an optional "chunk:" before a place id.
            bool isExitTo(const std::string& s) {
                const size_t colon = s.find(':');
                if (colon == std::string::npos) {
                    return isSlug(s);
                }
                return slugPart(s, 0, colon, 63) && slugPart(s, colon + 1, s.size(), 63);
            }
            // WORD_RE: an optional "namespace/" before a word.
            bool isWord(const std::string& s) {
                const size_t slash = s.find('/');
                if (slash == std::string::npos) {
                    return isSlug(s);
                }
                return slugPart(s, 0, slash, 63) && slugPart(s, slash + 1, s.size(), 63);
            }
            // A Walrus blob id: 43 characters of A-Za-z0-9_- (32 bytes in base64url).
            bool isBlobId(const std::string& s) {
                return s.size() == 43 && std::all_of(s.begin(), s.end(), [](char c) { return alnum(c) || c == '_' || c == '-'; });
            }
            // ASSET_NAME: 1-128 of A-Za-z0-9._/- with no "..".
            bool isAssetName(const std::string& s) {
                return !s.empty() && s.size() <= LimitAssetName && s.find("..") == std::string::npos
                       && std::all_of(s.begin(), s.end(), [](char c) { return alnum(c) || c == '.' || c == '_' || c == '/' || c == '-'; });
            }
            // https:// and 1-1024 characters that are no white space.
            bool isHttpsUrl(const std::string& s, size_t from = 0) {
                const std::string head = "https://";
                if (s.compare(from, head.size(), head) != 0) return false;
                const size_t n = s.size() - from - head.size();
                return n >= 1 && n <= 1024 && std::none_of(s.begin() + static_cast<long>(from + head.size()), s.end(), [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; });
            }
            // ASSET_REF: a blob id (walrus: optional), an https URL, or before upload a local file name.
            bool isAssetRef(const std::string& s) {
                return isBlobId(s) || (s.compare(0, 7, "walrus:") == 0 && isBlobId(s.substr(7))) || isHttpsUrl(s) || isAssetName(s);
            }
            // MODEL_REF: a walrus: or https: reference (else a model names one of the record's assets).
            bool isModelRef(const std::string& s) {
                return (s.compare(0, 7, "walrus:") == 0 && isBlobId(s.substr(7))) || isHttpsUrl(s);
            }
            // WORLD_REF
            bool isWorldRef(const std::string& s) {
                const size_t mark = s.find("/world:");
                if (mark != std::string::npos && slugPart(s, 0, mark, 63) && slugPart(s, mark + 7, s.size(), 127)) {
                    return true;
                }
                if (s.compare(0, 7, "walrus:") == 0) {
                    return isBlobId(s.substr(7));
                }
                if (s.compare(0, 6, "sui:0x") == 0) {
                    const size_t n = s.size() - 6;
                    return n >= 1 && n <= 64 && std::all_of(s.begin() + 6, s.end(), hexDigit);
                }
                return false;
            }
            // LICENSE_RE
            bool isLicense(const Json& v) {
                if (!v.is_string()) {
                    return false;
                }
                const std::string& s = v.get_ref<const std::string&>();
                if (s.compare(0, 11, "LicenseRef-") == 0) {
                    const size_t n = s.size() - 11;
                    return n >= 1 && n <= 64 && std::all_of(s.begin() + 11, s.end(), [](char c) { return alnum(c) || c == '.' || c == '-'; });
                }
                return !s.empty() && s.size() <= 64 && alnum(s[0])
                       && std::all_of(s.begin() + 1, s.end(), [](char c) { return alnum(c) || c == '.' || c == '+' || c == '-'; });
            }
            bool isHexColor(const std::string& s) {
                return s.size() == 7 && s[0] == '#' && std::all_of(s.begin() + 1, s.end(), hexDigit);
            }
            // /^continuum\.vocab\/[0-9]+$/
            bool isVocab(const std::string& s) {
                const std::string head = "continuum.vocab/";
                return s.size() > head.size() && s.compare(0, head.size(), head) == 0
                       && std::all_of(s.begin() + static_cast<long>(head.size()), s.end(), [](char c) { return c >= '0' && c <= '9'; });
            }
            // RFC3339 (docs/content.md#envelope): a full date, a time with seconds (fractions optional) and a zone, that
            // Date.parse takes too.
            bool isDateTime(const std::string& s) {
                auto digits = [&](size_t at, size_t n) {
                    if (at + n > s.size()) return false;
                    for (size_t i = at; i < at + n; i++) {
                        if (s[i] < '0' || s[i] > '9') return false;
                    }
                    return true;
                };
                if (!digits(0, 4) || s.size() < 10 || s[4] != '-' || !digits(5, 2) || s[7] != '-' || !digits(8, 2)) {
                    return false;
                }
                const int month = std::stoi(s.substr(5, 2)), day = std::stoi(s.substr(8, 2));
                if (month < 1 || month > 12 || day < 1 || day > 31) {
                    return false;
                }
                size_t i = 10;
                if (i == s.size() || (s[i] != 'T' && s[i] != 't')) {
                    return false;
                }
                i++;
                if (!digits(i, 2) || i + 2 >= s.size() || s[i + 2] != ':' || !digits(i + 3, 2)) {
                    return false;
                }
                if (std::stoi(s.substr(i, 2)) > 24 || std::stoi(s.substr(i + 3, 2)) > 59) {
                    return false;
                }
                i += 5;
                if (i >= s.size() || s[i] != ':' || !digits(i + 1, 2) || std::stoi(s.substr(i + 1, 2)) > 59) {
                    return false;
                }
                i += 3;
                if (i < s.size() && s[i] == '.') {
                    i++;
                    const size_t start = i;
                    while (i < s.size() && s[i] >= '0' && s[i] <= '9') i++;
                    if (i == start) return false;
                }
                if ((s[i] == 'Z' || s[i] == 'z') && i + 1 == s.size()) {
                    return true;
                }
                if ((s[i] == '+' || s[i] == '-') && digits(i + 1, 2) && i + 3 < s.size() && s[i + 3] == ':' && digits(i + 4, 2) && i + 6 == s.size()) {
                    return true;
                }
                return false;
            }
            // Number.isInteger.
            bool isInteger(const Json& v) {
                if (v.is_number_integer()) return true;
                if (!v.is_number_float()) return false;
                const double d = v.get<double>();
                return std::isfinite(d) && std::floor(d) == d;
            }
            double numberOf(const Json& v) { return v.get<double>(); }

            const Json* get(const Json& o, const char* key) {
                if (!o.is_object()) return nullptr;
                auto it = o.find(key);
                return it == o.end() ? nullptr : &*it;
            }
            bool isObj(const Json* v) { return v != nullptr && v->is_object(); }

            enum class WordKind { Core, Extension, UnknownCore, Malformed };
            WordKind classify(const Json& v, const std::set<std::string>& known) {
                if (!v.is_string() || !isWord(v.get_ref<const std::string&>())) return WordKind::Malformed;
                const std::string& s = v.get_ref<const std::string&>();
                if (s.find('/') != std::string::npos) return WordKind::Extension;
                return known.count(s) != 0 ? WordKind::Core : WordKind::UnknownCore;
            }

            struct Ctx {
                std::vector<Issue> errors, warnings;
                bool newerVocab = false;
                // The record's assets (file names), when it has them: what a model may name.
                bool hasAssets = false;
                std::set<std::string> assets;
                void err(const std::string& path, const std::string& message) { errors.push_back({path, message}); }
                void warn(const std::string& path, const std::string& message) { warnings.push_back({path, message}); }
            };

            using Pattern = bool (*)(const std::string&);
            // str(): null when absent (an error if required) or not a non-empty string.
            const std::string* str(Ctx& c, const Json& o, const char* key, const std::string& path, bool required = false, size_t max = 0,
                                   Pattern pattern = nullptr, const char* patternText = "") {
                const Json* v = get(o, key);
                const std::string at = path + "." + key;
                if (v == nullptr) {
                    if (required) c.err(at, "required");
                    return nullptr;
                }
                if (!v->is_string() || v->get_ref<const std::string&>().empty()) {
                    c.err(at, "must be a non-empty string");
                    return nullptr;
                }
                const std::string& s = v->get_ref<const std::string&>();
                if (max != 0 && jsLength(s) > max) c.err(at, "longer than " + std::to_string(max) + " characters");
                if (pattern != nullptr && !pattern(s)) c.err(at, std::string("doesn't match ") + patternText);
                return &s;
            }
            const std::string* description(Ctx& c, const Json& o, const std::string& path) {
                return str(c, o, "description", path, true, LimitDescription);
            }
            void pos(Ctx& c, const Json* v, const std::string& path) {
                if (v == nullptr) return;
                if (!v->is_object()) return c.err(path, "must be an object {x, y}");
                for (const char* k : {"x", "y", "z"}) {
                    const Json* n = get(*v, k);
                    if (k[0] == 'z' && n == nullptr) continue;
                    if (n == nullptr || !n->is_number() || numberOf(*n) < 0.0 || numberOf(*n) > 1.0) {
                        c.err(path + "." + k, "must be a number from 0 to 1");
                    }
                }
            }
            void hints(Ctx& c, const Json* v, const std::string& path) {
                if (v == nullptr) return;
                if (!v->is_object()) return c.err(path, "must be an object");
                if (const Json* palette = get(*v, "palette")) {
                    if (!palette->is_array() || palette->size() > 16) {
                        c.err(path + ".palette", "must be a list of up to 16 colors");
                    } else {
                        for (size_t i = 0; i < palette->size(); i++) {
                            const Json& p = (*palette)[i];
                            if (!p.is_string() || !isHexColor(p.get_ref<const std::string&>())) {
                                c.err(path + ".palette[" + std::to_string(i) + "]", "must be #rrggbb");
                            }
                        }
                    }
                }
                for (const char* k : {"mood", "style"}) {
                    if (get(*v, k) != nullptr) str(c, *v, k, path, false, 200);
                }
                if (const Json* refs = get(*v, "refs")) {
                    if (!refs->is_array() || std::any_of(refs->begin(), refs->end(), [](const Json& r) { return !r.is_string(); })) {
                        c.err(path + ".refs", "must be a list of strings");
                    }
                }
            }
            WordKind word(Ctx& c, const Json& v, const std::string& path, bool noun) {
                const WordKind k = classify(v, noun ? nouns() : verbs());
                if (k == WordKind::Malformed) {
                    c.err(path, "must be a word: \"core\" or \"namespace/word\" (a-z0-9-)");
                } else if (k == WordKind::UnknownCore) {
                    c.warn(path, "\"" + v.get<std::string>() + "\" is not a core " + (noun ? "noun" : "verb")
                                     + " in this vocabulary version (treated as unknown, not an error)");
                }
                return k;
            }
            // model: the thing's own 3D model and/or voxels, as files in the record's assets (or walrus:/https: refs).
            void modelComponent(Ctx& c, const Json& d, const std::string& p) {
                const Json* glb = get(d, "glb");
                const Json* vox = get(d, "vox");
                if (glb == nullptr && vox == nullptr) return c.err(p, "model needs glb or vox (or both)");
                for (const char* f : {"glb", "vox"}) {
                    const Json* file = get(d, f);
                    if (file == nullptr) continue;
                    if (!file->is_string() || file->get_ref<const std::string&>().empty() || jsLength(file->get_ref<const std::string&>()) > 1024) {
                        c.err(p + "." + f, "must be an asset name or a walrus:/https: reference");
                        continue;
                    }
                    const std::string& s = file->get_ref<const std::string&>();
                    if (!isModelRef(s) && c.hasAssets && c.assets.count(s) == 0) c.err(p + "." + f, "\"" + s + "\" is not in the record's assets");
                }
                const Json* cell = get(d, "cell_m");
                if (vox != nullptr && !(cell != nullptr && cell->is_number() && numberOf(*cell) > 0.0 && numberOf(*cell) <= 10.0)) {
                    c.err(p + ".cell_m", "required with vox: the size of one voxel in metres (0 < cell_m <= 10)");
                }
                const Json* up = get(d, "up");
                if (up != nullptr && *up != "y" && *up != "z") c.err(p + ".up", "must be \"y\" or \"z\"");
            }
            void components(Ctx& c, const Json* v, const std::string& path) {
                if (v == nullptr) return;
                if (!v->is_object()) return c.err(path, "must be an object of component name -> data");
                if (v->size() > LimitComponents) c.err(path, "more than " + std::to_string(LimitComponents) + " components");
                for (auto it = v->begin(); it != v->end(); ++it) {
                    const std::string& name = it.key();
                    const std::string p = path + "[\"" + name + "\"]";
                    const WordKind k = classify(Json(name), sharedComponents());
                    if (k == WordKind::Malformed) {
                        c.err(p, "component name must be \"shared\" or \"namespace/name\" (a-z0-9-)");
                        continue;
                    }
                    if (k == WordKind::UnknownCore) {
                        if (c.newerVocab) {
                            c.warn(p, "\"" + name + "\" is not a shared component in continuum.vocab/0 (treated as unknown, not an error)");
                        } else {
                            c.err(p, "\"" + name + "\" is not a shared component; a game's own components must be namespaced, e.g. \"mygame/" + name + "\"");
                        }
                        continue;
                    }
                    const Json& data = it.value();
                    if (!data.is_object()) {
                        c.err(p, "must be an object (plain data)");
                        continue;
                    }
                    const size_t bytes = data.dump(-1, ' ', false, Json::error_handler_t::replace).size();
                    if (bytes > LimitComponentBytes) {
                        c.err(p, "component data is " + std::to_string(bytes) + " bytes, cap is " + std::to_string(LimitComponentBytes));
                    }
                    if (k == WordKind::Core) {
                        const Json* value = get(data, "value");
                        const Json* unit = get(data, "unit");
                        const Json* handle = get(data, "handle");
                        if (name == "size" && (value == nullptr || !value->is_number() || unit == nullptr || !unit->is_string() || unit->get_ref<const std::string&>().empty())) {
                            c.err(p, "size must be {value: number, unit: string}");
                        }
                        if (name == "owner" && (handle == nullptr || !handle->is_string() || handle->get_ref<const std::string&>().empty()
                                                || jsLength(handle->get_ref<const std::string&>()) > 128)) {
                            c.err(p, "owner must be {handle: string}");
                        }
                        if (name == "model") modelComponent(c, data, p);
                    }
                }
            }
            void thingBase(Ctx& c, const Json& t, const std::string& path) {
                if (!t.is_object()) return c.err(path, "must be an object");
                WordKind isKind = WordKind::Malformed;
                const Json* is = get(t, "is");
                if (is == nullptr) {
                    c.err(path + ".is", "required");
                } else {
                    isKind = word(c, *is, path + ".is", true);
                }
                if (const Json* like = get(t, "like")) {
                    const WordKind lk = word(c, *like, path + ".like", true);
                    if (lk == WordKind::Extension || (lk == WordKind::UnknownCore && !c.newerVocab)) {
                        c.err(path + ".like", "must be a core noun (it is the fallback for engines that don't know \"is\")");
                    }
                } else if (isKind == WordKind::Extension || isKind == WordKind::UnknownCore) {
                    c.err(path + ".like", "required when \"is\" (" + is->get<std::string>() + ") is not a core noun");
                }
                str(c, t, "name", path, false, LimitName);
                description(c, t, path);
                if (const Json* list = get(t, "verbs")) {
                    if (!list->is_array()) {
                        c.err(path + ".verbs", "must be a list");
                    } else {
                        for (size_t i = 0; i < list->size(); i++) word(c, (*list)[i], path + ".verbs[" + std::to_string(i) + "]", false);
                    }
                }
                hints(c, get(t, "hints"), path + ".hints");
                components(c, get(t, "components"), path + ".components");
            }

            // The envelope (continuum.content/0) of a record of this kind.
            void envelope(Ctx& c, const Json& r, const std::string& kindWanted) {
                const Json* schema = get(r, "schema");
                if (schema == nullptr || *schema != "continuum.content/0") c.err("$.schema", "must be \"continuum.content/0\"");
                str(c, r, "game", "$", true, 0, isSlug, "a-z0-9-");
                const Json* kind = get(r, "kind");
                if (kind == nullptr || *kind != kindWanted) c.err("$.kind", "must be \"" + kindWanted + "\"");
                str(c, r, "id", "$", true, LimitId);
                str(c, r, "name", "$", true, LimitName);
                str(c, r, "published", "$", true);
                const Json* license = get(r, "license");
                if (license != nullptr && !isLicense(*license)) {
                    c.err("$.license", "must be an SPDX license id (e.g. CC0-1.0, CC-BY-4.0) or LicenseRef-<name>");
                }
                const Json* published = get(r, "published");
                if (published != nullptr && published->is_string() && !published->get_ref<const std::string&>().empty()
                    && !isDateTime(published->get_ref<const std::string&>())) {
                    c.err("$.published", "must be an RFC 3339 date-time, e.g. 2026-12-01T18:00:00Z");
                }
                const Json* origin = get(r, "origin");
                if (!isObj(origin)) {
                    c.err("$.origin", "required object {author, parent, game}");
                } else {
                    str(c, *origin, "author", "$.origin", true, LimitAuthor);
                    const Json* parent = get(*origin, "parent");
                    if (parent == nullptr) c.err("$.origin.parent", "required (string or null)");
                    else if (!parent->is_null() && !parent->is_string()) c.err("$.origin.parent", "must be a string or null");
                    else if (parent->is_string() && (parent->get_ref<const std::string&>().empty() || jsLength(parent->get_ref<const std::string&>()) > LimitRef)) {
                        c.err("$.origin.parent", "must be a reference of 1 to " + std::to_string(LimitRef) + " characters");
                    }
                    str(c, *origin, "game", "$.origin", true, 0, isSlug, "a-z0-9-");
                    // Optional: the exact version this record replaces (docs/content.md#versions).
                    if (const Json* supersedes = get(*origin, "supersedes")) {
                        if (!supersedes->is_string() || supersedes->get_ref<const std::string&>().empty()) {
                            c.err("$.origin.supersedes", "must be a reference string (the version this one replaces)");
                        } else if (jsLength(supersedes->get_ref<const std::string&>()) > LimitRef) {
                            c.err("$.origin.supersedes", "too long (max " + std::to_string(LimitRef) + ")");
                        }
                    }
                }
                if (const Json* assets = get(r, "assets")) {
                    if (!assets->is_object() || std::any_of(assets->begin(), assets->end(), [](const Json& v) { return !v.is_string(); })) {
                        c.err("$.assets", "must be an object of file name -> blob id or URL");
                    } else {
                        c.hasAssets = true;
                        for (auto it = assets->begin(); it != assets->end(); ++it) c.assets.insert(it.key());
                        if (c.assets.size() > LimitAssets) c.err("$.assets", "more than " + std::to_string(LimitAssets) + " files");
                        for (auto it = assets->begin(); it != assets->end(); ++it) {
                            const std::string& name = it.key();
                            if (!isAssetName(name)) c.err("$.assets[\"" + name.substr(0, 40) + "\"]", "file name must be 1 to " + std::to_string(LimitAssetName) + " characters of A-Za-z0-9._/- (no \"..\")");
                            else if (!isAssetRef(it.value().get<std::string>())) c.err("$.assets[\"" + name + "\"]", "must be a Walrus blob id (43 characters, optionally walrus:), an https:// URL, or before upload a local file name");
                        }
                    }
                }
            }

            void validateThingRecord(Ctx& c, const Json& r) {
                if (!r.is_object()) return c.err("$", "must be an object");
                envelope(c, r, "thing");
                const Json* body = get(r, "body");
                if (!isObj(body)) return c.err("$.body", "required object");
                const Json& b = *body;
                const Json* vocab = get(b, "vocab");
                if (vocab == nullptr || !vocab->is_string() || !isVocab(vocab->get_ref<const std::string&>())) {
                    c.err("$.body.vocab", "must be like \"continuum.vocab/0\"");
                } else if (*vocab != "continuum.vocab/0") {
                    c.newerVocab = true;
                    c.warn("$.body.vocab", "written against " + vocab->get<std::string>() + "; reading with continuum.vocab/0 (newer words are unknown words)");
                }
                const Json* rating = get(b, "rating");
                if (rating == nullptr || !(*rating == "everyone" || *rating == "teen" || *rating == "mature")) c.err("$.body.rating", "must be everyone, teen or mature");
                const Json* thing = get(b, "thing");
                if (!isObj(thing)) return c.err("$.body.thing", "required object (a thing, as in a world)");
                thingBase(c, *thing, "$.body.thing");
                for (const char* k : {"at", "table", "count"}) {
                    if (get(*thing, k) != nullptr) c.err(std::string("$.body.thing.") + k, "not allowed on a thing record (it has no place)");
                }
            }

            void validateWorld(Ctx& c, const Json& r) {
                if (!r.is_object()) {
                    c.err("$", "must be an object");
                    return;
                }
                envelope(c, r, "world");

                // Body
                const Json* body = get(r, "body");
                if (!isObj(body)) {
                    c.err("$.body", "required object");
                    return;
                }
                const Json& b = *body;
                const Json* worldVersion = get(b, "world");
                if (worldVersion == nullptr || *worldVersion != "continuum.world/0") c.err("$.body.world", "must be \"continuum.world/0\"");
                const Json* vocab = get(b, "vocab");
                if (vocab == nullptr || !vocab->is_string() || !isVocab(vocab->get_ref<const std::string&>())) {
                    c.err("$.body.vocab", "must be like \"continuum.vocab/0\"");
                } else if (*vocab != "continuum.vocab/0") {
                    c.newerVocab = true;
                    c.warn("$.body.vocab", "written against " + vocab->get<std::string>() + "; reading with continuum.vocab/0 (newer words are unknown words)");
                }
                description(c, b, "$.body");
                const Json* rating = get(b, "rating");
                if (rating == nullptr || !(*rating == "everyone" || *rating == "teen" || *rating == "mature")) {
                    c.err("$.body.rating", "must be everyone, teen or mature");
                }
                hints(c, get(b, "hints"), "$.body.hints");

                std::set<std::string> placeIds, thingIds, chunkIds, tableIds;
                std::vector<std::pair<std::string, std::string>> usedTables;

                // Chunks first (exits may point into them)
                if (const Json* chunks = get(b, "chunks")) {
                    if (!chunks->is_array()) {
                        c.err("$.body.chunks", "must be a list");
                    } else {
                        for (size_t i = 0; i < chunks->size(); i++) {
                            const std::string p = "$.body.chunks[" + std::to_string(i) + "]";
                            const Json& ch = (*chunks)[i];
                            if (!ch.is_object()) {
                                c.err(p, "must be an object");
                                continue;
                            }
                            if (const std::string* id = str(c, ch, "id", p, true, 0, isSlug, "a-z0-9-")) {
                                if (chunkIds.count(*id) != 0) c.err(p + ".id", "duplicate chunk id \"" + *id + "\"");
                                chunkIds.insert(*id);
                            }
                            str(c, ch, "ref", p, true, 256);
                            description(c, ch, p);
                        }
                    }
                }

                const Json* places = get(b, "places");
                if (places == nullptr || !places->is_array() || places->empty()) {
                    c.err("$.body.places", "must be a non-empty list");
                } else {
                    if (places->size() > LimitPlaces) c.err("$.body.places", "more than " + std::to_string(LimitPlaces) + " places");
                    for (size_t i = 0; i < places->size(); i++) {
                        const std::string p = "$.body.places[" + std::to_string(i) + "]";
                        const Json& pl = (*places)[i];
                        if (!pl.is_object()) {
                            c.err(p, "must be an object");
                            continue;
                        }
                        if (const std::string* id = str(c, pl, "id", p, true, 0, isSlug, "a-z0-9-")) {
                            if (placeIds.count(*id) != 0) c.err(p + ".id", "duplicate place id \"" + *id + "\"");
                            placeIds.insert(*id);
                        }
                        str(c, pl, "name", p, true, LimitName);
                        description(c, pl, p);
                        const Json* size = get(pl, "size");
                        if (size == nullptr || !(*size == "small" || *size == "medium" || *size == "large")) c.err(p + ".size", "must be small, medium or large");
                        hints(c, get(pl, "hints"), p + ".hints");
                        if (const Json* things = get(pl, "things")) {
                            if (!things->is_array()) {
                                c.err(p + ".things", "must be a list");
                            } else {
                                if (things->size() > LimitThingsPerPlace) c.err(p + ".things", "more than " + std::to_string(LimitThingsPerPlace) + " things");
                                for (size_t j = 0; j < things->size(); j++) {
                                    const std::string tp = p + ".things[" + std::to_string(j) + "]";
                                    const Json& t = (*things)[j];
                                    thingBase(c, t, tp);
                                    if (!t.is_object()) continue;
                                    if (const std::string* tid = str(c, t, "id", tp, true, 0, isSlug, "a-z0-9-")) {
                                        if (thingIds.count(*tid) != 0) c.err(tp + ".id", "duplicate thing id \"" + *tid + "\"");
                                        thingIds.insert(*tid);
                                    }
                                    pos(c, get(t, "at"), tp + ".at");
                                    if (const Json* count = get(t, "count")) {
                                        if (!isInteger(*count) || numberOf(*count) < 1 || numberOf(*count) > 1000) c.err(tp + ".count", "must be an integer from 1 to 1000");
                                        else if (numberOf(*count) > 64) c.warn(tp + ".count", std::to_string(static_cast<int>(numberOf(*count))) + " is allowed, but grid layouts (docs/layout.md) draw at most 64 of one thing: split a big number across several things or places");
                                    }
                                    if (get(t, "table") != nullptr) {
                                        if (const std::string* tb = str(c, t, "table", tp, false, 0, isSlug, "a-z0-9-")) usedTables.push_back({*tb, tp + ".table"});
                                    }
                                }
                            }
                        }
                    }
                    // Exits, after all place ids are known
                    for (size_t i = 0; i < places->size(); i++) {
                        const Json& pl = (*places)[i];
                        const Json* exits = get(pl, "exits");
                        if (exits == nullptr) continue;
                        const std::string p = "$.body.places[" + std::to_string(i) + "].exits";
                        if (!exits->is_array()) {
                            c.err(p, "must be a list");
                            continue;
                        }
                        if (exits->size() > LimitExitsPerPlace) c.err(p, "more than " + std::to_string(LimitExitsPerPlace) + " exits");
                        for (size_t j = 0; j < exits->size(); j++) {
                            const std::string ep = p + "[" + std::to_string(j) + "]";
                            const Json& ex = (*exits)[j];
                            if (!ex.is_object()) {
                                c.err(ep, "must be an object");
                                continue;
                            }
                            if (const std::string* to = str(c, ex, "to", ep, true, 0, isExitTo, "[chunk:]place")) {
                                const size_t colon = to->find(':');
                                if (colon != std::string::npos) {
                                    const std::string chunk = to->substr(0, colon);
                                    if (chunkIds.count(chunk) == 0) c.err(ep + ".to", "chunk \"" + chunk + "\" is not declared in body.chunks");
                                } else if (placeIds.count(*to) == 0) {
                                    c.err(ep + ".to", "no place \"" + *to + "\"");
                                }
                            }
                            if (const Json* dir = get(ex, "dir")) {
                                static const std::set<std::string> dirs = {"n", "e", "s", "w", "up", "down", "in", "out"};
                                if (!dir->is_string() || dirs.count(dir->get<std::string>()) == 0) c.err(ep + ".dir", "must be n, e, s, w, up, down, in or out");
                            }
                            description(c, ex, ep);
                        }
                    }
                }

                const Json* doors = get(b, "doors");
                if (doors == nullptr || !doors->is_array() || doors->empty()) {
                    c.err("$.body.doors", "must be a non-empty list (visitors need a way in)");
                } else {
                    if (doors->size() > LimitDoors) c.err("$.body.doors", "more than " + std::to_string(LimitDoors) + " doors");
                    std::set<std::string> doorIds;
                    for (size_t i = 0; i < doors->size(); i++) {
                        const std::string p = "$.body.doors[" + std::to_string(i) + "]";
                        const Json& d = (*doors)[i];
                        if (!d.is_object()) {
                            c.err(p, "must be an object");
                            continue;
                        }
                        if (const std::string* id = str(c, d, "id", p, true, 0, isSlug, "a-z0-9-")) {
                            if (doorIds.count(*id) != 0) c.err(p + ".id", "duplicate door id \"" + *id + "\"");
                            doorIds.insert(*id);
                        }
                        const std::string* pl = str(c, d, "place", p, true, 0, isSlug, "a-z0-9-");
                        if (pl != nullptr && placeIds.count(*pl) == 0) c.err(p + ".place", "no place \"" + *pl + "\" (a door must be in the main record)");
                        pos(c, get(d, "at"), p + ".at");
                        description(c, d, p);
                        if (const Json* link = get(d, "link")) {
                            if (!link->is_object()) {
                                c.err(p + ".link", "must be an object {world, door}");
                            } else {
                                str(c, *link, "world", p + ".link", true, 0, isWorldRef, "a world reference");
                                str(c, *link, "door", p + ".link", true, 0, isSlug, "a-z0-9-");
                                if (get(*link, "description") != nullptr) str(c, *link, "description", p + ".link", false, LimitDescription);
                            }
                        }
                    }
                }
                if (const Json* start = get(b, "start")) {
                    if (!start->is_string() || placeIds.count(start->get<std::string>()) == 0) {
                        c.err("$.body.start", "no place \"" + (start->is_string() ? start->get<std::string>() : start->dump()) + "\"");
                    }
                }

                if (const Json* tables = get(b, "tables")) {
                    if (!tables->is_object()) {
                        c.err("$.body.tables", "must be an object of tables by id");
                    } else {
                        for (auto it = tables->begin(); it != tables->end(); ++it) {
                            const std::string& tid = it.key();
                            const Json& t = it.value();
                            const std::string p = "$.body.tables." + tid;
                            if (!isSlug(tid)) c.err(p, "table id must be a-z0-9-");
                            tableIds.insert(tid);
                            if (!t.is_object()) {
                                c.err(p, "must be an object");
                                continue;
                            }
                            const Json* rollVersion = get(t, "roll");
                            if (rollVersion == nullptr || *rollVersion != "continuum.roll/0") c.err(p + ".roll", "must be \"continuum.roll/0\"");
                            if (const Json* verb = get(t, "verb")) word(c, *verb, p + ".verb", false);
                            const Json* entries = get(t, "entries");
                            if (entries == nullptr || !entries->is_array() || entries->empty()) {
                                c.err(p + ".entries", "must be a non-empty list");
                                continue;
                            }
                            if (entries->size() > LimitEntries) c.err(p + ".entries", "more than " + std::to_string(LimitEntries) + " entries");
                            for (size_t i = 0; i < entries->size(); i++) {
                                const std::string ep = p + ".entries[" + std::to_string(i) + "]";
                                const Json& e = (*entries)[i];
                                if (!e.is_object()) {
                                    c.err(ep, "must be an object");
                                    continue;
                                }
                                const Json* weight = get(e, "weight");
                                if (weight == nullptr || !isInteger(*weight) || numberOf(*weight) < 1 || numberOf(*weight) > 1000000) {
                                    c.err(ep + ".weight", "must be an integer from 1 to 1000000");
                                }
                                const Json* thing = get(e, "thing");
                                const Json* nothing = get(e, "nothing");
                                const bool nothingTrue = nothing != nullptr && *nothing == true;
                                if (nothingTrue && thing != nullptr) c.err(ep, "has both \"nothing\" and \"thing\"");
                                else if (!nothingTrue && thing == nullptr) c.err(ep, "needs \"nothing\": true or a \"thing\"");
                                if (nothing != nullptr && !nothingTrue) c.err(ep + ".nothing", "must be true if present");
                                if (thing != nullptr) thingBase(c, *thing, ep + ".thing");
                                if (get(e, "description") != nullptr) str(c, e, "description", ep, false, LimitDescription);
                                if (const Json* s = get(e, "size")) {
                                    const Json* mn = get(*s, "min");
                                    const Json* mx = get(*s, "max");
                                    const Json* unit = get(*s, "unit");
                                    if (!s->is_object() || mn == nullptr || !isInteger(*mn) || mx == nullptr || !isInteger(*mx) || unit == nullptr || !unit->is_string()) {
                                        c.err(ep + ".size", "must be {min, max, unit} with integer min and max");
                                    } else if (numberOf(*mn) > numberOf(*mx)) {
                                        c.err(ep + ".size", "min is greater than max");
                                    }
                                }
                                if (const Json* variants = get(e, "variants")) {
                                    if (!variants->is_array() || variants->empty()
                                        || std::any_of(variants->begin(), variants->end(), [](const Json& v) { return !v.is_string() || v.get_ref<const std::string&>().empty(); })) {
                                        c.err(ep + ".variants", "must be a non-empty list of names");
                                    }
                                }
                            }
                        }
                    }
                }
                for (const auto& used : usedTables) {
                    if (tableIds.count(used.first) == 0) c.err(used.second, "no table \"" + used.first + "\"");
                }

                if (const Json* takeout = get(b, "takeout")) {
                    if (!takeout->is_array()) {
                        c.err("$.body.takeout", "must be a list");
                    } else {
                        for (size_t i = 0; i < takeout->size(); i++) {
                            const std::string p = "$.body.takeout[" + std::to_string(i) + "]";
                            const Json& t = (*takeout)[i];
                            if (!t.is_object()) {
                                c.err(p, "must be an object");
                                continue;
                            }
                            if (const std::string* from = str(c, t, "from", p, true)) {
                                const size_t colon = from->find(':');
                                const std::string what = colon == std::string::npos ? std::string() : from->substr(0, colon);
                                const std::string id = colon == std::string::npos ? std::string() : from->substr(colon + 1);
                                if ((what != "table" && what != "thing") || !isSlug(id)) c.err(p + ".from", "must be \"table:<id>\" or \"thing:<id>\"");
                                else if (what == "table" && tableIds.count(id) == 0) c.err(p + ".from", "no table \"" + id + "\"");
                                else if (what == "thing" && thingIds.count(id) == 0) c.err(p + ".from", "no thing \"" + id + "\"");
                            }
                            description(c, t, p);
                        }
                    }
                }
            }

            std::string text(const Json& o, const char* key, const std::string& otherwise = std::string()) {
                const Json* v = get(o, key);
                return v != nullptr && v->is_string() ? v->get<std::string>() : otherwise;
            }
        }

        Validation validate(const std::string& source, std::shared_ptr<const Record>* record) {
            Validation result;
            if (source.size() > MaxRecordBytes) {
                result.errors.push_back({"$", "record is " + std::to_string(source.size()) + " bytes, cap is " + std::to_string(MaxRecordBytes)});
                return result;
            }
            auto parsed = std::make_shared<Record>();
            parsed->json = Json::parse(source, nullptr, false);
            if (parsed->json.is_discarded()) {
                result.errors.push_back({"$", "not JSON"});
                return result;
            }
            Ctx c;
            validateWorld(c, parsed->json);
            result.ok = c.errors.empty();
            result.errors = std::move(c.errors);
            result.warnings = std::move(c.warnings);
            if (result.ok && record != nullptr) {
                *record = parsed;
            }
            return result;
        }

        namespace {
            // The size cap, then JSON, then a check of the parsed record.
            Validation checkText(const std::string& source, void (*check)(Ctx&, const Json&)) {
                Validation result;
                if (source.size() > MaxRecordBytes) {
                    result.errors.push_back({"$", "record is " + std::to_string(source.size()) + " bytes, cap is " + std::to_string(MaxRecordBytes)});
                    return result;
                }
                const Json json = Json::parse(source, nullptr, false);
                if (json.is_discarded()) {
                    result.errors.push_back({"$", "not JSON"});
                    return result;
                }
                Ctx c;
                check(c, json);
                result.ok = c.errors.empty();
                result.errors = std::move(c.errors);
                result.warnings = std::move(c.warnings);
                return result;
            }
        }
        Validation validateThingRecord(const std::string& source) {
            return checkText(source, [](Ctx& c, const Json& r) { validateThingRecord(c, r); });
        }
        Validation validateEnvelope(const std::string& source) {
            return checkText(source, [](Ctx& c, const Json& r) {
                if (!r.is_object()) return c.err("$", "must be an object");
                const Json* kind = get(r, "kind");
                if (kind == nullptr || !kind->is_string() || !isSlug(kind->get<std::string>())) c.err("$.kind", "required: a-z0-9- (what it is, e.g. world, thing, run)");
                envelope(c, r, kind != nullptr && kind->is_string() ? kind->get<std::string>() : std::string());
                if (get(r, "body") == nullptr) c.err("$.body", "required");
            });
        }

        size_t limit(const std::string& name) {
            static const std::map<std::string, size_t> limits = {
                {"bytes", MaxRecordBytes}, {"slug", 64}, {"id", LimitId}, {"author", LimitAuthor}, {"ref", LimitRef}, {"hintText", 200}, {"palette", 16},
                {"assets", LimitAssets}, {"assetName", LimitAssetName}, {"places", LimitPlaces}, {"thingsPerPlace", LimitThingsPerPlace},
                {"exitsPerPlace", LimitExitsPerPlace}, {"doors", LimitDoors}, {"entriesPerTable", LimitEntries}, {"description", LimitDescription},
                {"name", LimitName}, {"components", LimitComponents}, {"componentBytes", LimitComponentBytes}};
            const auto it = limits.find(name);
            return it == limits.end() ? 0 : it->second;
        }

        // packages/world/src/validate.ts validateChunk, line for line.
        Validation validateChunk(const std::string& source, const Record& main, std::shared_ptr<const Record>* chunk) {
            Validation result;
            if (source.size() > MaxRecordBytes) {
                result.errors.push_back({"$", "record is " + std::to_string(source.size()) + " bytes, cap is " + std::to_string(MaxRecordBytes)});
                return result;
            }
            auto parsed = std::make_shared<Record>();
            parsed->json = Json::parse(source, nullptr, false);
            const Json& r = parsed->json;
            Ctx c;
            auto done = [&]() {
                result.ok = c.errors.empty();
                result.errors = std::move(c.errors);
                result.warnings = std::move(c.warnings);
                if (result.ok && chunk != nullptr) *chunk = parsed;
                return result;
            };
            if (r.is_discarded()) {
                c.err("$", "not JSON");
                return done();
            }
            if (!r.is_object()) {
                c.err("$", "must be an object");
                return done();
            }
            const Json& m = main.json;
            const Json* schema = get(r, "schema");
            if (schema == nullptr || *schema != "continuum.content/0") c.err("$.schema", "must be \"continuum.content/0\"");
            const Json* kind = get(r, "kind");
            if (kind == nullptr || *kind != "world") c.err("$.kind", "must be \"world\"");
            const std::string mainGame = text(m, "game");
            const Json* game = get(r, "game");
            if (game == nullptr || *game != mainGame) c.err("$.game", "must be the world's game \"" + mainGame + "\"");
            const Json* body = get(r, "body");
            if (!isObj(body)) {
                c.err("$.body", "required object");
                return done();
            }
            const Json& b = *body;
            const Json* worldVersion = get(b, "world");
            if (worldVersion == nullptr || *worldVersion != "continuum.world/0") c.err("$.body.world", "must be \"continuum.world/0\"");
            const std::string* chunkId = str(c, b, "chunk", "$.body", true, 0, isSlug, "a-z0-9-");
            const Json& mainBody = m["body"];
            const Json* decl = nullptr;
            if (const Json* chunks = get(mainBody, "chunks")) {
                if (chunks->is_array()) {
                    for (const Json& ch : *chunks) {
                        if (chunkId != nullptr && ch.is_object() && get(ch, "id") != nullptr && *get(ch, "id") == *chunkId) {
                            decl = &ch;
                            break;
                        }
                    }
                }
            }
            if (chunkId != nullptr && decl == nullptr) c.err("$.body.chunk", "the world declares no chunk \"" + *chunkId + "\"");
            if (chunkId != nullptr && text(r, "id") != text(m, "id") + "#" + *chunkId) c.err("$.id", "must be \"" + text(m, "id") + "#" + *chunkId + "\"");
            for (const char* k : {"doors", "tables", "takeout", "chunks"}) {
                if (get(b, k) != nullptr) c.err(std::string("$.body.") + k, "not allowed in a chunk (keep it in the main record)");
            }

            std::set<std::string> mainPlaces, mainThings, tables, chunkIds, mine;
            if (const Json* places = get(mainBody, "places")) {
                for (const Json& pl : *places) {
                    mainPlaces.insert(text(pl, "id"));
                    if (const Json* things = get(pl, "things")) {
                        if (things->is_array()) {
                            for (const Json& t : *things) mainThings.insert(text(t, "id"));
                        }
                    }
                }
            }
            if (const Json* all = get(mainBody, "tables")) {
                if (all->is_object()) {
                    for (auto it = all->begin(); it != all->end(); ++it) tables.insert(it.key());
                }
            }
            if (const Json* chunks = get(mainBody, "chunks")) {
                for (const Json& ch : *chunks) chunkIds.insert(text(ch, "id"));
            }
            const Json* places = get(b, "places");
            if (places == nullptr || !places->is_array() || places->empty()) {
                c.err("$.body.places", "must be a non-empty list");
                return done();
            }
            for (size_t i = 0; i < places->size(); i++) {
                const std::string p = "$.body.places[" + std::to_string(i) + "]";
                const Json& pl = (*places)[i];
                if (!pl.is_object()) {
                    c.err(p, "must be an object");
                    continue;
                }
                if (const std::string* id = str(c, pl, "id", p, true, 0, isSlug, "a-z0-9-")) {
                    if (mainPlaces.count(*id) || mine.count(*id)) c.err(p + ".id", "place id \"" + *id + "\" is already used in this world");
                    if (decl != nullptr) {
                        if (const Json* listed = get(*decl, "places")) {
                            if (listed->is_array() && std::find(listed->begin(), listed->end(), Json(*id)) == listed->end()) {
                                c.warn(p + ".id", "\"" + *id + "\" isn't in the main record's list for chunk \"" + (chunkId ? *chunkId : std::string()) + "\"");
                            }
                        }
                    }
                    mine.insert(*id);
                }
                str(c, pl, "name", p, true, LimitName);
                description(c, pl, p);
                const Json* size = get(pl, "size");
                if (size == nullptr || !(*size == "small" || *size == "medium" || *size == "large")) c.err(p + ".size", "must be small, medium or large");
                if (const Json* things = get(pl, "things")) {
                    if (things->is_array()) {
                        for (size_t j = 0; j < things->size(); j++) {
                            const std::string tp = p + ".things[" + std::to_string(j) + "]";
                            const Json& t = (*things)[j];
                            thingBase(c, t, tp);
                            if (!t.is_object()) continue;
                            const std::string* tid = str(c, t, "id", tp, true, 0, isSlug, "a-z0-9-");
                            if (tid != nullptr && mainThings.count(*tid)) c.err(tp + ".id", "thing id \"" + *tid + "\" is already used in this world");
                            pos(c, get(t, "at"), tp + ".at");
                            if (const Json* table = get(t, "table")) {
                                if (!table->is_string() || tables.count(table->get<std::string>()) == 0) c.err(tp + ".table", "no table \"" + (table->is_string() ? table->get<std::string>() : std::string()) + "\" in the main record");
                            }
                        }
                    }
                }
            }
            for (size_t i = 0; i < places->size(); i++) {
                const Json& pl = (*places)[i];
                const Json* exits = pl.is_object() ? get(pl, "exits") : nullptr;
                if (exits == nullptr || !exits->is_array()) continue;
                for (size_t j = 0; j < exits->size(); j++) {
                    const std::string ep = "$.body.places[" + std::to_string(i) + "].exits[" + std::to_string(j) + "]";
                    const Json& ex = (*exits)[j];
                    if (!ex.is_object()) continue;
                    const std::string* to = str(c, ex, "to", ep, true, 0, isExitTo, "[chunk:]place");
                    if (to == nullptr) continue;
                    const size_t colon = to->find(':');
                    if (colon != std::string::npos) {
                        const std::string ch = to->substr(0, colon), pid = to->substr(colon + 1);
                        if (chunkId != nullptr && ch == *chunkId ? mine.count(pid) == 0 : chunkIds.count(ch) == 0) c.err(ep + ".to", "can't resolve \"" + *to + "\"");
                    } else if (mainPlaces.count(*to) == 0 && mine.count(*to) == 0) {
                        c.err(ep + ".to", "no place \"" + *to + "\" in the main record or this chunk");
                    }
                    description(c, ex, ep);
                }
            }
            return done();
        }

        const std::string& pondRecord() {
            static const std::string record =
#include "Game/continuumpond.inc"
                ;
            return record;
        }

        std::string worldRef(const Record& record) {
            return text(record.json, "game") + "/world:" + text(record.json, "id");
        }
        std::string name(const Record& record) {
            return text(record.json, "name");
        }
        std::vector<std::string> tables(const Record& record) {
            std::vector<std::string> ids;
            const Json* body = get(record.json, "body");
            const Json* all = body != nullptr ? get(*body, "tables") : nullptr;
            if (all != nullptr && all->is_object()) {
                for (auto it = all->begin(); it != all->end(); ++it) ids.push_back(it.key());
            }
            return ids;
        }

        bool roll(const Record& record, const std::string& tableId, const std::string& seed, Outcome& outcome, std::string& error) {
            const Json* body = get(record.json, "body");
            const Json* all = body != nullptr ? get(*body, "tables") : nullptr;
            const Json* table = all != nullptr ? get(*all, tableId.c_str()) : nullptr;
            const Json* entries = table != nullptr ? get(*table, "entries") : nullptr;
            if (entries == nullptr || !entries->is_array() || entries->empty()) {
                error = "no table \"" + tableId + "\" in " + worldRef(record);
                return false;
            }
            const std::string key = worldRef(record) + "|" + tableId + "|" + seed;
            auto h = [&](int i) { return fnv1a32(key + "#" + std::to_string(i)); };
            uint64_t total = 0;
            for (const Json& e : *entries) total += static_cast<uint64_t>(numberOf(e["weight"]));
            uint64_t r = h(0) % total;
            size_t index = 0;
            for (; index < entries->size(); index++) {
                const uint64_t weight = static_cast<uint64_t>(numberOf((*entries)[index]["weight"]));
                if (r < weight) break;
                r -= weight;
            }
            const Json& e = (*entries)[index];
            outcome = Outcome();
            outcome.entry = static_cast<int>(index);
            const Json* nothing = get(e, "nothing");
            outcome.nothing = nothing != nullptr && *nothing == true;
            if (const Json* size = get(e, "size")) {
                const int64_t mn = static_cast<int64_t>(numberOf((*size)["min"])), mx = static_cast<int64_t>(numberOf((*size)["max"]));
                outcome.hasSize = true;
                outcome.size = mn + static_cast<int64_t>(h(1) % static_cast<uint64_t>(mx - mn + 1));
                outcome.unit = text(*size, "unit");
            }
            if (const Json* variants = get(e, "variants")) {
                if (variants->is_array() && !variants->empty()) outcome.variant = (*variants)[h(2) % variants->size()].get<std::string>();
            }
            // describeOutcome
            if (outcome.nothing) {
                outcome.says = text(e, "description", "nothing");
            } else {
                const Json* thing = get(e, "thing");
                std::string what = outcome.variant;
                if (what.empty() && thing != nullptr) what = text(*thing, "name", text(*thing, "is", "something"));
                if (what.empty()) what = "something";
                outcome.says = outcome.hasSize ? what + ", " + std::to_string(outcome.size) + " " + outcome.unit : what;
            }
            return true;
        }

        std::string wrapSign(const std::string& source, size_t width, size_t maxLines) {
            // Printable ASCII only (a sign shows nothing else): anything else is a space.
            std::string clean;
            for (unsigned char ch : source) clean += ch >= 32 && ch < 127 ? static_cast<char>(ch) : ' ';
            std::vector<std::string> lines;
            std::string line;
            size_t i = 0;
            while (i < clean.size() && lines.size() < maxLines) {
                while (i < clean.size() && clean[i] == ' ') i++;
                size_t end = i;
                while (end < clean.size() && clean[end] != ' ') end++;
                if (end == i) break;
                std::string w = clean.substr(i, end - i);
                i = end;
                while (!w.empty()) {
                    const size_t room = line.empty() ? width : (line.size() + 1 < width ? width - line.size() - 1 : 0);
                    if (w.size() <= room) {
                        line += (line.empty() ? "" : " ") + w;
                        w.clear();
                    } else if (line.empty()) {
                        // A word longer than a line is cut across lines.
                        line = w.substr(0, width);
                        w = w.substr(width);
                    }
                    if (!w.empty() || line.size() >= width) {
                        lines.push_back(line);
                        line.clear();
                        if (lines.size() >= maxLines) break;
                    }
                }
            }
            if (!line.empty() && lines.size() < maxLines) lines.push_back(line);
            std::string out;
            for (size_t k = 0; k < lines.size(); k++) out += (k ? "\n" : "") + lines[k];
            return out;
        }

        namespace {
            // What a sign of a thing says: the words painted on it when its description quotes them ("A small painted sign:
            // 'Catch and keep one koi a day.'" says just the quote), else its name and its description.
            std::string signWords(const std::string& label, const std::string& description) {
                for (size_t open = 0; open < description.size(); open++) {
                    const char quote = description[open];
                    if ((quote != '\'' && quote != '"') || (open > 0 && description[open - 1] != ' ' && description[open - 1] != ':')) continue;
                    const size_t close = description.rfind(quote);
                    if (close != std::string::npos && close > open + 1) return description.substr(open + 1, close - open - 1);
                    break;
                }
                return description.empty() ? label : label + ": " + description;
            }

            // How Hiili draws a core word: one piece, a deck of planks (3 by 3), a strip of path (planks 1 by 3), or nothing of
            // its own (then a 3D object: what its words name, else a curio with a sign of its name; an item is one of those:
            // a crate would say nothing of what it is).
            enum class Shape { Piece, Deck, Path, Marker };
            struct Look {
                Shape shape;
                const char* asset;
            };
            Look lookOf(const std::string& word) {
                static const std::map<std::string, Look> looks = {
                    {"structure", {Shape::Deck, "plank_pine"}}, {"path", {Shape::Path, "plank_oak"}},  {"seat", {Shape::Piece, "bench_oak"}},
                    {"sign", {Shape::Piece, "sign_oak"}},       {"light", {Shape::Piece, "lantern_oak"}}, {"container", {Shape::Piece, "chest_oak"}},
                    {"door", {Shape::Piece, "gate_pine"}},
                };
                auto it = looks.find(word);
                return it == looks.end() ? Look{Shape::Marker, "sign_oak"} : it->second;
            }
            constexpr const char* PathAsset = "plank_oak";
            constexpr const char* SignAsset = "sign_oak";
            constexpr const char* GateAsset = "gate_pine";

            double sideOf(const std::string& size) { return size == "small" ? 10.0 : size == "large" ? 24.0 : 16.0; }
            // A direction on the grid: n is far (-z), s near (+z), e +x, w -x. The others have no side: they go east.
            std::pair<int, int> stepOf(const std::string& dir) {
                if (dir == "n") return {0, -1};
                if (dir == "s") return {0, 1};
                if (dir == "w") return {-1, 0};
                return {1, 0};
            }
            int sideIndex(std::pair<int, int> step) {
                if (step.second < 0) return 0;
                if (step.first > 0) return 1;
                if (step.second > 0) return 2;
                return 3;
            }
            uint32_t seedOf(const std::string& text) { return fnv1a32(text); }
            // The word a thing is drawn by: its "is" when that is a core word, else its "like".
            std::string coreWord(const Json& t) {
                const std::string is = text(t, "is");
                return is.find('/') == std::string::npos ? is : text(t, "like");
            }
            // Its size in cells from its "size" component, 0 for none.
            int sizeCellsOf(const Json& t) {
                const Json* components = get(t, "components");
                const Json* size = components != nullptr ? get(*components, "size") : nullptr;
                if (size == nullptr || !size->is_object() || get(*size, "value") == nullptr || !(*size)["value"].is_number()) return 0;
                return sizeInCells(numberOf((*size)["value"]), text(*size, "unit"));
            }
            std::vector<std::string> paletteOf(const Json& t) {
                std::vector<std::string> out;
                const Json* hints = get(t, "hints");
                const Json* palette = hints != nullptr ? get(*hints, "palette") : nullptr;
                if (palette != nullptr && palette->is_array()) {
                    for (const Json& p : *palette) {
                        if (p.is_string()) out.push_back(p.get<std::string>());
                    }
                }
                return out;
            }
            // Does the text name any of these words (any case, whole words)?
            bool hasWord(const std::string& text, std::initializer_list<const char*> wanted) {
                std::string word;
                for (size_t i = 0; i <= text.size(); i++) {
                    const char c = i < text.size() ? text[i] : ' ';
                    const char lower = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
                    if (lower >= 'a' && lower <= 'z') {
                        word += lower;
                        continue;
                    }
                    for (const char* w : wanted) {
                        if (!word.empty() && word == w) return true;
                    }
                    word.clear();
                }
                return false;
            }
            // A Walrus blob id as a record may give it ("walrus:<id>" or bare), or empty when it isn't one.
            std::string blobId(const std::string& ref) {
                const std::string blob = ref.compare(0, 7, "walrus:") == 0 ? ref.substr(7) : ref;
                bool sound = blob.size() >= 20 && blob.size() <= 64;
                for (char ch : blob) sound = sound && (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_');
                return sound ? blob : std::string();
            }
            // A model file a record names, "walrus:<id>" or a path of its assets, as a blob to fetch (empty: none; https links
            // are not fetched: the server reads only Walrus).
            std::string modelBlob(const std::string& ref, const Json& assets) {
                std::string blob = ref.compare(0, 7, "walrus:") == 0 ? blobId(ref) : std::string();
                if (blob.empty() && assets.is_object()) {
                    const Json* asset = get(assets, ref.c_str());
                    if (asset != nullptr && asset->is_string()) blob = blobId(asset->get<std::string>());
                }
                return blob;
            }
            // The models of a thing that can be fetched: its shared model component's voxels, then its glTF
            // (continuum.vocab/0), then what its hints point to. At most three.
            std::vector<std::string> modelRefs(const Json& t, const Json& assets) {
                std::vector<std::string> out;
                auto add = [&](const Json& r) {
                    if (!r.is_string() || out.size() >= 3) return;
                    const std::string blob = modelBlob(r.get<std::string>(), assets);
                    if (!blob.empty() && std::find(out.begin(), out.end(), blob) == out.end()) out.push_back(blob);
                };
                const Json* components = get(t, "components");
                const Json* model = components != nullptr ? get(*components, "model") : nullptr;
                if (model != nullptr && model->is_object()) {
                    for (const char* f : {"vox", "glb"}) {
                        if (const Json* file = get(*model, f)) add(*file);
                    }
                }
                const Json* hints = get(t, "hints");
                const Json* refs = hints != nullptr ? get(*hints, "refs") : nullptr;
                if (refs != nullptr && refs->is_array()) {
                    for (const Json& r : *refs) add(r);
                }
                return out;
            }
            constexpr double PondBeach = 0.3, PondSlope = 0.6;
            uint8_t wool(int shade) { return Sculpt::woolCell(shade); }
            // The kind of koi (Chickens::koiKindName) nearest two colours: white with red a kohaku, black with red a showa,
            // gold or orange an ogon, red a benigoi, blue or grey an asagi, brown a chagoi.
            int koiKindOf(uint8_t first, uint8_t second) {
                auto is = [](uint8_t cell, std::initializer_list<int> shades) {
                    for (int s : shades) {
                        if (cell == Sculpt::woolCell(s)) return true;
                    }
                    return false;
                };
                if (is(first, {Dyeing::White})) return is(second, {Dyeing::Red, Dyeing::Orange}) ? 0 : is(second, {Dyeing::Black}) ? 9 : 6;
                if (is(first, {Dyeing::Black})) return is(second, {Dyeing::White}) ? 4 : 2;
                if (first == Terrain::GoldOre || is(first, {Dyeing::Yellow, Dyeing::Orange})) return 3;
                if (is(first, {Dyeing::Red, Dyeing::Pink, Dyeing::Magenta})) return 7;
                if (is(first, {Dyeing::Blue, Dyeing::Grey, Dyeing::Teal, Dyeing::Cyan, Dyeing::Indigo})) return 5;
                if (is(first, {Dyeing::Brown}) || first == Terrain::Soil || first == Terrain::Clay) return 8;
                return 0;
            }
            double shelfWidth(double radius) { return std::max(0.8, radius * 0.15); }
            double segmentDistance(double x, double z, double ax, double az, double bx, double bz) {
                const double dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz;
                const double t = l2 > 0.0 ? std::clamp(((x - ax) * dx + (z - az) * dz) / l2, 0.0, 1.0) : 0.0;
                return std::hypot(x - (ax + dx * t), z - (az + dz * t));
            }
            // How far a point is from a channel's middle line: not a straight cut but a stream bending once each way between
            // its ponds (ChannelBend at most to either side).
            double channelDistance(const Earthwork& w, double x, double z) {
                const double dx = w.x2 - w.x, dz = w.z2 - w.z, length = std::hypot(dx, dz);
                if (length < 0.01) return std::hypot(x - w.x, z - w.z);
                const double nx = -dz / length, nz = dx / length, bend = std::min(ChannelBend, length * 0.1);
                constexpr int Steps = 16;
                double best = 1e18, px = w.x, pz = w.z;
                for (int s = 1; s <= Steps; s++) {
                    const double t = static_cast<double>(s) / Steps, off = bend * std::sin(t * 6.283185307179586);
                    const double qx = w.x + dx * t + nx * off, qz = w.z + dz * t + nz * off;
                    best = std::min(best, segmentDistance(x, z, px, pz, qx, qz));
                    px = qx, pz = qz;
                }
                return best;
            }
        }

        std::string recordText(const Record& record) {
            return record.json.dump();
        }
        std::vector<std::pair<std::string, std::string>> walrusChunks(const Record& record) {
            std::vector<std::pair<std::string, std::string>> out;
            const Json* chunks = get(record.json["body"], "chunks");
            if (chunks == nullptr || !chunks->is_array()) return out;
            for (const Json& c : *chunks) {
                const std::string ref = text(c, "ref");
                const std::string blob = ref.compare(0, 7, "walrus:") == 0 ? ref.substr(7) : std::string();
                bool sound = blob.size() >= 20 && blob.size() <= 64;
                for (char ch : blob) sound = sound && (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_');
                if (sound) out.push_back({text(c, "id"), blob});
            }
            return out;
        }

        Plan plan(const Record& record, const std::vector<std::shared_ptr<const Record>>& chunkRecords) {
            Plan out;
            const Json& body = record.json["body"];
            // Every place of the world that was read: the main record's, then each chunk's, with the assets of its record.
            struct Place {
                const Json* json;
                const Json* assets;
            };
            std::vector<Place> places;
            static const Json noAssets = Json::object();
            const Json* mainAssets = get(record.json, "assets");
            for (const Json& pl : body["places"]) places.push_back({&pl, mainAssets != nullptr && mainAssets->is_object() ? mainAssets : &noAssets});
            std::set<std::string> loadedChunks;
            for (const auto& chunk : chunkRecords) {
                if (chunk == nullptr) continue;
                const Json& cb = chunk->json["body"];
                loadedChunks.insert(text(cb, "chunk"));
                const Json* assets = get(chunk->json, "assets");
                for (const Json& pl : cb["places"]) places.push_back({&pl, assets != nullptr && assets->is_object() ? assets : &noAssets});
            }
            const size_t count = places.size();
            std::map<std::string, size_t> indexOf;
            double widest = 0.0;
            for (size_t i = 0; i < count; i++) {
                indexOf[(*places[i].json)["id"].get<std::string>()] = i;
                widest = std::max(widest, sideOf(text(*places[i].json, "size")));
            }
            const double pitch = widest + 6.0;
            // An exit's place, "" when it leads into a chunk that was not read.
            auto target = [&](const std::string& to) -> std::string {
                const size_t colon = to.find(':');
                if (colon == std::string::npos) return to;
                const std::string place = to.substr(colon + 1);
                return loadedChunks.count(to.substr(0, colon)) && indexOf.count(place) ? place : std::string();
            };

            // Where each place goes on the grid: from the start, each place beside the one whose exit leads to it.
            size_t start = 0;
            if (get(body, "start") != nullptr) {
                start = indexOf[body["start"].get<std::string>()];
            } else if (body["doors"].is_array() && !body["doors"].empty()) {
                start = indexOf[body["doors"][0]["place"].get<std::string>()];
            }
            std::vector<std::pair<int, int>> cell(count);
            std::vector<bool> placed(count, false);
            std::map<std::pair<int, int>, size_t> taken;
            auto nearestFree = [&](std::pair<int, int> want) {
                if (taken.count(want) == 0) return want;
                for (int r = 1; r < 64; r++) {
                    for (int dz = -r; dz <= r; dz++) {
                        for (int dx = -r; dx <= r; dx++) {
                            if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                            const std::pair<int, int> c(want.first + dx, want.second + dz);
                            if (taken.count(c) == 0) return c;
                        }
                    }
                }
                return want;
            };
            auto putAt = [&](size_t i, std::pair<int, int> c) {
                cell[i] = c;
                placed[i] = true;
                taken[c] = i;
            };
            std::vector<size_t> queue = {start};
            putAt(start, {0, 0});
            for (size_t q = 0; q < queue.size(); q++) {
                const size_t a = queue[q];
                const Json* exits = get(*places[a].json, "exits");
                if (exits == nullptr) continue;
                for (const Json& ex : *exits) {
                    const std::string to = target(ex["to"].get<std::string>());
                    if (to.empty() || placed[indexOf[to]]) continue;
                    const auto step = stepOf(text(ex, "dir"));
                    putAt(indexOf[to], nearestFree({cell[a].first + step.first, cell[a].second + step.second}));
                    queue.push_back(indexOf[to]);
                }
            }
            for (size_t i = 0; i < count; i++) {
                if (!placed[i]) {
                    putAt(i, nearestFree({0, 0}));
                    out.notes.push_back("place \"" + (*places[i].json)["id"].get<std::string>() + "\" has no way in from the start; put beside the others");
                }
            }
            auto plotX = [&](size_t i) { return cell[i].first * pitch; };
            auto plotZ = [&](size_t i) { return cell[i].second * pitch; };
            auto half = [&](size_t i) { return sideOf(text(*places[i].json, "size")) * 0.5; };
            // A point in a place from the record's 0-1 position over it, a meter and a half in from its edge.
            auto spot = [&](size_t i, double tx, double ty, double& x, double& z) {
                const double side = 2.0 * half(i);
                x = plotX(i) - half(i) + 1.5 + tx * (side - 3.0);
                z = plotZ(i) - half(i) + 1.5 + ty * (side - 3.0);
            };
            // A point just inside the middle of a place's side, a little to one side of where its path comes in.
            auto inside = [&](size_t i, int side, double& x, double& z) {
                const double h = half(i) - 1.0;
                const double dx[4] = {1.6, h, -1.6, -h}, dz[4] = {-h, 1.6, h, -1.6};
                x = plotX(i) + dx[side];
                z = plotZ(i) + dz[side];
            };

            // Paths between places side by side; a sign toward an exit that is not (or leads into a chunk not read).
            std::vector<Piece> floors, paths, things, signs;
            // The docks' platforms (their middles).
            std::vector<std::pair<double, double>> decks;
            std::set<std::pair<size_t, size_t>> joined;
            for (size_t a = 0; a < count; a++) {
                const Json& pl = *places[a].json;
                const std::string from = pl["id"].get<std::string>();
                const Json* exits = get(pl, "exits");
                if (exits == nullptr) continue;
                for (const Json& ex : *exits) {
                    const std::string raw = ex["to"].get<std::string>();
                    const std::string to = target(raw);
                    if (to.empty()) {
                        Piece sign;
                        sign.asset = SignAsset;
                        inside(a, sideIndex(stepOf(text(ex, "dir"))), sign.x, sign.z);
                        sign.text = wrapSign("Not loaded: " + text(ex, "description"));
                        sign.what = "exit " + from + " -> " + raw + " (chunk, not loaded)";
                        signs.push_back(sign);
                        out.notes.push_back("exit " + from + " -> " + raw + " leads into a part of the world that wasn't read");
                        continue;
                    }
                    const size_t b = indexOf[to];
                    const int dx = cell[b].first - cell[a].first, dz = cell[b].second - cell[a].second;
                    if (std::abs(dx) + std::abs(dz) == 1) {
                        if (joined.insert({std::min(a, b), std::max(a, b)}).second) {
                            const double edgeFrom = (dx != 0 ? plotX(a) : plotZ(a)) + (dx + dz) * (half(a) - 1.0);
                            const double edgeTo = (dx != 0 ? plotX(b) : plotZ(b)) - (dx + dz) * (half(b) - 1.0);
                            const int n = static_cast<int>(std::lround(std::abs(edgeTo - edgeFrom)));
                            for (int k = 0; k < n; k++) {
                                const double along = edgeFrom + (dx + dz) * (k + 0.5);
                                Piece piece;
                                piece.asset = PathAsset;
                                piece.x = dx != 0 ? along : plotX(a);
                                piece.z = dx != 0 ? plotZ(a) : along;
                                piece.what = "path " + from + " - " + to;
                                piece.followsGround = dx != 0 ? 1 : 2;
                                paths.push_back(piece);
                            }
                        }
                        continue;
                    }
                    Piece sign;
                    sign.asset = SignAsset;
                    inside(a, sideIndex(stepOf(text(ex, "dir"))), sign.x, sign.z);
                    sign.text = wrapSign("To " + text(*places[b].json, "name"));
                    sign.what = "exit " + from + " -> " + to;
                    signs.push_back(sign);
                }
            }

            int hiiliItemsSkipped = 0;
            // (Not a Hiili world's items: those are kinds of things in a catalogue, never ground to change.)
            auto isItem = [&](const Json& t) {
                const Json* components = get(t, "components");
                return components != nullptr && get(*components, "hiili/item") != nullptr;
            };
            // Where a thing goes in its place: its own spot, else the next of a row along the place's near side.
            std::vector<int> looseIn(count, 0);
            auto thingSpot = [&](size_t i, const Json& t, double& x, double& z) {
                double tx = 0.15 + 0.14 * (looseIn[i] % 6), ty = 0.85;
                if (const Json* at = get(t, "at")) {
                    tx = numberOf((*at)["x"]);
                    ty = numberOf((*at)["y"]);
                } else {
                    looseIn[i]++;
                }
                spot(i, tx, ty, x, z);
            };

            // The ground first, in every place: water and rock. The rest stands on it (fish go into the pond, a dock runs out
            // over it).
            std::vector<std::vector<size_t>> pondsOf(count);
            for (size_t i = 0; i < count; i++) {
                const Json* list = get(*places[i].json, "things");
                if (list == nullptr) continue;
                const double h = half(i);
                for (const Json& t : *list) {
                    const std::string word = coreWord(t);
                    if ((word != "water" && word != "rock") || isItem(t)) continue;
                    double x, z;
                    thingSpot(i, t, x, z);
                    const std::string what = t["id"].get<std::string>() + " (" + text(t, "is") + ")";
                    if (word == "water") {
                        Earthwork pond;
                        pond.kind = Earthwork::Kind::Pond;
                        pond.radius = std::max(2.5, std::min(7.0, h * 0.7));
                        pond.wobble = 0.14;
                        pond.phase1 = (seedOf(what) % 6283u) / 1000.0;
                        pond.phase2 = ((seedOf(what) / 6283u) % 6283u) / 1000.0;
                        // (Kept inside the place.)
                        pond.x = std::max(plotX(i) - h + pond.radius * 1.1, std::min(plotX(i) + h - pond.radius * 1.1, x));
                        pond.z = std::max(plotZ(i) - h + pond.radius * 1.1, std::min(plotZ(i) + h - pond.radius * 1.1, z));
                        pond.depth = PondDepth;
                        pond.what = what;
                        pondsOf[i].push_back(out.earth.size());
                        out.earth.push_back(pond);
                    } else {
                        int many = 1;
                        if (const Json* c = get(t, "count")) many = std::max(1, std::min(6, static_cast<int>(numberOf(*c))));
                        const int cells = sizeCellsOf(t);
                        const double radius = cells > 0 ? std::max(0.4, std::min(1.5, cells / 64.0)) : 0.7;
                        for (int k = 0; k < many; k++) {
                            Earthwork rock;
                            rock.kind = Earthwork::Kind::Boulder;
                            rock.x = x + (k == 0 ? 0.0 : std::cos(k * 2.1) * 1.8);
                            rock.z = z + (k == 0 ? 0.0 : std::sin(k * 2.1) * 1.8);
                            rock.radius = radius;
                            rock.what = what;
                            out.earth.push_back(rock);
                        }
                    }
                }
            }
            // The water of two places side by side is one water when they come near each other (a pond, and its edge at the
            // dock next to it): a channel joins them, as wide as most of the smaller.
            for (const auto& pair : joined) {
                const auto& as = pondsOf[pair.first];
                const auto& bs = pondsOf[pair.second];
                double best = 1e18;
                size_t pa = 0, pb = 0;
                for (size_t a : as) {
                    for (size_t b : bs) {
                        const double gap = std::hypot(out.earth[a].x - out.earth[b].x, out.earth[a].z - out.earth[b].z) - out.earth[a].radius - out.earth[b].radius;
                        if (gap < best) best = gap, pa = a, pb = b;
                    }
                }
                if (best > 6.0 + std::max(half(pair.first), half(pair.second))) continue;
                Earthwork channel;
                channel.kind = Earthwork::Kind::Channel;
                channel.x = out.earth[pa].x;
                channel.z = out.earth[pa].z;
                channel.x2 = out.earth[pb].x;
                channel.z2 = out.earth[pb].z;
                channel.radius = std::max(1.5, std::min(out.earth[pa].radius, out.earth[pb].radius) * 0.75);
                channel.depth = 1.0;
                channel.from = static_cast<int>(pa);
                channel.to = static_cast<int>(pb);
                channel.what = "water of " + out.earth[pa].what + " and " + out.earth[pb].what;
                out.earth.push_back(channel);
            }
            // Each pond's water (its earthworks and the channels joining it to others).
            std::map<size_t, std::vector<size_t>> waterOf;
            const std::vector<std::vector<size_t>> allWater = waters(out);
            for (const std::vector<size_t>& water : allWater) {
                for (size_t e : water) waterOf[e] = water;
            }
            // A path between two places that would lie in their water (down the channel joining their ponds) runs beside it
            // instead, all of it moved the same whole meters to the nearer side where it is dry all the way; what is still wet
            // then is left out (the water is the way between them).
            {
                auto wet = [&](double x, double z) {
                    for (const std::vector<size_t>& water : allWater) {
                        if (waterEdgeAt(out, water, x, z) < 0.7) return true;
                    }
                    return false;
                };
                std::map<std::string, std::vector<size_t>> ways;
                for (size_t p = 0; p < paths.size(); p++) ways[paths[p].what].push_back(p);
                std::vector<bool> drop(paths.size(), false);
                for (const auto& way : ways) {
                    const std::vector<size_t>& at = way.second;
                    bool anyWet = false;
                    for (size_t p : at) anyWet = anyWet || wet(paths[p].x, paths[p].z);
                    if (!anyWet) continue;
                    const bool alongZ = at.size() < 2 || std::fabs(paths[at.front()].x - paths[at.back()].x) < 0.01;
                    double shift = 0.0;
                    for (int step = 1; step <= 8 && shift == 0.0; step++) {
                        for (const int sign : {1, -1}) {
                            bool dry = true;
                            for (size_t p : at) dry = dry && !wet(paths[p].x + (alongZ ? sign * step : 0), paths[p].z + (alongZ ? 0 : sign * step));
                            if (dry) {
                                shift = sign * step;
                                break;
                            }
                        }
                    }
                    for (size_t p : at) {
                        (alongZ ? paths[p].x : paths[p].z) += shift;
                        drop[p] = wet(paths[p].x, paths[p].z);
                    }
                }
                std::vector<Piece> kept;
                for (size_t p = 0; p < paths.size(); p++) {
                    if (!drop[p]) kept.push_back(std::move(paths[p]));
                }
                paths = std::move(kept);
            }
            // The pond nearest a point within reach (the earthwork's index), or -1.
            auto nearestPond = [&](double x, double z, double reach) {
                int best = -1;
                double bestGap = reach;
                for (size_t e = 0; e < out.earth.size(); e++) {
                    if (out.earth[e].kind != Earthwork::Kind::Pond) continue;
                    const double gap = std::hypot(x - out.earth[e].x, z - out.earth[e].z) - out.earth[e].radius;
                    if (gap < bestGap) bestGap = gap, best = static_cast<int>(e);
                }
                return best;
            };

            int group = 0;
            for (size_t i = 0; i < count; i++) {
                const Json& pl = *places[i].json;
                const std::string placeId = pl["id"].get<std::string>();
                const double h = half(i);
                out.plots.push_back({placeId, plotX(i), plotZ(i), 2.0 * h});
                Piece title;
                title.asset = SignAsset;
                title.x = plotX(i) - h + 1.0;
                title.z = plotZ(i) - h + 1.0;
                title.text = wrapSign(text(pl, "name"));
                title.what = "name of " + placeId;
                signs.push_back(title);

                const Json* list = get(pl, "things");
                if (list == nullptr) continue;
                looseIn[i] = 0;
                // This place's pond (the first), if it has one.
                const Earthwork* pond = pondsOf[i].empty() ? nullptr : &out.earth[pondsOf[i].front()];
                for (const Json& t : *list) {
                    const std::string id = t["id"].get<std::string>();
                    const std::string is = t["is"].get<std::string>();
                    const std::string like = text(t, "like");
                    const std::string word = coreWord(t);
                    const std::string what = id + " (" + is + (like.empty() ? "" : ", like " + like) + ")";
                    const std::string label = text(t, "name", is);
                    const std::string words = is + " " + label + " " + text(t, "description");
                    double x, z;
                    thingSpot(i, t, x, z);
                    const Json* components = get(t, "components");
                    int many = 1;
                    if (const Json* c = get(t, "count")) many = std::max(1, std::min(12, static_cast<int>(numberOf(*c))));
                    // (Copies round its spot: six, then six more further out.)
                    static const double ringNear[6][2] = {{0, 0}, {1.3, 0}, {-1.3, 0.4}, {0.3, 1.3}, {-0.4, -1.3}, {1.1, 1.1}};
                    static const double ringFar[6][2] = {{2.4, -1.0}, {-2.5, -0.6}, {-1.2, 2.4}, {1.6, 2.3}, {0.6, -2.6}, {-2.2, 1.9}};
                    const auto ring = [&](int k) { return k < 6 ? ringNear[k] : ringFar[k % 6]; };

                    // Hiili's own items: a piece is that piece; anything else would be an item for nothing, so it isn't put down.
                    if (components != nullptr) {
                        if (const Json* item = get(*components, "hiili/item")) {
                            const std::string asset = item->is_object() ? text(*item, "asset") : std::string();
                            const Building::Asset* found = asset.empty() ? nullptr : Building::findAsset(asset);
                            // (Boats and ships too: they go on water deep enough for them, not on a hall's floor.)
                            if (found != nullptr && asset != Building::StatueAsset && !Building::isBoat(*found)) {
                                Piece piece;
                                piece.asset = asset;
                                piece.x = x;
                                piece.z = z;
                                piece.what = what;
                                things.push_back(piece);
                            } else {
                                hiiliItemsSkipped++;
                            }
                            continue;
                        }
                    }
                    // A Hiili sculpture: the statue it is, its exact cells from its .vox (a stand-in until those come).
                    const Json* sculptData = components != nullptr ? get(*components, "hiili/sculpture") : nullptr;
                    if (is == "hiili/sculpture" || sculptData != nullptr) {
                        Piece piece;
                        piece.asset = Building::StatueAsset;
                        piece.x = x;
                        piece.z = z;
                        piece.what = what + " statue";
                        piece.sculpture = std::make_shared<Sculpt::Carried>();
                        piece.sculpture->name = Sculpt::cleanName(label);
                        Sculpt::Block stand;
                        for (int sx = 13; sx < 19; sx++) {
                            for (int sz = 13; sz < 19; sz++) {
                                for (int sy = 0; sy < 4; sy++) stand.cells[static_cast<size_t>(Sculpt::index(sx, sy, sz))] = Terrain::Rock;
                            }
                        }
                        piece.sculpture->block = stand;
                        // Its voxels: the shared model's, or (records before it) Hiili's own "voxels".
                        const Json* model = components != nullptr ? get(*components, "model") : nullptr;
                        std::string blob = model != nullptr && model->is_object() ? modelBlob(text(*model, "vox"), *places[i].assets) : std::string();
                        if (blob.empty() && sculptData != nullptr && sculptData->is_object()) blob = modelBlob(text(*sculptData, "voxels"), *places[i].assets);
                        if (!blob.empty()) {
                            piece.voxBlob = blob;
                            out.exact++;
                        }
                        if (sculptData != nullptr && sculptData->is_object()) {
                            if (const Json* materials = get(*sculptData, "materials")) {
                                if (materials->is_array()) {
                                    for (const Json& m : *materials) piece.voxMaterials.push_back(m.is_object() ? text(m, "name") : std::string());
                                }
                            }
                            if (const Json* behaviors = get(*sculptData, "behaviors")) {
                                int slot = 0;
                                for (const Json& b : *behaviors) {
                                    for (int k = 1; k < Sculpt::BehaviorCount && slot < 2 && b.is_string(); k++) {
                                        if (b.get<std::string>() == Sculpt::behaviorName(static_cast<uint8_t>(k))) piece.sculpture->state.behaviors[slot++] = static_cast<uint8_t>(k);
                                    }
                                }
                            }
                        }
                        out.statues++;
                        things.push_back(piece);
                        continue;
                    }
                    if ((word == "water" || word == "rock") || word == "ground") {
                        continue;
                    }

                    // What it is drawn as: a living thing's form, a Hiili piece for a core word it has one for, a made thing's
                    // form, else a curio. Its own model, if its world has one, before any of those but a piece.
                    const std::vector<std::string> refs = modelRefs(t, *places[i].assets);
                    Form form = Form::Curio;
                    // (A living thing is what its name says it is: a keeper "who knows every koi by name" is no fish. Its
                    // description tells which plant or creature.)
                    bool living = formOf(word, is + " " + label, form);
                    if (living && (word == "creature" || word == "plant")) formOf(word, words, form);
                    Look look = lookOf(word);
                    const bool dock = word == "structure" && hasWord(words, {"dock", "pier", "jetty", "wharf", "boardwalk", "landing"});
                    const bool floating = hasWord(words, {"floating", "float", "floats", "drifting", "adrift"});
                    if (!living && look.shape != Shape::Path && !dock && word != "sign") {
                        // (What it is by its name; by its description too when Hiili has no piece for it at all.)
                        Form made;
                        const bool named = objectOf(is + " " + label, made) || (look.shape == Shape::Marker && objectOf(words, made));
                        // (A deck stays a deck and a seat a bench, unless its words name what it is: a well, a throne.)
                        if (named && (look.shape == Shape::Marker || look.shape == Shape::Deck
                                      || (look.shape == Shape::Piece && (made == Form::Fountain || made == Form::Well || made == Form::House || made == Form::Tower || made == Form::Tent
                                                                         || made == Form::Arch || made == Form::Campfire || made == Form::Chair)))) {
                            form = made;
                            look = Look{Shape::Marker, SignAsset};
                        } else if (!refs.empty() && look.shape != Shape::Piece) {
                            look = Look{Shape::Marker, SignAsset};
                        }
                    }

                    // A dock: from the bank nearest its spot, planks two wide out over the water toward the pond's middle, a
                    // platform of three by three at their end (what stands in the water near it goes on it).
                    if (dock) {
                        const int p = nearestPond(x, z, 14.0);
                        if (p >= 0) {
                            const Earthwork& water = out.earth[static_cast<size_t>(p)];
                            const double dx = x - water.x, dz = z - water.z;
                            const bool alongX = std::fabs(dx) > std::fabs(dz);
                            // (Outward, snapped to the grid's ways: the planks lie square.)
                            const double ux = alongX ? (dx >= 0 ? 1.0 : -1.0) : 0.0, uz = alongX ? 0.0 : (dz >= 0 ? 1.0 : -1.0);
                            const double rim = rimAt(water, water.x + ux * water.radius, water.z + uz * water.radius);
                            const double from = rim + 0.8, to = std::max(1.5, rim * 0.3);
                            const int steps = std::max(2, static_cast<int>(std::lround(from - to)));
                            for (int s = 0; s <= steps; s++) {
                                const double along = from - s;
                                const bool platform = s >= steps - 1;
                                for (int side = platform ? -1 : 0; side <= 1; side++) {
                                    const double across = platform ? side : side - 0.5;
                                    Piece plank;
                                    plank.asset = look.asset;
                                    plank.x = water.x + ux * along + uz * across;
                                    plank.z = water.z + uz * along + ux * across;
                                    plank.what = what;
                                    floors.push_back(plank);
                                }
                            }
                            decks.push_back({water.x + ux * (from - steps + 0.5), water.z + uz * (from - steps + 0.5)});
                            continue;
                        }
                    }

                    if (look.shape == Shape::Deck || look.shape == Shape::Path) {
                        for (int a = -1; a <= 1; a++) {
                            for (int b = -1; b <= 1; b++) {
                                if (look.shape == Shape::Path && a != 0) continue;
                                Piece plank;
                                plank.asset = look.asset;
                                plank.x = x + a;
                                plank.z = z + b;
                                plank.what = what;
                                // (A strip of path runs north-south.)
                                plank.followsGround = look.shape == Shape::Path ? 2 : 0;
                                floors.push_back(plank);
                            }
                        }
                        continue;
                    }
                    // A light that floats on water is a paper lantern out on it, always lit and bobbing (not a lantern box
                    // standing on the water).
                    const int floatsOn = floating && word == "light" ? nearestPond(x, z, 6.0) : -1;
                    if (floatsOn >= 0) {
                        form = Form::Lantern;
                        look = Look{Shape::Marker, SignAsset};
                    }
                    if (look.shape == Shape::Piece) {
                        for (int k = 0; k < many; k++) {
                            Piece piece;
                            piece.asset = look.asset;
                            piece.x = x + ring(k)[0];
                            piece.z = z + ring(k)[1];
                            piece.what = what;
                            if (std::string(look.asset) == SignAsset) piece.text = wrapSign(signWords(label, text(t, "description")));
                            things.push_back(piece);
                        }
                        continue;
                    }

                    // A 3D object.
                    if (!living && form == Form::Curio) objectOf(words, form);
                    const std::vector<uint8_t> colours = coloursOf(paletteOf(t), label + " " + text(t, "description"));
                    int cells = sizeCellsOf(t) > 0 ? sizeCellsOf(t) : sizeByWords(defaultSize(form), words);
                    double fx = x, fz = z, lift = 0.0;
                    int reedClumps = 0;
                    if (pond != nullptr) {
                        const double dx = fx - pond->x, dz = fz - pond->z, d = std::sqrt(dx * dx + dz * dz);
                        const double a = d > 0.01 ? std::atan2(dz, dx) : 0.0;
                        if (form == Form::Fish) {
                            // Fish are Hiili's own koi, let go in the pond's deep water: they swim there (a statue would not).
                            double room = 0.0;
                            const double inner = pond->radius * (1.0 - pond->wobble);
                            while (room + 0.25 < inner && pondFloorAt(inner, room + 0.25) >= PondDepth - 0.01) room += 0.25;
                            room = std::max(0.5, room - 0.5);
                            for (int k = 0; k < many; k++) {
                                Plan::Swimmer swimmer;
                                const double ka = a + k * 2.39996, kr = room * (0.3 + 0.7 * ((k * 7) % 5) / 4.0);
                                swimmer.x = pond->x + std::cos(ka) * kr;
                                swimmer.z = pond->z + std::sin(ka) * kr;
                                // Each in the next two of its colours ("white with red patches, black and orange, one gold").
                                const uint8_t first = colours.empty() ? wool(Dyeing::Orange) : colours[(static_cast<size_t>(k) * 2) % colours.size()];
                                const uint8_t second = colours.size() < 2 ? first : colours[(static_cast<size_t>(k) * 2 + 1) % colours.size()];
                                swimmer.kind = koiKindOf(first, second);
                                swimmer.what = what + " " + std::to_string(k + 1);
                                out.swimmers.push_back(swimmer);
                            }
                            continue;
                        } else if (form == Form::Lily) {
                            // Lilies on its shelf near the rim, their pads at the water's top.
                            cells = static_cast<int>(std::lround(PondShelf * Sculpt::Side)) + 1;
                        } else if (form == Form::Reeds && d < pond->radius + 3.0) {
                            // Reeds in clumps along its bank.
                            reedClumps = std::max(many, 6);
                        }
                    }
                    const int copies = reedClumps > 0 ? reedClumps : many;
                    // Lilies round the shelf and reeds round the bank from where the record puts them, each a step on, where
                    // the shelf is the shelf and the bank dry (not where a channel runs out of the pond).
                    std::vector<std::pair<double, double>> round;
                    if (pond != nullptr && (form == Form::Lily || reedClumps > 0)) {
                        const std::vector<size_t>& water = waterOf[pondsOf[i].front()];
                        const double a0 = std::atan2(fz - pond->z, fx - pond->x), step = form == Form::Lily ? 0.33 : 0.3;
                        for (int tries = 0; tries < 60 && static_cast<int>(round.size()) < copies; tries++) {
                            const double a = a0 + ((tries + 1) / 2) * step * (tries % 2 ? 1.0 : -1.0);
                            const double rim = rimAt(*pond, pond->x + std::cos(a), pond->z + std::sin(a));
                            const double r = form == Form::Lily ? pondShelfAt(rim) : rim + 0.4 + (tries % 3) * 0.35;
                            const double px = pond->x + std::cos(a) * r, pz = pond->z + std::sin(a) * r;
                            const bool fits = form == Form::Lily ? std::fabs(waterDepthAt(out, water, px, pz) - PondShelf) < 0.01 : waterEdgeAt(out, water, px, pz) > 0.2;
                            if (fits) round.push_back({px, pz});
                        }
                    }
                    for (int k = 0; k < copies; k++) {
                        Piece piece;
                        piece.asset = Building::StatueAsset;
                        piece.x = fx + ring(k % 12)[0];
                        piece.z = fz + ring(k % 12)[1];
                        if (static_cast<size_t>(k) < round.size()) {
                            piece.x = round[static_cast<size_t>(k)].first;
                            piece.z = round[static_cast<size_t>(k)].second;
                        }
                        if (form == Form::Lantern && floatsOn >= 0) {
                            // Out on the water, its bottom just in it.
                            const Earthwork& water = out.earth[static_cast<size_t>(floatsOn)];
                            const double a = std::atan2(z - water.z, x - water.x) + k * 2.39996;
                            const double rim = rimAt(water, water.x + std::cos(a), water.z + std::sin(a));
                            const double r = std::max(0.8, rim * (0.3 + 0.15 * (k % 3)));
                            piece.x = water.x + std::cos(a) * r;
                            piece.z = water.z + std::sin(a) * r;
                            const double depth = pondFloorAt(rim, r);
                            piece.lift = (std::isnan(depth) ? 0.0 : depth) - 0.06;
                            piece.modelState.behaviors[0] = Sculpt::AlwaysLit;
                            piece.modelState.behaviors[1] = Sculpt::AlwaysBob;
                        }
                        const uint32_t seed = seedOf(id) + static_cast<uint32_t>(k) * 7919u;
                        // Each of a school in the next of the colours ("white with red patches, black and orange, gold").
                        std::vector<uint8_t> own = colours;
                        if (form == Form::Fish && colours.size() > 2) {
                            own.clear();
                            for (size_t c = 0; c < 2; c++) own.push_back(colours[(static_cast<size_t>(k) * 2 + c) % colours.size()]);
                        }
                        piece.model = std::make_shared<Model>(carveModel(form, own, cells, seed, words));
                        piece.quarterTurns = form == Form::Person || form == Form::House || form == Form::Tent || form == Form::Arch ? 0 : static_cast<int>(seed % 4);
                        piece.modelName = Sculpt::cleanName(label);
                        if (form != Form::Lantern) piece.lift = lift;
                        piece.group = ++group;
                        if (k == 0 && !refs.empty()) {
                            piece.modelBlobs = refs;
                            piece.modelCells = sizeCellsOf(t);
                            out.exact++;
                        }
                        piece.what = what + " " + formName(form);
                        out.statues++;
                        things.push_back(piece);
                    }
                    if (form == Form::Person || (form == Form::Curio && refs.empty())) {
                        Piece sign;
                        sign.asset = SignAsset;
                        sign.x = fx + 1.0 + cells / 64.0;
                        sign.z = fz + 0.8;
                        sign.text = wrapSign(label);
                        sign.what = what + " name";
                        signs.push_back(sign);
                        if (form == Form::Curio) out.markers++;
                    }
                }
            }
            if (hiiliItemsSkipped > 0) {
                out.skipped = hiiliItemsSkipped;
                out.notes.push_back(std::to_string(hiiliItemsSkipped) + " of Hiili's items aren't put down: things that are no piece would be items for nothing, and boats need deep water");
            }

            // What stands where a pond came to be (a bench, a sign) goes on the dock's platform if one is near, else out on
            // the bank: not on the water, nor at its bottom.
            for (auto* list : {&things, &signs}) {
                int onPlatform = 0;
                for (Piece& piece : *list) {
                    if (piece.asset == Building::StatueAsset || piece.model != nullptr) continue;
                    for (const Earthwork& water : out.earth) {
                        if (water.kind != Earthwork::Kind::Pond) continue;
                        const double dx = piece.x - water.x, dz = piece.z - water.z, d = std::hypot(dx, dz);
                        if (d >= rimAt(water, piece.x, piece.z) + 0.3) continue;
                        const std::pair<double, double>* deck = nullptr;
                        for (const auto& candidate : decks) {
                            if (std::hypot(candidate.first - piece.x, candidate.second - piece.z) < 4.0) deck = &candidate;
                        }
                        if (deck != nullptr) {
                            static const double offsets[4][2] = {{0.0, 0.0}, {0.9, 0.0}, {-0.9, 0.0}, {0.0, 0.9}};
                            piece.x = deck->first + offsets[onPlatform % 4][0];
                            piece.z = deck->second + offsets[onPlatform % 4][1];
                            piece.onDeck = true;
                            onPlatform++;
                        } else {
                            const double a = d > 0.01 ? std::atan2(dz, dx) : 0.0;
                            const double bank = rimAt(water, water.x + std::cos(a), water.z + std::sin(a)) + 1.0;
                            piece.x = water.x + std::cos(a) * bank;
                            piece.z = water.z + std::sin(a) * bank;
                        }
                        break;
                    }
                }
            }

            // Doors: an archway where visitors come in, turned to the way they come (a gate standing alone in a field is
            // a wall); one that links to another world has a sign saying where it goes.
            if (body["doors"].is_array()) {
                for (const Json& d : body["doors"]) {
                    const size_t i = indexOf[d["place"].get<std::string>()];
                    double tx = 0.5, ty = 0.9;
                    if (const Json* at = get(d, "at")) {
                        tx = numberOf((*at)["x"]);
                        ty = numberOf((*at)["y"]);
                    }
                    double x, z;
                    spot(i, tx, ty, x, z);
                    const std::string doorWords = text(d, "description");
                    Piece gate;
                    gate.asset = Building::StatueAsset;
                    gate.x = x;
                    gate.z = z;
                    gate.model = std::make_shared<Model>(carveModel(Form::Arch, coloursOf({}, doorWords), defaultSize(Form::Arch), seedOf(d["id"].get<std::string>()),
                                                                    hasWord(doorWords, {"torii"}) ? "archway torii" : "archway"));
                    // (Its posts across the way in: along x for a door on a north or south side, along z for one on a side.)
                    gate.quarterTurns = std::fabs(tx - 0.5) > std::fabs(ty - 0.5) ? 1 : 0;
                    gate.modelName = "Door";
                    gate.group = ++group;
                    gate.what = "door " + d["id"].get<std::string>();
                    things.push_back(gate);
                    if (const Json* link = get(d, "link")) {
                        Piece sign;
                        sign.asset = SignAsset;
                        sign.x = x + (gate.quarterTurns ? 0.0 : 2.6);
                        sign.z = z + (gate.quarterTurns ? 2.6 : 0.0);
                        sign.text = wrapSign("To " + text(*link, "description", text(*link, "world")));
                        sign.what = "link of door " + d["id"].get<std::string>() + " to " + text(*link, "world");
                        signs.push_back(sign);
                        out.notes.push_back("door " + d["id"].get<std::string>() + " links to " + text(*link, "world") + ": shown as a sign, not followed");
                    }
                }
            }
            Piece title;
            title.asset = SignAsset;
            title.x = plotX(start) + half(start) - 1.0;
            title.z = plotZ(start) - half(start) + 1.0;
            title.text = wrapSign(name(record) + " (" + text(record.json, "game") + ")");
            title.what = "world " + worldRef(record);
            signs.push_back(title);

            // Every sign faces the middle of its place, where people stand to read it (its text is on its front only; a
            // turn of yaw degrees points the front along (sin, cos)).
            for (auto* list : {&things, &signs}) {
                for (Piece& piece : *list) {
                    if (piece.asset != SignAsset || out.plots.empty()) continue;
                    const Plan::Plot* home = &out.plots.front();
                    for (const Plan::Plot& plot : out.plots) {
                        if (std::hypot(plot.x - piece.x, plot.z - piece.z) < std::hypot(home->x - piece.x, home->z - piece.z)) home = &plot;
                    }
                    const double dx = home->x - piece.x, dz = home->z - piece.z;
                    if (std::hypot(dx, dz) < 0.5) continue;
                    const double yaw = std::round(std::atan2(dx, dz) * 180.0 / 3.14159265358979 / 90.0) * 90.0;
                    piece.yaw = static_cast<float>(std::fmod(yaw + 360.0, 360.0));
                }
            }
            for (auto* group : {&floors, &paths, &things, &signs}) {
                for (Piece& piece : *group) {
                    if (out.pieces.size() >= MaxPlanPieces) {
                        out.notes.push_back("the world is bigger than " + std::to_string(MaxPlanPieces) + " pieces: the rest is left out");
                        return out;
                    }
                    out.pieces.push_back(std::move(piece));
                }
            }
            return out;
        }

        double pondFloorAt(double radius, double distance) {
            const double fromRim = radius - distance;
            if (fromRim < 0.0) return std::nan("");
            if (fromRim < PondBeach) return 0.05 + (PondShelf - 0.05) * fromRim / PondBeach;
            const double shelfEnd = PondBeach + shelfWidth(radius);
            if (fromRim < shelfEnd) return PondShelf;
            return std::min(PondDepth, PondShelf + (fromRim - shelfEnd) * PondSlope);
        }
        double rimAt(const Earthwork& pond, double x, double z) {
            if (pond.wobble <= 0.0) return pond.radius;
            const double a = std::atan2(z - pond.z, x - pond.x);
            return pond.radius * (1.0 + pond.wobble * (0.6 * std::sin(2.0 * a + pond.phase1) + 0.4 * std::sin(3.0 * a + pond.phase2)));
        }
        double pondShelfAt(double radius) {
            return radius - PondBeach - shelfWidth(radius) * 0.5;
        }

        void tileModels(Plan& plan) {
            int group = 0;
            for (const Piece& piece : plan.pieces) group = std::max(group, piece.group);
            std::vector<Piece> out;
            out.reserve(plan.pieces.size());
            bool cut = false;
            for (Piece& piece : plan.pieces) {
                if (piece.model == nullptr) {
                    out.push_back(std::move(piece));
                    continue;
                }
                const Model model = turned(*piece.model, piece.quarterTurns);
                const std::vector<Tile> tiles = tilesOf(model);
                const int own = piece.group != 0 ? piece.group : ++group;
                for (const Tile& tile : tiles) {
                    if (out.size() >= MaxPlanPieces) {
                        cut = true;
                        break;
                    }
                    Piece part;
                    part.asset = Building::StatueAsset;
                    part.x = piece.x + tile.x + 0.5 - model.w / static_cast<double>(2 * Sculpt::Side);
                    part.z = piece.z + tile.z + 0.5 - model.d / static_cast<double>(2 * Sculpt::Side);
                    part.lift = piece.lift + tile.y;
                    part.group = own;
                    part.what = piece.what;
                    part.sculpture = std::make_shared<Sculpt::Carried>();
                    part.sculpture->block = tile.block;
                    part.sculpture->name = piece.modelName;
                    part.sculpture->state = piece.modelState;
                    out.push_back(std::move(part));
                }
            }
            if (cut) plan.notes.push_back("the world is bigger than " + std::to_string(MaxPlanPieces) + " pieces once its objects are cut into statues: the rest is left out");
            plan.pieces = std::move(out);
        }

        std::vector<std::vector<size_t>> waters(const Plan& plan) {
            const size_t n = plan.earth.size();
            std::vector<size_t> root(n);
            for (size_t i = 0; i < n; i++) root[i] = i;
            auto find = [&](size_t i) {
                while (root[i] != i) i = root[i] = root[root[i]];
                return i;
            };
            for (size_t i = 0; i < n; i++) {
                const Earthwork& w = plan.earth[i];
                if (w.kind != Earthwork::Kind::Channel) continue;
                for (int end : {w.from, w.to}) {
                    if (end >= 0 && static_cast<size_t>(end) < n) root[find(i)] = find(static_cast<size_t>(end));
                }
            }
            std::map<size_t, std::vector<size_t>> groups;
            for (size_t i = 0; i < n; i++) {
                if (plan.earth[i].kind != Earthwork::Kind::Boulder) groups[find(i)].push_back(i);
            }
            std::vector<std::vector<size_t>> out;
            for (auto& g : groups) out.push_back(std::move(g.second));
            return out;
        }
        double waterDepthAt(const Plan& plan, const std::vector<size_t>& water, double x, double z) {
            double depth = std::nan("");
            for (size_t i : water) {
                const Earthwork& w = plan.earth[i];
                double here = std::nan("");
                if (w.kind == Earthwork::Kind::Pond) {
                    here = pondFloorAt(rimAt(w, x, z), std::hypot(x - w.x, z - w.z));
                } else if (w.kind == Earthwork::Kind::Channel) {
                    const double u = channelDistance(w, x, z) / w.radius;
                    if (u < 1.0) here = u < 0.5 ? w.depth : w.depth + (0.05 - w.depth) * (u - 0.5) / 0.5;
                }
                if (!std::isnan(here) && (std::isnan(depth) || here > depth)) depth = here;
            }
            return depth;
        }
        double waterEdgeAt(const Plan& plan, const std::vector<size_t>& water, double x, double z) {
            double edge = 1e18;
            for (size_t i : water) {
                const Earthwork& w = plan.earth[i];
                if (w.kind == Earthwork::Kind::Pond) edge = std::min(edge, std::hypot(x - w.x, z - w.z) - rimAt(w, x, z));
                else if (w.kind == Earthwork::Kind::Channel) edge = std::min(edge, channelDistance(w, x, z) - w.radius);
            }
            return edge;
        }

        Building::Result put(Building::PlacedObjects& world, Scene& scene, const Piece& piece, double x, double groundY, double z, const std::string& owner,
                             Building::PlacedObject& added, double slopeX, double slopeZ) {
            const Building::Asset* asset = Building::findAsset(piece.asset);
            if (asset == nullptr) {
                return Building::Result::UnknownAsset;
            }
            // Tilted with the ground (Transform: a pitch round x lowers the south end, a roll round z raises the east end; place
            // rounds both to RotationStep, so ground under 7.5 degrees leaves it level).
            glm::vec3 turn(0.0f, piece.yaw, 0.0f);
            if (piece.followsGround == 2 && piece.yaw == 0.0f) {
                turn.x = static_cast<float>(-glm::degrees(std::atan(std::clamp(slopeZ, -0.6, 0.6))));
            } else if (piece.followsGround == 1 && piece.yaw == 0.0f) {
                turn.z = static_cast<float>(glm::degrees(std::atan(std::clamp(slopeX, -0.6, 0.6))));
            }
            Building::Result result = Building::Result::Ok;
            // A plank is 0.12 m thick: on the ground, else on one plank, else on a plank on a plank (a deck over a path).
            for (double lift : {0.0, 0.13, 0.26}) {
                const glm::dvec3 at(x, groundY + asset->size.y * 0.5 + 0.02 + lift, z);
                result = world.place(scene, piece.asset, at, turn, owner, &added);
                if (result == Building::Result::Ok) {
                    break;
                }
            }
            return result;
        }

        bool isLicense(const std::string& license) {
            return isLicense(Json(license));
        }
        const char* reuseOf(const std::string* license) {
            if (license == nullptr || !isLicense(*license)) return "ask";
            static const std::set<std::string> free = {"CC0-1.0", "Unlicense", "0BSD"};
            static const std::set<std::string> credit = {"CC-BY-4.0", "CC-BY-3.0", "MIT", "Apache-2.0", "BSD-2-Clause", "BSD-3-Clause", "ISC", "Zlib"};
            static const std::set<std::string> shareAlike = {"CC-BY-SA-4.0", "CC-BY-SA-3.0"};
            if (free.count(*license)) return "free";
            if (credit.count(*license)) return "credit";
            if (shareAlike.count(*license)) return "share-alike";
            return "ask";
        }
    }
}
