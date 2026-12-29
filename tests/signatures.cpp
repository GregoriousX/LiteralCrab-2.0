// SPDX-License-Identifier: GPL-3.0-only
// Reads DisneyInfinity2.exe from disk and checks the measured code bytes.
// It does not load the executable.
#include "engine_profile.hpp"
#include "mod_profile.hpp"
#include "toybox_profile.hpp"
#include "character_profile.hpp"
#include "character_tool_profile.hpp"
#include "character_particle_profile.hpp"
#include "character_combat_trace_profile.hpp"
#include "custom_audio_profile.hpp"
#include "characters/text_lookup_profile.hpp"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {
    using crabe::di2::GameProfile;
    int checks{};
    void check(bool ok, const char* message) {
        ++checks;
        if (!ok) {
            std::fprintf(stderr, "FAIL: %s\n", message);
            std::exit(1);
        }
    }
    std::uint32_t read32(const std::vector<std::uint8_t>& file, std::size_t offset) {
        check(offset + 4 <= file.size(), "read stays inside the executable");
        std::uint32_t value{};
        std::memcpy(&value, file.data() + offset, 4);
        return value;
    }
    std::uint16_t read16(const std::vector<std::uint8_t>& file, std::size_t offset) {
        check(offset + 2 <= file.size(), "read stays inside the executable");
        std::uint16_t value{};
        std::memcpy(&value, file.data() + offset, 2);
        return value;
    }
    struct Section { std::uint32_t virtualAddress, virtualSize, rawPointer, rawSize; };
    std::size_t fileOffset(const std::vector<Section>& sections, std::uint32_t rva) {
        for (const auto& section : sections) {
            const auto span = section.virtualSize > section.rawSize ? section.virtualSize : section.rawSize;
            if (rva >= section.virtualAddress && rva < section.virtualAddress + span) {
                check(rva - section.virtualAddress < section.rawSize, "RVA has file bytes");
                return static_cast<std::size_t>(section.rawPointer + (rva - section.virtualAddress));
            }
        }
        check(false, "RVA belongs to a section");
        return 0;
    }
    bool matches(const std::vector<std::uint8_t>& file, std::size_t offset, const char* pattern) {
        for (std::size_t index = 0;; ++index) {
            while (*pattern == ' ') ++pattern;
            if (!*pattern) return true;
            if (offset + index >= file.size()) return false;
            if (pattern[0] == '?' && pattern[1] == '?') { pattern += 2; continue; }
            char* next{};
            const auto expected = std::strtoul(pattern, &next, 16);
            if (next == pattern || expected > 0xFF || file[offset + index] != expected) return false;
            pattern = next;
        }
    }
    void expectPattern(const std::vector<std::uint8_t>& file, const std::vector<Section>& sections,
                       std::uint32_t rva, const char* pattern, const char* name) {
        check(matches(file, fileOffset(sections, rva), pattern), name);
    }
    void expectCall(const std::vector<std::uint8_t>& file, const std::vector<Section>& sections,
                    std::uint32_t site, std::uint32_t target, const char* name) {
        const auto offset = fileOffset(sections, site);
        check(offset + 5 <= file.size() && file[offset] == 0xE8, name);
        std::int32_t relative{};
        std::memcpy(&relative, file.data() + offset + 1, 4);
        check(static_cast<std::uint32_t>(site + 5 + relative) == target, name);
    }
}

