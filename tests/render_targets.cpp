// SPDX-License-Identifier: GPL-3.0-only
// Exercise the real cache guard with synthetic engine layouts, without running DI2.
#include "../src/render_targets.cpp"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace crabe::di2;
static void check(bool ok) { if (!ok) { std::puts("FAIL: scene cache guard"); std::exit(1); } }
int main() {
    std::vector<std::uint8_t> fakeImage(GameProfile::sizeOfImage);
    std::vector<std::uint8_t> fakeContext(0x3C80), fakeEnvironment(sceneConfigsOffset + 8 * sceneConfigSize);
    image = reinterpret_cast<std::uintptr_t>(fakeImage.data());
    std::uintptr_t contextSlot = reinterpret_cast<std::uintptr_t>(fakeContext.data());
    contextPointer = reinterpret_cast<std::uintptr_t>(&contextSlot);
    *reinterpret_cast<std::uintptr_t*>(fakeImage.data() + GameProfile::sceneEnvironmentRva) = reinterpret_cast<std::uintptr_t>(fakeEnvironment.data());
    *reinterpret_cast<unsigned*>(fakeContext.data() + 0x39C0) = 3840;
    *reinterpret_cast<unsigned*>(fakeContext.data() + 0x39C4) = 2160;
    *reinterpret_cast<unsigned*>(fakeImage.data() + GameProfile::splitScreenCountRva) = 1;
    SceneViewport viewport{0, 0, 3840, 2160, 0.f, 1.f, 0.5625f, 1.7777778f};
    std::memcpy(fakeImage.data() + GameProfile::splitScreensRva, &viewport, sizeof(viewport));
    std::memcpy(fakeEnvironment.data() + sceneConfigsOffset + 0x950 + 0x3C, &viewport, sizeof(viewport));
    auto& count = *reinterpret_cast<unsigned*>(fakeEnvironment.data() + 0x5C30);
    count = 8;
    sceneAvailable = true;
    check(canResizeSceneTargets(3840, 2160)); // base target can be reused even with a full cache
    check(!canResizeSceneTargets(3840, 720));
    check(!canResizeSceneTargets(1280, 2160));
    count = 7;
    check(canResizeSceneTargets(3840, 720));
    count = 8;
    viewport.height = 720;
    std::memcpy(fakeEnvironment.data() + sceneConfigsOffset + 8, &viewport, sizeof(viewport));
    check(canResizeSceneTargets(3840, 720)); // an existing entry costs no new slot
    auto& environmentSlot = *reinterpret_cast<std::uintptr_t*>(fakeImage.data() + GameProfile::sceneEnvironmentRva);
    const auto valid = environmentSlot;
    const auto expected = fakeEnvironment.data() + sceneConfigsOffset + 0x950;
    check(sceneTemplateTarget() == expected && checkedEnvironment == valid); // checked once
    check(sceneTemplateTarget() == expected);
    environmentSlot = 0;
    check(!sceneTemplateTarget()); // before the scene exists
    environmentSlot = 0x1000;
    check(!sceneTemplateTarget() && checkedEnvironment == valid); // a new pointer is checked again
    environmentSlot = valid;
    check(sceneTemplateTarget() == expected);
    std::vector<std::uint8_t> second(fakeEnvironment.size());
    environmentSlot = reinterpret_cast<std::uintptr_t>(second.data());
    check(sceneTemplateTarget() == second.data() + sceneConfigsOffset + 0x950 && checkedEnvironment == environmentSlot);
    std::puts("PASS: actual scene-cache capacity and reused viewport dimensions");
}
