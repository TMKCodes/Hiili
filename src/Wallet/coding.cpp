#include "wallet_internal.hpp"

#include <cctype>
#include <cstring>

namespace Tomulo {
namespace Kas {
namespace {

const char* kBase58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
const char* kBech32 = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
const uint64_t kBech32Gen[5] = {0x98f2bc8e61ULL, 0x79b76d99e2ULL, 0xf33e5fb3c4ULL, 0xae2eabe2a8ULL, 0x1e4f43e470ULL};

uint64_t polyModStep(uint64_t checksum, int value) {
    uint64_t top = checksum >> 35;
    checksum = ((checksum & 0x07ffffffffULL) << 5) ^ static_cast<uint64_t>(value);
    for (int i = 0; i < 5; i++) {
        if ((top >> static_cast<uint64_t>(i)) & 1ULL) checksum ^= kBech32Gen[i];
    }
    return checksum;
}

int bech32Value(char c) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    const char* found = std::strchr(kBech32, c);
    return found == nullptr ? -1 : static_cast<int>(found - kBech32);
}

bool convertBits(const uint8_t* in, size_t inLength, int from, int to, bool pad, std::vector<uint8_t>& out) {
    out.clear();
    unsigned accumulator = 0;
    int bits = 0;
    const unsigned max = (1u << to) - 1u;
    for (size_t i = 0; i < inLength; i++) {
        unsigned value = in[i];
        if (value >> from) return false;
        accumulator = (accumulator << from) | value;
        bits += from;
        while (bits >= to) {
            bits -= to;
            out.push_back(static_cast<uint8_t>((accumulator >> bits) & max));
        }
    }
    if (pad && bits > 0) out.push_back(static_cast<uint8_t>((accumulator << (to - bits)) & max));
    return true;
}

bool base58DecodeRaw(const std::string& text, std::vector<uint8_t>& out) {
    out.clear();
    size_t zeros = 0;
    while (zeros < text.size() && text[zeros] == '1') zeros++;
    std::vector<uint8_t> bytes(text.size() * 733 / 1000 + 1);
    for (size_t i = zeros; i < text.size(); i++) {
        const char* found = std::strchr(kBase58, text[i]);
        if (found == nullptr) return false;
        int carry = static_cast<int>(found - kBase58);
        for (size_t j = bytes.size(); j-- > 0;) {
            carry += 58 * bytes[j];
            bytes[j] = static_cast<uint8_t>(carry % 256);
            carry /= 256;
        }
        if (carry != 0) return false;
    }
    size_t start = 0;
    while (start < bytes.size() && bytes[start] == 0) start++;
    out.assign(zeros, 0);
    out.insert(out.end(), bytes.begin() + static_cast<std::ptrdiff_t>(start), bytes.end());
    return true;
}

void skipSpace(const std::string& text, size_t& i) {
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) i++;
}

bool parseValue(const std::string& text, size_t& i, Json& out, std::string& error);

bool parseString(const std::string& text, size_t& i, std::string& out) {
    if (i >= text.size() || text[i] != '"') return false;
    i++;
    out.clear();
    while (i < text.size()) {
        char c = text[i++];
        if (c == '"') return true;
        if (c == '\\') {
            if (i >= text.size()) return false;
            char e = text[i++];
            if (e == '"' || e == '\\' || e == '/') out.push_back(e);
            else if (e == 'b') out.push_back('\b');
            else if (e == 'f') out.push_back('\f');
            else if (e == 'n') out.push_back('\n');
            else if (e == 'r') out.push_back('\r');
            else if (e == 't') out.push_back('\t');
            else if (e == 'u') {
                if (i + 4 > text.size()) return false;
                int code = 0;
                for (int n = 0; n < 4; n++) {
                    char h = text[i++];
                    code <<= 4;
                    if (h >= '0' && h <= '9') code += h - '0';
                    else if (h >= 'a' && h <= 'f') code += h - 'a' + 10;
                    else if (h >= 'A' && h <= 'F') code += h - 'A' + 10;
                    else return false;
                }
                if (code < 0x80) out.push_back(static_cast<char>(code));
                else if (code < 0x800) {
                    out.push_back(static_cast<char>(0xc0 | (code >> 6)));
                    out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
                } else {
                    out.push_back(static_cast<char>(0xe0 | (code >> 12)));
                    out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
                    out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
                }
            } else return false;
        } else if (static_cast<unsigned char>(c) < 0x20) return false;
        else out.push_back(c);
    }
    return false;
}

bool parseValue(const std::string& text, size_t& i, Json& out, std::string& error) {
    skipSpace(text, i);
    if (i >= text.size()) {
        error = "the wallet file is damaged";
        return false;
    }
    char c = text[i];
    if (c == '"') {
        out.kind = Json::String;
        if (!parseString(text, i, out.text)) {
            error = "the wallet file is damaged";
            return false;
        }
        return true;
    }
    if (c == '{') {
        out.kind = Json::Object;
        i++;
        skipSpace(text, i);
        if (i < text.size() && text[i] == '}') {
            i++;
            return true;
        }
        while (i < text.size()) {
            skipSpace(text, i);
            std::string name;
            if (!parseString(text, i, name)) {
                error = "the wallet file is damaged";
                return false;
            }
            skipSpace(text, i);
            if (i >= text.size() || text[i] != ':') {
                error = "the wallet file is damaged";
                return false;
            }
            i++;
            Json child;
            if (!parseValue(text, i, child, error)) return false;
            out.fields.emplace_back(name, std::move(child));
            skipSpace(text, i);
            if (i < text.size() && text[i] == ',') {
                i++;
                continue;
            }
            if (i < text.size() && text[i] == '}') {
                i++;
                return true;
            }
            error = "the wallet file is damaged";
            return false;
        }
        error = "the wallet file is damaged";
        return false;
    }
    if (c == '[') {
        out.kind = Json::Array;
        i++;
        skipSpace(text, i);
        if (i < text.size() && text[i] == ']') {
            i++;
            return true;
        }
        while (i < text.size()) {
            Json child;
            if (!parseValue(text, i, child, error)) return false;
            out.array.push_back(std::move(child));
            skipSpace(text, i);
            if (i < text.size() && text[i] == ',') {
                i++;
                continue;
            }
            if (i < text.size() && text[i] == ']') {
                i++;
                return true;
            }
            error = "the wallet file is damaged";
            return false;
        }
        error = "the wallet file is damaged";
        return false;
    }
    if (text.compare(i, 4, "true") == 0) {
        out.kind = Json::Bool;
        out.boolean = true;
        i += 4;
        return true;
    }
    if (text.compare(i, 5, "false") == 0) {
        out.kind = Json::Bool;
        out.boolean = false;
        i += 5;
        return true;
    }
    if (text.compare(i, 4, "null") == 0) {
        out.kind = Json::Null;
        i += 4;
        return true;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        size_t start = i;
        if (text[i] == '-') i++;
        if (i >= text.size() || text[i] < '0' || text[i] > '9') {
            error = "the wallet file is damaged";
            return false;
        }
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') i++;
        if (i < text.size() && text[i] == '.') {
            i++;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9') i++;
        }
        if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
            i++;
            if (i < text.size() && (text[i] == '+' || text[i] == '-')) i++;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9') i++;
        }
        out.kind = Json::Number;
        out.text = text.substr(start, i - start);
        return true;
    }
    error = "the wallet file is damaged";
    return false;
}

