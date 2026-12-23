// SPDX-License-Identifier: GPL-3.0-only
// The controller search option on a copy of the game's input setup code. The device list is this
// PC's own; whether a DirectInput controller is attached decides which result is expected.
// Adapted from the LiteralCrab for Disney Infinity 1.0 test.
#include "../src/controller_search.cpp"
#include <cstdio>
#include <cstring>

namespace crabe::di2 {
namespace {
unsigned failures{};
#define CHECK(value) do { if (!(value)) { std::printf("FAIL line %d: %s\n", __LINE__, #value); ++failures; } } while (0)
}
int run() {
    using P = GameProfile;
    // Which devices keep the native search.
    CHECK(directInputController({0x01, 0x04, L"\\\\?\\HID#VID_044F&PID_B10A#7&1"}));    // Joystick.
    CHECK(directInputController({0x01, 0x05, L"\\\\?\\HID#VID_054C&PID_05C4#7&1"}));    // Gamepad without XInput.
    CHECK(directInputController({0x01, 0x08, L""}) && directInputController({0x02, 0x01, L""}) && directInputController({0x05, 0x39, L""}));
    CHECK(!directInputController({0x01, 0x05, L"\\\\?\\HID#VID_045E&PID_028E&IG_00#7&1"}));  // Xbox 360 pad.
    CHECK(!directInputController({0x01, 0x05, L"\\\\?\\hid#vid_045e&pid_02ff&ig_00#7&1"}));
    for (const unsigned usage : {0x00u, 0x01u, 0x02u, 0x06u, 0x07u, 0x0Cu, 0x80u}) CHECK(!directInputController({0x01, usage, L""}));
    for (const unsigned page : {0x0Bu, 0x0Cu, 0x0Du, 0x20u, 0x59u, 0xFF00u}) CHECK(!directInputController({page, 0x01, L""}));

    std::vector<HidDevice> devices;
    CHECK(listHidDevices(devices));
    bool attached{};
    for (const auto& device : devices) attached = attached || directInputController(device);
    std::printf("  This PC: %zu HID device(s), DirectInput controller attached: %s\n", devices.size(), attached ? "yes" : "no");

    // The game's code around the search (RVA 0xA3E2A), with the callback address relocated.
    constexpr unsigned char code[] = {0x68,0x00,0x08,0x00,0x00,0x52,0xE8,0x75,0x10,0xB9,0x00,0x85,0xC0,0x75,0x14,0x8B,0x03,0x8B,0x08,
        0x8B,0x51,0x10,0x6A,0x01,0x56,0x68,0,0,0,0,0x6A,0x04,0x50,0xFF,0xD2,0x33,0xED};
    auto* image = static_cast<unsigned char*>(VirtualAlloc(nullptr, 0xA5000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    CHECK(image != nullptr);
    if (!image) return 1;
    const auto host = reinterpret_cast<HMODULE>(image);
    auto* branch = image + P::controllerBranchRva;
    const auto restore = [&] {
        std::memcpy(image + P::controllerSearchRva, code, sizeof(code));
        const auto callback = reinterpret_cast<std::uintptr_t>(image) + P::controllerCallbackRva;
        std::memcpy(image + P::controllerCallbackOperandRva, &callback, 4);
    };
    auto& options = const_cast<Config&>(config());
    restore();
    options.skipEmptyControllerSearch = false;
    CHECK(installControllerSearchSkip(host) && *branch == 0x75);  // Off.
    options.skipEmptyControllerSearch = true;
    const std::vector<unsigned char> before(image + 0xA3000, image + 0xA4000);
    CHECK(installControllerSearchSkip(host));
    CHECK(*branch == (attached ? 0x75 : 0xEB));
    unsigned changed{};
    for (std::size_t index = 0; index < before.size(); ++index) changed += before[index] != image[0xA3000 + index];
    CHECK(changed == (attached ? 0u : 1u));
    // The jump lands on the instruction after the call, as the native failure branch does.
    CHECK(P::controllerBranchRva + 2 + branch[1] == P::controllerSearchRva + 35);
    // Any other code or callback is refused and left alone.
    restore();
    image[P::controllerSearchRva + 31] = 0x02;
    CHECK(!installControllerSearchSkip(host) && *branch == 0x75);
    restore();
    image[P::controllerCallbackOperandRva] ^= 0x10;
    CHECK(!installControllerSearchSkip(host) && *branch == 0x75);
    VirtualFree(image, 0, MEM_RELEASE);
    if (failures) return 1;
    std::puts("PASS: controller search is skipped only without a DirectInput controller");
    return 0;
}
}
int main() { return crabe::di2::run(); }
