// SPDX-License-Identifier: GPL-3.0-only
#include "common.hpp"
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace crabe::di2 {
namespace {
    Config settings;
    wchar_t iniPath[32768]{};
    std::wstring directory;
    HANDLE logFile = INVALID_HANDLE_VALUE;
    SRWLOCK logLock = SRWLOCK_INIT;
    std::atomic<unsigned> presented{};
}
void openLogAndConfig(HMODULE module) {
    wchar_t path[32768]{};
    const DWORD count = GetModuleFileNameW(module, path, 32768);
    if (!count || count >= 32768) return;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return;
    *(slash + 1) = L'\0';
    directory = path;
    swprintf_s(iniPath, L"%sLiteralCrab.ini", path);
    wchar_t logfile[32768]{};
    swprintf_s(logfile, L"%sLiteralCrab.log", path);
    logFile = CreateFileW(logfile, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                          nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    wchar_t mode[32]{};
    GetPrivateProfileStringW(L"Display", L"Mode", L"borderless", mode, 32, iniPath);
    if (!_wcsicmp(mode, L"windowed")) settings.mode = Mode::Windowed;
    else if (!_wcsicmp(mode, L"fullscreen")) settings.mode = Mode::Fullscreen;
    else if (_wcsicmp(mode, L"borderless")) log("Invalid Mode; using borderless.");
    settings.unlockResolutions = GetPrivateProfileIntW(L"Display", L"UnlockResolutions", 1, iniPath) != 0;
    settings.fixUiAspect = GetPrivateProfileIntW(L"Display", L"FixUIAspect", 1, iniPath) != 0;
    settings.fixFov = GetPrivateProfileIntW(L"Display", L"FixFOV", 1, iniPath) != 0;
    settings.keepVisibleOnFocusLoss = GetPrivateProfileIntW(L"Display", L"KeepVisibleOnFocusLoss", 1, iniPath) != 0;
    settings.scaleMouse = GetPrivateProfileIntW(L"Display", L"ScaleMouse", 1, iniPath) != 0;
    settings.altEnter = GetPrivateProfileIntW(L"Display", L"AltEnter", 1, iniPath) != 0;
    settings.rememberMode = GetPrivateProfileIntW(L"Display", L"RememberMode", 1, iniPath) != 0;
    wchar_t limit[64]{}, sync[32]{};
    GetPrivateProfileStringW(L"Display", L"FrameLimit", L"120", limit, 64, iniPath);
    wchar_t* end{};
    const long long parsedLimit = _wcstoi64(limit, &end, 10);
    settings.frameLimit = end != limit && *end == L'\0' ? clampFrameLimit(parsedLimit) : 120;
    GetPrivateProfileStringW(L"Display", L"VSync", L"auto", sync, 32, iniPath);
    if (!_wcsicmp(sync, L"off")) settings.vsync = VSync::Off;
    else if (!_wcsicmp(sync, L"on")) settings.vsync = VSync::On;
    else if (_wcsicmp(sync, L"auto")) log("Invalid VSync; using auto.");
    settings.sleeplessWindow = GetPrivateProfileIntW(L"Display", L"SleeplessWindow", 0, iniPath) != 0;
    settings.messageBudget = (std::min)(GetPrivateProfileIntW(L"Display", L"MessageBudget", 3, iniPath), 50u);
    settings.diagnostics = GetPrivateProfileIntW(L"Display", L"Diagnostics", 0, iniPath) != 0;
    wchar_t gammaText[32]{};
    GetPrivateProfileStringW(L"Video", L"Gamma", L"default", gammaText, 32, iniPath);
    if (gammaText[0] && _wcsicmp(gammaText, L"default")) {
        wchar_t* gammaEnd{};
        const float parsed = wcstof(gammaText, &gammaEnd);
        if (gammaEnd == gammaText || *gammaEnd != L'\0' || !std::isfinite(parsed))
            log("Invalid Video Gamma; leaving the game's saved brightness.");
        else {
            settings.gamma = clampGamma(parsed);
            settings.gammaOverride = true;
            if (settings.gamma != parsed) log("Video Gamma clamped to 0..1.");
        }
    }
    wchar_t detailText[32]{};
    GetPrivateProfileStringW(L"Display", L"DetailDistance", L"default", detailText, 32, iniPath);
    if (detailText[0] && _wcsicmp(detailText, L"default")) {
        wchar_t* detailEnd{};
        const float parsed = wcstof(detailText, &detailEnd);
        if (detailEnd == detailText || *detailEnd != L'\0' || !std::isfinite(parsed) || parsed < 1.f)
            log("Invalid Display DetailDistance; small objects keep the native distance.");
        else {
            settings.detailDistance = clampDetailDistance(parsed);
            if (parsed > 8.f) log("Display DetailDistance clamped to 8.");
        }
    }
    settings.showWholeCity = GetPrivateProfileIntW(L"Display", L"ShowWholeCity", 0, iniPath) != 0;
    wchar_t propText[32]{};
    GetPrivateProfileStringW(L"Display", L"PropDistance", L"default", propText, 32, iniPath);
    if (propText[0] && _wcsicmp(propText, L"default")) {
        wchar_t* propEnd{};
        const float parsed = wcstof(propText, &propEnd);
        if (propEnd == propText || *propEnd != L'\0' || !std::isfinite(parsed) || parsed < 1.f)
            log("Invalid Display PropDistance; street props keep the native distance.");
        else {
            settings.propDistance = clampPropDistance(parsed);
            if (parsed > 3.f) log("Display PropDistance clamped to 3.");
        }
    }
    wchar_t trafficText[32]{};
    GetPrivateProfileStringW(L"Display", L"TrafficDistance", L"default", trafficText, 32, iniPath);
    if (trafficText[0] && _wcsicmp(trafficText, L"default")) {
        wchar_t* trafficEnd{};
        const float parsed = wcstof(trafficText, &trafficEnd);
        if (trafficEnd == trafficText || *trafficEnd != L'\0' || !std::isfinite(parsed) || parsed < 1.f)
            log("Invalid Display TrafficDistance. Moving traffic keeps the native distance.");
        else {
            settings.trafficDistance = clampTrafficDistance(parsed);
            if (parsed > 2.f) log("Display TrafficDistance clamped to 2.");
        }
    }
    wchar_t parkedText[32]{};
    GetPrivateProfileStringW(L"Display", L"ParkedCarDistance", L"default", parkedText, 32, iniPath);
    if (parkedText[0] && _wcsicmp(parkedText, L"default")) {
        wchar_t* parkedEnd{};
        const float parsed = wcstof(parkedText, &parkedEnd);
        if (parkedEnd == parkedText || *parkedEnd != L'\0' || !std::isfinite(parsed) || parsed < 1.f)
            log("Invalid Display ParkedCarDistance; parked cars keep the native distance.");
        else {
            settings.parkedCarDistance = clampPropDistance(parsed);
            if (parsed > 3.f) log("Display ParkedCarDistance clamped to 3.");
        }
    }
    log("LiteralCrab DI2 ASI " LITERALCRAB_VERSION ".");
    log("Display mode: %ls; resolution unlock=%d; UI aspect=%d; FOV=%d.",
        modeName(settings.mode), settings.unlockResolutions, settings.fixUiAspect, settings.fixFov);
    log("Frame limit=%u FPS (0=unlimited); VSync=%ls.", settings.frameLimit,
        settings.vsync == VSync::Off ? L"off" : settings.vsync == VSync::On ? L"on" : L"auto");
    log("Frame pacing delays presentation only. The game's own clock still advances from wall time.");
    if (settings.diagnostics) log("Diagnostics enabled: frame statistics on focus changes/exit and bounded GPU target/viewport measurements.");
    if (settings.gammaOverride)
        log("Video Gamma %.3f requested (0.5 is the normal picture, higher is brighter).", settings.gamma);
    settings.skipIntro = GetPrivateProfileIntW(L"Startup", L"SkipIntro", 0, iniPath) != 0;
    settings.shortHostTimeout = GetPrivateProfileIntW(L"Startup", L"ShortHostTimeout", 1, iniPath) != 0;
    settings.skipEmptyControllerSearch = GetPrivateProfileIntW(L"Startup", L"SkipEmptyControllerSearch", 1, iniPath) != 0;
    settings.preloadArchives = GetPrivateProfileIntW(L"Startup", L"PreloadArchives", 1, iniPath) != 0;
    wchar_t delayText[32]{};
    GetPrivateProfileStringW(L"Camera", L"ReturnDelay", L"default", delayText, 32, iniPath);
    if (delayText[0] && _wcsicmp(delayText, L"default")) {
        wchar_t* delayEnd{};
        const float parsed = wcstof(delayText, &delayEnd);
        if (delayEnd == delayText || *delayEnd != L'\0' || !std::isfinite(parsed) || parsed < 0.f)
            log("Invalid Camera ReturnDelay; each camera keeps its own timing.");
        else {
            settings.cameraReturnDelay = clampReturnDelay(parsed);
            if (settings.cameraReturnDelay != parsed) log("Camera ReturnDelay clamped to 0..3600 seconds.");
        }
    }
    settings.swapXY = GetPrivateProfileIntW(L"Controller", L"SwapXY", 0, iniPath) != 0;
    settings.mods = GetPrivateProfileIntW(L"Mods", L"Enabled", 1, iniPath) != 0;
    settings.modTrace = GetPrivateProfileIntW(L"Mods", L"Trace", 0, iniPath) != 0;
    wchar_t disabled[1024]{};
    GetPrivateProfileStringW(L"Mods", L"DisableBuiltin", L"", disabled, 1024, iniPath);
    // Labels are ASCII; anything else cannot name a built-in patch and is dropped.
    for (const wchar_t* ch = disabled; *ch; ++ch)
        if (*ch < 128) settings.disabledBuiltins += static_cast<char>(*ch);
    wchar_t scaleText[64]{};
    GetPrivateProfileStringW(L"ToyBox", L"LimitScale", L"1", scaleText, 64, iniPath);
    wchar_t* scaleEnd{};
    const double scale = wcstod(scaleText, &scaleEnd);
    if (scaleEnd != scaleText && !*scaleEnd && std::isfinite(scale) && scale >= 1 && scale <= 4)
        settings.toyBoxLimitScale = scale;
    else log("Invalid ToyBox LimitScale; using native thresholds (1). Accepted range: 1..4.");
    settings.toyBoxShare = GetPrivateProfileIntW(L"ToyBoxes", L"Enabled", 0, iniPath) != 0;
    wchar_t servers[4096]{};
    GetPrivateProfileStringW(L"ToyBoxes", L"Servers", L"", servers, 4096, iniPath);
    settings.toyBoxServers = servers;
    const auto bounded = [&](const wchar_t* key, unsigned fallback, unsigned low, unsigned high) {
        wchar_t value[32]{};
        GetPrivateProfileStringW(L"ToyBoxes", key, L"", value, 32, iniPath);
        if (!value[0]) return fallback;
        wchar_t* end{};
        const auto parsed = _wcstoi64(value, &end, 10);
        if (end != value && !*end && parsed >= low && parsed <= high) return static_cast<unsigned>(parsed);
        log("Toy Boxes: invalid %ls; using %u.", key, fallback);
        return fallback;
    };
    settings.toyBoxMaximum = bounded(L"MaxToyBoxes", 5000, 1, 20000);
    settings.toyBoxServerPackageMB = bounded(L"ServerMaxPackageMB", 32, 1, 1024);
    settings.toyBoxServerMirrorMB = bounded(L"ServerMirrorMB", 1024, 16, 65536);
    settings.charactersInAnyPlayset = GetPrivateProfileIntW(L"Gameplay", L"CharactersInAnyPlayset", 0, iniPath) != 0;
    settings.traceCharacterFreedom = GetPrivateProfileIntW(L"Gameplay", L"TraceCharacterFreedom", 0, iniPath) != 0;
    wchar_t skillKey[16]{};
    GetPrivateProfileStringW(L"Gameplay", L"UnlockSkillsKey", L"", skillKey, 16, iniPath);
    settings.unlockSkillsKey = skillKey;
}
const Config& config() noexcept { return settings; }
void notePresent() noexcept { presented.fetch_add(1, std::memory_order_relaxed); }
unsigned presentCount() noexcept { return presented.load(std::memory_order_relaxed); }
bool firstPresentSeen() noexcept { return presentCount() != 0; }
const wchar_t* pluginDirectory() noexcept { return directory.c_str(); }
void saveMode(Mode mode) {
    if (settings.rememberMode && iniPath[0] &&
        !WritePrivateProfileStringW(L"Display", L"Mode", modeName(mode), iniPath))
        log("Could not persist display mode (Win32 %lu).", GetLastError());
}
void log(const char* format, ...) {
    if (logFile == INVALID_HANDLE_VALUE) return;
    char buffer[2048]{};
    SYSTEMTIME now{};
    GetLocalTime(&now);
    int prefix = sprintf_s(buffer, "[%02u:%02u:%02u.%03u] ", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    va_list args;
    va_start(args, format);
    vsnprintf_s(buffer + prefix, sizeof(buffer) - prefix - 3, _TRUNCATE, format, args);
    va_end(args);
    strcat_s(buffer, "\r\n");
    DWORD written{};
    AcquireSRWLockExclusive(&logLock);
    WriteFile(logFile, buffer, static_cast<DWORD>(strlen(buffer)), &written, nullptr);
    // WriteFile makes each line visible to readers. Avoid forcing the storage
    // device to commit every routine diagnostic; flush explicitly at boundaries.
    if (std::strstr(buffer + prefix, "REFUSED") || std::strstr(buffer + prefix, "fault") ||
        std::strstr(buffer + prefix, "native exception"))
        FlushFileBuffers(logFile);
    ReleaseSRWLockExclusive(&logLock);
}
void tryLog(const char* format, ...) noexcept {
    if (logFile == INVALID_HANDLE_VALUE || !TryAcquireSRWLockExclusive(&logLock)) return;
    char buffer[2048]{};
    SYSTEMTIME now{};
    GetLocalTime(&now);
    const int prefix=sprintf_s(buffer,"[%02u:%02u:%02u.%03u] ",now.wHour,now.wMinute,now.wSecond,now.wMilliseconds);
    va_list args;
    va_start(args,format);
    vsnprintf_s(buffer+prefix,sizeof(buffer)-prefix-3,_TRUNCATE,format,args);
    va_end(args);
    strcat_s(buffer,"\r\n");
    DWORD written{};
    WriteFile(logFile,buffer,static_cast<DWORD>(strlen(buffer)),&written,nullptr);
    FlushFileBuffers(logFile);
    ReleaseSRWLockExclusive(&logLock);
}
std::vector<std::string> disabledBuiltinLabels() {
    std::vector<std::string> labels;
    std::string current;
    for (const char ch : config().disabledBuiltins + ",") {
        if (ch == ',' || ch == ' ' || ch == '\t') {
            if (!current.empty()) labels.push_back(current);
            current.clear();
        } else current += ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + 32) : ch;
    }
    return labels;
}
bool builtinDisabled(std::string_view label) {
    for (const auto& disabled : disabledBuiltinLabels())
        if (disabled.size() == label.size() && !_strnicmp(disabled.data(), label.data(), label.size())) return true;
    return false;
}
void flushLog() {
    AcquireSRWLockExclusive(&logLock);
    if (logFile != INVALID_HANDLE_VALUE) FlushFileBuffers(logFile);
    ReleaseSRWLockExclusive(&logLock);
}
bool codeMatches(std::uintptr_t address, const char* pattern) noexcept {
    for (std::size_t offset = 0;; ++offset) {
        while (*pattern == ' ') ++pattern;
        if (!*pattern) return true;
        if (!readable(reinterpret_cast<const void*>(address + offset), 1)) return false;
        if (pattern[0] == '?' && pattern[1] == '?') {
            pattern += 2;
            continue;
        }
        char* next{};
        const auto byte = std::strtoul(pattern, &next, 16);
        if (next == pattern || byte > 0xFF || *reinterpret_cast<const unsigned char*>(address + offset) != byte) return false;
        pattern = next;
    }
}
bool callsTo(std::uintptr_t imageBase, std::uint32_t site, std::uint32_t target) noexcept {
    const auto* bytes = reinterpret_cast<const unsigned char*>(imageBase + site);
    return readable(bytes, 5) && bytes[0] == 0xE8 &&
        imageBase + site + 5 + *reinterpret_cast<const std::int32_t*>(bytes + 1) == imageBase + target;
}
bool readable(const void* address, std::size_t length) noexcept {
    auto cursor = reinterpret_cast<std::uintptr_t>(address);
    if (!cursor || length > UINTPTR_MAX - cursor) return false;
    const auto end = cursor + length;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void*>(cursor), &info, sizeof(info)) ||
            info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
        const auto next = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
        if (next <= cursor) return false;
        cursor = next;
    }
    return true;
}
}