bool decimalToSompi(const std::string& whole, const std::string& frac, uint64_t& sompi) {
    uint64_t value = 0;
    for (char c : whole) {
        if (c < '0' || c > '9') return false;
        if (value > (UINT64_MAX - static_cast<uint64_t>(c - '0')) / 10) return false;
        value = value * 10 + static_cast<uint64_t>(c - '0');
    }
    if (value > UINT64_MAX / 100000000ULL) return false;
    value *= 100000000ULL;
    uint64_t scale = 10000000ULL;
    for (char c : frac) {
        if (c < '0' || c > '9') return false;
        uint64_t extra = static_cast<uint64_t>(c - '0') * scale;
        if (value > UINT64_MAX - extra) return false;
        value += extra;
        scale /= 10;
    }
    sompi = value;
    return true;
}

} // namespace

std::string formatSompi(uint64_t sompi) {
    std::string digits = std::to_string(sompi);
    if (digits.size() < 8) digits.insert(0, 8 - digits.size(), '0');
    std::string whole = digits.substr(0, digits.size() - 8);
    std::string frac = digits.substr(digits.size() - 8);
    if (whole.empty()) whole = "0";
    size_t keep = 0;
    while (keep + 1 < whole.size() && whole[keep] == '0') keep++;
    whole.erase(0, keep);
    while (!frac.empty() && frac.back() == '0') frac.pop_back();
    if (frac.empty()) return whole;
    return whole + "." + frac;
}

