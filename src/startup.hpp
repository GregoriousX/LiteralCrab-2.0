// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>

namespace crabe::di2 {
void installHostTimeout(HMODULE module);
// [Startup] SkipIntro. Off leaves the logo movies alone. On sends the startup
// list down the empty-queue path. Movie files stay where they are.
void installStartup(HMODULE module);
}
