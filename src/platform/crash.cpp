#include "mm6r/platform/crash.h"

#include "mm6r/core/crash_report.h"
#include "mm6r/core/log.h"
#include "mm6r/core/version.h"

#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_platform.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <format>
#include <fstream>
#include <mutex>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#include <execinfo.h>
#endif

namespace mm6r::platform {

namespace {

constexpr int kCrashExit = 3;
constexpr std::size_t kDeepest = 64; // frames of the stack told

// The notes, in room taken once.
struct Note {
    std::array<char, 32> key{};
    std::array<char, 256> value{};
};
constexpr std::size_t kNotes = 24;

struct State {
    std::filesystem::path folder;
    CrashWords words;
    std::array<Note, kNotes> notes{};
    std::mutex notesMutex;
    std::atomic_flag reporting = ATOMIC_FLAG_INIT;
};

State& state() {
    static State instance;
    return instance;
}

template <std::size_t N>
void copyInto(std::array<char, N>& into, std::string_view text) {
    const std::size_t length = std::min(text.size(), N - 1);
    std::copy_n(text.begin(), length, into.begin());
    into.at(length) = '\0';
}

std::string replaced(std::string text, std::string_view with) {
    if (const auto at = text.find("%s"); at != std::string::npos) {
        text.replace(at, 2, with);
    }
    return text;
}

// A path as UTF-8 text.
std::string utf8(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

// An address as the module it lies in and the offset in it, the hex as
// the PDB of that build reads it: mm6r.exe+0x1a2b3c.
std::string whereIs(const void* where) {
    const auto address = reinterpret_cast<std::uintptr_t>(where);
#if defined(_WIN32)
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(where), &module) != 0) {
        std::array<wchar_t, MAX_PATH> name{};
        const DWORD length = GetModuleFileNameW(module, name.data(), static_cast<DWORD>(name.size()));
        const auto file = std::filesystem::path(std::wstring(name.data(), length)).filename();
        return std::format("{}+0x{:x}", utf8(file), address - reinterpret_cast<std::uintptr_t>(module));
    }
#else
    Dl_info info{};
    if (dladdr(where, &info) != 0 && info.dli_fname != nullptr) {
        const auto file = std::filesystem::path(info.dli_fname).filename();
        return std::format("{}+0x{:x}", file.string(),
                           address - reinterpret_cast<std::uintptr_t>(info.dli_fbase));
    }
#endif
    return std::format("0x{:x}", address);
}

// The stack where this is called from, without the frames of the report.
std::vector<std::string> stackHere() {
    std::array<void*, kDeepest> frames{};
#if defined(_WIN32)
    const auto count = RtlCaptureStackBackTrace(1, static_cast<DWORD>(frames.size()), frames.data(), nullptr);
#else
    const int count = backtrace(frames.data(), static_cast<int>(frames.size()));
#endif
    std::vector<std::string> stack;
    stack.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < static_cast<int>(count); ++i) {
        stack.push_back(whereIs(frames.at(static_cast<std::size_t>(i))));
    }
    return stack;
}

std::string timeText(const std::tm& when) {
    return std::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}", when.tm_year + 1900, when.tm_mon + 1,
                       when.tm_mday, when.tm_hour, when.tm_min, when.tm_sec);
}

#if defined(_WIN32)

std::wstring wide(const std::string& text) {
    const int length =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring result(static_cast<std::size_t>(std::max(length, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length);
    return result;
}

// Puts the program's own windows out of the way of the message: a full
// screen game window would stay over it, the picture only frozen. Async, for
// the thread that owns them may be waiting on the one that crashed.
BOOL CALLBACK minimizeOwn(HWND window, LPARAM /*unused*/) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == GetCurrentProcessId() && IsWindowVisible(window) != 0) {
        ShowWindowAsync(window, SW_MINIMIZE);
    }
    return TRUE;
}

#endif

// Says the message over everything else on the screen.
void tell(const std::string& title, const std::string& message) {
#if defined(_WIN32)
    EnumWindows(minimizeOwn, 0);
    MessageBoxW(nullptr, wide(message).c_str(), wide(title).c_str(),
                MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
#else
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), nullptr);
#endif
}

