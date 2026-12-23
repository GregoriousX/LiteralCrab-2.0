// SPDX-License-Identifier: GPL-3.0-only
// [Startup] SkipEmptyControllerSearch: no waiting for a controller search that finds nothing.
// Found and first written for LiteralCrab for Disney Infinity 1.0, measured again for DI2.
//
// Once at startup, after the window exists, the game's input driver lists the attached
// game controllers with IDirectInput8::EnumDevices. DirectInput asks every HID device for its
// name while it does so, also headsets, keyboards and USB sound cards, and a device that never
// answers holds it up for five seconds per question. Measured on one PC: 10.1 seconds, no
// controller found, at every start. Xbox-compatible controllers are not affected: the game leaves
// them out of this list and reads them through XInput.
//
// Raw Input knows the type of every HID device without asking it, in well under a millisecond.
// Without a joystick, gamepad or similar device among them the search has nothing to find, so the
// game takes the branch it already has for a DirectInput that could not be created. Keyboard and
// mouse are set up after that branch, as always.
#include "controller_search.hpp"
#include "common.hpp"
#include "engine_profile.hpp"
#include <cstdint>
#include <cwchar>
#include <string_view>

namespace crabe::di2 {
bool directInputController(const HidDevice& device) noexcept {
    // Windows marks the HID side of an Xbox-compatible controller with "IG_" in its name.
    if (std::wstring_view(device.name).find(L"IG_") != std::wstring_view::npos ||
        std::wstring_view(device.name).find(L"ig_") != std::wstring_view::npos) return false;
    switch (device.usagePage) {
    case 0x01: // Generic desktop: joystick, gamepad, multi-axis controller. A device with an undefined
               // usage (0) is no controller: DirectInput did not list one that was attached.
        return device.usage == 0x04 || device.usage == 0x05 || device.usage == 0x08;
    case 0x02: case 0x03: case 0x04: case 0x05: // Simulation, VR, sport and game controls.
        return true;
    default:   // Consumer keys, headsets, lights, digitizers, sensors, vendor channels.
        return false;
    }
}

bool listHidDevices(std::vector<HidDevice>& devices) {
    constexpr UINT failed = static_cast<UINT>(-1);
    devices.clear();
    std::vector<RAWINPUTDEVICELIST> list;
    // The list may grow between the two calls; then the count is asked for again.
    for (int attempt = 0;; ++attempt) {
        UINT count{};
        if (attempt == 4 || GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) == failed) return false;
        list.resize(count);
        if (!count) return true;
        const UINT stored = GetRawInputDeviceList(list.data(), &count, sizeof(RAWINPUTDEVICELIST));
        if (stored != failed) { list.resize(stored); break; }
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) return false;
    }
    for (const auto& entry : list) {
        if (entry.dwType != RIM_TYPEHID) continue;
        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT size = sizeof(info), length{};
        if (GetRawInputDeviceInfoW(entry.hDevice, RIDI_DEVICEINFO, &info, &size) == failed) return false;
        HidDevice device{info.hid.usUsagePage, info.hid.usUsage, {}};
        if (!GetRawInputDeviceInfoW(entry.hDevice, RIDI_DEVICENAME, nullptr, &length) && length) {
            device.name.resize(length);
            const UINT copied = GetRawInputDeviceInfoW(entry.hDevice, RIDI_DEVICENAME, device.name.data(), &length);
            device.name.resize(copied == failed ? 0 : wcsnlen(device.name.c_str(), device.name.size()));
        }
        devices.push_back(std::move(device));
    }
    return true;
}

bool installControllerSearchSkip(HMODULE host) {
    if (!config().skipEmptyControllerSearch) return true;
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!codeMatches(base + GameProfile::controllerSearchRva, GameProfile::controllerSearchPattern) ||
        *reinterpret_cast<const std::uintptr_t*>(base + GameProfile::controllerCallbackOperandRva) != base + GameProfile::controllerCallbackRva) {
        log("Startup: SkipEmptyControllerSearch unavailable: the input setup differs; the game searches as usual.");
        return false;
    }
    std::vector<HidDevice> devices;
    if (!listHidDevices(devices)) {
        log("Startup: Windows did not list the input devices (Win32 %lu); the game searches for controllers as usual.", GetLastError());
        return true;
    }
    for (const auto& device : devices)
        if (directInputController(device)) {
            log("Startup: a DirectInput controller is attached (HID usage %02X:%02X); the game searches for controllers as usual.",
                device.usagePage, device.usage);
            return true;
        }
    auto* branch = reinterpret_cast<unsigned char*>(base + GameProfile::controllerBranchRva);
    DWORD previous{};
    if (!VirtualProtect(branch, 1, PAGE_EXECUTE_READWRITE, &previous)) {
        log("Startup: SkipEmptyControllerSearch unavailable (Win32 %lu); the game searches as usual.", GetLastError());
        return false;
    }
    *branch = 0xEB; // jne -> jmp, over the search only.
    DWORD unused{};
    VirtualProtect(branch, 1, previous, &unused);
    FlushInstructionCache(GetCurrentProcess(), branch, 1);
    log("Startup: no DirectInput controller among %zu HID device(s); the slow controller search is skipped. "
        "Xbox-compatible controllers are not affected.", devices.size());
    return true;
}
}
