// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mods/mod_index.hpp"

namespace crabe::di2 {
// Script half of character freedom. Registered only after the native half is active.
void addCharacterFreedomPatches(mods::Index& index);
}
