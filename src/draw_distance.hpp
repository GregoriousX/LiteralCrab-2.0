// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>

namespace crabe::di2 {
// [Display] DetailDistance. "default" writes nothing.
void installDetailDistance(HMODULE module);
// [Display] PropDistance: street-prop (expendables) spawn distance.
void installPropDistance(HMODULE module);
}
