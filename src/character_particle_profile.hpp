// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace crabe::di2 {
struct CharacterParticleProfile {
    using Load = void*(__cdecl*)(const char*, unsigned);
    using Import = bool(__cdecl*)(void*, unsigned, void*);
    using Unload = void(__cdecl*)(void*);
    using Find = void*(__thiscall*)(void*, unsigned);
    static constexpr unsigned load = 0x2B7480, import = 0x2B6F50, unload = 0x2A80B0, find = 0x2ABC80;
    static constexpr unsigned worldLoadReturn = 0xCC9969, unloadAllReturn = 0x2A81A1;
    static constexpr unsigned threadGlobal = 0x1643CA8, curvesGlobal = 0x1643CAC, curveLimit = 30000;
    static constexpr unsigned database = 0x28, criticalSection = 0x204;
    static constexpr unsigned maps[] = {0x80, 0xB8, 0xF0, 0x48, 0x10};
    struct Pattern { unsigned rva; const char* bytes; };
    static constexpr Pattern patterns[] = {
        {load, "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 10"},
        {import, "8B 0D ?? ?? ?? ?? 83 EC 10 53 55 81 C1 04 02 00 00 E8"},
        {unload, "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 A1"},
        {0x29DB30, "8B 44 24 04 8B 4C 24 08 8D 44 08 E8 BA 23 01 00 00"},
        {0x29DB49, "33 C9 66 83 78 02 2B 0F 95 C1"},
        {0x29F376, "0F B7 35 ?? ?? ?? ?? 57 8D 3C 30 81 FF 30 75 00 00"},
        {0x2B6F97, "0F B7 4B 0C 8B 53 08 56 57 51 03 D5 52 E8"},
        {0x2B70EE, "52 6A 06 56 E8"},
        {0x2B718F, "8B 54 24 10 0F B6 86 0D 01 00 00 52 50 8D 8E 10 01 00 00 51 E8"},
        {0x2B7041, "0F B6 4E 30 50 51 8D 56 3C 52 E8"},
        {0x2AE3D4, "50 83 E9 80 E8"},
        {0x2AE414, "50 81 C1 B8 00 00 00 E8"},
        {0x2AE434, "50 81 C1 F0 00 00 00 E8"},
        {0x2AE454, "50 83 C1 48 E8"},
        {0x2AE3F4, "50 83 C1 10 E8"},
        {find, "83 EC 08 8D 44 24 0C 50 8D 54 24 04 52 8B 54 24 14"},
        {0x2B335A, "8B 46 0C 39 44 24 3C 77 7D 3B 44 24 40 73 77"},
        {0x2A8160, "8B 44 24 04 85 C0 74 09 89 44 24 04 E9"},
        {0x2A8150, "C3"},
        {0xCDA0, "51 FF 15 ?? ?? ?? ?? C3"},
        {0xCDB0, "51 FF 15 ?? ?? ?? ?? C3"},
    };
    struct Call { unsigned site, target; };
    static constexpr Call calls[] = {
        {0xCC9964, load}, {0xCC9EDA, 0x2A8160},
        {0x2B75AD, 0x2B7390}, {0x2B7441, 0x2B7270}, {0x2B72AC, import},
        {0x2B6F70, 0x29DB30}, {0x2B6FA4, 0x29F370},
        {0x2B70F2, 0x29DB60}, {0x2B71A3, 0x29DB60}, {0x2B704B, 0x29DB60},
        {0x2AE3D8, find}, {0x2AE41B, find}, {0x2AE43B, find}, {0x2AE458, find}, {0x2AE3F8, find},
        {0x2A8104, 0x2A2FB0}, {0x2A812B, 0x2A3020}, {0x2A819C, unload},
        {0x2B6F61, 0xCDA0}, {0x2B7237, 0xCDB0},
    };
};

