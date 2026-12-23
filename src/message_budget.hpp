// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>

namespace crabe::di2 {
// Decides when one run of the game's message loop has used its share of the frame.
class MessageBudget {
public:
    // Call before fetching. True: report an empty queue so the loop ends and the frame continues.
    bool spent(long long now, long long limit) noexcept {
        if (!running) { running = true; start = now; handled = 0; return false; }
        if (!handled || now - start < limit) return false;
        running = false;
        return true;
    }
    // Call after fetching. An empty queue ends the run by itself.
    void fetched(bool message) noexcept { if (message) ++handled; else running = false; }
    unsigned count() const noexcept { return handled; }
private:
    bool running{};
    long long start{};
    unsigned handled{};
};
// Allows one skipped sleep per presented frame. Without new frames (minimized, paused or
// waiting for the device) the native sleep stays, so the loop cannot spin.
class FrameSleep {
public:
    bool skip(unsigned frame) noexcept { if (frame == last) return false; last = frame; return true; }
private:
    unsigned last{};
};
// [Display] SleeplessWindow.
void installSleeplessWindow(HMODULE host);
// [Display] MessageBudget, in milliseconds. 0 keeps the native loop.
void installMessageBudget(HMODULE host);
}
