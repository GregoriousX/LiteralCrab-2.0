// SPDX-License-Identifier: GPL-3.0-only
// DI2 profile for asset mods: Kernel::HogThread's _CheckCacheForLoad and
// _CheckCacheForLoadAndAlloc in the supported build. Both look a file up in the file thread's
// memory cache before any archive is touched; on a hit they copy the data, fill the async
// status and signal it. A mod file is served through that same path.
#include "asset_loader.hpp"
#include "common.hpp"
#include "mod_profile.hpp"
#include "minhook/MinHook.h"
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace crabe::di2 {
namespace {
    constexpr auto loadRva = AssetProfile::load, loadAndAllocRva = AssetProfile::loadAlloc;
    constexpr auto signalRva = AssetProfile::signal, allocateRva = AssetProfile::allocate;
    // Status fields written on completion: data pointer, byte count and error code.
    constexpr std::size_t statusData = 0x18, statusBytes = 0x14, statusError = 0x10;
    constexpr unsigned maxTraceLines = 20000;

    using LoadFn = bool(__cdecl*)(const char*, void*, unsigned, unsigned, void*);
    using LoadAndAllocFn = bool(__cdecl*)(const char*, void**, unsigned, bool, void*, void*);
    using SignalFn = void(__thiscall*)(void*);
    using AllocateFn = void*(__cdecl*)(unsigned, bool, unsigned*, void*);
    LoadFn originalLoad{};
    LoadAndAllocFn originalLoadAndAlloc{};
    SignalFn signal{};
    AllocateFn allocate{};
    AssetProvider provider{};
    bool trace{};
    std::atomic<unsigned> traced{};
    std::atomic<unsigned> served{};


    void note(const char* kind, const char* name, bool replaced) {
        if (!trace || traced.fetch_add(1, std::memory_order_relaxed) >= maxTraceLines) return;
        log("Engine %s %s%s", kind, name ? name : "<null>", replaced ? " <- mod" : "");
    }

    void complete(void* status, void* data, unsigned bytes) {
        auto* fields = static_cast<unsigned char*>(status);
        *reinterpret_cast<void**>(fields + statusData) = data;
        *reinterpret_cast<unsigned*>(fields + statusBytes) = bytes;
        *reinterpret_cast<unsigned*>(fields + statusError) = 0;
    }

    // SEH-guarded halves: locals stay trivially destructible.
    bool serveLoad(const std::string& data, void* dest, unsigned size, unsigned offset, void* status) noexcept {
        if (offset > data.size() || (size && !dest) || !status) return false;
        __try {
            const std::size_t available = offset <= data.size() ? data.size() - offset : 0;
            const auto count = static_cast<unsigned>(available < size ? available : size);
            std::memcpy(dest, data.data() + (offset <= data.size() ? offset : data.size()), count);
            complete(status, dest, count);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        // Outside the guard: the waiting thread may retire the request as soon as it is signalled,
        // so a failure in here must never send that request to the original loader again.
        signal(status);
        return true;
    }
    bool serveAlloc(const std::string& data, void** out, unsigned extra, bool flag, void* heap, void* status) noexcept {
        if (!out || !status || data.size() > UINT_MAX || extra > UINT_MAX - data.size()) return false;
        __try {
            const auto size = static_cast<unsigned>(data.size());
            void* buffer = allocate(size + extra, !flag, nullptr, heap);
            if (!buffer) return false;
            std::memcpy(buffer, data.data(), size);
            if (extra) std::memset(static_cast<char*>(buffer) + size, 0, extra);
            *out = buffer;
            complete(status, buffer, size + extra);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        signal(status);
        return true;
    }

    bool provide(const char* name, std::string& data) {
        if (!provider || !name) return false;
        try {
            return provider(name, data);
        } catch (...) {
            return false;
        }
    }

    // The file name belongs to the request, which may be gone once it is completed.
    struct NameCopy {
        char text[260]{};
        explicit NameCopy(const char* name) { if (trace && name) strncpy_s(text, name, _TRUNCATE); }
    };

    bool __cdecl hookLoad(const char* name, void* dest, unsigned size, unsigned offset, void* status) {
        std::string data;
        if (provide(name, data)) {
            const NameCopy copy(name);
            if (serveLoad(data, dest, size, offset, status)) {
                served.fetch_add(1, std::memory_order_relaxed);
                note("load", copy.text, true);
                return true;
            }
        }
        note("load", name, false);
        return originalLoad(name, dest, size, offset, status);
    }
    bool __cdecl hookLoadAndAlloc(const char* name, void** out, unsigned extra, bool flag, void* heap, void* status) {
        std::string data;
        if (provide(name, data)) {
            const NameCopy copy(name);
            if (serveAlloc(data, out, extra, flag, heap, status)) {
                served.fetch_add(1, std::memory_order_relaxed);
                note("load+alloc", copy.text, true);
                return true;
            }
        }
        note("load+alloc", name, false);
        return originalLoadAndAlloc(name, out, extra, flag, heap, status);
    }
}

bool installAssetLoader(HMODULE host, AssetProvider assets, bool traceRequests) {
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!codeMatches(base + loadRva, AssetProfile::loadPattern) ||
        !codeMatches(base + loadAndAllocRva, AssetProfile::allocPattern) ||
        !codeMatches(base + signalRva, AssetProfile::signalPattern) || !codeMatches(base + allocateRva, AssetProfile::allocatePattern) ||
        !codeMatches(base + 0x1EF12, AssetProfile::loadStatus) || !codeMatches(base + 0x1F307, AssetProfile::allocStatus) ||
        !callsTo(base, 0x1EF1F, signalRva) || !callsTo(base, 0x1F31C, signalRva) || !callsTo(base, 0x1F2E2, allocateRva) ||
        !callsTo(base, 0x1F896, loadAndAllocRva) || !callsTo(base, 0x1F7E0, loadRva)) {
        log("Mods: file loader signature differs; files inside archives cannot be replaced.");
        return false;
    }
    provider = assets;
    trace = traceRequests;
    signal = reinterpret_cast<SignalFn>(base + signalRva);
    allocate = reinterpret_cast<AllocateFn>(base + allocateRva);
    void* targets[] = {reinterpret_cast<void*>(base + loadRva), reinterpret_cast<void*>(base + loadAndAllocRva)};
    bool ok = MH_CreateHook(targets[0], reinterpret_cast<void*>(&hookLoad), reinterpret_cast<void**>(&originalLoad)) == MH_OK &&
        MH_CreateHook(targets[1], reinterpret_cast<void*>(&hookLoadAndAlloc), reinterpret_cast<void**>(&originalLoadAndAlloc)) == MH_OK &&
        MH_EnableHook(targets[0]) == MH_OK && MH_EnableHook(targets[1]) == MH_OK;
    if (!ok) {
        for (const auto target : targets) { MH_DisableHook(target); MH_RemoveHook(target); }
        log("Mods: file loader hook refused.");
        return false;
    }
    log("Mods: file loader hooked (RVA 0x%X/0x%X)%s.", loadRva, loadAndAllocRva, trace ? "; requests are traced" : "");
    return true;
}
}
