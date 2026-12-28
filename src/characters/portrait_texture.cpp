// SPDX-License-Identifier: GPL-3.0-only
#include "characters/portrait_texture.hpp"
extern "C" {
#include "third_party/puff/puff.h"
}
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace crabe::di2 {
namespace {
constexpr std::uint32_t pitchFlag = 0x8, linearSizeFlag = 0x80000;
constexpr std::uint32_t rgbFlag = 0x40, alphaPixelsFlag = 0x1, fourCcFlag = 0x4;
constexpr std::size_t maximumPixels = 16 * 1024 * 1024;
struct Pixel { std::uint8_t b{}, g{}, r{}, a{}; };
struct Image { unsigned width{}, height{}; std::vector<Pixel> pixels; };

[[noreturn]] void invalid(const char* message) { throw std::runtime_error(message); }
std::uint32_t word(std::string_view bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 4) invalid("truncated DDS header");
    std::uint32_t value{};
    for (unsigned i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + i])) << (8 * i);
    return value;
}
void put(std::string& bytes, std::size_t offset, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes[offset + i] = static_cast<char>(value >> (8 * i));
}
std::uint16_t half(const unsigned char* bytes) {
    return static_cast<std::uint16_t>(bytes[0] | (static_cast<unsigned>(bytes[1]) << 8));
}
Pixel color565(std::uint16_t color) {
    const auto b = static_cast<unsigned>(color & 31);
    const auto g = static_cast<unsigned>((color >> 5) & 63);
    const auto r = static_cast<unsigned>((color >> 11) & 31);
    return {static_cast<std::uint8_t>((b << 3) | (b >> 2)),
        static_cast<std::uint8_t>((g << 2) | (g >> 4)),
        static_cast<std::uint8_t>((r << 3) | (r >> 2)), 255};
}
Pixel mix(Pixel first, Pixel second, unsigned firstWeight, unsigned secondWeight, unsigned divisor) {
    return {static_cast<std::uint8_t>((first.b * firstWeight + second.b * secondWeight) / divisor),
        static_cast<std::uint8_t>((first.g * firstWeight + second.g * secondWeight) / divisor),
        static_cast<std::uint8_t>((first.r * firstWeight + second.r * secondWeight) / divisor), 255};
}
std::array<Pixel, 16> decodeBlock(const unsigned char* bytes, unsigned format) {
    const auto* colors = bytes + (format == 1 ? 0 : 8);
    const auto first = half(colors), second = half(colors + 2);
    std::array<Pixel, 4> palette{color565(first), color565(second), {}, {}};
    if (format != 1 || first > second) {
        palette[2] = mix(palette[0], palette[1], 2, 1, 3);
        palette[3] = mix(palette[0], palette[1], 1, 2, 3);
    } else {
        palette[2] = mix(palette[0], palette[1], 1, 1, 2);
        palette[3] = {}; // DXT1's transparent code; RGB must not contribute on resampling.
    }
    std::uint32_t codes{};
    for (unsigned i = 0; i < 4; ++i) codes |= static_cast<std::uint32_t>(colors[4 + i]) << (8 * i);
    std::array<Pixel, 16> result{};
    for (unsigned i = 0; i < 16; ++i) result[i] = palette[(codes >> (2 * i)) & 3];
    if (format == 3) {
        for (unsigned i = 0; i < 16; ++i)
            result[i].a = static_cast<std::uint8_t>(((bytes[i / 2] >> (4 * (i % 2))) & 15) * 17);
    } else if (format == 5) {
        std::array<unsigned, 8> alpha{bytes[0], bytes[1], 0, 0, 0, 0, 0, 0};
        if (alpha[0] > alpha[1]) {
            for (unsigned i = 1; i <= 6; ++i) alpha[i + 1] = ((7 - i) * alpha[0] + i * alpha[1]) / 7;
        } else {
            for (unsigned i = 1; i <= 4; ++i) alpha[i + 1] = ((5 - i) * alpha[0] + i * alpha[1]) / 5;
            alpha[6] = 0; alpha[7] = 255;
        }
        std::uint64_t indices{};
        for (unsigned i = 0; i < 6; ++i) indices |= static_cast<std::uint64_t>(bytes[2 + i]) << (8 * i);
        for (unsigned i = 0; i < 16; ++i)
            result[i].a = static_cast<std::uint8_t>(alpha[static_cast<unsigned>((indices >> (3 * i)) & 7)]);
    }
    return result;
}
Image decode(std::string_view bytes) {
    if (bytes.size() < 128 || bytes.substr(0, 4) != "DDS " || word(bytes, 4) != 124 || word(bytes, 76) != 32)
        invalid("invalid legacy DDS header");
    const auto flags = word(bytes, 8), pixelFlags = word(bytes, 80);
    if ((flags & 0x1007) != 0x1007) invalid("DDS lacks required header flags");
    const auto height = word(bytes, 12), width = word(bytes, 16);
    if (!width || !height || width > 8192 || height > 8192 ||
        static_cast<std::size_t>(width) * height > maximumPixels) invalid("unsupported DDS dimensions");
    if (word(bytes, 24) > 1 || (word(bytes, 112) & 0x20FE00)) invalid("DDS volume/cubemap textures are unsupported");
    unsigned format{}, blockBytes{};
    std::size_t rowBytes{}, required{};
    if (pixelFlags & fourCcFlag) {
        if (pixelFlags & rgbFlag) invalid("ambiguous DDS pixel format");
        const auto fourCc = bytes.substr(84, 4);
        if (fourCc == "DXT1") { format = 1; blockBytes = 8; }
        else if (fourCc == "DXT3") { format = 3; blockBytes = 16; }
        else if (fourCc == "DXT5") { format = 5; blockBytes = 16; }
        else invalid("unsupported DDS compressed format");
        rowBytes = static_cast<std::size_t>((width + 3) / 4) * blockBytes;
        required = rowBytes * ((height + 3) / 4);
        if (flags & pitchFlag) invalid("compressed DDS must not declare an uncompressed row pitch");
        if ((flags & linearSizeFlag) && word(bytes, 20) != required) invalid("invalid DDS compressed linear size");
    } else {
        if ((pixelFlags & (rgbFlag | alphaPixelsFlag)) != (rgbFlag | alphaPixelsFlag) ||
            word(bytes, 88) != 32 || word(bytes, 92) != 0x00FF0000 || word(bytes, 96) != 0x0000FF00 ||
            word(bytes, 100) != 0x000000FF || word(bytes, 104) != 0xFF000000)
            invalid("unsupported DDS format; expected A8R8G8B8");
        rowBytes = static_cast<std::size_t>(width) * 4;
        if (flags & pitchFlag) {
            const auto pitch = word(bytes, 20);
            if (pitch < rowBytes) invalid("DDS row pitch is too small");
            rowBytes = pitch;
        }
        if (rowBytes > (std::numeric_limits<std::size_t>::max)() / height) invalid("DDS row pitch overflows");
        required = rowBytes * height;
    }
    if (required > bytes.size() - 128) invalid("truncated DDS top-level pixels");
    Image image{width, height, std::vector<Pixel>(static_cast<std::size_t>(width) * height)};
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data() + 128);
    if (!format) {
        for (unsigned y = 0; y < height; ++y)
            for (unsigned x = 0; x < width; ++x) {
                const auto* pixel = data + static_cast<std::size_t>(y) * rowBytes + x * 4;
                image.pixels[static_cast<std::size_t>(y) * width + x] = {pixel[0], pixel[1], pixel[2], pixel[3]};
            }
    } else {
        for (unsigned by = 0; by < (height + 3) / 4; ++by)
            for (unsigned bx = 0; bx < (width + 3) / 4; ++bx) {
                const auto block = decodeBlock(data + static_cast<std::size_t>(by) * rowBytes + bx * blockBytes, format);
                for (unsigned y = 0; y < 4 && by * 4 + y < height; ++y)
                    for (unsigned x = 0; x < 4 && bx * 4 + x < width; ++x)
                        image.pixels[static_cast<std::size_t>(by * 4 + y) * width + bx * 4 + x] = block[y * 4 + x];
            }
    }
    return image;
}
unsigned rounded(double value) { return static_cast<unsigned>(std::clamp(std::lround(value), 0L, 255L)); }

