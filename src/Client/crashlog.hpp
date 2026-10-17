#pragma once

#include <string>

namespace Tomulo::CrashLog {
    // What ended the game goes to the end of hiili-crash.txt next to it: a crash (a bad memory access and the like) or an
    // exception nobody caught, on any thread, with the call stack as offsets in the game (Hiili.exe+0x...). The build
    // keeps line tables (-g1), so an offset of that same build turns into a file and line:
    //   addr2line -f -C -i -e Hiili.exe <0x140000000 + offset>
    // (0x140000000: where a 64-bit MinGW exe asks to be loaded; objdump -p Hiili.exe | grep ImageBase). Windows only;
    // elsewhere install does nothing.
    void install();
    // An error the game stopped on (main's catch): written the same way, with the stack of the caller.
    void write(const std::string& what);
}
