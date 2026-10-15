// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>

namespace crabe::di2 {
// Checks the brightness functions. A mismatch leaves the game's saved value alone.
void installGamma(HMODULE module);
// Writes the configured slider once the game's settings object exists.
// Called from the outer Present. Default Gamma does nothing.
void serviceGamma() noexcept;
}