// Squared Euclidean distance to the nearest set cell (Felzenszwalb-Huttenlocher, separable).
std::vector<double> distanceField(const std::vector<bool>& set, unsigned size) {
    constexpr double far = 1e20;
    std::vector<double> field(set.size()), f(size), d(size), z(size + 1);
    std::vector<unsigned> v(size);
    for (std::size_t i = 0; i < set.size(); ++i) field[i] = set[i] ? 0 : far;
    const auto pass = [&](auto at) {
        for (unsigned q = 0; q < size; ++q) f[q] = field[at(q)];
        unsigned k = 0; v[0] = 0; z[0] = -far; z[1] = far;
        const auto meet = [&](unsigned q, unsigned p) {
            return ((f[q] + double(q) * q) - (f[p] + double(p) * p)) / (2.0 * q - 2.0 * p);
        };
        for (unsigned q = 1; q < size; ++q) {
            auto s = meet(q, v[k]);
            while (s <= z[k]) { --k; s = meet(q, v[k]); } // z[0] = -far ends the loop at k = 0.
            ++k; v[k] = q; z[k] = s; z[k + 1] = far;
        }
        k = 0;
        for (unsigned q = 0; q < size; ++q) {
            while (z[k + 1] < q) ++k;
            const auto p = v[k];
            d[q] = (double(q) - p) * (double(q) - p) + f[p];
        }
        for (unsigned q = 0; q < size; ++q) field[at(q)] = d[q];
    };
    for (unsigned y = 0; y < size; ++y) pass([&](unsigned x) { return std::size_t(y) * size + x; });
    for (unsigned x = 0; x < size; ++x) pass([&](unsigned y) { return std::size_t(y) * size + x; });
    return field;
}

