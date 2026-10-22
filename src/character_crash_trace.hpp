// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mods/lua_mods.hpp"
#include <cstddef>
#include <cstdint>

namespace crabe::di2 {
// The callback must be nonblocking and safe to call from an exception handler.
bool installCharacterCrashTrace(std::uintptr_t hostBase, std::size_t hostSize,
                               mods::LogFunction nonblockingLogger);
// Crystal/Glow actors are always in scope; visitor=true admits any other actor
// (used for every character swap when character tracing is enabled).
void armCharacterCrashTrace(const char* actor, bool visitor = false) noexcept;
void removeCharacterCrashTrace() noexcept;
}
