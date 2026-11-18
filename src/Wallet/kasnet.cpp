#include "wallet_internal.hpp"
#include "Net/http.hpp"

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace Tomulo {
namespace Kas {
namespace {

std::string clip(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    if (text.size() > 160) text.resize(160);
    return text;
}

std::string urlEncode(const std::string& text) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out.push_back(static_cast<char>(c));
        else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

std::string lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

bool parseU64(const std::string& text, uint64_t& value) {
    if (text.empty()) return false;
    value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        if (value > (UINT64_MAX - static_cast<uint64_t>(c - '0')) / 10) return false;
        value = value * 10 + static_cast<uint64_t>(c - '0');
    }
    return true;
}

struct Site {
    std::string base;
    bool proxy = true;
};

std::vector<Site> sites() {
    std::vector<Site> list;
    const char* env = std::getenv("HIILI_KAS_API");
    if (env != nullptr && env[0] != '\0') {
        std::string base = env;
        while (!base.empty() && base.back() == '/') base.pop_back();
        // A ".../api/v1" base is the old proxy style; anything else is the Kaspa REST API style.
        list.push_back(Site{base, base.find("/api/v1") != std::string::npos});
        return list;
    }
    // The public Kaspa REST API (https://api.kaspa.org/docs).
    list.push_back(Site{"https://api.kaspa.org", false});
    return list;
}

#ifdef _WIN32
bool httpRequest(const std::string& url, const wchar_t* method, const std::string* body, int& status, std::string& response, std::string& error) {
    status = 0;
    response.clear();
    std::wstring wide(url.begin(), url.end());
    URL_COMPONENTS parts;
    std::memset(&parts, 0, sizeof(parts));
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256];
    wchar_t path[4096];
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 4096;
    if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) {
        error = "the Kaspa API did not answer";
        return false;
    }
    HINTERNET session = WinHttpOpen(L"Hiili", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr) {
        error = "the Kaspa API did not answer";
        return false;
    }
    DWORD protocols = 0x00000800UL | 0x00002000UL;
    if (!WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols))) {
        protocols = 0x00000800UL;
        WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
    }
    WinHttpSetTimeouts(session, 12000, 12000, 12000, 12000);
    HINTERNET connection = WinHttpConnect(session, host, parts.nPort, 0);
    if (connection == nullptr) {
        WinHttpCloseHandle(session);
        error = "the Kaspa API did not answer";
        return false;
    }
    DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connection, method, path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (request == nullptr) {
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        error = "the Kaspa API did not answer";
        return false;
    }
    BOOL sent;
    if (body != nullptr) {
        sent = WinHttpSendRequest(request, L"Content-Type: application/json\r\n", static_cast<DWORD>(-1),
                                  const_cast<char*>(body->data()), static_cast<DWORD>(body->size()), static_cast<DWORD>(body->size()), 0);
    } else {
        sent = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    }
    if (!sent || !WinHttpReceiveResponse(request, nullptr)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        error = "the Kaspa API did not answer";
        return false;
    }
    DWORD code = 0;
    DWORD codeSize = sizeof(code);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &codeSize, WINHTTP_NO_HEADER_INDEX);
    status = static_cast<int>(code);
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available)) break;
        if (available == 0) break;
        if (response.size() + available > 4u * 1024u * 1024u) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connection);
            WinHttpCloseHandle(session);
            error = "the Kaspa API sent too much";
            return false;
        }
        size_t at = response.size();
        response.resize(at + available);
        DWORD read = 0;
        if (!WinHttpReadData(request, &response[at], available, &read)) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connection);
            WinHttpCloseHandle(session);
            error = "the Kaspa API did not answer";
            return false;
        }
        response.resize(at + read);
    }
    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return true;
}
#else
// Elsewhere through the curl program (Net/http.hpp).
bool httpRequest(const std::string& url, const wchar_t* method, const std::string* body, int& status, std::string& response, std::string& error) {
    const std::string verb = method != nullptr && method[0] == L'P' ? "POST" : "GET";
    std::string reason;
    if (!Net::httpRequest(verb, url, body, 12, status, response, reason)) {
        error = "the Kaspa API did not answer";
        return false;
    }
    return true;
}
#endif

