// SPDX-License-Identifier: GPL-3.0-only
// [Controller] SwapXY: exchange the X and Y buttons of XInput controllers.
//
// The game reads Xbox-compatible controllers through XInputGetState from
// XINPUT9_1_0.dll. The import is redirected so every action and menu sees the
// swapped bits. On-screen prompts keep the original letters.
#include "controller.hpp"
#include "common.hpp"
#include "imports.hpp"

namespace crabe::di2 {
namespace {
    struct Gamepad {
        WORD buttons;
        BYTE leftTrigger, rightTrigger;
        SHORT thumbLX, thumbLY, thumbRX, thumbRY;
    };
    struct State { DWORD packet; Gamepad gamepad; };
    using GetStateFn = DWORD(WINAPI*)(DWORD, State*);

    ImportPatch getStateImport;

    DWORD WINAPI getState(DWORD user, State* state) {
        const DWORD result = reinterpret_cast<GetStateFn>(getStateImport.original)(user, state);
        if (result == ERROR_SUCCESS && state)
            state->gamepad.buttons = swapXYButtons(state->gamepad.buttons);
        return result;
    }
}

void installController(HMODULE module) {
    if (!config().swapXY) {
        log("Controller: X and Y buttons unchanged.");
        return;
    }
    if (!getStateImport.install(module, "XINPUT9_1_0.dll", "XInputGetState", reinterpret_cast<void*>(&getState))) {
        log("Controller: SwapXY unavailable: XInputGetState import not found. Buttons stay as the game sets them.");
        return;
    }
    log("Controller: X and Y buttons swapped. On-screen prompts keep the original letters.");
}
}
