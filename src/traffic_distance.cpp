// SPDX-License-Identifier: GPL-3.0-only
#include "draw_distance.hpp"
#include "common.hpp"
#include <cmath>
#include <cstring>

namespace crabe::di2 {
namespace {
constexpr unsigned movingCall = 0x901042, parkedCall = 0x901025, setter = 0x384B60;
using SetDistance = void (__thiscall*)(void*, float);
SetDistance setDistance{};
float trafficScale{};
constexpr unsigned fadeCall = 0x910FCA, alphaSetter = 0x37A880;
SetDistance setAlpha{};
float movingFadeScale{}, parkedFadeScale{};

// TrafficQuarterback::GetRecycleDistance indexes five floats per traffic type.
// The car enters its type before its local copy is initialized. Read the zone
// values from the manager already attached to this traffic actor instead.
struct MovingDistances {
    float outNear, outFar, outInvisible, inNear, inFar;
};
bool matchesTrafficZone(const MovingDistances& zone, float scale, bool parked = false) noexcept {
    const auto matches = [scale](float value, float original) {
        return std::fabs(value - original * scale) < 0.0001f;
    };
    if (!(scale > 1.f) || !matches(zone.inNear, 80.f)) return false;
    if (parked) return matches(zone.outNear, 200.f) && matches(zone.outFar, 215.f) &&
        matches(zone.outInvisible, 80.f) && matches(zone.inFar, 200.f);
    return matches(zone.outNear, 150.f) && matches(zone.outFar, 165.f) && matches(zone.inFar, 150.f);
}

void __fastcall setMovingDistance(void* actor, const unsigned char* manager, float distance) {
    if (manager && distance == 170.f) {
        MovingDistances zone{};
        std::memcpy(&zone, manager + 0x88, sizeof(zone));
        if (matchesTrafficZone(zone, trafficScale)) {
            distance *= trafficScale;
            static volatile LONG reported{};
            if (InterlockedCompareExchange(&reported, 1, 0) == 0)
                tryLog("Traffic distance: moving NPC placement %.1f-%.1f m, recycle %.1f-%.1f m, shutdown %.1f m.",
                       zone.inNear, zone.inFar, zone.outNear, zone.outFar, distance);
        }
    }
    setDistance(actor, distance);
}

// At this one call in TrafficActorVehicle::EnterNewType, ESI is the traffic
// record. Keep the receiver in ECX and the float on the stack for __fastcall.
__declspec(naked) void movingDistanceBridge() {
    __asm {
        mov edx, [esi + 24h]
        jmp setMovingDistance
    }
}

// TrafficActorBase::Update interpolates alpha over one second after recycling.
// Only change the visual ramp. Leave the timer and traffic state transitions alone.
void __fastcall setTrafficAlpha(void* actor, const unsigned char* record, float alpha) {
    unsigned type{};
    std::memcpy(&type, record + 0x18, sizeof(type));
    if ((type == 2 || type == 3) && alpha > 0.f && alpha < 1.f) {
        const bool parked = type == 3;
        const unsigned char* manager{};
        std::memcpy(&manager, record + 0x24, sizeof(manager));
        if (manager) {
            MovingDistances zone{};
            std::memcpy(&zone, manager + (parked ? 0x9C : 0x88), sizeof(zone));
            if (matchesTrafficZone(zone, parked ? parkedFadeScale : movingFadeScale, parked)) {
                alpha = (std::min)(1.f, 4.f * alpha);
                static volatile LONG reported[2]{};
                if (InterlockedCompareExchange(&reported[parked], 1, 0) == 0)
                    tryLog("Traffic fade: %s NPC placement %.1f-%.1f m, fade-in 0.25 s.",
                        parked ? "parked" : "moving", zone.inNear, zone.inFar);
            }
        }
    }
    setAlpha(actor, alpha);
}

__declspec(naked) void trafficFadeBridge() {
    __asm {
        mov edx, esi
        jmp setTrafficAlpha
    }
}

bool matchesFadeCode(std::uintptr_t base) {
    return codeMatches(base + 0x910F60,
        "83 EC 30 56 57 8B F1 E8 44 93 FF FF F3 0F 10 8E 60 0B 00 00 "
        "F3 0F 10 15 ?? ?? ?? ?? 0F 57 DB 0F 2E CA 9F F6 C4 44 7B 47 "
        "F3 0F 10 05 ?? ?? ?? ?? F3 0F 5C C1 0F 2F D8 76 05 0F 28 C3 EB 23 "
        "F3 0F 10 0D ?? ?? ?? ?? 0F 2F C1 76 05 0F 28 C1 EB 09 0F 2E C1 9F F6 C4 44 7A 08 "
        "F3 0F 11 96 60 0B 00 00 51 8B 4E 0C F3 0F 11 04 24 E8 ?? ?? ?? ?? F6 86 F8 0A 00 00 01") &&
        callsTo(base, fadeCall, alphaSetter) &&
        codeMatches(base + alphaSetter, "0F B7 05 ?? ?? ?? ?? 8B 49 04 50 51 E8 AF 3D F6 FF 83 C4 08 85 C0 74 15 "
                    "F3 0F 10 44 24 04 51 F3 0F 11 04 24 6A 01 8B C8 E8 93 22 CB 00 C2 04 00");
}

bool matchesTrafficCode(std::uintptr_t base) {
    return codeMatches(base + 0x900FF0,
        "83 EC 24 53 56 8B F1 8B 46 08 50 E8 E0 2C A8 FF 8B D8 "
        "8B 46 18 83 C4 04 83 E8 02 74 23 48 0F 85 AF 00 00 00 "
        "F3 0F 10 05 ?? ?? ?? ?? 51 8D 4B 1C F3 0F 11 04 24 E8 ?? ?? ?? ?? 5E 5B 83 C4 24 C3 "
        "F3 0F 10 05 ?? ?? ?? ?? 57 51 8D 4B 1C F3 0F 11 04 24 E8 ?? ?? ?? ?? 8B CE") &&
        *reinterpret_cast<const unsigned*>(base + 0x901034) == base + 0x1294D30 &&
        codeMatches(base + 0x1294D30, "00 00 2A 43") &&
        callsTo(base, movingCall, setter) && callsTo(base, parkedCall, setter) &&
        codeMatches(base + setter, "F3 0F 10 44 24 04 56 8B F1 8B 4E 04 F3 0F 11 46 1C") &&
        codeMatches(base + setter + 0x24, "C2 04 00") &&
        codeMatches(base + 0x8FC76F, "89 56 24 C7 46 18 FF FF FF FF E8 52 D5 FF FF") &&
        codeMatches(base + 0x8FC8C8, "8B 4E 24 57 6A 01 E8 7D E3 FB FF D9 96 D8 0A 00 00") &&
        codeMatches(base + 0x8BAC50,
            "8B 44 24 08 83 E8 02 74 11 48 8B 44 24 04 75 18 D9 84 81 9C 00 00 00 C2 08 00 "
            "8B 54 24 04 D9 84 91 88 00 00 00 C2 08 00");
}

bool redirectTrafficCall(std::uintptr_t base, unsigned call, void (*bridge)()) {
    auto* site = reinterpret_cast<void*>(base + call + 1);
    const auto delta = reinterpret_cast<std::uintptr_t>(bridge) - (base + call + 5);
    DWORD old{}, ignored{};
    if (!VirtualProtect(site, sizeof(delta), PAGE_EXECUTE_READWRITE, &old)) {
        log("Traffic distance: cannot update NPC call at %X.", call);
        return false;
    }
    std::memcpy(site, &delta, sizeof(delta));
    const BOOL restored = VirtualProtect(site, sizeof(delta), old, &ignored);
    const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(delta));
    if (!restored || !flushed) {
        log("Traffic distance: protection restored=%d, cache flushed=%d.", restored, flushed);
        return false;
    }
    return true;
}
}

bool installTrafficDistance(HMODULE module, float multiplier) {
    const float scale = clampTrafficDistance(multiplier);
    if (!scale) return false;
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    if (!matchesTrafficCode(base)) {
        log("Traffic distance unavailable. Moving traffic code differs, keeping native distances.");
        return false;
    }
    setDistance = reinterpret_cast<SetDistance>(base + setter);
    trafficScale = scale;
    if (!redirectTrafficCall(base, movingCall, &movingDistanceBridge)) return false;
    log("Traffic distance x%.2f ready for matching moving NPC zones.", scale);
    return true;
}

bool installTrafficFade(HMODULE module, float moving, float parked) {
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    if (!moving && !parked) return false;
    if (!matchesFadeCode(base) || (!moving && !matchesTrafficCode(base))) {
        log("Traffic fade unavailable. Keeping native timing.");
        return false;
    }
    setAlpha = reinterpret_cast<SetDistance>(base + alphaSetter);
    movingFadeScale = moving;
    parkedFadeScale = parked;
    return redirectTrafficCall(base, fadeCall, &trafficFadeBridge);
}
}