bool rejected(const Json& json, std::string& error) {
    const Json* success = json.find("success");
    if (success != nullptr && success->kind == Json::Bool && !success->boolean) {
        std::string message = json.fieldText("error");
        if (message.empty()) message = json.fieldText("message");
        if (message.empty()) {
            const Json* data = json.find("data");
            if (data != nullptr) message = data->fieldText("message");
        }
        error = message.empty() ? "the Kaspa API refused the request" : clip(message);
        return true;
    }
    return false;
}

bool findBalance(const Json& json, uint64_t& balance) {
    if (json.kind == Json::Object) {
        std::string text = json.fieldText("balance");
        if (!text.empty() && parseU64(text, balance)) return true;
        for (const auto& field : json.fields) {
            if (findBalance(field.second, balance)) return true;
        }
    } else if (json.kind == Json::Array) {
        for (const Json& child : json.array) {
            if (findBalance(child, balance)) return true;
        }
    }
    return false;
}

bool findDaa(const Json& json, uint64_t& daa) {
    if (json.kind == Json::Object) {
        std::string text = json.fieldText("virtualDaaScore");
        if (text.empty()) text = json.fieldText("virtualDAAScore");
        if (!text.empty() && parseU64(text, daa)) return true;
        for (const auto& field : json.fields) {
            if (findDaa(field.second, daa)) return true;
        }
    } else if (json.kind == Json::Array) {
        for (const Json& child : json.array) {
            if (findDaa(child, daa)) return true;
        }
    }
    return false;
}

bool oneBalance(const Site& site, const std::string& address, uint64_t& balance, std::string& error) {
    std::string url = site.base + (site.proxy ? "/address/" : "/addresses/") + urlEncode(address) + "/balance";
    int status = 0;
    std::string body;
    if (!httpRequest(url, L"GET", nullptr, status, body, error)) return false;
    if (status == 404) {
        balance = 0;
        return true;
    }
    if (status < 200 || status >= 300) {
        error = clip("the Kaspa API answered " + std::to_string(status));
        return false;
    }
    Json json;
    std::string parseError;
    if (!parseJson(body, json, parseError)) {
        error = clip("the Kaspa API sent an unexpected answer" + (body.empty() ? "" : ": " + body));
        return false;
    }
    if (rejected(json, error)) return false;
    if (!findBalance(json, balance)) balance = 0;
    return true;
}

void collectCoins(const Json& json, const std::string& receiveScript, const std::string& changeScript, std::vector<Coin>& coins) {
    if (json.kind == Json::Array) {
        for (const Json& child : json.array) collectCoins(child, receiveScript, changeScript, coins);
        return;
    }
    if (json.kind != Json::Object) return;
    const Json* outpoint = json.find("outpoint");
    const Json* entry = json.find("utxoEntry");
    if (outpoint == nullptr || entry == nullptr || outpoint->kind != Json::Object || entry->kind != Json::Object) {
        for (const auto& field : json.fields) collectCoins(field.second, receiveScript, changeScript, coins);
        return;
    }
    const Json* scriptKey = entry->find("scriptPublicKey");
    std::string scriptHex = scriptKey != nullptr ? lower(scriptKey->fieldText("scriptPublicKey")) : std::string();
    bool change = scriptHex == changeScript;
    if (scriptHex != receiveScript && !change) return;
    Coin coin;
    std::vector<uint8_t> txid;
    if (!hexDecode(outpoint->fieldText("transactionId"), txid) || txid.size() != 32) return;
    std::memcpy(coin.txid, txid.data(), 32);
    uint64_t index = 0, amount = 0, daa = 0, version = 0;
    if (!parseU64(outpoint->fieldText("index"), index) || index > 0xffffffffULL) return;
    if (!parseU64(entry->fieldText("amount"), amount)) return;
    std::string daaText = entry->fieldText("blockDaaScore");
    if (daaText.empty()) daaText = json.fieldText("blockDaaScore");
    if (!daaText.empty()) parseU64(daaText, daa);
    if (scriptKey != nullptr && !scriptKey->fieldText("version").empty()) parseU64(scriptKey->fieldText("version"), version);
    const Json* coinbase = entry->find("isCoinbase");
    if (coinbase == nullptr) coinbase = json.find("isCoinbase");
    coin.index = static_cast<uint32_t>(index);
    coin.amount = amount;
    coin.daa = daa;
    coin.coinbase = coinbase != nullptr && coinbase->kind == Json::Bool && coinbase->boolean;
    coin.change = change;
    coin.scriptVersion = static_cast<uint16_t>(version);
    hexDecode(scriptHex, coin.script);
    coins.push_back(std::move(coin));
}

