// SPDX-License-Identifier: GPL-3.0-only
// Passive first-chance diagnostics never consume the original exception.
#include "../src/character_crash_trace.cpp"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

using namespace crabe::di2;
namespace {
char captured[256][1024]{};
volatile LONG capturedCount{};
bool reenterLogger{};
volatile LONG caughtOriginal{};
void check(bool ok, const char* message) {
    if (!ok) { std::printf("FAIL: %s\n", message); std::exit(1); }
}
void raiseAndCatch() {
    __try {
        ULONG_PTR arguments[] = {0, 0x1234};
        RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 2, arguments);
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&caughtOriginal); }
}
void capture(const char* format, ...) {
    const LONG slot = InterlockedIncrement(&capturedCount) - 1;
    if (slot >= 0 && slot < 256) {
        va_list args; va_start(args, format);
        _vsnprintf_s(captured[slot], sizeof(captured[slot]), _TRUNCATE, format, args);
        va_end(args);
    }
    if (reenterLogger) { reenterLogger = false; raiseAndCatch(); }
}
bool capturedText(const char* text) {
    const LONG count = capturedCount;
    for (LONG i = 0; i < count && i < 256; ++i) if (std::strstr(captured[i], text)) return true;
    return false;
}
}
int main() {
    static_assert(sizeof(void*) == 4, "Tests validate the DI2 x86 context.");
    const auto host = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    check(!installCharacterCrashTrace(0, 4096, &capture), "zero host refused");
    check(!installCharacterCrashTrace(host, 0, &capture), "empty host image refused");
    check(!installCharacterCrashTrace(UINTPTR_MAX - 1, 100, &capture), "overflowing host range refused");
    check(!installCharacterCrashTrace(host, 0x100000, nullptr), "missing nonblocking logger refused");
    check(installCharacterCrashTrace(host, 0x100000, &capture), "passive handler installs");
    check(!installCharacterCrashTrace(host, 0x100000, &capture), "duplicate install refused");
    check(characterTraceCode(EXCEPTION_ACCESS_VIOLATION) && characterTraceCode(EXCEPTION_IN_PAGE_ERROR) &&
        characterTraceCode(EXCEPTION_ILLEGAL_INSTRUCTION) && characterTraceCode(EXCEPTION_INT_DIVIDE_BY_ZERO) &&
        characterTraceCode(EXCEPTION_FLT_DIVIDE_BY_ZERO), "serious native exceptions allowed");
    check(!characterTraceCode(0xE06D7363) && !characterTraceCode(EXCEPTION_BREAKPOINT) &&
        !characterTraceCode(EXCEPTION_SINGLE_STEP), "benign C++ and debugger exceptions excluded");

    EXCEPTION_RECORD record{};
    CONTEXT context{};
    record.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    record.ExceptionAddress = reinterpret_cast<void*>(host + 0x100);
    record.NumberParameters = 2;
    record.ExceptionInformation[0] = 1; record.ExceptionInformation[1] = 0x1234;
    context.Eip = static_cast<DWORD>(host + 0x100);
    context.Eax = 0x12345678; context.EFlags = 0x202;
    context.Esp = 1; // Deliberately unreadable stack: must never dereference it.
    EXCEPTION_POINTERS pointers{&record, &context};
    check(characterExceptionTrace(&pointers) == EXCEPTION_CONTINUE_SEARCH && !capturedCount,
        "disarmed handler does not log or consume exceptions");
    armCharacterCrashTrace("PNF_Perry");
    check(!characterTraceActive(GetTickCount()), "ordinary Perry stays disarmed");
    armCharacterCrashTrace("PNF_Perry_PS");
    check(!characterTraceActive(GetTickCount()), "ordinary playset Perry stays disarmed");
    armCharacterCrashTrace("Infinite");
    check(!characterTraceActive(GetTickCount()), "bare marker is not an actor");
    armCharacterCrashTrace("AV_BuzzInfiniteX");
    check(!characterTraceActive(GetTickCount()), "marker must be the trailing variant");
    armCharacterCrashTrace("AV_Buzz_Glow_PS");
    check(characterTraceActive(GetTickCount()) && !std::strcmp(characterTraceName, "AV_Buzz_Glow_PS"),
        "Glow playset variant is in scope and its name is retained");
    armCharacterCrashTrace("PNF_PerryInfinite_PS");
    check(characterTraceActive(GetTickCount()), "Crystal playset variant is in scope");
    char longName[200]{};
    std::memset(longName, 'A', sizeof(longName) - 1);
    std::memcpy(longName + sizeof(longName) - 9, "infinite", 8);
    armCharacterCrashTrace(longName);
    check(!characterTraceActive(GetTickCount()), "overlong names are refused");
    armCharacterCrashTrace("AV_Holly", true);
    check(characterTraceActive(GetTickCount()) && !std::strcmp(characterTraceName, "AV_Holly"),
        "any visitor actor can be armed explicitly");
    armCharacterCrashTrace("AV_Holly");
    check(!characterTraceActive(GetTickCount()), "ordinary selection without visitor status stays disarmed");
    armCharacterCrashTrace(longName, true);
    check(!characterTraceActive(GetTickCount()), "overlong visitor names are refused");
    armCharacterCrashTrace("pnf_PERRYinfinite");
    check(characterTraceActive(GetTickCount()), "Crystal scope is case insensitive");
    InterlockedExchange(&characterTraceStarted, static_cast<LONG>(0xFFFFFFF0u));
    check(characterTraceActive(0x10u) && !characterTraceActive(0xFFFFFFF0u + characterTraceDuration),
        "45 second expiry handles tick wrap");
    armCharacterCrashTrace("PNF_PerryInfinite");
    check(characterExceptionTrace(nullptr) == EXCEPTION_CONTINUE_SEARCH && !capturedCount,
        "invalid exception pointers do not log");
    const auto beforeRecord = record;
    const auto beforeContext = context;
    check(characterExceptionTrace(&pointers) == EXCEPTION_CONTINUE_SEARCH && capturedCount > 0,
        "serious native exception observed without consuming it");
    check(!std::memcmp(&record, &beforeRecord, sizeof(record)) && !std::memcmp(&context, &beforeContext, sizeof(context)),
        "exception record and x86 context remain byte for byte unchanged");
    check(capturedText("actor=PNF_PerryInfinite code=") && capturedText("FIRST-CHANCE") && capturedText("not a fatal-crash verdict") && capturedText("EXE-RVA=0x00000100"),
        "report distinguishes first chance from fatal and identifies host RVA");
    check(capturedText("EAX=12345678") && capturedText("operation=1") && capturedText("0 executable candidate"),
        "registers, memory fault and invalid stack handled safely");
    const LONG beforeBenign = capturedCount;
    record.ExceptionCode = 0xE06D7363;
    check(characterExceptionTrace(&pointers) == EXCEPTION_CONTINUE_SEARCH && capturedCount == beforeBenign,
        "benign exception does not spend reporting budget");
    record.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;

    auto* guard = static_cast<unsigned char*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    check(guard != nullptr, "guard stack fixture allocated");
    DWORD previous{};
    check(VirtualProtect(guard, 4096, PAGE_READWRITE | PAGE_GUARD, &previous), "guard fixture protected");
    DWORD word{};
    check(!characterTraceReadWord(reinterpret_cast<std::uintptr_t>(guard), word), "guard page is not touched");
    MEMORY_BASIC_INFORMATION guardInfo{};
    VirtualQuery(guard, &guardInfo, sizeof(guardInfo));
    check((guardInfo.Protect & PAGE_GUARD) != 0, "diagnostics leave guard protection intact");
    VirtualFree(guard, 0, MEM_RELEASE);
    DWORD stack[characterTraceStackWords]{};
    for (auto& slot : stack) slot = static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(&raiseAndCatch));
    context.Esp = static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(stack));
    characterExceptionTrace(&pointers);
    check(capturedText("not a proven frame") && capturedText("12 executable candidate"),
        "stack reports only bounded executable candidates with allocation offsets");

    // Verify the actual Windows vectored path forwards the original exception
    // to the application's own SEH, including a nested logger exception.
    reenterLogger = true;
    const LONG beforeRaises = caughtOriginal;
    const LONG previousReports = characterTraceReports;
    raiseAndCatch();
    check(caughtOriginal == beforeRaises + 2 && characterTraceReports == previousReports + 1,
        "actual original and nested exceptions still reach original SEH without recursive diagnostics");
    armCharacterCrashTrace("Thor");
    const LONG disarmedLines = capturedCount;
    raiseAndCatch();
    check(capturedCount == disarmedLines && caughtOriginal == beforeRaises + 3,
        "normal selection disarms diagnostics while original SEH still runs");
    armCharacterCrashTrace("PNF_PerryInfinite");
    while (characterTraceReports < characterTraceMaximum) characterExceptionTrace(&pointers);
    const LONG exhaustedLines = capturedCount;
    raiseAndCatch();
    check(characterTraceReports == characterTraceMaximum && capturedCount == exhaustedLines,
        "process reporting budget is bounded to 32");
    removeCharacterCrashTrace();
    check(!characterTraceRegistration && !characterTraceActive(GetTickCount()), "removal unregisters and disarms");
    check(installCharacterCrashTrace(host, 0x100000, &capture), "handler can reinstall");
    armCharacterCrashTrace("PNF_PerryInfinite");
    characterExceptionTrace(&pointers);
    check(capturedCount == exhaustedLines && characterTraceReports == characterTraceMaximum,
        "reinstall and rearming do not reset process budget");
    removeCharacterCrashTrace();
    std::puts("PASS: passive first-chance trace, Crystal/Glow scope, expiry, immutable context, guarded stack, reentrancy and original SEH");
    return 0;
}
