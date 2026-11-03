#include "openurl.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <cstdlib>
#endif

namespace Tomulo {
    void openUrl(const char* url) {
#ifdef _WIN32
        ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL);
#else
        const std::string command = std::string("xdg-open '") + url + "' >/dev/null 2>&1 &";
        (void)std::system(command.c_str());
#endif
    }
}