bool oneUtxoCall(const std::string& url, const wchar_t* method, const std::string* body, const std::string& receiveScript,
                 const std::string& changeScript, std::vector<Coin>& coins, std::string& error) {
    int status = 0;
    std::string response;
    if (!httpRequest(url, method, body, status, response, error)) return false;
    if (status == 404) return true;
    if (status < 200 || status >= 300) {
        error = clip("the Kaspa API answered " + std::to_string(status));
        return false;
    }
    Json json;
    std::string parseError;
    if (!parseJson(response, json, parseError)) {
        error = clip("the Kaspa API sent an unexpected answer" + (response.empty() ? "" : ": " + response));
        return false;
    }
    if (rejected(json, error)) return false;
    collectCoins(json, receiveScript, changeScript, coins);
    return true;
}

bool siteUtxos(const Site& site, const std::string& receive, const std::string& change, const std::string& receiveScript,
               const std::string& changeScript, std::vector<Coin>& coins, std::string& error) {
    coins.clear();
    if (site.proxy) {
        std::string body = std::string("{\"addresses\":[\"") + receive + "\",\"" + change + "\"]}";
        return oneUtxoCall(site.base + "/address/utxos", L"POST", &body, receiveScript, changeScript, coins, error);
    }
    if (!oneUtxoCall(site.base + "/addresses/" + urlEncode(receive) + "/utxos", L"GET", nullptr, receiveScript, changeScript, coins, error)) return false;
    std::vector<Coin> more;
    if (!oneUtxoCall(site.base + "/addresses/" + urlEncode(change) + "/utxos", L"GET", nullptr, receiveScript, changeScript, more, error)) return false;
    coins.insert(coins.end(), more.begin(), more.end());
    return true;
}

bool siteDaa(const Site& site, uint64_t& daa) {
    daa = 0;
    std::string url = site.base + (site.proxy ? "/blockchain/dag-info" : "/info/network");
    int status = 0;
    std::string body, error;
    if (!httpRequest(url, L"GET", nullptr, status, body, error) || status < 200 || status >= 300) return false;
    Json json;
    std::string parseError;
    if (!parseJson(body, json, parseError)) return false;
    findDaa(json, daa);
    return true;
}

std::string nestedId(const Json& json) {
    if (json.kind == Json::Object) {
        std::string text = json.fieldText("transactionId");
        if (!text.empty()) return text;
        for (const auto& field : json.fields) {
            text = nestedId(field.second);
            if (!text.empty()) return text;
        }
    } else if (json.kind == Json::String) return json.text;
    else if (json.kind == Json::Array) {
        for (const Json& child : json.array) {
            std::string text = nestedId(child);
            if (!text.empty()) return text;
        }
    }
    return std::string();
}

} // namespace

