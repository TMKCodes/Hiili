#pragma once

#include <string>

namespace Tomulo {
    namespace Net {
        // A blocking HTTP(S) request, for the Hoosat network's REST API (the server checks parcel payments with it, the
        // client's wallet reads balances). method is "GET" or "POST"; a POST sends jsonBody as application/json. Only http://
        // and https:// URLs. Gives the status code and at most MaxHttpResponse bytes of the answer; false (with a short reason)
        // when no answer came. Windows uses WinHTTP; elsewhere the curl program is started directly (no shell).
        constexpr size_t MaxHttpResponse = 4u * 1024u * 1024u;
        bool httpRequest(const std::string& method, const std::string& url, const std::string* jsonBody, int timeoutSeconds,
                         int& status, std::string& response, std::string& error);
    }
}
