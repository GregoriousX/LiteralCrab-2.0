// SPDX-License-Identifier: GPL-3.0-only
// Resolution bounds and 16:9 UI policy ported from CrabeLoader's engine_resolution.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <limits>

namespace crabe::di2 {
enum class Mode { Borderless, Windowed, Fullscreen };
constexpr unsigned clampFrameLimit(long long fps) noexcept {
    if (fps <= 0) return 0;
    return static_cast<unsigned>(std::clamp(fps, 15LL, 1000LL));
}
// DI1's brightness slider is 0..1. 0.5 is unchanged. The curve is the one DI2 still applies:
// exponent = (1 - slider) * 1.2 + 0.4, so 0 is darker and 1 is brighter.
inline float clampGamma(float value) noexcept {
    if (!std::isfinite(value)) return 0.5f;
    return std::clamp(value, 0.f, 1.f);
}
inline float gammaExponent(float slider) noexcept {
    return (1.f - clampGamma(slider)) * 1.2f + 0.4f;
}
// Negative means each camera keeps its own return delay. 0 returns at once.
inline float clampReturnDelay(float seconds) noexcept {
    if (!std::isfinite(seconds) || seconds < 0.f) return -1.f;
    return seconds > 3600.f ? 3600.f : seconds;
}
// [Display] DetailDistance. The main view hides an object whose bounding sphere covers
// less than a 5-pixel radius at 1280x720 and fades it in up to 10 pixels. Dividing both
// radii by the multiplier keeps the 2:1 fade band and moves the cut that many times farther.
// 0 means native: nothing is written.
inline float clampDetailDistance(float multiplier) noexcept {
    if (!std::isfinite(multiplier) || multiplier <= 1.f) return 0.f;
    return multiplier > 8.f ? 8.f : multiplier;
}
struct DetailCull { float pop, fade; };
inline DetailCull detailCullRadii(float multiplier) noexcept {
    constexpr float nativePop = 5.f, nativeFade = 10.f;
    const float scale = clampDetailDistance(multiplier);
    if (scale == 0.f) return {nativePop, nativeFade};
    return {nativePop / scale, nativeFade / scale};
}
// [Display] PropDistance. Street props (lamps, benches, hydrants, phone booths) are spawned
// within sqrt(7800) m (~88 m) of the camera and removed beyond sqrt(8000) m.
inline float clampPropDistance(float multiplier) noexcept {
    if (!std::isfinite(multiplier) || multiplier <= 1.f) return 0.f;
    return multiplier > 3.f ? 3.f : multiplier;
}
inline float clampTrafficDistance(float multiplier) noexcept {
    if (!std::isfinite(multiplier) || multiplier <= 1.f) return 0.f;
    return multiplier > 2.f ? 2.f : multiplier;
}
// Expendable pop-in/pop-out compare squared distances.
struct PropRadii { float popinSquared, popoutSquared; };
inline PropRadii propRadii(float multiplier) noexcept {
    constexpr float nativePopin = 7800.f, nativePopout = 8000.f;
    const float scale = clampPropDistance(multiplier);
    if (scale == 0.f) return {nativePopin, nativePopout};
    return {nativePopin * scale * scale, nativePopout * scale * scale};
}
// XINPUT_GAMEPAD_X is 0x4000 and XINPUT_GAMEPAD_Y is 0x8000. Other buttons stay put.
inline std::uint16_t swapXYButtons(std::uint16_t buttons) noexcept {
    constexpr std::uint16_t buttonX = 0x4000, buttonY = 0x8000;
    const auto swapped = static_cast<std::uint16_t>((buttons & buttonX ? buttonY : 0) | (buttons & buttonY ? buttonX : 0));
    return static_cast<std::uint16_t>((buttons & ~(buttonX | buttonY)) | swapped);
}
constexpr bool plausibleMode(std::uint32_t a, std::uint32_t b) noexcept {
    const auto small = (std::min)(a, b);
    const auto large = (std::max)(a, b);
    // R_Target stores signed 16-bit dimensions. The driver still determines available modes.
    // Do not reject portrait, 32:9 or multi-monitor aspect ratios.
    return small >= 480 && large <= 32767;
}
struct Resolution { std::uint32_t width, height; };
struct SceneViewport {
    std::int16_t x{}, y{}, width{}, height{};
    float nearDepth{}, farDepth{}, aspectX{}, aspectY{};
};
static_assert(sizeof(SceneViewport) == 24);
inline bool resizeSceneViewport(SceneViewport& viewport, Resolution previous, Resolution next) noexcept {
    if (!plausibleMode(previous.width, previous.height) || !plausibleMode(next.width, next.height) ||
        viewport.x < 0 || viewport.y < 0 || viewport.width <= 0 || viewport.height <= 0 ||
        static_cast<unsigned>(viewport.x + viewport.width) > previous.width ||
        static_cast<unsigned>(viewport.y + viewport.height) > previous.height) return false;
    const auto scale = [](unsigned edge, unsigned to, unsigned from) {
        return static_cast<std::int16_t>(static_cast<std::uint64_t>(edge) * to / from);
    };
    const auto left = scale(viewport.x, next.width, previous.width);
    const auto top = scale(viewport.y, next.height, previous.height);
    const auto right = scale(viewport.x + viewport.width, next.width, previous.width);
    const auto bottom = scale(viewport.y + viewport.height, next.height, previous.height);
    if (right <= left || bottom <= top) return false;
    viewport.x = left; viewport.y = top;
    viewport.width = static_cast<std::int16_t>(right - left);
    viewport.height = static_cast<std::int16_t>(bottom - top);
    viewport.aspectX = static_cast<float>(viewport.height) / viewport.width;
    viewport.aspectY = static_cast<float>(viewport.width) / viewport.height;
    return true;
}
inline unsigned normalizeResolutions(Resolution* modes, unsigned count) noexcept {
    if (!modes || !count) return 0;
    std::sort(modes, modes + count, [](Resolution a, Resolution b) {
        const auto pixelsA = static_cast<std::uint64_t>(a.width) * a.height;
        const auto pixelsB = static_cast<std::uint64_t>(b.width) * b.height;
        if (pixelsA != pixelsB) return pixelsA < pixelsB;
        if (a.width != b.width) return a.width < b.width;
        return a.height < b.height;
    });
    const auto end = std::unique(modes, modes + count, [](Resolution a, Resolution b) {
        return a.width == b.width && a.height == b.height;
    });
    return static_cast<unsigned>(end - modes);
}
// ApplyProjection multiplies tan(half-angle) by (target aspectY * scene aspectX) on one path.
// Divide that factor back out before the 16:9 policy runs. A factor of 1 is a no-op.
inline float undoNativeVerticalFov(float degrees, float factor) noexcept {
    constexpr double radians = 3.14159265358979323846 / 180.0;
    if (!std::isfinite(degrees) || degrees <= 0.f || degrees >= 179.9f ||
        !std::isfinite(factor) || factor < 0.01f || factor > 100.f) return degrees;
    const double tangent = std::tan(degrees * radians * 0.5) / static_cast<double>(factor);
    const double result = 2.0 * std::atan(tangent) / radians;
    return std::isfinite(result) && result > 0.0 && result < 180.0 ? static_cast<float>(result) : degrees;
}
inline float correctVerticalFov(float nativeDegrees, float actualAspect, float referenceAspect,
                                bool nativeConversionApplied, float displayAspect = 0) noexcept {
    constexpr double baseline = 16.0 / 9.0;
    constexpr double radians = 3.14159265358979323846 / 180.0;
    if (!std::isfinite(nativeDegrees) || nativeDegrees <= 0 || nativeDegrees >= 179.9f ||
        !std::isfinite(actualAspect) || actualAspect <= 0 ||
        !std::isfinite(referenceAspect) || referenceAspect <= 0) return nativeDegrees;
    // Undo only ApplyProjection's native Vert- conversion, then recreate its 16:9 view.
    // Wide displays retain that vertical view (Hor+); narrower displays gain vertical space.
    const double nativeFactor = nativeConversionApplied ? actualAspect / referenceAspect : 1.0;
    const double baselineFactor = (std::min)(1.0, baseline / referenceAspect);
    if (!std::isfinite(displayAspect) || displayAspect <= 0) displayAspect = actualAspect;
    const double fit = (std::max)(1.0, baseline / displayAspect);
    const double tangent = std::tan(nativeDegrees * radians * 0.5) * baselineFactor * fit / nativeFactor;
    const double result = 2.0 * std::atan(tangent) / radians;
    return std::isfinite(result) && result > 0 && result < 180 ? static_cast<float>(result) : nativeDegrees;
}
inline float correctProjectionAspect(float nativeAspect, float renderAspect, float displayAspect) noexcept {
    if (!std::isfinite(nativeAspect) || nativeAspect <= 0 || !std::isfinite(renderAspect) || renderAspect <= 0 ||
        !std::isfinite(displayAspect) || displayAspect <= 0) return nativeAspect;
    const float result = nativeAspect * displayAspect / renderAspect;
    return std::isfinite(result) && result > 0 ? result : nativeAspect;
}
struct UiViewport { float x, y, width, height; };
inline UiViewport centreUi(UiViewport v, int screenWidth, int screenHeight, float displayAspect = 0) noexcept {
    // Leave sub-rectangles (including split-screen) and already placed movies alone.
    if (v.x != 0 || v.y != 0 || v.width != 1 || v.height != 1 || screenWidth <= 0 || screenHeight <= 0)
        return v;
    constexpr float aspect = 16.0f / 9.0f;
    const float actual = std::isfinite(displayAspect) && displayAspect > 0 ? displayAspect :
        static_cast<float>(screenWidth) / screenHeight;
    if (actual > aspect + 0.01f) {
        const float width = screenWidth * aspect / actual;
        v.x = (screenWidth - width) * 0.5f; // SetViewport's x/y are pixels; w/h are fractions.
        v.width = width / screenWidth;
    } else if (actual < aspect - 0.01f) {
        const float height = screenHeight * actual / aspect;
        v.y = (screenHeight - height) * 0.5f;
        v.height = height / screenHeight;
    }
    return v;
}
inline long scaleCoordinate(long value, unsigned toSize, unsigned fromSize) noexcept {
    if (!toSize || !fromSize) return value;
    const double scaled = static_cast<double>(value) * toSize / fromSize;
    return static_cast<long>(std::clamp(scaled,
        static_cast<double>((std::numeric_limits<long>::min)()),
        static_cast<double>((std::numeric_limits<long>::max)())));
}
inline const wchar_t* modeName(Mode mode) noexcept {
    switch (mode) {
    case Mode::Windowed: return L"windowed";
    case Mode::Fullscreen: return L"fullscreen";
    default: return L"borderless";
    }
}
}
