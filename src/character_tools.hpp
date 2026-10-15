// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace crabe::di2 {
// The owner predicate must admit only a registered player in a supported playset
// while CharactersInAnyPlayset is active. NPC and frontend tools remain native.
using CharacterToolOwnerPredicate = bool(*)(std::uint32_t) noexcept;
bool installCharacterTools(std::uintptr_t base, CharacterToolOwnerPredicate owner, bool trace);
void removeCharacterTools();
}