// Writes the report and says where; once, whatever crashes after.
void report(const std::string& what, std::vector<std::string> stack) {
    auto& own = state();
    if (own.reporting.test_and_set()) {
        return;
    }
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    std::tm utc{};
#if defined(_WIN32)
    localtime_s(&local, &now);
    gmtime_s(&utc, &now);
#else
    localtime_r(&now, &local);
    gmtime_r(&now, &utc);
#endif
    core::logger("crash")->critical("{}", what);

    core::CrashReport crash{.what = what,
                            .version = core::versionText(),
                            .localTime = timeText(local),
                            .utcTime = timeText(utc),
                            .stack = std::move(stack),
                            .notes = {},
                            .recentLines = core::recentLogLines()};
    for (const auto& note : own.notes) {
        if (note.key.front() != '\0') {
            crash.notes.emplace_back(note.key.data(), note.value.data());
        }
    }
    const auto text = core::crashReportText(crash);

    std::filesystem::path written;
    if (!own.folder.empty()) {
        std::error_code ignored;
        for (const auto& old : core::crashReportsToRemove(own.folder, core::kKeptCrashReports)) {
            std::filesystem::remove(old, ignored);
        }
        const auto file = own.folder / core::crashFileName(local);
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << text;
        out.close();
        if (!out.fail()) {
            written = file;
        }
    }
    const auto message =
        written.empty() ? replaced(own.words.unsaved, text) : replaced(own.words.saved, utf8(written));
    tell(own.words.title, message);
}

[[noreturn]] void reportAndEnd(const std::string& what, std::vector<std::string> stack) {
    report(what, std::move(stack));
    std::_Exit(kCrashExit);
}

void onTerminate() {
    std::string what = "std::terminate";
    if (const auto current = std::current_exception()) {
        try {
            std::rethrow_exception(current);
        } catch (const std::exception& error) {
            what += std::format(": an exception not caught: {}", error.what());
        } catch (...) {
            what += ": an exception not caught";
        }
    }
    reportAndEnd(what, stackHere());
}

void onAbort(int /*signal*/) {
    reportAndEnd("abort", stackHere());
}

#if defined(_WIN32)

std::string_view exceptionName(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:
        return "EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_DATATYPE_MISALIGNMENT:
        return "EXCEPTION_DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_ILLEGAL_INSTRUCTION:
        return "EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR:
        return "EXCEPTION_IN_PAGE_ERROR";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
        return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_PRIV_INSTRUCTION:
        return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_STACK_OVERFLOW:
        return "EXCEPTION_STACK_OVERFLOW";
    default:
        return "exception";
    }
}

// The stack of the crash itself, unwound from the moment of the fault.
std::vector<std::string> stackOf(const CONTEXT& fault) {
    std::vector<std::string> stack;
#if defined(_M_X64)
    CONTEXT context = fault;
    for (std::size_t i = 0; i < kDeepest && context.Rip != 0; ++i) {
        stack.push_back(whereIs(reinterpret_cast<const void*>(context.Rip)));
        DWORD64 base = 0;
        auto* function = RtlLookupFunctionEntry(context.Rip, &base, nullptr);
        if (function == nullptr) {
            // A leaf function: its return address is on top of the stack.
            context.Rip = *reinterpret_cast<const DWORD64*>(context.Rsp);
            context.Rsp += sizeof(DWORD64);
            continue;
        }
        void* handlerData = nullptr;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, function, &context, &handlerData, &frame,
                         nullptr);
    }
#else
    (void)fault;
    stack = stackHere();
#endif
    return stack;
}

