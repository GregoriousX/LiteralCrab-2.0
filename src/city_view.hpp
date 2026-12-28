// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mods/mod_index.hpp"
namespace crabe::di2 {
// [Display] ShowWholeCity. Turns off visibility-region culling in the New York playsets
// for single-screen play, as the PS4 and Xbox One releases do for Avengers. false adds nothing.
void addCityView(mods::Index& index, bool modsEnabled, bool enabled);
// Only register after the traffic AI distance override is available.
void addTrafficDistance(mods::Index& index, float multiplier);
// [Display] ParkedCarDistance: parked-car placement distance in the same two zones.
void addParkedCarDistance(mods::Index& index, float multiplier);
}
