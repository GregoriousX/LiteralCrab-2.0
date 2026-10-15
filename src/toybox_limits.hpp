// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mods/mod_index.hpp"
namespace crabe::di2 {
// Adds an optional data patch after third-party patches. 1 leaves the loader untouched.
void addToyBoxLimits(mods::Index& index, double scale);
}