int main() {
    const char* path = std::getenv("DI2_EXE");
    if (!path || !path[0]) path = "DisneyInfinity2.exe";
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        std::printf("SKIP: DisneyInfinity2.exe is not available (%s)\n", path);
        return 0;
    }
    std::vector<std::uint8_t> file(std::istreambuf_iterator<char>(input), {});
    check(file.size() > 0x200 && file[0] == 'M' && file[1] == 'Z', "DOS header");
    const auto pe = read32(file, 0x3C);
    check(pe + 0xF8 < file.size() && file[pe] == 'P' && file[pe + 1] == 'E', "PE header");
    check(read16(file, pe + 4) == 0x14C, "x86 machine");
    check(read32(file, pe + 8) == GameProfile::timeDateStamp, "Gold Edition time stamp");
    check(read16(file, pe + 24) == 0x10B, "PE32 optional header");
    check(read32(file, pe + 24 + 56) == GameProfile::sizeOfImage, "image size");
    const auto imageBase = read32(file, pe + 24 + 28);
    using crabe::di2::ToyBoxProfile;
    const auto sectionCount = read16(file, pe + 6);
    const auto optionalSize = read16(file, pe + 20);
    std::vector<Section> sections(sectionCount);
    for (unsigned index = 0; index < sectionCount; ++index) {
        const auto offset = pe + 24 + optionalSize + index * 40;
        sections[index] = {read32(file, offset + 12), read32(file, offset + 8), read32(file, offset + 20), read32(file, offset + 16)};
    }
    expectPattern(file, sections, GameProfile::supportedRva, GameProfile::supportedPattern, "resolution whitelist");
    expectPattern(file, sections, GameProfile::controllerSearchRva, GameProfile::controllerSearchPattern, "DirectInput controller search");
    check(read32(file, fileOffset(sections, GameProfile::controllerCallbackOperandRva)) == imageBase + GameProfile::controllerCallbackRva,
        "controller search callback");
    check(GameProfile::controllerBranchRva + 2 + file[fileOffset(sections, GameProfile::controllerBranchRva + 1)] ==
        GameProfile::controllerSearchRva + 35, "failed DirectInput branch lands after the search");
    expectPattern(file, sections, ToyBoxProfile::slotFormatter, ToyBoxProfile::slotFormatterPattern,
        "DI2 world-slot zero maps to letter A");
    expectPattern(file, sections, ToyBoxProfile::setLimit, ToyBoxProfile::setLimitPattern, "DI2 CSaveGame TotalSets ToyBox branch");
    expectCall(file, sections, ToyBoxProfile::setLimitCaller,ToyBoxProfile::totalSets,"set header loader calls TotalSets");
    expectPattern(file, sections, ToyBoxProfile::setPrefix,ToyBoxProfile::setPrefixPattern,"native set headers use EH prefix");
    expectPattern(file, sections, ToyBoxProfile::versionWriter, ToyBoxProfile::versionPattern, "DI2 writes Toy Box version 95");
    expectPattern(file, sections, ToyBoxProfile::directoryReader, ToyBoxProfile::directoryPattern, "native save listing uses FindFirstFileA");
    expectPattern(file, sections, ToyBoxProfile::ugcHeaderReader, ToyBoxProfile::ugcPattern, "native loader accepts legacy UGC header");
    expectPattern(file, sections, ToyBoxProfile::legacyReader, ToyBoxProfile::legacyPattern, "DI2 has DI1 version 31 migration path");
    expectPattern(file, sections, GameProfile::resolutionListRva, GameProfile::resolutionListPattern, "resolution list builder layout");
    expectCall(file, sections, GameProfile::resolutionListCaller, GameProfile::resolutionListRva, "resolution list builder caller");
    expectPattern(file, sections, GameProfile::containsRva, GameProfile::containsPattern, "resolution membership");
    expectPattern(file, sections, GameProfile::targetRva, GameProfile::targetPattern, "render-target getter");
    expectPattern(file, sections, GameProfile::createDefaultTargetRva, GameProfile::createDefaultTargetPattern, "default framebuffer creator ABI");
    expectPattern(file, sections, GameProfile::textureStoresRva, GameProfile::textureStoresPattern, "framebuffer texture and GPU pointer layout");
    expectPattern(file, sections, GameProfile::textureRecordRva, GameProfile::textureRecordPattern, "texture restore record layout");
    expectPattern(file, sections, GameProfile::criticalEnterRva, GameProfile::criticalPattern, "texture database lock");
    expectPattern(file, sections, GameProfile::criticalLeaveRva, GameProfile::criticalPattern, "texture database unlock");
    expectPattern(file, sections, GameProfile::mainTextureDescriptionRva, GameProfile::mainTextureDescriptionPattern, "native scene texture dimensions");
    expectPattern(file, sections, GameProfile::updateSplitScreensRva, GameProfile::updateSplitScreensPattern, "native scene submission viewports");
    expectPattern(file, sections, GameProfile::sceneTemplateComparison, GameProfile::sceneTemplateComparisonPattern, "scene default target comparison");
    expectPattern(file, sections, GameProfile::hudTemplateComparison, GameProfile::hudTemplateComparisonPattern, "HUD scene depth target comparison");
    expectCall(file, sections, GameProfile::sceneTemplateComparison, GameProfile::targetRva, "scene default target reference");
    expectCall(file, sections, GameProfile::hudTemplateComparison, GameProfile::targetRva, "HUD default target reference");
    expectPattern(file, sections, GameProfile::sceneCacheLookupRva, GameProfile::sceneCacheLookupPattern, "scene cache count and array layout");
    expectPattern(file, sections, GameProfile::sceneCacheStrideRva, GameProfile::sceneCacheStridePattern, "scene cache entry stride");
    expectCall(file, sections, 0x6D51D6, 0x6D3AE0, "native scene texture and material allocator");
    check(read32(file, fileOffset(sections, GameProfile::mainTextureDescriptionRva + 2)) == imageBase + 0x15AE0DC, "scene texture descriptor context");
    check(read32(file, fileOffset(sections, GameProfile::updateSplitScreensRva + 6)) == imageBase + GameProfile::splitScreenCountRva, "scene screen count location");
    check(read32(file, fileOffset(sections, GameProfile::updateSplitScreensRva + 19)) == imageBase + GameProfile::splitScreensRva, "scene viewport array location");
    check(read32(file, fileOffset(sections, 0x6D5117)) == imageBase + GameProfile::sceneEnvironmentRva, "scene environment pointer location");
    expectCall(file, sections, 0xC475F, 0xBE360, "first colour buffer allocation");
    expectCall(file, sections, 0xC476C, 0xBE360, "second colour buffer allocation");
    expectCall(file, sections, 0xC4781, 0xBE360, "depth buffer allocation");
    expectCall(file, sections, 0xC47B8, 0xB3730, "default target viewport rebuild");
    expectPattern(file, sections, GameProfile::viewportRva, GameProfile::viewportPattern, "menu viewport");
    expectPattern(file, sections, GameProfile::fovRva, GameProfile::setterPattern, "field-of-view setter");
    expectPattern(file, sections, GameProfile::aspectRva, GameProfile::setterPattern, "aspect setter");
    expectPattern(file, sections, GameProfile::aspectCall, GameProfile::applyPattern, "projection apply site");
    expectCall(file, sections, GameProfile::supportedCaller, GameProfile::supportedRva, "whitelist caller");
    expectCall(file, sections, GameProfile::containsCallerA, GameProfile::containsRva, "membership caller A");
    expectCall(file, sections, GameProfile::containsCallerB, GameProfile::containsRva, "membership caller B");
    expectCall(file, sections, GameProfile::aspectCall, GameProfile::aspectRva, "aspect call");
    expectCall(file, sections, GameProfile::targetCall, GameProfile::targetRva, "projection target call");
    expectCall(file, sections, GameProfile::fovConvertedCall, GameProfile::fovRva, "converted field-of-view call");
    expectCall(file, sections, GameProfile::fovPlainCall, GameProfile::fovRva, "plain field-of-view call");
    expectCall(file, sections, GameProfile::viewportTargetCallA, GameProfile::targetRva, "viewport target call A");
    expectCall(file, sections, GameProfile::viewportTargetCallB, GameProfile::targetRva, "viewport target call B");
    expectPattern(file, sections, GameProfile::setGammaRva, GameProfile::setGammaPattern, "brightness slider writer");
    expectPattern(file, sections, GameProfile::applyGammaRva, GameProfile::applyGammaPattern, "brightness curve apply");
    expectPattern(file, sections, GameProfile::setGammaTableRva + GameProfile::tableStore, GameProfile::gammaTableStore, "curve table store");
    expectCall(file, sections, GameProfile::setGammaRva + GameProfile::setGammaCall, GameProfile::applyGammaRva, "slider writer calls apply");
    expectCall(file, sections, GameProfile::applyGammaRva + GameProfile::applyTableCall, GameProfile::setGammaTableRva, "apply fills the curve table");
    const auto settingsA = read32(file, fileOffset(sections, GameProfile::setGammaRva + GameProfile::settingsImmediate));
    const auto settingsB = read32(file, fileOffset(sections, GameProfile::setGammaRva + GameProfile::settingsImmediateRepeat));
    const auto realm = read32(file, fileOffset(sections, GameProfile::applyGammaRva + GameProfile::realmImmediate));
    const auto curve = read32(file, fileOffset(sections, GameProfile::setGammaTableRva + GameProfile::tableImmediate));
    check(settingsA == settingsB && settingsA == imageBase + 0x16B4900, "brightness slider object");
    check(realm == imageBase + 0x164599C, "brightness realm pointer");
    check(curve == imageBase + 0x15ADF18, "brightness curve table");
    const auto dirtySite = fileOffset(sections, GameProfile::applyGammaRva + GameProfile::dirtyJump);
    check(dirtySite + 5 <= file.size() && file[dirtySite] == 0xE9, "brightness rebuild jump");
    std::int32_t dirtyRelative{};
    std::memcpy(&dirtyRelative, file.data() + dirtySite + 1, 4);
    check(static_cast<std::uint32_t>(GameProfile::applyGammaRva + GameProfile::dirtyJump + 5 + dirtyRelative) == GameProfile::dirtyGammaRva,
          "brightness rebuild target");
    auto expectFloat = [&](std::uint32_t rva, float expected, const char* name) {
        float value{};
        std::memcpy(&value, file.data() + fileOffset(sections, rva), 4);
        check(value == expected, name);
    };
    expectFloat(0x119F684, 1.0f, "brightness clamp is 1");
    expectFloat(0x11C08D0, 1.2f, "brightness curve scale is 1.2");
    expectFloat(0x11C17D4, 0.4f, "brightness curve floor is 0.4");
    expectPattern(file, sections, GameProfile::hostWaitRva, GameProfile::hostWaitPattern, "host wait and timeout fallback");
    expectCall(file, sections, GameProfile::hostWaitRva, 0xC6D2E0, "host game before setting deadline");
    expectCall(file, sections, GameProfile::hostTimeoutRva - 6, 0xD1C0, "host deadline reads millisecond clock");
    expectCall(file, sections, GameProfile::hostTimeoutRva + 12, 0xD1C0, "host wait checks the same clock");
    const auto timeout = fileOffset(sections, GameProfile::hostTimeoutRva);
    check(file[timeout - 1] == 0x05 && read32(file, timeout) == 20000, "host timeout is the ADD immediate");
    check(GameProfile::shortHostTimeoutMs == 1000, "short host timeout is one second");
    expectPattern(file, sections, GameProfile::logoRva, GameProfile::logoPrologue, "logo function prologue");
    expectPattern(file, sections, GameProfile::logoLoopRva, GameProfile::logoLoopPattern, "logo movie loop");
    expectCall(file, sections, GameProfile::logoCaller, GameProfile::logoRva, "startup calls the logo list");
    check(GameProfile::logoIncRva == GameProfile::logoLoopRva + 2 + 0x5A, "logo skip lands on the loop increment");
    check(read32(file, fileOffset(sections, GameProfile::logoLoopRva + GameProfile::logoNameDis)) == imageBase + 0x12FF8B8, "Disney logo name");
    check(read32(file, fileOffset(sections, GameProfile::logoLoopRva + GameProfile::logoNameStudio)) == imageBase + 0x12FF8A8, "studio logo name");
    check(read32(file, fileOffset(sections, GameProfile::logoLoopRva + GameProfile::logoNameAvalanche)) == imageBase + 0x12FF89C, "Avalanche logo name");
    const auto getterSlot = read32(file, fileOffset(sections, GameProfile::targetRva + 1));
    const auto applySlot = read32(file, fileOffset(sections, GameProfile::aspectCall + 12));
    check(getterSlot == applySlot && getterSlot == imageBase + 0x15AE0DC, "render context is shared by the getter and ApplyProjection");
    check(read32(file, fileOffset(sections, 0x148170C)) == 9, "static resolution table has nine modes");
    expectPattern(file, sections, GameProfile::cameraGetRva, GameProfile::cameraGetPattern, "camera return getter");
    expectPattern(file, sections, GameProfile::cameraGetRva + GameProfile::cameraGetCopy, GameProfile::cameraGetCopyPattern, "camera return copy");
    check(read32(file, fileOffset(sections, GameProfile::cameraGetSlot)) == imageBase + GameProfile::cameraGetRva, "camera return getter slot");
    expectPattern(file, sections, GameProfile::cameraDelayReaderRva, GameProfile::cameraDelayReaderPattern, "camera delay reader");
    check(read32(file, fileOffset(sections, GameProfile::cameraDelayReaderRva + 1)) == imageBase + GameProfile::cameraDelayNameRva, "camera delay field name");
    expectPattern(file, sections, GameProfile::detailCullRva, GameProfile::detailCullPattern, "visibility pop/fade setup");
    check(read32(file, fileOffset(sections, GameProfile::detailCullRva + GameProfile::detailPixelOperand)) == imageBase + GameProfile::detailPixelRva,
          "visibility setup scales by the 1280x720 pixel constant");
    float pixel{};
    const auto pixelBits = read32(file, fileOffset(sections, GameProfile::detailPixelRva));
    std::memcpy(&pixel, &pixelBits, 4);
    check(pixel == 1.f / (1280.f * 720.f), "pixel constant is 1/(1280*720)");
    check(read32(file, fileOffset(sections, GameProfile::detailCullRva + GameProfile::detailPopOperand)) == imageBase + GameProfile::detailPopRva,
          "visibility setup reads the pop table");
    check(read32(file, fileOffset(sections, GameProfile::detailCullRva + GameProfile::detailFadeOperand)) == imageBase + GameProfile::detailFadeRva,
          "visibility setup reads the fade table");
    check(std::memcmp(file.data() + fileOffset(sections, GameProfile::detailPopRva), GameProfile::detailPopTable, 16) == 0,
          "native pop table");
    check(std::memcmp(file.data() + fileOffset(sections, GameProfile::detailFadeRva), GameProfile::detailFadeTable, 16) == 0,
          "native fade table");
    {
        // Only the setup code may reference the tables, so writing them changes nothing else.
        const auto countRefs = [&](std::uint32_t rva) {
            const std::uint32_t value = imageBase + rva;
            unsigned count{};
            for (std::size_t i = 0; i + 4 <= file.size(); ++i)
                if (std::memcmp(file.data() + i, &value, 4) == 0) ++count;
            return count;
        };
        check(countRefs(GameProfile::detailPopRva) == 1 && countRefs(GameProfile::detailFadeRva) == 1,
              "pop and fade tables have one reader");
    }
    expectPattern(file, sections, GameProfile::propStoreRva, GameProfile::propStorePattern, "expendables distance stores");
    expectPattern(file, sections, GameProfile::messageLoopRva, GameProfile::messageLoopPattern, "window message loop");
    expectPattern(file, sections, GameProfile::messageSleepRva, GameProfile::messageSleepPattern, "window message loop sleep");
    check(read32(file, fileOffset(sections, GameProfile::propStoreRva + GameProfile::propPopinOperand)) == imageBase + GameProfile::propPopinRva,
          "expendables pop-in operand");
    check(read32(file, fileOffset(sections, GameProfile::propStoreRva + GameProfile::propPopoutOperand)) == imageBase + GameProfile::propPopoutRva,
          "expendables pop-out operand");
    {
        float popin{}, popout{};
        const auto popinBits = read32(file, fileOffset(sections, GameProfile::propPopinRva));
        const auto popoutBits = read32(file, fileOffset(sections, GameProfile::propPopoutRva));
        std::memcpy(&popin, &popinBits, 4);
        std::memcpy(&popout, &popoutBits, 4);
        check(popin == 7800.f && popout == 8000.f, "native expendables squared distances");
    }
    expectCall(file, sections, GameProfile::propCtorCaller, GameProfile::propCtorRva, "systems setup constructs expendables manager");
    expectPattern(file, sections, GameProfile::propGlobalStore, GameProfile::propGlobalStorePattern, "expendables manager pointer store");
    check(read32(file, fileOffset(sections, GameProfile::propGlobalStore + 1)) == imageBase + GameProfile::propGlobalRva,
          "expendables manager global");
    const auto table = fileOffset(sections, 0x1481B38);
    const std::uint32_t modes[][2] = {{960,540},{1024,576},{1136,640},{1280,720},{1360,768},{1366,768},{1600,900},{1920,1080},{2560,1440}};
    for (unsigned index = 0; index < 9; ++index) {
        check(read32(file, table + index * 8) == modes[index][0] && read32(file, table + index * 8 + 4) == modes[index][1],
              "static resolution entry");
    }
    for (const auto& function : crabe::di2::luaFunctions) {
        expectPattern(file, sections, function.rva, function.pattern, "DI2 Lua function ABI");
        expectCall(file, sections, function.caller, function.rva, "DI2 Lua standard-library caller");
    }
    for (const auto& library : crabe::di2::modLibraries) {
        const auto offset = fileOffset(sections, library.rva);
        check(read32(file, offset + library.count * 8) == 0 && read32(file, offset + library.count * 8 + 4) == 0,
              "Lua library table terminator");
        for (unsigned i = 0; i < library.count; ++i) {
            const auto name = read32(file, offset + i * 8), fn = read32(file, offset + i * 8 + 4);
            check(name >= imageBase && name < imageBase + GameProfile::sizeOfImage - 32, "Lua library name in image");
            check(fn >= imageBase + 0x1000 && fn < imageBase + 0x1120000, "Lua library function in code");
            const auto nameOffset = fileOffset(sections, name - imageBase);
            check(std::memchr(file.data() + nameOffset, 0, 32) != nullptr, "Lua library name terminated");
        }
    }
    using crabe::di2::AssetProfile;
    expectPattern(file, sections, AssetProfile::load, AssetProfile::loadPattern, "DI2 asset load ABI");
    expectPattern(file, sections, AssetProfile::loadAlloc, AssetProfile::allocPattern, "DI2 asset allocate ABI");
    expectPattern(file, sections, AssetProfile::signal, AssetProfile::signalPattern, "DI2 asset completion signal");
    expectPattern(file, sections, AssetProfile::allocate, AssetProfile::allocatePattern, "DI2 asset allocator");
    expectPattern(file, sections, 0x1EF12, AssetProfile::loadStatus, "DI2 read completion fields");
    expectPattern(file, sections, 0x1F307, AssetProfile::allocStatus, "DI2 allocate completion fields");
    expectCall(file, sections, 0x1EF1F, AssetProfile::signal, "DI2 load signals completion");
    expectCall(file, sections, 0x1F31C, AssetProfile::signal, "DI2 allocated load signals completion");
    expectCall(file, sections, 0x1F2E2, AssetProfile::allocate, "DI2 buffer allocator call");
    expectCall(file, sections, 0x1F896, AssetProfile::loadAlloc, "DI2 archive request to allocating load");
    expectCall(file, sections, 0x1F7E0, AssetProfile::load, "DI2 archive request to load");
    using crabe::di2::TextLookupProfile;
    expectPattern(file, sections, TextLookupProfile::lookup, TextLookupProfile::pattern, "text lookup");
    expectPattern(file, sections, TextLookupProfile::lookupEnd, TextLookupProfile::endPattern, "text lookup cleans three stack arguments");
    for (const auto caller : TextLookupProfile::callers)
        expectCall(file, sections, caller, TextLookupProfile::lookup, "text lookup caller");
    using crabe::di2::CharacterProfile;
    for (const auto& pattern : crabe::di2::CharacterCombatTraceProfile::patterns)
        expectPattern(file,sections,pattern.rva,pattern.bytes,"DI2 passive combat ABI");
    for (const auto& call : crabe::di2::CharacterCombatTraceProfile::calls)
        expectCall(file,sections,call.site,call.target,"DI2 passive combat caller");
    for (const auto& pattern : crabe::di2::CharacterParticleProfile::patterns)
        expectPattern(file,sections,pattern.rva,pattern.bytes,"DI2 particle layout/ABI");
    for (const auto& call : crabe::di2::CharacterParticleProfile::calls)
        expectCall(file,sections,call.site,call.target,"DI2 particle caller");
    check(read32(file,fileOffset(sections,crabe::di2::CharacterParticleProfile::import+2)) ==
        imageBase+crabe::di2::CharacterParticleProfile::threadGlobal,"DI2 particle thread global");
    check(read32(file,fileOffset(sections,0x29F379)) ==
        imageBase+crabe::di2::CharacterParticleProfile::curvesGlobal,"DI2 particle curve global");
    for (const auto& pattern : crabe::di2::CharacterToolProfile::patterns)
        expectPattern(file,sections,pattern.rva,pattern.bytes,"DI2 character tool layout/ABI");
    for (const auto& call : crabe::di2::CharacterToolProfile::calls)
        expectCall(file,sections,call.site,call.target,"DI2 character tool caller");
    expectPattern(file,sections,0xC9F600,"8B 83 E8 00 00 00 8B 44 30 40","player avatar row accessor");
    expectPattern(file,sections,0xF197A0,"B8 04 00 00 00 C3","native four player slots");
    expectPattern(file, sections, CharacterProfile::actorListGate, CharacterProfile::loadAllPattern, "actor-list load-all gate");
    expectPattern(file, sections, CharacterProfile::dataMapGate, CharacterProfile::loadAllPattern, "dependency-map load-all gate");
    expectPattern(file, sections, CharacterProfile::unloadActors, CharacterProfile::unloadActorsPattern, "actor-list unload flag");
    expectPattern(file, sections, CharacterProfile::unloadDataMaps, CharacterProfile::unloadDataMapsPattern, "dependency-map unload flag");
    expectPattern(file, sections, CharacterProfile::actorFlagSet, CharacterProfile::actorFlagPattern, "actor-list loaded-all store");
    expectPattern(file, sections, CharacterProfile::dataMapFlagSet, CharacterProfile::dataMapFlagPattern, "dependency-map loaded-all store");
    expectPattern(file, sections, CharacterProfile::sessionFlag, CharacterProfile::sessionFlagPattern, "play session valid store");
    expectPattern(file, sections, CharacterProfile::skuCallSite, CharacterProfile::skuCallPattern, "Toy Box Game SKU admission call site");
    expectPattern(file, sections, CharacterProfile::isValidSku, CharacterProfile::isValidSkuPrologue, "IsValidSKU prologue");
    expectPattern(file, sections, CharacterProfile::isValidSkuReturnA, CharacterProfile::ret8, "IsValidSKU first return cleans two stack arguments");
    expectPattern(file, sections, CharacterProfile::isValidSkuReturnB, CharacterProfile::ret8, "IsValidSKU second return cleans two stack arguments");
    expectCall(file, sections, CharacterProfile::skuCall, CharacterProfile::isValidSku, "Toy Box Game branch calls IsValidSKU");
    expectCall(file, sections, CharacterProfile::powerDiscSkuCall, CharacterProfile::isValidSku, "Power Disc SKU check keeps IsValidSKU");
    expectPattern(file, sections, CharacterProfile::emptyPlayset, CharacterProfile::emptyPlaysetPattern, "empty avatar playset rejection");
    expectPattern(file, sections, CharacterProfile::sendAllMessages, CharacterProfile::sendAllPattern, "creation diagnostic message dispatcher");
    expectPattern(file, sections, CharacterProfile::sendAllReturn, CharacterProfile::ret0C, "message dispatcher cleans three stack arguments");
    expectCall(file, sections, CharacterProfile::swapKickoffMessageCall, CharacterProfile::sendAllMessages, "swap kickoff message dispatcher");
    expectCall(file, sections, CharacterProfile::avatarReadyMessageCall, CharacterProfile::sendAllMessages, "avatar ready message dispatcher");
    const auto blankJump = fileOffset(sections, CharacterProfile::emptyPlaysetJump);
    check(CharacterProfile::emptyPlaysetJump + 2 + static_cast<signed char>(file[blankJump + 1]) ==
        CharacterProfile::admissionArguments, "blank-playset bypass reaches existing admission arguments and cleanup");
    expectPattern(file, sections, CharacterProfile::avatarValidReturn, CharacterProfile::ret14, "avatar validation return");
    expectPattern(file, sections, CharacterProfile::isMatchingPlaysets, CharacterProfile::matchPrologue, "playset matcher prologue");
    expectPattern(file, sections, CharacterProfile::matchReturn, CharacterProfile::ret0C, "playset matcher return");
    expectPattern(file, sections, CharacterProfile::creationKey, CharacterProfile::creationKeyPattern, "avatar creation key");
    expectPattern(file, sections, CharacterProfile::creationReturn, CharacterProfile::ret4, "avatar creation key return");
    expectPattern(file, sections, CharacterProfile::masterZone, CharacterProfile::masterZonePattern, "master zone offset");
    expectPattern(file, sections, CharacterProfile::zoneString, CharacterProfile::zoneStringPattern, "zone string lookup");
    expectPattern(file, sections, CharacterProfile::zoneStringReturn, CharacterProfile::ret10, "zone string return");
    expectPattern(file, sections, CharacterProfile::assignLiteral, CharacterProfile::assignPattern, "string assignment");
    expectPattern(file, sections, CharacterProfile::assignReturn, CharacterProfile::ret4, "string assignment return");
    expectPattern(file, sections, CharacterProfile::pushBoolean, CharacterProfile::pushBooleanPattern, "lua_pushboolean");
    expectCall(file, sections, CharacterProfile::avatarValidCall, CharacterProfile::isAvatarValid, "script avatar check calls validation");
    expectCall(file, sections, CharacterProfile::matchCall, CharacterProfile::isMatchingPlaysets, "validation calls the playset matcher");
    expectCall(file, sections, CharacterProfile::travelCall, CharacterProfile::isMatchingPlaysets, "travel dialog keeps the playset matcher");
    expectCall(file, sections, CharacterProfile::zoneStringCall, CharacterProfile::zoneString, "creation key reads the zone suffix");
    expectCall(file, sections, CharacterProfile::fallbackCall, CharacterProfile::zoneString, "creation key reads the fallback avatar");
    expectCall(file, sections, CharacterProfile::assignCall, CharacterProfile::assignLiteral, "fallback assigns a literal");
    for (const auto caller : CharacterProfile::creationCallers)
        expectCall(file, sections, caller, CharacterProfile::creationKey, "avatar creation key caller");
    const auto absolute = [&](std::uint32_t rva, std::uint32_t target, const char* name) {
        check(read32(file, fileOffset(sections, rva)) == imageBase + target, name);
    };
    using W = CharacterProfile;
    expectPattern(file, sections, 0x8F1255, W::wheelAction, "wheel action in EBX");
    expectPattern(file, sections, 0x8F131A, W::wheelActor, "wheel actor and handle");
    expectPattern(file, sections, W::component, W::componentPattern, "actor component lookup");
    expectPattern(file, sections, W::zoneBool, W::boolPattern, "zone bool query");
    expectCall(file, sections, W::wheelCall, W::zoneBool, "wheel playset query");
    expectCall(file, sections, 0x7335E9, W::component, "wheel inventory query");
    absolute(0x8F1276, W::worldPlayset, "wheel playset key");
    absolute(0x7335E3, W::carInventory, "wheel inventory key");
    check(std::strcmp(reinterpret_cast<const char*>(file.data()+fileOffset(sections,W::worldPlayset)), "WorldIsPlayset")==0 &&
        std::strcmp(reinterpret_cast<const char*>(file.data()+fileOffset(sections,W::carInventory)), "CarsWeaponInventory")==0, "wheel keys");
    absolute(CharacterProfile::isMatchingPlaysets + 9, CharacterProfile::matchScope, "playset matcher scope");
    absolute(CharacterProfile::isValidSku + 9, CharacterProfile::isValidSkuScope, "IsValidSKU scope");
    check(file[fileOffset(sections, CharacterProfile::skirmishPush)] == 0x68, "skirmish key push");
    absolute(CharacterProfile::skirmishPush + 1, CharacterProfile::skirmishString, "skirmish key name");
    check(std::strcmp(reinterpret_cast<const char*>(file.data() + fileOffset(sections, CharacterProfile::skirmishString)), "MetaGame_Skirmish") == 0,
        "skirmish key string");
    absolute(CharacterProfile::creationKey + 9, CharacterProfile::creationScope, "avatar creation scope");
    absolute(CharacterProfile::zoneManagerInsn + 2, CharacterProfile::zoneManagerGlobal, "zone manager global");
    absolute(CharacterProfile::suffixPush, CharacterProfile::suffixString, "avatar suffix name");
    absolute(CharacterProfile::fallbackPush, CharacterProfile::fallbackString, "fallback avatar name");
    check(file[fileOffset(sections, CharacterProfile::holodeckPush)] == 0x68, "holodeck key push");
    check(file[fileOffset(sections, CharacterProfile::frontEndPush)] == 0x68, "front-end key push");
    check(file[fileOffset(sections, CharacterProfile::actorFormat)] == 0xB8, "actor-list format");
    check(file[fileOffset(sections, CharacterProfile::dataMapTagPush)] == 0x68, "dependency-map tag push");
    const unsigned char loadAll[] = {0x8B,0x74,0x24,0x20,0x84,0xC0,0x75,0x08,0x85,0xF6,0x74,0x04,0x32,0xDB,0xEB,0x02,0xB3,0x01};
    unsigned loadAllHits = 0;
    for (std::size_t offset = 0; offset + sizeof(loadAll) <= file.size(); ++offset)
        if (!std::memcmp(file.data() + offset, loadAll, sizeof(loadAll))) ++loadAllHits;
    check(loadAllHits == 2, "load-all gate occurs only at the two loaders");
    using crabe::di2::CustomAudioProfile;
    expectPattern(file, sections, CustomAudioProfile::enoughReserve, CustomAudioProfile::enoughReservePrologue, "audio EnoughReserve prologue");
    check(file[fileOffset(sections, CustomAudioProfile::fevExtPush)] == 0x68, "EnoughReserve .fev push");
    absolute(CustomAudioProfile::fevExtPush + 1, CustomAudioProfile::fevExt, "EnoughReserve .fev string");
    check(std::strcmp(reinterpret_cast<const char*>(file.data() + fileOffset(sections, CustomAudioProfile::fevExt)), ".fev") == 0, "EnoughReserve .fev literal");
    check(file[fileOffset(sections, CustomAudioProfile::fsbExtPush)] == 0x68, "EnoughReserve .fsb push");
    absolute(CustomAudioProfile::fsbExtPush + 1, CustomAudioProfile::fsbExt, "EnoughReserve .fsb string");
    check(std::strcmp(reinterpret_cast<const char*>(file.data() + fileOffset(sections, CustomAudioProfile::fsbExt)), ".fsb") == 0, "EnoughReserve .fsb literal");
    expectPattern(file, sections, CustomAudioProfile::groupMemCheck, CustomAudioProfile::groupMemPattern, "EnoughReserve gGroupMem table check");
    absolute(CustomAudioProfile::groupMemCheck + 2, CustomAudioProfile::groupMemTable, "EnoughReserve gGroupMem null check operand");
    absolute(CustomAudioProfile::groupMemCheck + 8, CustomAudioProfile::groupMemTable, "EnoughReserve gGroupMem iterator operand");
    expectPattern(file, sections, CustomAudioProfile::bankMemCheck, CustomAudioProfile::bankMemPattern, "EnoughReserve gBankMem table check");
    absolute(CustomAudioProfile::bankMemCheck + 2, CustomAudioProfile::bankMemTable, "EnoughReserve gBankMem null check operand");
    absolute(CustomAudioProfile::bankMemCheck + 8, CustomAudioProfile::bankMemTable, "EnoughReserve gBankMem iterator operand");
    expectPattern(file, sections, CustomAudioProfile::heapCheckFev, CustomAudioProfile::heapCheckFevPattern, "EnoughReserve .fev heap free check");
    expectPattern(file, sections, CustomAudioProfile::heapCheckFsb, CustomAudioProfile::heapCheckFsbPattern, "EnoughReserve .fsb heap free check");
    expectPattern(file, sections, CustomAudioProfile::notFoundReturn, CustomAudioProfile::notFoundPattern, "EnoughReserve NotFound return");
    expectPattern(file, sections, CustomAudioProfile::totalFree, CustomAudioProfile::totalFreePattern, "Heap::TotalFree");
    for (const auto site : CustomAudioProfile::totalFreeCalls)
        expectCall(file, sections, site, CustomAudioProfile::totalFree, "EnoughReserve calls Heap::TotalFree");
    for (const auto caller : CustomAudioProfile::enoughReserveCallers)
        expectCall(file, sections, caller, CustomAudioProfile::enoughReserve, "audio loader calls EnoughReserve");
    expectPattern(file, sections, CustomAudioProfile::startEngine, CustomAudioProfile::startEnginePrologue, "CarAudio::StartEngine prologue");
    expectPattern(file, sections, CustomAudioProfile::startEngineTail, CustomAudioProfile::startEngineTailPattern, "CarAudio::StartEngine return");
    expectCall(file, sections, CustomAudioProfile::startEngineCall, CustomAudioProfile::startEngine, "vehicle calls CarAudio::StartEngine");
    expectPattern(file, sections, CustomAudioProfile::startEngineTailJump, CustomAudioProfile::startEngineTailJumpPattern, "vehicle tail-jumps to CarAudio::StartEngine");
    {
        const auto off = fileOffset(sections, CustomAudioProfile::startEngineTailJump);
        const auto rel = static_cast<std::int32_t>(read32(file, off + 1));
        check(CustomAudioProfile::startEngineTailJump + 5 + rel == CustomAudioProfile::startEngine, "CarAudio::StartEngine tail-jump target");
    }
    std::printf("PASS: %d signature checks (%s)\n", checks, path);
}
