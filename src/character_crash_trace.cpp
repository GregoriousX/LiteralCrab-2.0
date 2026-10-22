// SPDX-License-Identifier: GPL-3.0-only
#include "character_crash_trace.hpp"
#include <windows.h>
#include <cstring>

namespace crabe::di2 {
namespace {
constexpr DWORD characterTraceDuration = 45000;
constexpr LONG characterTraceMaximum = 32;
constexpr unsigned characterTraceStackWords = 64, characterTraceStackCandidates = 12;
std::uintptr_t characterTraceBase{};
std::size_t characterTraceImageSize{};
mods::LogFunction characterTraceLog{};
PVOID characterTraceRegistration{};
volatile LONG characterTraceArmed{};
volatile LONG characterTraceStarted{};
volatile LONG characterTraceReporting{};
// This process budget deliberately survives removal and reinstallation.
volatile LONG characterTraceReports{};

bool characterTraceCode(DWORD code) noexcept {
    return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR ||
        code == EXCEPTION_ILLEGAL_INSTRUCTION || code == EXCEPTION_INT_DIVIDE_BY_ZERO ||
        code == EXCEPTION_FLT_DIVIDE_BY_ZERO;
}
// Crystal (Infinite) and Glow variants, optionally with the playset suffix.
// The copied name stays readable to the handler for the whole window.
char characterTraceName[64]{};
bool characterTraceActor(const char* actor, bool visitor) noexcept {
    if (!actor) return false;
    char name[sizeof(characterTraceName)]{};
    __try {
        unsigned length = 0;
        for (; length + 1 < sizeof(name) && actor[length]; ++length) name[length] = actor[length];
        if (actor[length]) return false;
        char lower[sizeof(name)]{};
        for (unsigned i = 0; i < length; ++i)
            lower[i] = name[i] >= 'A' && name[i] <= 'Z' ? static_cast<char>(name[i] + ('a' - 'A')) : name[i];
        if (length >= 3 && !std::strcmp(lower + length - 3, "_ps")) lower[length -= 3] = '\0';
        const bool crystal = length > 8 && !std::strcmp(lower + length - 8, "infinite");
        const bool glow = length > 5 && !std::strcmp(lower + length - 5, "_glow");
        if (!crystal && !glow && !visitor) return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    std::memcpy(characterTraceName, name, sizeof(name));
    return true;
}
bool characterTraceActive(DWORD now) noexcept {
    if (!InterlockedCompareExchange(&characterTraceArmed, 0, 0)) return false;
    const DWORD started = static_cast<DWORD>(InterlockedCompareExchange(&characterTraceStarted, 0, 0));
    return static_cast<DWORD>(now - started) < characterTraceDuration;
}
bool characterTraceReserve() noexcept {
    LONG current = InterlockedCompareExchange(&characterTraceReports, 0, 0);
    while (current < characterTraceMaximum) {
        const LONG observed = InterlockedCompareExchange(&characterTraceReports, current + 1, current);
        if (observed == current) return true;
        current = observed;
    }
    return false;
}
bool characterTraceExecutable(std::uintptr_t address, MEMORY_BASIC_INFORMATION& info) noexcept {
    if (!VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) ||
        info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const DWORD protection = info.Protect & 0xFF;
    return protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
}
bool characterTraceReadWord(std::uintptr_t address, DWORD& value) noexcept {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) ||
        info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const DWORD protection = info.Protect & 0xFF;
    if (protection != PAGE_READONLY && protection != PAGE_READWRITE && protection != PAGE_WRITECOPY &&
        protection != PAGE_EXECUTE_READ && protection != PAGE_EXECUTE_READWRITE && protection != PAGE_EXECUTE_WRITECOPY)
        return false;
    const auto begin = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
    if (address < begin || address - begin > info.RegionSize ||
        sizeof(value) > info.RegionSize - (address - begin)) return false;
    __try { value = *reinterpret_cast<const DWORD*>(address); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool characterTraceSnapshot(EXCEPTION_POINTERS* pointers, EXCEPTION_RECORD& record, CONTEXT& context) noexcept {
    __try {
        if (!pointers || !pointers->ExceptionRecord || !pointers->ContextRecord) return false;
        record = *pointers->ExceptionRecord;
        context = *pointers->ContextRecord;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void characterTraceReport(const EXCEPTION_RECORD& record, const CONTEXT& context) noexcept {
    const auto logger = characterTraceLog;
    if (!logger) return;
    const auto eip = static_cast<std::uintptr_t>(context.Eip);
    const bool inHost = eip >= characterTraceBase && eip - characterTraceBase < characterTraceImageSize;
    MEMORY_BASIC_INFORMATION faultInfo{};
    const bool mapped = characterTraceExecutable(eip, faultInfo);
    const auto allocation = mapped ? reinterpret_cast<std::uintptr_t>(faultInfo.AllocationBase) : 0;
    logger("Character exception FIRST-CHANCE (not a fatal-crash verdict): actor=%s code=0x%08lX flags=0x%08lX fault=%p EIP=0x%08lX EXE-RVA=%s0x%08lX allocation=%p offset=0x%08lX thread=%lu.",
        characterTraceName, record.ExceptionCode, record.ExceptionFlags, record.ExceptionAddress, context.Eip,
        inHost ? "" : "unavailable/", inHost ? static_cast<DWORD>(eip - characterTraceBase) : 0,
        reinterpret_cast<void*>(allocation), mapped ? static_cast<DWORD>(eip - allocation) : 0, GetCurrentThreadId());
    logger("Character exception registers: EAX=%08lX EBX=%08lX ECX=%08lX EDX=%08lX ESI=%08lX EDI=%08lX EBP=%08lX ESP=%08lX EFLAGS=%08lX.",
        context.Eax, context.Ebx, context.Ecx, context.Edx, context.Esi, context.Edi, context.Ebp, context.Esp, context.EFlags);
    if ((record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
        record.NumberParameters >= 2 && record.NumberParameters <= EXCEPTION_MAXIMUM_PARAMETERS)
        logger("Character exception memory: operation=%lu address=%p status=0x%08lX.",
            static_cast<DWORD>(record.ExceptionInformation[0]), reinterpret_cast<void*>(record.ExceptionInformation[1]),
            record.NumberParameters >= 3 ? static_cast<DWORD>(record.ExceptionInformation[2]) : 0);
    unsigned candidates = 0;
    for (unsigned index = 0; index < characterTraceStackWords && candidates < characterTraceStackCandidates; ++index) {
        const auto slot = static_cast<std::uintptr_t>(context.Esp) + index * sizeof(DWORD);
        if (slot < context.Esp) break;
        DWORD word{};
        if (!characterTraceReadWord(slot, word)) break;
        MEMORY_BASIC_INFORMATION info{};
        if (!characterTraceExecutable(word, info)) continue;
        const auto owner = reinterpret_cast<std::uintptr_t>(info.AllocationBase);
        logger("Character exception executable stack candidate (not a proven frame): slot=ESP+0x%X address=%p allocation=%p offset=0x%08lX.",
            index * static_cast<unsigned>(sizeof(DWORD)), reinterpret_cast<void*>(static_cast<std::uintptr_t>(word)),
            info.AllocationBase, static_cast<DWORD>(static_cast<std::uintptr_t>(word) - owner));
        ++candidates;
    }
    logger("Character exception stack scan: %u executable candidate(s); limit=%u words/%u candidates. Original exception handling continues.",
        candidates, characterTraceStackWords, characterTraceStackCandidates);
}
LONG CALLBACK characterExceptionTrace(EXCEPTION_POINTERS* pointers) noexcept {
    if (!characterTraceLog || !characterTraceActive(GetTickCount())) return EXCEPTION_CONTINUE_SEARCH;
    // Skip nested handler faults before reading even the exception pointers.
    if (InterlockedCompareExchange(&characterTraceReporting, 1, 0)) return EXCEPTION_CONTINUE_SEARCH;
    __try {
        EXCEPTION_RECORD record{};
        CONTEXT context{};
        if (characterTraceSnapshot(pointers, record, context) && characterTraceCode(record.ExceptionCode) &&
            characterTraceReserve()) characterTraceReport(record, context);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Passive diagnostics must never replace the game's exception policy.
    }
    InterlockedExchange(&characterTraceReporting, 0);
    return EXCEPTION_CONTINUE_SEARCH;
}
}
bool installCharacterCrashTrace(std::uintptr_t base, std::size_t size, mods::LogFunction logger) {
    if (characterTraceRegistration || !base || !size || size > UINTPTR_MAX - base || !logger) return false;
    characterTraceBase = base; characterTraceImageSize = size; characterTraceLog = logger;
    InterlockedExchange(&characterTraceArmed, 0);
    characterTraceRegistration = AddVectoredExceptionHandler(1, &characterExceptionTrace);
    if (!characterTraceRegistration) { characterTraceLog = nullptr; return false; }
    return true;
}
void armCharacterCrashTrace(const char* actor, bool visitor) noexcept {
    InterlockedExchange(&characterTraceArmed, 0);
    if (characterTraceActor(actor, visitor)) {
        InterlockedExchange(&characterTraceStarted, static_cast<LONG>(GetTickCount()));
        InterlockedExchange(&characterTraceArmed, 1);
    }
}
void removeCharacterCrashTrace() noexcept {
    InterlockedExchange(&characterTraceArmed, 0);
    if (characterTraceRegistration) {
        RemoveVectoredExceptionHandler(characterTraceRegistration);
        characterTraceRegistration = nullptr;
    }
}
}
