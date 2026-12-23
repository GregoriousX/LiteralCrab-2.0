// SPDX-License-Identifier: GPL-3.0-only
#include "message_budget.hpp"
#include <cstdio>
#include <cstdlib>
using namespace crabe::di2;
static int checks{};
static void check(bool ok, const char* message) {
    ++checks;
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
int main() {
    MessageBudget budget;
    check(!budget.spent(100, 30), "a run always starts by fetching");
    budget.fetched(false);
    check(!budget.spent(1000, 30), "an empty queue ends the run, the next one starts fresh");
    budget.fetched(true);
    check(!budget.spent(1029, 30), "messages are handled within the limit");
    budget.fetched(true);
    check(budget.spent(1030, 30) && budget.count() == 2, "the run ends at the limit");
    check(!budget.spent(5000, 30), "the next frame gets a full budget");
    check(!budget.spent(9000, 30), "at least one message is handled even when slow");
    budget.fetched(true);
    check(budget.spent(9001, 30), "one slow message uses up the budget");

    FrameSleep sleep;
    check(!sleep.skip(0), "nothing is skipped before the first frame");
    check(sleep.skip(1) && !sleep.skip(1), "one sleep is skipped per frame, later ones are kept");
    check(sleep.skip(2) && sleep.skip(4) && !sleep.skip(4), "each new frame allows one more");

    // Real queue: the game's loop shape, with 5 ms handling and a message posted for each one handled.
    MSG message{};
    PeekMessageW(&message, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    const auto thread = GetCurrentThreadId();
    for (unsigned n = 0; n < 40; ++n) PostThreadMessageW(thread, WM_APP, n, 0);
    LARGE_INTEGER frequency{}, now{};
    QueryPerformanceFrequency(&frequency);
    MessageBudget live;
    unsigned next{}, frames{}, most{};
    while (next < 40 && frames < 100) {
        unsigned handled{};
        for (;;) {
            QueryPerformanceCounter(&now);
            if (live.spent(now.QuadPart, frequency.QuadPart * 3 / 1000)) break;
            const BOOL got = PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);
            live.fetched(got != FALSE);
            if (!got) break;
            if (message.message != WM_APP) continue;
            check(message.wParam == next, "messages keep their order and none is lost");
            ++next; ++handled;
            Sleep(5);
        }
        most = handled > most ? handled : most;
        ++frames;
    }
    check(next == 40, "every message is handled in the end");
    check(most == 1 && frames >= 40, "slow messages are spread over frames");
    std::printf("PASS: %d message budget checks\n", checks);
}
