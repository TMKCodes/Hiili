#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char** environ;
#endif

#include "Net/http.hpp"

#include <cstdlib>
#include <cstring>
#include <vector>

namespace Tomulo {
    namespace Net {
        namespace {
            bool validUrl(const std::string& url) {
                if (url.compare(0, 7, "http://") != 0 && url.compare(0, 8, "https://") != 0) {
                    return false;
                }
                if (url.size() > 2000) {
                    return false;
                }
                for (unsigned char c : url) {
                    if (c <= 32 || c >= 127) {
                        return false;
                    }
                }
                return true;
            }
        }

#ifdef _WIN32
        bool httpRequest(const std::string& method, const std::string& url, const std::string* jsonBody, int timeoutSeconds,
                         int& status, std::string& response, std::string& error) {
            status = 0;
            response.clear();
            if (!validUrl(url) || (method != "GET" && method != "POST")) {
                error = "bad address";
                return false;
            }
            std::wstring wide(url.begin(), url.end());
            std::wstring verb(method.begin(), method.end());
            URL_COMPONENTS parts;
            std::memset(&parts, 0, sizeof(parts));
            parts.dwStructSize = sizeof(parts);
            wchar_t host[256];
            wchar_t path[2048];
            parts.lpszHostName = host;
            parts.dwHostNameLength = 256;
            parts.lpszUrlPath = path;
            parts.dwUrlPathLength = 2048;
            if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) {
                error = "bad address";
                return false;
            }
            HINTERNET session = WinHttpOpen(L"TerraForge", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
            if (session == nullptr) {
                error = "no answer";
                return false;
            }
            DWORD protocols = 0x00000800UL | 0x00002000UL;
            if (!WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols))) {
                protocols = 0x00000800UL;
                WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
            }
            const int ms = timeoutSeconds * 1000;
            WinHttpSetTimeouts(session, ms, ms, ms, ms);
            HINTERNET connection = WinHttpConnect(session, host, parts.nPort, 0);
            HINTERNET request = connection == nullptr ? nullptr
                : WinHttpOpenRequest(connection, verb.c_str(), path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                     parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
            auto close = [&]() {
                if (request != nullptr) WinHttpCloseHandle(request);
                if (connection != nullptr) WinHttpCloseHandle(connection);
                WinHttpCloseHandle(session);
            };
            if (request == nullptr) {
                close();
                error = "no answer";
                return false;
            }
            BOOL sent;
            if (jsonBody != nullptr) {
                sent = WinHttpSendRequest(request, L"Content-Type: application/json\r\n", static_cast<DWORD>(-1),
                                          const_cast<char*>(jsonBody->data()), static_cast<DWORD>(jsonBody->size()), static_cast<DWORD>(jsonBody->size()), 0);
            } else {
                sent = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
            }
            if (!sent || !WinHttpReceiveResponse(request, nullptr)) {
                close();
                error = "no answer";
                return false;
            }
            DWORD code = 0;
            DWORD codeSize = sizeof(code);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &codeSize, WINHTTP_NO_HEADER_INDEX);
            status = static_cast<int>(code);
            for (;;) {
                DWORD available = 0;
                if (!WinHttpQueryDataAvailable(request, &available) || available == 0) {
                    break;
                }
                if (response.size() + available > MaxHttpResponse) {
                    close();
                    error = "answer too long";
                    return false;
                }
                const size_t at = response.size();
                response.resize(at + available);
                DWORD read = 0;
                if (!WinHttpReadData(request, &response[at], available, &read)) {
                    close();
                    error = "no answer";
                    return false;
                }
                response.resize(at + read);
            }
            close();
            return true;
        }
#else
        bool httpRequest(const std::string& method, const std::string& url, const std::string* jsonBody, int timeoutSeconds,
                         int& status, std::string& response, std::string& error) {
            status = 0;
            response.clear();
            if (!validUrl(url) || (method != "GET" && method != "POST")) {
                error = "bad address";
                return false;
            }
            // curl, started directly with its arguments (no shell sees any of them). --data-raw sends the body as it is
            // (an @ at its start is not a file name).
            const std::string timeout = std::to_string(timeoutSeconds > 0 ? timeoutSeconds : 15);
            std::vector<std::string> args = {"curl", "-sS", "--proto", "=http,https", "--max-time", timeout, "--connect-timeout", "8",
                                             "-X", method, "-H", "Accept: application/json", "-w", "\n%{http_code}", "-o", "-"};
            if (jsonBody != nullptr) {
                args.push_back("-H");
                args.push_back("Content-Type: application/json");
                args.push_back("--data-raw");
                args.push_back(*jsonBody);
            }
            args.push_back("--");
            args.push_back(url);
            std::vector<char*> argv;
            for (std::string& arg : args) {
                argv.push_back(&arg[0]);
            }
            argv.push_back(nullptr);
            int pipes[2];
            if (::pipe(pipes) != 0) {
                error = "could not start curl";
                return false;
            }
            ::fcntl(pipes[0], F_SETFD, FD_CLOEXEC);
            posix_spawn_file_actions_t actions;
            posix_spawn_file_actions_init(&actions);
            posix_spawn_file_actions_adddup2(&actions, pipes[1], 1);
            posix_spawn_file_actions_addclose(&actions, pipes[0]);
            posix_spawn_file_actions_addclose(&actions, pipes[1]);
            posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
            posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
            pid_t child = 0;
            const int spawned = posix_spawnp(&child, "curl", &actions, nullptr, argv.data(), environ);
            posix_spawn_file_actions_destroy(&actions);
            ::close(pipes[1]);
            if (spawned != 0) {
                ::close(pipes[0]);
                error = "could not start curl (is it installed?)";
                return false;
            }
            std::string output;
            bool tooLong = false;
            char buffer[16384];
            for (;;) {
                const ssize_t got = ::read(pipes[0], buffer, sizeof(buffer));
                if (got < 0 && errno == EINTR) {
                    continue;
                }
                if (got <= 0) {
                    break;
                }
                if (output.size() + static_cast<size_t>(got) > MaxHttpResponse + 16) {
                    tooLong = true;
                    break;
                }
                output.append(buffer, static_cast<size_t>(got));
            }
            ::close(pipes[0]);
            if (tooLong) {
                ::kill(child, SIGKILL);
            }
            int exitStatus = 0;
            while (::waitpid(child, &exitStatus, 0) < 0 && errno == EINTR) {
            }
            if (tooLong) {
                error = "answer too long";
                return false;
            }
            if (!WIFEXITED(exitStatus) || WEXITSTATUS(exitStatus) != 0) {
                error = "no answer";
                return false;
            }
            const size_t newline = output.rfind('\n');
            if (newline == std::string::npos) {
                error = "no answer";
                return false;
            }
            status = std::atoi(output.c_str() + newline + 1);
            response = output.substr(0, newline);
            if (status == 0) {
                error = "no answer";
                return false;
            }
            return true;
        }
#endif
    }
}