bool fetchCoins(const std::string& receive, const std::string& change, const std::vector<uint8_t>& receiveScript,
                const std::vector<uint8_t>& changeScript, std::vector<Coin>& coins, uint64_t& balanceSompi, uint64_t& virtualDaa,
                std::string& error) {
    const std::string receiveHex = hexEncode(receiveScript.data(), receiveScript.size());
    const std::string changeHex = hexEncode(changeScript.data(), changeScript.size());
    std::string last = "the Kaspa API did not answer";
    bool haveBalance = false;
    uint64_t savedBalance = 0;
    uint64_t savedDaa = 0;
    for (const Site& site : sites()) {
        uint64_t first = 0, second = 0;
        std::vector<Coin> found;
        uint64_t daa = 0;
        if (!oneBalance(site, receive, first, error)) {
            last = error;
            continue;
        }
        if (!oneBalance(site, change, second, error)) {
            last = error;
            continue;
        }
        if (first > UINT64_MAX - second) {
            last = "the balance is too large to show";
            continue;
        }
        haveBalance = true;
        savedBalance = first + second;
        // The public proxy often times out on getUtxosByAddresses. The balance is still valid.
        if (!siteUtxos(site, receive, change, receiveHex, changeHex, found, error)) {
            last = error;
            siteDaa(site, savedDaa);
            continue;
        }
        siteDaa(site, daa);
        coins.swap(found);
        balanceSompi = savedBalance;
        virtualDaa = daa;
        return true;
    }
    if (haveBalance) {
        coins.clear();
        balanceSompi = savedBalance;
        virtualDaa = savedDaa;
        return true;
    }
    error = last.empty() ? "the Kaspa API did not answer" : last;
    return false;
}

bool submitTransaction(const std::string& transactionJson, std::string& txid, std::string& error) {
    std::string last = "the Kaspa API did not answer";
    for (const Site& site : sites()) {
        std::string url = site.base + (site.proxy ? "/transaction/submit" : "/transactions");
        int status = 0;
        std::string body;
        // The Kaspa REST API wants {"transaction": {...}, "allowOrphan": false}.
        const std::string request = site.proxy ? transactionJson : "{\"transaction\":" + transactionJson + ",\"allowOrphan\":false}";
        if (!httpRequest(url, L"POST", &request, status, body, error)) {
            last = error;
            std::cout << "[kas] submit " << url << " failed: " << error << std::endl;
            continue;
        }
        if (status < 200 || status >= 300) {
            // A Kaspa node's refusal puts the reason last ("Rejected transaction <id>: transaction <id> <reason>"), so the
            // screen shows the end of it and the log all of it.
            std::string reason = body;
            const size_t lastId = reason.rfind("transaction ");
            if (lastId != std::string::npos && reason.size() > lastId + 12 + 64) reason = reason.substr(lastId + 12 + 64);
            while (!reason.empty() && (reason[0] == ' ' || reason[0] == ':')) reason.erase(0, 1);
            last = clip("the Kaspa API answered " + std::to_string(status) + (reason.empty() ? "" : ": " + reason));
            std::cout << "[kas] submit " << url << " HTTP " << status << ": " << body << std::endl;
            continue;
        }
        if (!body.empty() && (body[0] == '<' || body.compare(0, 9, "<!DOCTYPE") == 0 || body.compare(0, 9, "<!doctype") == 0)) {
            last = clip("the Kaspa API sent a web page instead of an API answer (wrong address?)");
            std::cout << "[kas] submit " << url << " got HTML, not JSON" << std::endl;
            continue;
        }
        Json json;
        std::string parseError;
        if (!parseJson(body, json, parseError)) {
            last = clip("the Kaspa API sent an unexpected answer" + (body.empty() ? "" : ": " + body));
            std::cout << "[kas] submit " << url << " bad JSON (" << parseError << "): " << clip(body) << std::endl;
            continue;
        }
        if (rejected(json, error)) {
            last = error;
            std::cout << "[kas] submit " << url << " refused: " << error << std::endl;
            continue;
        }
        txid = nestedId(json);
        if (txid.empty()) txid = "sent";
        return true;
    }
    error = last;
    return false;
}

} // namespace Kas
} // namespace Tomulo