// DI2 PC particledata v43. Directories are right-aligned before the 24-byte
// footer. Filtering never moves recipes: native deferred release uses their
// original buffer address range. This format differs from DI1 v12.
struct CharacterParticleDirectory {
    const unsigned char* data{};
    std::size_t footer{}, begin[5]{};
    std::uint16_t count[5]{}, curves{};
    std::uint32_t bodyEnd{}, envelopes{};
    static constexpr std::size_t stride[] = {16, 8, 8, 12, 8};
    template<class T> static T read(const unsigned char* p) noexcept {
        T value{}; std::memcpy(&value, p, sizeof(value)); return value;
    }
    const unsigned char* row(unsigned kind, unsigned index) const noexcept {
        return data + begin[kind] + index * stride[kind];
    }
    bool parse(const void* source, std::size_t size) noexcept {
        *this = {};
        if (!source || size < 24 || size > (64u << 20)) return false;
        data = static_cast<const unsigned char*>(source); footer = size - 24;
        const auto* end = data + footer;
        if (read<std::uint16_t>(end) != 0x123 || read<std::uint16_t>(end + 2) != 43) return false;
        bodyEnd = read<std::uint32_t>(end + 4); envelopes = read<std::uint32_t>(end + 8);
        curves = read<std::uint16_t>(end + 12);
        std::size_t bytes = 0;
        for (unsigned kind = 0; kind < 5; ++kind) {
            count[kind] = read<std::uint16_t>(end + 14 + kind * 2);
            bytes += count[kind] * stride[kind];
        }
        if (bytes > footer || bodyEnd > envelopes || envelopes > footer - bytes ||
            curves * std::size_t(8) > footer - bytes - envelopes) return false;
        std::size_t position = footer - bytes;
        for (unsigned kind = 0; kind < 5; ++kind) {
            begin[kind] = position;
            for (unsigned i = 0; i < count[kind]; ++i)
                if (read<std::uint32_t>(data + position + i * stride[kind]) >= bodyEnd) return false;
            position += count[kind] * stride[kind];
        }
        return true;
    }
    bool curveRange(unsigned kind, unsigned offset, unsigned& start, unsigned& references) const noexcept {
        start = kind == 0 ? 0x110 : kind == 3 ? 0x3C : 0;
        if (offset > bodyEnd || start > bodyEnd - offset) return false;
        references = kind == 0 ? data[offset + 0x10D] : kind == 3 ? data[offset + 0x30] : 6;
        return references * 2u <= bodyEnd - offset - start;
    }
};

// Work on a private copy until both filtering and all curve references validate;
// failed supplemental imports leave the engine buffer untouched.
template<class Keep> bool prepareCharacterParticleDirectory(void* source, std::size_t size, Keep keep) {
    CharacterParticleDirectory view;
    if (!view.parse(source, size) || view.curves >= CharacterParticleProfile::curveLimit) return false;
    std::array<std::uint16_t, CharacterParticleProfile::curveLimit> mapping;
    mapping.fill(0xFFFF);
    for (unsigned kind : {0u, 2u, 3u})
        for (unsigned i = 0; i < view.count[kind]; ++i) {
            const auto* row = view.row(kind, i);
            const auto offset = view.read<unsigned>(row);
            if (!keep(kind, view.read<unsigned>(row + 4), offset, row)) continue;
            unsigned start{}, references{};
            if (!view.curveRange(kind, offset, start, references)) return false;
            for (unsigned j = 0; j < references; ++j) {
                const auto id = view.read<std::uint16_t>(view.data + offset + start + j * 2);
                if (id == 0xFFFF) continue;
                if (id >= view.curves) return false;
                mapping[id] = 0;
            }
        }
    std::uint16_t retained = 0;
    for (unsigned i = 0; i < view.curves; ++i) if (!mapping[i]) mapping[i] = retained++;
    auto* output = static_cast<unsigned char*>(source);
    // Patch unique retained recipes once, even if aliases share an offset.
    for (unsigned kind : {0u, 2u, 3u})
        for (unsigned i = 0; i < view.count[kind]; ++i) {
            const auto* row = view.row(kind, i);
            const auto offset = view.read<unsigned>(row);
            if (!keep(kind, view.read<unsigned>(row + 4), offset, row)) continue;
            bool duplicate = false;
            for (unsigned j = 0; j < i; ++j) {
                const auto* previous = view.row(kind, j);
                if (view.read<unsigned>(previous) == offset && keep(kind, view.read<unsigned>(previous + 4), offset, previous)) {
                    duplicate = true; break;
                }
            }
            if (duplicate) continue;
            unsigned start{}, references{};
            view.curveRange(kind, offset, start, references);
            for (unsigned j = 0; j < references; ++j) {
                auto* reference = output + offset + start + j * 2;
                const auto id = view.read<std::uint16_t>(reference);
                if (id != 0xFFFF) std::memcpy(reference, &mapping[id], 2);
            }
        }
    for (unsigned i = 0; i < view.curves; ++i) if (mapping[i] != 0xFFFF)
        std::memmove(output + view.envelopes + mapping[i] * 8, output + view.envelopes + i * 8, 8);
    std::size_t destination = view.footer;
    std::uint16_t counts[5]{};
    for (int kind = 4; kind >= 0; --kind)
        for (unsigned i = view.count[kind]; i > 0; --i) {
            const auto* row = view.row(kind, i - 1);
            if (!keep(kind, view.read<unsigned>(row + 4), view.read<unsigned>(row), row)) continue;
            destination -= view.stride[kind];
            std::memmove(output + destination, row, view.stride[kind]);
            ++counts[kind];
        }
    std::memcpy(output + view.footer + 12, &retained, 2);
    std::memcpy(output + view.footer + 14, counts, sizeof(counts));
    return true;
}
}
