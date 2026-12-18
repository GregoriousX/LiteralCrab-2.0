// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "policy.hpp"

namespace crabe::di2 {
enum class VSync { Auto, Off, On };
struct Config {
    Mode mode = Mode::Borderless;
    bool unlockResolutions = true;
    bool fixUiAspect = true;
    bool fixFov = true;
    bool keepVisibleOnFocusLoss = true;
    bool scaleMouse = true;
    bool altEnter = true;
    bool rememberMode = true;
    unsigned frameLimit = 120;
    VSync vsync = VSync::Auto;
    bool diagnostics = false;
    // False leaves the game's saved brightness alone. True writes gamma each time it drifts.
    bool gammaOverride = false;
    float gamma = 0.5f;
    bool skipIntro = false;
    bool shortHostTimeout = true;
    // Negative leaves each camera's own return delay.
    float cameraReturnDelay = -1.f;
    // 0 leaves the main view's small-object culling native.
    float detailDistance = 0.f;
    // Draws every visibility region of the New York maps (needs [Mods] Enabled=1).
    bool showWholeCity = false;
    // 0 leaves the street-prop spawn distance native.
    float propDistance = 0.f;
    // 0 leaves parked-car placement native (needs [Mods] Enabled=1).
    float parkedCarDistance = 0.f;
    bool swapXY = false;
    bool mods = true;
    bool modTrace = false;
    // Diagnostic: comma-separated built-in patch labels to skip ([Mods] DisableBuiltin).
    std::string disabledBuiltins;
    double toyBoxLimitScale = 1;
    bool toyBoxShare = false;
    bool charactersInAnyPlayset = false;
    // Opt-in spawn, combat and exception diagnostics for character freedom.
    bool traceCharacterFreedom = false;
    std::wstring toyBoxServers;
    unsigned toyBoxMaximum = 5000;
    unsigned toyBoxServerPackageMB = 32, toyBoxServerMirrorMB = 1024;
};
void openLogAndConfig(HMODULE module);
const Config& config() noexcept;
const wchar_t* pluginDirectory() noexcept;
void saveMode(Mode mode);
void log(const char* format, ...);
// Labels from [Mods] DisableBuiltin, trimmed and lower case.
std::vector<std::string> disabledBuiltinLabels();
bool builtinDisabled(std::string_view label);
// Best-effort diagnostic sink: never waits for a log lock held by a faulting thread.
void tryLog(const char* format, ...) noexcept;
void flushLog();
bool readable(const void* address, std::size_t length) noexcept;
bool codeMatches(std::uintptr_t address, const char* pattern) noexcept;
bool callsTo(std::uintptr_t base, std::uint32_t site, std::uint32_t target) noexcept;
}