bool parseKasAmount(const std::string& text, bool& sendAll, uint64_t& sompi, std::string& error) {
    sendAll = false;
    sompi = 0;
    std::string trimmed;
    for (char c : text) {
        if (!std::isspace(static_cast<unsigned char>(c))) trimmed.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (trimmed == "all") {
        sendAll = true;
        return true;
    }
    if (trimmed.empty()) {
        error = "type an amount";
        return false;
    }
    std::string whole, frac;
    bool dot = false;
    for (char c : trimmed) {
        if (c == '.') {
            if (dot) {
                error = "that amount is not a number";
                return false;
            }
            dot = true;
            continue;
        }
        if (c < '0' || c > '9') {
            error = "that amount is not a number";
            return false;
        }
        if (dot) frac.push_back(c);
        else whole.push_back(c);
    }
    if (frac.size() > 8) {
        error = "KAS amounts use at most 8 decimal places";
        return false;
    }
    if (whole.empty()) whole = "0";
    if (!decimalToSompi(whole, frac, sompi)) {
        error = "that amount is too large";
        return false;
    }
    if (sompi == 0) {
        error = "the amount is zero";
        return false;
    }
    return true;
}

std::string base58Encode(const uint8_t* data, size_t length) {
    size_t zeros = 0;
    while (zeros < length && data[zeros] == 0) zeros++;
    std::vector<uint8_t> digits((length - zeros) * 138 / 100 + 1);
    size_t used = 0;
    for (size_t i = zeros; i < length; i++) {
        int carry = data[i];
        size_t j = 0;
        for (size_t k = digits.size(); (carry != 0 || j < used) && k-- > 0; j++) {
            carry += 256 * digits[k];
            digits[k] = static_cast<uint8_t>(carry % 58);
            carry /= 58;
        }
        used = j;
    }
    size_t start = 0;
    while (start < digits.size() && digits[start] == 0) start++;
    std::string out(zeros, '1');
    for (size_t i = start; i < digits.size(); i++) out.push_back(kBase58[digits[i]]);
    return out;
}

bool base58CheckDecode(const std::string& text, std::vector<uint8_t>& payload) {
    std::vector<uint8_t> full;
    if (!base58DecodeRaw(text, full) || full.size() < 4) return false;
    uint8_t first[32], second[32];
    sha256(full.data(), full.size() - 4, first);
    sha256(first, 32, second);
    if (std::memcmp(second, full.data() + full.size() - 4, 4) != 0) return false;
    payload.assign(full.begin(), full.end() - 4);
    return true;
}

std::string bech32Encode(const std::string& prefix, const uint8_t* payload, size_t payloadLength, uint8_t version) {
    std::vector<uint8_t> data(payloadLength + 1);
    data[0] = version;
    if (payloadLength > 0) std::memcpy(data.data() + 1, payload, payloadLength);
    std::vector<uint8_t> five;
    if (!convertBits(data.data(), data.size(), 8, 5, true, five)) return std::string();
    uint64_t checksum = 1;
    for (char c : prefix) checksum = polyModStep(checksum, c & 31);
    checksum = polyModStep(checksum, 0);
    for (uint8_t b : five) checksum = polyModStep(checksum, b);
    for (int n = 0; n < 8; n++) checksum = polyModStep(checksum, 0);
    checksum ^= 1;
    std::string out;
    for (char c : prefix) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        out.push_back(c);
    }
    out.push_back(':');
    for (uint8_t b : five) out.push_back(kBech32[b]);
    for (int n = 0; n < 8; n++) {
        int shift = 5 * (7 - n);
        out.push_back(kBech32[(checksum >> shift) & 31]);
    }
    return out;
}

bool bech32Decode(const std::string& encoded, std::string& prefix, std::vector<uint8_t>& payload, uint8_t& version, std::string& error) {
    if (encoded.size() < 10) {
        error = "that is not a Hoosat address";
        return false;
    }
    bool lower = false, upper = false;
    for (char c : encoded) {
        unsigned char u = static_cast<unsigned char>(c);
        if (u < 33 || u > 126) {
            error = "that is not a Hoosat address";
            return false;
        }
        if (c >= 'a' && c <= 'z') lower = true;
        if (c >= 'A' && c <= 'Z') upper = true;
    }
    if (lower && upper) {
        error = "that is not a Hoosat address";
        return false;
    }
    size_t colon = encoded.rfind(':');
    if (colon == std::string::npos || colon < 1 || colon + 9 > encoded.size()) {
        error = "that is not a Hoosat address";
        return false;
    }
    prefix = encoded.substr(0, colon);
    for (char& c : prefix) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    std::vector<uint8_t> five;
    five.reserve(encoded.size() - colon - 1);
    for (size_t i = colon + 1; i < encoded.size(); i++) {
        int value = bech32Value(encoded[i]);
        if (value < 0) {
            error = "that is not a Hoosat address";
            return false;
        }
        five.push_back(static_cast<uint8_t>(value));
    }
    uint64_t checksum = 1;
    for (char c : prefix) checksum = polyModStep(checksum, c & 31);
    checksum = polyModStep(checksum, 0);
    for (uint8_t b : five) checksum = polyModStep(checksum, b);
    if (checksum != 1) {
        error = "that is not a Hoosat address";
        return false;
    }
    five.resize(five.size() - 8);
    std::vector<uint8_t> data;
    if (!convertBits(five.data(), five.size(), 5, 8, false, data) || data.empty()) {
        error = "that is not a Hoosat address";
        return false;
    }
    version = data[0];
    payload.assign(data.begin() + 1, data.end());
    return true;
}

const Json* Json::find(const char* name) const {
    for (const auto& field : fields) {
        if (field.first == name) return &field.second;
    }
    return nullptr;
}

std::string Json::fieldText(const char* name) const {
    const Json* field = find(name);
    if (field == nullptr) return std::string();
    if (field->kind == String || field->kind == Number) return field->text;
    return std::string();
}

bool parseJson(const std::string& text, Json& out, std::string& error) {
    size_t i = 0;
    if (!parseValue(text, i, out, error)) return false;
    skipSpace(text, i);
    if (i != text.size()) {
        error = "the wallet file is damaged";
        return false;
    }
    return true;
}

} // namespace Kas
} // namespace Tomulo
