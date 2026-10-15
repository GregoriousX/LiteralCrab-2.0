// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
namespace crabe::di2 {
void initializeRenderTargetResize(HMODULE host);
void removeRenderTargetResize();
bool canResizeSceneTargets(unsigned width, unsigned height);
// Called on the requesting engine thread after a successful presentation reset.
void synchronizeRenderTargets(unsigned width, unsigned height);
}
