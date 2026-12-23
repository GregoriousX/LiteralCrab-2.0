// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace crabe::di2 {
struct HidDevice { unsigned usagePage{}, usage{}; std::wstring name; };
// True when DirectInput could list this device as a game controller that the game would use.
// Xbox-compatible controllers do not count: the game skips them here and reads them through XInput.
bool directInputController(const HidDevice& device) noexcept;
// Every HID device Windows knows, except mice and keyboards. Asks the devices nothing.
// False when Windows cannot tell.
bool listHidDevices(std::vector<HidDevice>& devices);
// [Startup] SkipEmptyControllerSearch: leave out the DirectInput controller search when it cannot
// find anything. Changes nothing while the option is off.
bool installControllerSearchSkip(HMODULE host);
}