// Turns a fitted portrait into the portal's "picked" overlay, which the ribbon draws over the
// normal portrait at the same place: a white line just outside the silhouette with a cyan glow
// outside, a lighter glow inside and a fill rising towards the base. Measured on the shipped
// av_mrinc_s/av_ralph_s/av_elastigirl_s textures.
void selectionOutline(std::string& dds, unsigned size) {
    const auto count = std::size_t(size) * size;
    std::vector<bool> inside(count), outside(count);
    unsigned top = size, bottom = 0;
    for (std::size_t i = 0; i < count; ++i) {
        inside[i] = static_cast<unsigned char>(dds[128 + i * 4 + 3]) >= 128;
        outside[i] = !inside[i];
        if (inside[i]) { top = (std::min)(top, unsigned(i / size)); bottom = (std::max)(bottom, unsigned(i / size)); }
    }
    std::fill(dds.begin() + 128, dds.end(), '\0');
    if (top > bottom) return;
    const auto toInside = distanceField(inside, size), toOutside = distanceField(outside, size);
    const double scale = size / 512.0, middle = (top + bottom) / 2.0, half = (std::max)(1.0, (bottom - top) / 2.0);
    for (std::size_t i = 0; i < count; ++i) {
        // Signed distance from the silhouette edge in 512-canvas pixels, positive outside.
        const auto edge = (inside[i] ? -(std::sqrt(toOutside[i]) - 0.5) : std::sqrt(toInside[i]) - 0.5) / scale;
        double alpha{}, red{}, green{}, blue{};
        if (edge > 3) {
            alpha = 156 * std::exp(-(edge - 3) / 4.3) / 255;
            red = 0; green = 198; blue = 255;
        } else if (edge < 0) {
            const auto depth = -edge;
            const auto glow = depth < 18 ? 190 * std::exp(-depth / 6) / 255 : 0.0;
            const auto rise = std::clamp((double(i / size) - middle) / half, 0.0, 1.0);
            const auto fill = 100 * std::pow(rise, 1.5) / 255;
            alpha = (std::max)(glow, fill);
            if (alpha > 0) {
                const auto w = glow / (glow + fill);
                red = w * 104 + (1 - w) * (rise * 115);
                green = w * 210 + (1 - w) * (200 + rise * 31);
                blue = 255;
            }
        }
        // The 3px white line from the edge outwards, antialiased on both sides.
        const auto line = std::clamp(2.0 - std::abs(edge - 1.5), 0.0, 1.0);
        const auto outAlpha = line + alpha * (1 - line);
        if (outAlpha <= 0) continue;
        const auto mix = [&](double under, double white) { return (white * line + under * alpha * (1 - line)) / outAlpha; };
        const auto at = 128 + i * 4;
        dds[at] = static_cast<char>(rounded(mix(blue, 255)));
        dds[at + 1] = static_cast<char>(rounded(mix(green, 253)));
        dds[at + 2] = static_cast<char>(rounded(mix(red, 250)));
        dds[at + 3] = static_cast<char>(rounded(outAlpha * 254));
    }
}
}

