// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
namespace crabe::di2 {
using CharacterCombatOwnerPredicate = bool(*)(std::uint32_t) noexcept;
// Passive, bounded diagnostics for assigned local players in supported playsets.
// Enabled independently of verbose mod tracing, to capture reported combat faults.
bool installCharacterCombatTrace(std::uintptr_t base, CharacterCombatOwnerPredicate owner);
void removeCharacterCombatTrace();
}
