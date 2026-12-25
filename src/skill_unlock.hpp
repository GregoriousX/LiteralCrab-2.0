// SPDX-License-Identifier: GPL-3.0-only
// [Gameplay] UnlockSkillsKey: a key that buys every skill of the character being played.
#pragma once
#include <windows.h>
#include <string_view>

namespace crabe::di2 {
// Virtual key for "F1".."F12", a letter or 1..9; 0 for anything else.
unsigned skillUnlockKey(std::wstring_view name) noexcept;
// An empty name, "0" and "off" leave the game untouched.
void installSkillUnlock(HMODULE host, std::wstring_view name);
}