LONG WINAPI onException(EXCEPTION_POINTERS* info) {
    const auto& record = *info->ExceptionRecord;
    std::string what = std::format("{} (0x{:08x}) at {}", exceptionName(record.ExceptionCode),
                                   record.ExceptionCode, whereIs(record.ExceptionAddress));
    if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2) {
        constexpr ULONG_PTR kWrite = 1;
        constexpr ULONG_PTR kExecute = 8;
        const auto kind = record.ExceptionInformation[0];
        what += std::format(", {} 0x{:x}",
                            kind == kWrite     ? "writing"
                            : kind == kExecute ? "running"
                                               : "reading",
                            record.ExceptionInformation[1]);
    }
    report(what, stackOf(*info->ContextRecord));
    return EXCEPTION_EXECUTE_HANDLER;
}

void onInvalidParameter(const wchar_t* /*expression*/, const wchar_t* /*function*/, const wchar_t* /*file*/,
                        unsigned int /*line*/, std::uintptr_t /*reserved*/) {
    reportAndEnd("an invalid parameter of the C runtime", stackHere());
}

void onPureCall() {
    reportAndEnd("a pure virtual function called", stackHere());
}

#else

// The name of a fault's `signal`.
const char* faultName(int signal) {
    switch (signal) {
    case SIGSEGV:
        return "SIGSEGV";
    case SIGBUS:
        return "SIGBUS";
    case SIGFPE:
        return "SIGFPE";
    default:
        return "SIGILL";
    }
}

void onFault(int signal, siginfo_t* info, void* /*context*/) {
    const char* name = faultName(signal);
    reportAndEnd(std::format("{} at 0x{:x}", name, reinterpret_cast<std::uintptr_t>(info->si_addr)),
                 stackHere());
}

#endif

} // namespace

void catchCrashes(const std::filesystem::path& folder, CrashWords words) {
    auto& own = state();
    own.folder = folder;
    own.words = std::move(words);
    std::set_terminate(onTerminate);
    std::signal(SIGABRT, onAbort);
#if defined(_WIN32)
    SetUnhandledExceptionFilter(onException);
    _set_invalid_parameter_handler(onInvalidParameter);
    _set_purecall_handler(onPureCall);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#else
    struct sigaction action{};
    action.sa_sigaction = onFault;
    action.sa_flags = SA_SIGINFO;
    sigemptyset(&action.sa_mask);
    for (const int signal : {SIGSEGV, SIGBUS, SIGFPE, SIGILL}) {
        sigaction(signal, &action, nullptr);
    }
#endif
}

void setCrashNote(std::string_view key, std::string_view value) {
    auto& own = state();
    const std::scoped_lock lock(own.notesMutex);
    Note* free = nullptr;
    for (auto& note : own.notes) {
        if (note.key.front() != '\0' &&
            std::string_view(note.key.data()) == key.substr(0, note.key.size() - 1)) {
            copyInto(note.value, value);
            return;
        }
        if (free == nullptr && note.key.front() == '\0') {
            free = &note;
        }
    }
    if (free != nullptr) {
        copyInto(free->key, key);
        copyInto(free->value, value);
    }
}

void crashWith(std::string_view what) {
    reportAndEnd(std::string(what), stackHere());
}

std::string systemText() {
#if defined(_WIN32)
    // RtlGetVersion tells the version as it is (GetVersionEx as the
    // program's manifest allows).
    using GetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW info{};
    info.dwOSVersionInfoSize = sizeof(info);
    if (const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        if (const auto get = reinterpret_cast<GetVersion>(GetProcAddress(ntdll, "RtlGetVersion"));
            get != nullptr && get(&info) == 0) {
            return std::format("Windows {}.{}.{}", info.dwMajorVersion, info.dwMinorVersion,
                               info.dwBuildNumber);
        }
    }
    return "Windows";
#else
    return SDL_GetPlatform();
#endif
}

void attachConsole(bool own) {
#if defined(_WIN32)
    const BOOL attached = own ? AllocConsole() : AttachConsole(ATTACH_PARENT_PROCESS);
    if (attached == 0) {
        return;
    }
    FILE* stream = nullptr;
    freopen_s(&stream, "CONOUT$", "w", stdout);
    freopen_s(&stream, "CONOUT$", "w", stderr);
#else
    (void)own;
#endif
}

} // namespace mm6r::platform
