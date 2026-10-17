#include "crashlog.hpp"

#ifndef HIILI_VERSION
#define HIILI_VERSION "?"
#endif

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#include <ctime>
#include <exception>
#include <cstdlib>

namespace Tomulo::CrashLog {
    namespace {
        // Plain C files and fixed buffers: this runs after something went wrong, perhaps with the heap broken.
        std::FILE* open() {
            std::FILE* file = std::fopen("hiili-crash.txt", "a");
            if (file == nullptr) {
                return nullptr;
            }
            const std::time_t now = std::time(nullptr);
            char stamp[64] = "?";
            if (const std::tm* local = std::localtime(&now)) {
                std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", local);
            }
            std::fprintf(file, "== Hiili %s, %s, thread %lu\n", HIILI_VERSION, stamp, static_cast<unsigned long>(GetCurrentThreadId()));
            return file;
        }
        // "Hiili.exe+0x1a2b3c" (or another module's name), or the bare address outside any.
        void address(std::FILE* file, DWORD64 at) {
            HMODULE module = nullptr;
            char path[MAX_PATH] = "";
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(at), &module)
                && GetModuleFileNameA(module, path, sizeof(path)) > 0) {
                const char* name = path;
                for (const char* c = path; *c != '\0'; c++) {
                    if (*c == '\\' || *c == '/') {
                        name = c + 1;
                    }
                }
                std::fprintf(file, "  %s+0x%llx\n", name, static_cast<unsigned long long>(at - reinterpret_cast<DWORD64>(module)));
            } else {
                std::fprintf(file, "  0x%llx\n", static_cast<unsigned long long>(at));
            }
        }
        // The frames from this context outwards, by the unwind tables every 64-bit Windows function has.
        void stack(std::FILE* file, CONTEXT context) {
            std::fprintf(file, "stack:\n");
            for (int frame = 0; frame < 64 && context.Rip != 0; frame++) {
                address(file, context.Rip);
                DWORD64 imageBase = 0;
                PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr);
                if (function == nullptr) {
                    // A leaf function: the return address is on top of the stack.
                    if (context.Rsp == 0) {
                        break;
                    }
                    context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
                    context.Rsp += 8;
                } else {
                    void* handlerData = nullptr;
                    DWORD64 establisher = 0;
                    RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function, &context, &handlerData, &establisher, nullptr);
                }
            }
        }
        const char* codeName(DWORD code) {
            switch (code) {
                case EXCEPTION_ACCESS_VIOLATION: return "access violation";
                case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
                case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
                case EXCEPTION_INT_DIVIDE_BY_ZERO: return "integer divide by zero";
                case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "array bounds exceeded";
                case EXCEPTION_IN_PAGE_ERROR: return "in-page error";
                case EXCEPTION_PRIV_INSTRUCTION: return "privileged instruction";
                case 0xC0000409: return "stack buffer overrun / fail fast";
                case 0xC0000374: return "heap corruption";
                default: return "exception";
            }
        }
        LONG WINAPI unhandled(EXCEPTION_POINTERS* pointers) {
            if (std::FILE* file = open()) {
                const EXCEPTION_RECORD& record = *pointers->ExceptionRecord;
                std::fprintf(file, "crash: %s (0x%08lx) at", codeName(record.ExceptionCode), static_cast<unsigned long>(record.ExceptionCode));
                address(file, reinterpret_cast<DWORD64>(record.ExceptionAddress));
                if ((record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) && record.NumberParameters >= 2) {
                    const ULONG_PTR kind = record.ExceptionInformation[0];
                    std::fprintf(file, "  %s address 0x%llx\n", kind == 0 ? "reading" : kind == 1 ? "writing" : "executing",
                                 static_cast<unsigned long long>(record.ExceptionInformation[1]));
                }
                stack(file, *pointers->ContextRecord);
                std::fprintf(file, "\n");
                std::fclose(file);
            }
            return EXCEPTION_CONTINUE_SEARCH;
        }
        void terminated() {
            std::string what = "terminate (no exception)";
            if (std::exception_ptr current = std::current_exception()) {
                try {
                    std::rethrow_exception(current);
                } catch (const std::exception& e) {
                    what = std::string("uncaught exception: ") + e.what();
                } catch (...) {
                    what = "uncaught exception (not a std::exception)";
                }
            }
            write(what);
            std::abort();
        }
    }

    void install() {
        SetUnhandledExceptionFilter(unhandled);
        std::set_terminate(terminated);
    }
    void write(const std::string& what) {
        if (std::FILE* file = open()) {
            std::fprintf(file, "%s\n", what.c_str());
            CONTEXT context;
            RtlCaptureContext(&context);
            stack(file, context);
            std::fprintf(file, "\n");
            std::fclose(file);
        }
    }
}

#else

namespace Tomulo::CrashLog {
    void install() {
    }
    void write(const std::string&) {
    }
}

#endif
