// SPDX-License-Identifier: GPL-3.0-only
#include "policy.hpp"
#include "draw_distance.hpp"
#undef near  // Windows SDK legacy pointer qualifier.
#include "character_freedom_policy.hpp"
#include "character_profile.hpp"
#include "custom_audio.hpp"
#include <cstdio>
#include <cstdlib>
#include <climits>
#include <cmath>

using namespace crabe::di2;
static int checks{};
static void check(bool ok, const char* message) {
    ++checks;
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
static bool near(float a, float b) { return std::abs(a - b) < 0.1f; }
// Same x86 return contract as the stock matcher: false in AL, dirty upper EAX.
// __fastcall's unused EDX slot adapts to the thiscall function pointer below.
__declspec(naked) static bool __fastcall dirtyFalse(void*, void*, void*, void*, int*) {
    __asm {
        mov eax, 012345600h
        ret 0Ch
    }
}
__declspec(naked) static bool __fastcall dirtyFalseSku(void*, void*, int, int*) {
    __asm {
        mov eax, 012345600h
        ret 8
    }
}
__declspec(naked) static const char* __fastcall zoneReceiver(void*, void*, const char*, int, bool, const char*) {
    __asm {
        mov eax, ecx
        ret 10h
    }
}
static void* messageReceiver=nullptr;
static void* messagePayload=nullptr;
static const char* messageName=nullptr;
static std::uint32_t messageSender=0;
static void __fastcall dispatcherStandIn(void* receiver,void*,const char* name,void* payload,std::uint32_t sender) {
    messageReceiver=receiver; messageName=name; messagePayload=payload; messageSender=sender;
}
int main() {
    const auto matcher = reinterpret_cast<CharacterProfile::MatchFn>(&dirtyFalse);
    check(!matcher(nullptr, nullptr, nullptr, nullptr), "native matcher reads false from AL despite dirty upper EAX");
    const auto skuCheck = reinterpret_cast<CharacterProfile::SkuFn>(&dirtyFalseSku);
    check(!skuCheck(nullptr, 1000100, nullptr), "IsValidSKU reads false from AL and cleans two stack arguments");
    int zoneManagerStandIn=0;
    const auto readZone=reinterpret_cast<CharacterProfile::ZoneStringFn>(&zoneReceiver);
    check(readZone(&zoneManagerStandIn,"PlaysetProperties",1,false,nullptr)==
        reinterpret_cast<const char*>(&zoneManagerStandIn), "zone string getter receives ZoneManager in ECX and cleans four stack arguments");
    const auto dispatch=reinterpret_cast<CharacterProfile::MessageFn>(&dispatcherStandIn);
    const char* event="AvatarReady";
    dispatch(&zoneManagerStandIn,event,&zoneManagerStandIn,0x12345678u);
    check(messageReceiver==&zoneManagerStandIn && messagePayload==&zoneManagerStandIn &&
        messageName==event && messageSender==0x12345678u, "creation message ABI preserves receiver, name, payload and 32-bit actor handle");
    SceneViewport full{0,0,1920,1440,0.1f,0.9f,0.75f,4.f/3.f};
    check(resizeSceneViewport(full, {1920,1440}, {3840,2160}) && full.width == 3840 && full.height == 2160,
          "3D submission uses all 4K pixels after a startup resolution change");
    check(full.nearDepth == 0.1f && full.farDepth == 0.9f && full.aspectX == 0.5625f,
          "scene resize preserves depth mapping and updates the real viewport aspect");
    SceneViewport left{0,0,1920,2160}, right{1920,0,1920,2160};
    check(resizeSceneViewport(left, {3840,2160}, {3177,1780}) &&
          resizeSceneViewport(right, {3840,2160}, {3177,1780}) &&
          left.x + left.width == right.x && right.x + right.width == 3177 && right.height == 1780,
          "split viewports share the same scaled edge and cover an odd-sized window completely");
    SceneViewport invalid{-1,0,1920,1080};
    check(!resizeSceneViewport(invalid, {1920,1080}, {3840,2160}) && invalid.x == -1,
          "unknown viewports are rejected without altering their coordinates");
    Resolution modes[]{{3840,2160},{1920,1080},{1280,720},{3840,2160},{2560,1440},{1920,1080},{1080,1920}};
    const auto uniqueModes = normalizeResolutions(modes, 7);
    check(uniqueModes == 5, "refresh-rate duplicates do not become duplicate rendering resolutions");
    const Resolution expectedModes[]{{1280,720},{1080,1920},{1920,1080},{2560,1440},{3840,2160}};
    for (unsigned index = 0; index < uniqueModes; ++index)
        check(modes[index].width == expectedModes[index].width && modes[index].height == expectedModes[index].height,
              "the same driver modes have a deterministic order from low to high pixel count");
    Resolution reordered[]{{1080,1920},{2560,1440},{3840,2160},{1280,720},{1920,1080}};
    check(normalizeResolutions(reordered, 5) == uniqueModes, "driver enumeration order does not change list membership");
    for (unsigned index = 0; index < uniqueModes; ++index)
        check(reordered[index].width == modes[index].width && reordered[index].height == modes[index].height,
              "selection indices are stable across differently ordered driver enumerations");
    check(clampFrameLimit(-1) == 0 && clampFrameLimit(0) == 0,"uncapped option remains available");
    check(clampFrameLimit(120) == 120 && clampFrameLimit(240) == 240,"high frame limits are accepted");
    check(clampGamma(-1.f) == 0.f && clampGamma(2.f) == 1.f && clampGamma(0.5f) == 0.5f, "brightness slider stays inside 0..1");
    check(clampGamma(NAN) == 0.5f, "a non-finite brightness request stays neutral");
    check(clampReturnDelay(-1.f) < 0.f && clampReturnDelay(NAN) < 0.f, "an absent camera delay keeps the game value");
    check(clampReturnDelay(0.f) == 0.f && clampReturnDelay(5.f) == 5.f, "a camera delay of zero or five seconds is kept");
    check(clampReturnDelay(9999.f) == 3600.f, "a camera delay above one hour is clamped");
    check(swapXYButtons(0x4000) == 0x8000 && swapXYButtons(0x8000) == 0x4000, "X and Y exchange places");
    check(swapXYButtons(0xC000) == 0xC000 && swapXYButtons(0x1001) == 0x1001, "other buttons and a held pair stay put");
    check(std::fabs(gammaExponent(0.5f) - 1.f) < 0.00001f, "the middle slider is a linear curve");
    check(std::fabs(gammaExponent(0.f) - 1.6f) < 0.00001f, "the dark end of the slider matches the game curve");
    check(std::fabs(gammaExponent(1.f) - 0.4f) < 0.00001f, "the bright end of the slider matches the game curve");
    check(clampFrameLimit(1) == 15 && clampFrameLimit(2000) == 1000,"frame limit range matches upstream");
    for (const auto mode : {std::pair{3840u,2160u}, {3440u,1440u}, {1280u,800u}, {7680u,2160u},
                           {1920u,1080u}, {11520u,2160u}, {7680u,480u}, {32767u,480u}}) {
        check(plausibleMode(mode.first,mode.second), "modern display mode accepted");
        check(plausibleMode(mode.second,mode.first), "resolution ABI argument order does not matter");
    }
    for (const auto mode : {std::pair{0u,0u}, {3840u,0u}, {479u,1080u}, {32768u,2160u}, {UINT_MAX,UINT_MAX}})
        check(!plausibleMode(mode.first,mode.second), "invalid/overflow dimensions stay under original validation");
    const auto normal = centreUi({0,0,1,1},3840,2160);
    check(normal.x == 0 && normal.y == 0 && normal.width == 1 && normal.height == 1, "16:9 UI unchanged");
    const auto wide = centreUi({0,0,1,1},3440,1440);
    check(near(wide.x,440) && wide.y == 0 && near(wide.width * 3440,2560) && wide.height == 1, "ultrawide UI uses a centred 2560px frame");
    const auto tall = centreUi({0,0,1,1},1280,800);
    check(tall.x == 0 && near(tall.y,40) && tall.width == 1 && near(tall.height * 800,720), "16:10 UI centres vertically");
    const auto split = centreUi({0,0,0.5f,1},3840,2160);
    check(split.width == 0.5f && split.height == 1 && split.x == 0, "split-screen rectangle unchanged");
    const auto placed = centreUi({100,20,1,1},3440,1440);
    check(placed.x == 100 && placed.y == 20 && placed.width == 1, "explicitly placed movie unchanged");
    check(centreUi({0,0,1,1},0,0).width == 1, "uninitialized render target ignored");
    const auto stretched = centreUi({0,0,1,1},1280,720,32.0f/9.0f);
    check(near(stretched.x,320) && near(stretched.width,0.5f),"UI uses physical aspect when a 16:9 buffer fills a 32:9 window");
    constexpr double radians = 3.14159265358979323846 / 180.0;
    constexpr float baseline = 16.0f/9.0f;
    for (const float source : {30.0f,75.0f,90.0f,110.0f}) {
        const double sourceTangent = std::tan(source*radians*0.5);
        const double baseTangent = sourceTangent;
        for (const float renderAspect : {0.5625f,1.0f,4.0f/3.0f,baseline,21.0f/9.0f,32.0f/9.0f,48.0f/9.0f}) {
            const bool converted = renderAspect < baseline;
            const float native = static_cast<float>(2*std::atan(sourceTangent * (converted ? renderAspect/baseline : 1))/radians);
            for (const float physicalAspect : {0.5625f,1.0f,4.0f/3.0f,baseline,21.0f/9.0f,32.0f/9.0f,48.0f/9.0f}) {
                const float corrected = correctVerticalFov(native,renderAspect,baseline,converted,physicalAspect);
                const double tangent = std::tan(corrected*radians*0.5);
                const double expected = baseTangent * (std::max)(1.0f,baseline/physicalAspect);
                check(std::abs(tangent-expected)<0.00001,"FOV preserves 16:9 zoom and gains horizontal/vertical view for each shape");
                const float nodeAspect = correctProjectionAspect(1,renderAspect,physicalAspect);
                const double pixelShape = physicalAspect / (nodeAspect*renderAspect);
                check(std::abs(pixelShape-1)<0.00001,"render projection preserves circles when window and render aspect differ");
            }
        }
    }
    constexpr float authored = 75.f;
    const float narrowed = static_cast<float>(2.0 * std::atan(std::tan(authored * radians * 0.5) * 0.8) / radians);
    check(near(undoNativeVerticalFov(narrowed, 0.8f), authored), "native vertical conversion is removed before the 16:9 policy");
    check(near(undoNativeVerticalFov(authored, 1.f), authored), "a matching scene and target leave the authored field of view");
    check(undoNativeVerticalFov(authored, 0.f) == authored, "a degenerate conversion factor leaves the field of view unchanged");
    const float wideView = correctVerticalFov(undoNativeVerticalFov(narrowed, 0.8f), 21.f / 9.f, baseline, false, 21.f / 9.f);
    check(near(wideView, authored), "a wide display keeps the 16:9 vertical field of view");
    const float narrowDisplay = correctVerticalFov(authored, 4.f / 3.f, baseline, false, 4.f / 3.f);
    const double narrowExpected = std::tan(authored * radians * 0.5) * (baseline / (4.0 / 3.0));
    check(std::abs(std::tan(narrowDisplay * radians * 0.5) - narrowExpected) < 0.00001, "a narrow display gains vertical field of view");
    check(correctVerticalFov(0,3,1,true)==0,"orthographic projection is preserved");
    check(correctVerticalFov(75,0,1,true)==75,"invalid render dimensions leave FOV native");
    check(std::isnan(correctVerticalFov(NAN,2,1,true)),"non-finite FOV remains native");
    check(near(correctProjectionAspect(2,baseline,baseline),2),"custom native projection aspect is preserved when no compensation is needed");
    check(scaleCoordinate(640,3840,1280) == 1920, "window centre maps to render centre");
    check(scaleCoordinate(1920,1280,3840) == 640, "cursor centring uses inverse scale");
    check(scaleCoordinate(-80,3840,1280) == -240, "off-window mouse coordinates preserve sign");
    check(scaleCoordinate(640,3840,0) == 640, "minimized client does not divide by zero");
    check(scaleCoordinate(LONG_MAX,7680,1) == LONG_MAX, "coordinate multiplication saturates");
    CharacterPlaysets upgraded;
    upgraded.add("ToyBox", "avg_blackwidow, av_buzz");
    upgraded.add("Avengers", "avg_blackwidow_ps");
    check(upgraded.homeIs("AVG_BlackWidow", "Avengers"), "a story variant replaces the Toy Box home");
    check(!upgraded.homeIs("avg_blackwidow_ps", "ToyBox"), "the Toy Box registration does not remain the home");
    check(!upgraded.foreign("avg_blackwidow", "Avengers"), "the story world is home");
    check(upgraded.foreign("avg_blackwidow_ps", "SpiderMan"), "another story world is a visit");
    check(!upgraded.foreign("avg_blackwidow", "ToyBox"), "Toy Box is not a foreign world");
    check(!upgraded.foreign("avg_blackwidow", "HoloDecks"), "holodecks are not a foreign world");
    check(!upgraded.foreign("avg_blackwidow", "Core"), "core is not a foreign world");
    check(!upgraded.foreign("avg_blackwidow", "rumpusroom"), "a rumpus room is not a foreign world");
    check(!upgraded.foreign("avg_blackwidow", ""), "an unknown world is not treated as foreign");
    check(!upgraded.foreign("av_custom", "Avengers"), "an unregistered actor keeps the engine choice");
    CharacterPlaysets kept;
    kept.add("Avengers", "avg_blackwidow_ps");
    kept.add("ToyBox", "avg_blackwidow");
    kept.add("Guardians", "avg_blackwidow");
    check(kept.homeIs("avg_blackwidow", "Avengers"), "a later neutral or different story list keeps the first story home");
    CharacterPlaysets crystal;
    crystal.add("ToyBox", "av_mrincredibleinfinite");
    crystal.add("Incredibles", "av_mrincredibleinfinite_ps");
    check(crystal.homeIs("av_mrincredible", "Incredibles"), "crystal and playset spellings share the story home");
    check(crystal.registered("AV_MrIncredibleInfinite_PS"), "either spelling finds the same avatar");
    check(!crystal.foreign("av_mrincredibleinfinite", "Incredibles"), "the crystal name is home in its story world");
    CharacterPlaysets glow;
    glow.add("ToyStoryInSpace", "av_buzz_glow");
    glow.add("ToyBox", "av_buzz_ps");
    check(glow.homeIs("av_buzz", "ToyStoryInSpace"), "a glow record shares the base avatar");
    check(!glow.foreign("av_buzz_glow", "ToyStoryInSpace"), "the same playset is not a visit");
    check(!CharacterPlaysets{}.foreign("av_francesco", "Cars"), "an unknown name is not aliased or blocked");
    check(CharacterPlaysets::suffixed("avg_blackwidow", "avg_blackwidow_ps", "_ps"), "a trailing zone suffix is recognized");
    check(!CharacterPlaysets::suffixed("avg_blackwidow", "spd_fallback", "_ps"), "a fallback replacement is left alone");
    check(!CharacterPlaysets::suffixed("avg_blackwidow", "avg_blackwidow", "_ps"), "an unchanged base name is left alone");
    check(!CharacterPlaysets::suffixed("avg_blackwidow", "avg_blackwidow_ps", ""), "an empty suffix is not stripped");
    check(clampDetailDistance(1.f) == 0.f && clampDetailDistance(0.5f) == 0.f, "detail distance 1 or less is native");
    check(clampDetailDistance(NAN) == 0.f && clampDetailDistance(INFINITY) == 0.f, "non-finite detail distance is native");
    check(clampDetailDistance(2.5f) == 2.5f && clampDetailDistance(20.f) == 8.f, "detail distance is clamped to 8");
    const auto nativeCull = detailCullRadii(0.f);
    check(nativeCull.pop == 5.f && nativeCull.fade == 10.f, "native main-view pop/fade radii");
    const auto doubled = detailCullRadii(2.f);
    check(doubled.pop == 2.5f && doubled.fade == 5.f, "doubling the distance halves both radii");
    const auto widest = detailCullRadii(100.f);
    check(widest.pop == 0.625f && widest.fade == 1.25f && widest.fade > widest.pop, "clamped radii keep a finite fade band");
    check(clampPropDistance(1.f) == 0.f && clampPropDistance(NAN) == 0.f, "prop distance 1 or invalid is native");
    check(clampPropDistance(2.f) == 2.f && clampPropDistance(9.f) == 3.f, "prop distance is clamped to 3");
    const auto nativeProps = propRadii(0.f);
    check(nativeProps.popinSquared == 7800.f && nativeProps.popoutSquared == 8000.f, "native expendable distances");
    const auto doubledProps = propRadii(2.f);
    check(doubledProps.popinSquared == 31200.f && doubledProps.popoutSquared == 32000.f, "doubling props scales squared distances by 4");
    for (int fail : {1, 2, 0}) {
        float fields[]{nativeProps.popinSquared, nativeProps.popoutSquared};
        int calls{};
        const auto nativeOut = reinterpret_cast<const void*>(GameProfile::propPopoutRva);
        const void* out = nativeOut;
        const bool ok = applyPropDistance(0, fields, doubledProps, [&](std::uintptr_t address, const void* value) {
            if (++calls == fail) return false;
            if (address == GameProfile::propStoreRva + GameProfile::propPopoutOperand) out = value;
            return true;
        });
        const auto expected = fail ? nativeProps : doubledProps;
        check(ok == !fail && fields[0] == expected.popinSquared && fields[1] == expected.popoutSquared,
              "only update the live manager after both writes succeed");
        check(out == (fail ? nativeOut : &doubledProps.popoutSquared), "restore pop-out on a failed second write");
    }
    const AudioNameSize modeGroups[] = {
        {"brv_bears", 0, {}, 100, 100},
        {"las_enemies", 0, {}, 100, 100},
    };
    const AudioGroupMem groups[] = {
        {{"tb_modes.fev", 0, {}, 500, 200}, 2, modeGroups},
        {{"ts_buzz.fev", 1, {}, 400, 150}, 0, nullptr},
        {{nullptr, 0, {}, 0, 0}, 0, nullptr},
    };
    const AudioNameSize banks[] = {
        {"finn.fsb", 1, {}, 300, 100},
        {"buzz.fsb", 1, {}, 300, 100},
        {nullptr, 0, {}, 0, 0},
    };
    const auto listed = [&](const char* file, const char* group, bool loadGroup) {
        AudioHandlerData data{0, file, nullptr, group, nullptr};
        return audioEntryListed(groups, banks, &data, loadGroup);
    };
    check(listed("ts_buzz.fev", nullptr, false), "listed .fev without groups keeps native OOM rejection");
    check(listed("TB_MODES.FEV", "BRV_Bears", true), "listed .fev and group keep native OOM rejection");
    check(!listed("tb_modes.fev", "custom_group", true), "unlisted group in a listed .fev uses heap-reserve fallback");
    check(!listed("trn_clu.fev", nullptr, false), "unlisted shipped .fev uses heap-reserve fallback");
    check(!listed("custom_hero.fev", nullptr, false), "unlisted mod .fev uses heap-reserve fallback");
    check(listed("finn.fsb", nullptr, false), "listed bare .fsb keeps native OOM rejection");
    check(listed("FINN_STR.FSB", nullptr, false), "listed _str .fsb normalizes to its base name");
    check(listed("buzz_tb.fsb", nullptr, false) && listed("buzz_ps.fsb", nullptr, false), "_tb and _ps .fsb normalize to base name");
    check(!listed("zurg.fsb", nullptr, false) && !listed("zurg_str.fsb", nullptr, false), "unlisted .fsb uses heap-reserve fallback");
    check(!listed("finn_extra.fsb", nullptr, false), "unknown suffix is not stripped to an unrelated bank");
    check(listed("in2_clu.dlg", nullptr, false), "non-.fev/.fsb entries are left to native handling");
    const std::vector<CustomCarEngine> carEngines = {
        {"lcr_finn_engine", "av_holly_engine"},
        {"lcr_luigi_engine", "av_mater_engine"},
    };
    const auto* finnEngine = findCarEngineFallback(carEngines, "LCR_Finn_Engine");
    check(finnEngine && std::strcmp(finnEngine, "av_holly_engine") == 0, "custom car engine fallback matches case-insensitively");
    const auto* luigiEngine = findCarEngineFallback(carEngines, "lcr_luigi_engine");
    check(luigiEngine && std::strcmp(luigiEngine, "av_mater_engine") == 0, "custom Mater-template car maps to av_mater_engine");
    check(!findCarEngineFallback(carEngines, "av_mcqueen_engine"), "stock car engines are never redirected");
    check(!findCarEngineFallback(carEngines, ""), "empty engine name returns null");
    check(!findCarEngineFallback(carEngines, nullptr), "null engine name returns null");
    std::printf("PASS: %d policy checks\n",checks);
}
