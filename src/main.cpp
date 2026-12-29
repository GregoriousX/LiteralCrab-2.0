// SPDX-License-Identifier: GPL-3.0-only
#include "camera.hpp"
#include "draw_distance.hpp"
#include "common.hpp"
#include "controller.hpp"
#include "controller_search.hpp"
#include "display.hpp"
#include "engine.hpp"
#include "gamma.hpp"
#include "startup.hpp"
#include "preload.hpp"
#include "message_budget.hpp"
#include "mods.hpp"
#include "skill_unlock.hpp"
#include "toybox_share.hpp"
#include "engine_profile.hpp"
#include "minhook/MinHook.h"
#include <atomic>
#include <cwchar>

namespace {
    HMODULE self{};
    std::atomic<bool> initialized{};
    // Windows display scaling otherwise virtualizes the game window: a 4K back buffer is
    // shrunk into a logical client and stretched by DWM, and mouse mapping gains the same
    // ratio. This has to run before the game creates its window.
    void enableDpiAwareness() {
        using SetContext = BOOL (WINAPI*)(HANDLE);
        const HMODULE user32 = GetModuleHandleW(L"user32.dll");
        const auto setContext = user32 ? reinterpret_cast<SetContext>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")) : nullptr;
        if (setContext && setContext(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4))))
            crabe::di2::log("DPI awareness: per-monitor v2. The game window uses physical pixels.");
        else if (setContext && GetLastError() == ERROR_ACCESS_DENIED)
            crabe::di2::log("DPI awareness was already set for this process.");
        else if (SetProcessDPIAware())
            crabe::di2::log("DPI awareness: system aware.");
        else crabe::di2::log("DPI awareness could not be enabled (Win32 %lu).", GetLastError());
    }
    void initialize() {
        if (initialized.exchange(true)) return;
        crabe::di2::openLogAndConfig(self);
        const HMODULE host = GetModuleHandleW(nullptr);
        wchar_t path[32768]{};
        const auto length = GetModuleFileNameW(host, path, 32768);
        const wchar_t* filename = length && length < 32768 ? wcsrchr(path, L'\\') : nullptr;
        if (!filename || _wcsicmp(filename + 1, L"DisneyInfinity2.exe") || !crabe::di2::supportedBuild(host)) {
            crabe::di2::log("REFUSED: executable is not the measured Disney Infinity 2.0 Gold Edition PC build. No hooks installed.");
            return;
        }
        crabe::di2::log("Host: DisneyInfinity2.exe; x86 TimeDateStamp 0x%08X; SizeOfImage 0x%X.",
            crabe::di2::GameProfile::timeDateStamp, crabe::di2::GameProfile::sizeOfImage);
        enableDpiAwareness();
        const auto status = MH_Initialize();
        if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
            crabe::di2::log("MinHook initialization refused: %s. No hooks installed.", MH_StatusToString(status));
            return;
        }
        if (!crabe::di2::installEngineHooks(host)) {
            crabe::di2::removeEngineHooks();
            crabe::di2::log("REFUSED: engine hooks could not be installed.");
            return;
        }
        if (!crabe::di2::installDisplayHooks(host, crabe::di2::config())) {
            crabe::di2::removeDisplayHooks();
            crabe::di2::removeEngineHooks();
            crabe::di2::log("REFUSED: D3D9 interception failed. No hooks left installed.");
            return;
        }
        HMODULE pinned{};
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&initialize), &pinned);
        crabe::di2::installGamma(host);
        crabe::di2::installStartup(host);
        crabe::di2::installHostTimeout(host);
        crabe::di2::installControllerSearchSkip(host);
        crabe::di2::installCamera(host);
        crabe::di2::installDetailDistance(host);
        crabe::di2::installPropDistance(host);
        crabe::di2::installController(host);
        // Before Toy Box Share: both watch CreateFileA, and that one may undo its own hook.
        crabe::di2::installPreload(host);
        crabe::di2::installMessageBudget(host);
        crabe::di2::installSleeplessWindow(host);
        crabe::di2::installToyBoxShare(host, crabe::di2::config());
        const bool scriptsReady = crabe::di2::installMods(host);
        crabe::di2::startToyBoxShare(scriptsReady);
        crabe::di2::installSkillUnlock(host, crabe::di2::config().unlockSkillsKey);
        crabe::di2::log("READY: DI2 display hooks installed before engine startup.");
        crabe::di2::flushLog();
    }
}
extern "C" void WINAPI InitializeASI() { initialize(); }
BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        self = module;
        initialize();
    }
    return TRUE;
}