namespace {
// Picture area and baseline as fractions of the canvas.
struct Frame { double width, height, bottom; };
std::string fit(std::string_view dds, unsigned size, const Frame& frame) {
    if (!size || size > 4096) invalid("portal portrait size must be 1..4096");
    const auto image = decode(dds);
    std::string result(128 + static_cast<std::size_t>(size) * size * 4, '\0');
    result.replace(0, 4, "DDS "); put(result, 4, 124); put(result, 8, 0x100F);
    put(result, 12, size); put(result, 16, size); put(result, 20, size * 4); put(result, 28, 1);
    put(result, 76, 32); put(result, 80, rgbFlag | alphaPixelsFlag); put(result, 88, 32);
    put(result, 92, 0x00FF0000); put(result, 96, 0x0000FF00); put(result, 100, 0x000000FF);
    put(result, 104, 0xFF000000); put(result, 108, 0x1000);
    unsigned minX = image.width, minY = image.height, maxX{}, maxY{};
    bool visible{};
    for (unsigned y = 0; y < image.height; ++y)
        for (unsigned x = 0; x < image.width; ++x)
            if (image.pixels[static_cast<std::size_t>(y) * image.width + x].a) {
                minX = (std::min)(minX, x); minY = (std::min)(minY, y);
                maxX = (std::max)(maxX, x); maxY = (std::max)(maxY, y); visible = true;
            }
    if (!visible) return result;
    const auto maxWidth = frame.width * size, maxHeight = frame.height * size;
    const auto sourceWidth = static_cast<double>(maxX - minX + 1), sourceHeight = static_cast<double>(maxY - minY + 1);
    const auto scale = (std::min)(maxWidth / sourceWidth, maxHeight / sourceHeight);
    const auto width = sourceWidth * scale, height = sourceHeight * scale;
    const auto left = (size - width) / 2, right = left + width;
    const auto bottom = frame.bottom * size, top = bottom - height;
    // Coverage handles fractional destination edges. Sampling clamps to the source
    // bounds, while alpha-weighted interpolation excludes RGB in transparent pixels.
    const auto firstX = static_cast<unsigned>((std::max)(0.0, std::floor(left)));
    const auto firstY = static_cast<unsigned>((std::max)(0.0, std::floor(top)));
    const auto endX = static_cast<unsigned>((std::min)(static_cast<double>(size), std::ceil(right)));
    const auto endY = static_cast<unsigned>((std::min)(static_cast<double>(size), std::ceil(bottom)));
    for (unsigned y = firstY; y < endY; ++y) {
        const auto coverageY = (std::min)(y + 1.0, bottom) - (std::max)(static_cast<double>(y), top);
        const auto sy = std::clamp((y + 0.5 - top) / scale - 0.5 + minY, static_cast<double>(minY), static_cast<double>(maxY));
        const auto y0 = static_cast<unsigned>(sy), y1 = (std::min)(y0 + 1, maxY);
        const auto fy = sy - y0;
        for (unsigned x = firstX; x < endX; ++x) {
            const auto coverageX = (std::min)(x + 1.0, right) - (std::max)(static_cast<double>(x), left);
            const auto sx = std::clamp((x + 0.5 - left) / scale - 0.5 + minX, static_cast<double>(minX), static_cast<double>(maxX));
            const auto x0 = static_cast<unsigned>(sx), x1 = (std::min)(x0 + 1, maxX);
            const auto fx = sx - x0;
            const std::array<Pixel, 4> samples{image.pixels[static_cast<std::size_t>(y0) * image.width + x0],
                image.pixels[static_cast<std::size_t>(y0) * image.width + x1],
                image.pixels[static_cast<std::size_t>(y1) * image.width + x0],
                image.pixels[static_cast<std::size_t>(y1) * image.width + x1]};
            const std::array<double, 4> weights{(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
            double alpha{}, blue{}, green{}, red{};
            for (unsigned i = 0; i < samples.size(); ++i) {
                const auto weight = weights[i] * samples[i].a;
                alpha += weight; blue += weight * samples[i].b;
                green += weight * samples[i].g; red += weight * samples[i].r;
            }
            const auto outAlpha = rounded(alpha * coverageX * coverageY);
            if (!outAlpha || alpha <= 0) continue;
            const auto at = 128 + (static_cast<std::size_t>(y) * size + x) * 4;
            result[at] = static_cast<char>(rounded(blue / alpha));
            result[at + 1] = static_cast<char>(rounded(green / alpha));
            result[at + 2] = static_cast<char>(rounded(red / alpha));
            result[at + 3] = static_cast<char>(outAlpha);
        }
    }
    return result;
}
}

std::string pngToDds(std::string_view png) {
    const auto big = [&](std::size_t at) {
        if (at > png.size() || png.size() - at < 4) invalid("the PNG file is cut off");
        std::uint32_t value{};
        for (unsigned i = 0; i < 4; ++i) value = value << 8 | static_cast<unsigned char>(png[at + i]);
        return value;
    };
    if (png.size() < 33 || png.substr(0, 8) != std::string_view("\x89PNG\r\n\x1a\n", 8) || png.substr(12, 4) != "IHDR") invalid("invalid PNG file");
    const std::size_t width = big(16), height = big(20);
    const unsigned depth = static_cast<unsigned char>(png[24]), type = static_cast<unsigned char>(png[25]);
    if (!width || !height || width > 4096 || height > 4096) invalid("PNG pictures can be up to 4096 pixels wide and high");
    if (png[28]) invalid("save the PNG without interlacing");
    const unsigned channels = type == 0 || type == 3 ? 1 : type == 2 ? 3 : type == 4 ? 2 : type == 6 ? 4 : 0;
    if (!channels || !(depth == 8 || (depth == 16 && type != 3) || ((depth == 1 || depth == 2 || depth == 4) && channels == 1))) invalid("unsupported PNG pixel format");
    std::string packed;
    std::string_view palette, clear;
    bool ended{};
    for (std::size_t at = 8; at + 12 <= png.size() && !ended;) {
        const std::size_t size = big(at);
        if (size > png.size() - at - 12) invalid("the PNG file is cut off");
        const auto name = png.substr(at + 4, 4), data = png.substr(at + 8, size);
        if (name == "IDAT") packed += data;
        else if (name == "PLTE") palette = data;
        else if (name == "tRNS") clear = data;
        ended = name == "IEND";
        at += size + 12;
    }
    const std::size_t bits = channels * depth, step = (std::max)(std::size_t(1), bits / 8), row = (width * bits + 7) / 8;
    if (packed.size() < 6) invalid("the PNG file has no picture data");
    std::vector<unsigned char> raw((row + 1) * height);
    unsigned long produced = static_cast<unsigned long>(raw.size()), consumed = static_cast<unsigned long>(packed.size() - 2);
    if (puff(raw.data(), &produced, reinterpret_cast<const unsigned char*>(packed.data()) + 2, &consumed) != 0 || produced != raw.size()) invalid("damaged PNG picture data");
    std::string dds(128 + width * height * 4, '\0');
    dds.replace(0, 4, "DDS "); put(dds, 4, 124); put(dds, 8, 0x100F);
    put(dds, 12, static_cast<std::uint32_t>(height)); put(dds, 16, static_cast<std::uint32_t>(width)); put(dds, 20, static_cast<std::uint32_t>(width * 4)); put(dds, 28, 1);
    put(dds, 76, 32); put(dds, 80, rgbFlag | alphaPixelsFlag); put(dds, 88, 32);
    put(dds, 92, 0x00FF0000); put(dds, 96, 0x0000FF00); put(dds, 100, 0x000000FF); put(dds, 104, 0xFF000000); put(dds, 108, 0x1000);
    for (std::size_t y = 0; y < height; ++y) {
        auto* line = raw.data() + y * (row + 1) + 1;
        const auto* above = y ? line - (row + 1) : nullptr;
        const unsigned filter = line[-1];
        if (filter > 4) invalid("damaged PNG picture data");
        for (std::size_t i = 0; i < row; ++i) {
            const int a = i >= step ? line[i - step] : 0, b = above ? above[i] : 0, c = above && i >= step ? above[i - step] : 0;
            int guess = filter == 1 ? a : filter == 2 ? b : filter == 3 ? (a + b) / 2 : 0;
            if (filter == 4) {
                const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                guess = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            }
            line[i] = static_cast<unsigned char>(line[i] + guess);
        }
        for (std::size_t x = 0; x < width; ++x) {
            const auto sample = [&](unsigned channel) -> unsigned {
                if (depth >= 8) return line[x * step + channel * (depth / 8)];
                return (line[x * depth / 8] >> (8 - depth - x * depth % 8)) & ((1u << depth) - 1);
            };
            unsigned r{}, g{}, b{}, a = 255;
            if (type == 3) {
                const std::size_t index = sample(0);
                if (index * 3 + 3 > palette.size()) invalid("damaged PNG palette");
                r = static_cast<unsigned char>(palette[index * 3]); g = static_cast<unsigned char>(palette[index * 3 + 1]); b = static_cast<unsigned char>(palette[index * 3 + 2]);
                if (index < clear.size()) a = static_cast<unsigned char>(clear[index]);
            } else if (channels <= 2) {
                r = g = b = depth < 8 ? sample(0) * 255 / ((1u << depth) - 1) : sample(0);
                if (channels == 2) a = sample(1);
            } else {
                r = sample(0); g = sample(1); b = sample(2);
                if (channels == 4) a = sample(3);
            }
            const auto at = 128 + (y * width + x) * 4;
            dds[at] = static_cast<char>(b); dds[at + 1] = static_cast<char>(g); dds[at + 2] = static_cast<char>(r); dds[at + 3] = static_cast<char>(a);
        }
    }
    return dds;
}

std::string makePortalPortrait(std::string_view dds, unsigned size, bool selected) {
    auto result = fit(dds, size, {360.0 / 512, 370.0 / 512, 500.0 / 512});
    if (selected) selectionOutline(result, size);
    return result;
}

std::string makeHudIcon(std::string_view dds) { return fit(dds, 128, {108.0 / 128, 108.0 / 128, 120.0 / 128}); }
}
