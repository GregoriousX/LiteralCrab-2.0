// SPDX-License-Identifier: GPL-3.0-only
#include "mods/file_redirect.hpp"
#include "minhook/MinHook.h"
#include <windows.h>
#include <atomic>
#include <cstring>
#include <cwchar>

namespace crabe::mods {
namespace {
    AssetIndex index;
    LogFunction log = [](const char*, ...) {};
    bool trace{};

    using CreateFileAFn = HANDLE(WINAPI*)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
    using CreateFileWFn = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
    using AttributesAFn = DWORD(WINAPI*)(LPCSTR);
    using AttributesWFn = DWORD(WINAPI*)(LPCWSTR);
    using AttributesExAFn = BOOL(WINAPI*)(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
    using AttributesExWFn = BOOL(WINAPI*)(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
    CreateFileAFn createFileA{};
    CreateFileWFn createFileW{};
    AttributesAFn attributesA{};
    AttributesWFn attributesW{};
    AttributesExAFn attributesExA{};
    AttributesExWFn attributesExW{};

    std::atomic<unsigned> failures{};
    constexpr unsigned maxFailureLines = 64;

    struct Resolution {
        const std::wstring* target{};  // File to open instead, or null.
        bool directory{};              // A folder that a mod adds.
    };
    template <class Char> Resolution resolve(const Char* fileName, bool directories = false) noexcept {
        Resolution result;
        if (!fileName || index.redirects.empty()) return result;
        auto length = std::char_traits<Char>::length(fileName);
        if (directories)
            while (length && (fileName[length - 1] == '/' || fileName[length - 1] == '\\')) --length;
        char path[maxAssetPath];
        const auto size = assetPath(std::basic_string_view<Char>(fileName, length), path);
        if (!size) return result;
        const std::string_view key(path, size);
        result.target = index.find(key);
        if (!result.target && directories) result.directory = index.hasDirectory(key);
        if (result.target && trace) log("Asset %.*s served from %ls.", static_cast<int>(size), path, result.target->c_str());
        return result;
    }
    template <class Char> const std::wstring* lookup(const Char* fileName) noexcept { return resolve(fileName).target; }
    // A mod file that was indexed but can no longer be read: the original is used instead.
    void unavailable(const std::wstring& target, DWORD error) noexcept {
        if (failures.fetch_add(1, std::memory_order_relaxed) < maxFailureLines)
            log("Mods: cannot open %ls (Win32 %lu); the original file is requested.", target.c_str(), error);
    }
    // Writes, deletes and creations always reach the original path.
    bool readOnly(DWORD access, DWORD disposition) noexcept {
        return !(access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE |
            FILE_WRITE_ATTRIBUTES | FILE_WRITE_EA | WRITE_DAC | WRITE_OWNER | MAXIMUM_ALLOWED)) &&
            disposition == OPEN_EXISTING;
    }

    HANDLE openTarget(const std::wstring& target, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
        DWORD flags, HANDLE templateFile) noexcept {
        const auto handle = createFileW(target.c_str(), access, share, security, OPEN_EXISTING, flags, templateFile);
        if (handle == INVALID_HANDLE_VALUE) unavailable(target, GetLastError());
        return handle;
    }
    HANDLE WINAPI hookCreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
        DWORD disposition, DWORD flags, HANDLE templateFile) {
        if (readOnly(access, disposition))
            if (const auto* target = lookup(name)) {
                const auto handle = openTarget(*target, access, share, security, flags, templateFile);
                if (handle != INVALID_HANDLE_VALUE) return handle;
            }
        return createFileA(name, access, share, security, disposition, flags, templateFile);
    }
    HANDLE WINAPI hookCreateFileW(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
        DWORD disposition, DWORD flags, HANDLE templateFile) {
        if (readOnly(access, disposition))
            if (const auto* target = lookup(name)) {
                const auto handle = openTarget(*target, access, share, security, flags, templateFile);
                if (handle != INVALID_HANDLE_VALUE) return handle;
            }
        return createFileW(name, access, share, security, disposition, flags, templateFile);
    }
    // Attribute queries for a folder only a mod provides succeed without touching the disk. The
    // caller's last error is kept, as a successful native query does.
    template <class Char, class Native> DWORD attributesOf(const Char* name, Native native) noexcept {
        const auto resolved = resolve(name, true);
        if (resolved.target) {
            const auto result = attributesW(resolved.target->c_str());
            if (result != INVALID_FILE_ATTRIBUTES) return result;
        }
        const auto incoming = GetLastError();
        const auto result = native(name);
        if (result != INVALID_FILE_ATTRIBUTES || !resolved.directory) return result;
        SetLastError(incoming);
        return FILE_ATTRIBUTE_DIRECTORY;
    }
    template <class Char, class Native> BOOL attributesExOf(const Char* name, GET_FILEEX_INFO_LEVELS level, LPVOID data,
        Native native) noexcept {
        const auto resolved = resolve(name, true);
        if (resolved.target && attributesExW(resolved.target->c_str(), level, data)) return TRUE;
        const auto incoming = GetLastError();
        if (native(name, level, data)) return TRUE;
        if (!resolved.directory || level != GetFileExInfoStandard || !data) return FALSE;
        auto* information = static_cast<WIN32_FILE_ATTRIBUTE_DATA*>(data);
        *information = {};
        information->dwFileAttributes = FILE_ATTRIBUTE_DIRECTORY;
        SetLastError(incoming);
        return TRUE;
    }
    DWORD WINAPI hookAttributesA(LPCSTR name) { return attributesOf(name, attributesA); }
    DWORD WINAPI hookAttributesW(LPCWSTR name) { return attributesOf(name, attributesW); }
    BOOL WINAPI hookAttributesExA(LPCSTR name, GET_FILEEX_INFO_LEVELS level, LPVOID data) {
        return attributesExOf(name, level, data, attributesExA);
    }
    BOOL WINAPI hookAttributesExW(LPCWSTR name, GET_FILEEX_INFO_LEVELS level, LPVOID data) {
        return attributesExOf(name, level, data, attributesExW);
    }
}

const std::wstring* redirectedAsset(const char* fileName) noexcept { return lookup(fileName); }
bool readAssetMember(const char* name, std::string& data) {
    char key[maxAssetPath];
    const auto length = name ? requestName(name, key) : 0;
    const auto* member = length ? index.member(std::string_view(key, length)) : nullptr;
    return member && index.read(*member, data);
}
const std::wstring* redirectedAsset(const wchar_t* fileName) noexcept { return lookup(fileName); }
void setAssetIndexForTest(AssetIndex loaded) { index = std::move(loaded); }

bool installFileRedirect(AssetIndex loaded, LogFunction logger, bool traceFiles) {
    index = std::move(loaded);
    log = logger;
    trace = traceFiles;
    failures = 0;
    if (index.redirects.empty()) return true;
    const HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    struct Hook {
        const char* name;
        void* detour;
        void** original;
    };
    const Hook hooks[] = {
        {"CreateFileA", reinterpret_cast<void*>(&hookCreateFileA), reinterpret_cast<void**>(&createFileA)},
        {"CreateFileW", reinterpret_cast<void*>(&hookCreateFileW), reinterpret_cast<void**>(&createFileW)},
        {"GetFileAttributesA", reinterpret_cast<void*>(&hookAttributesA), reinterpret_cast<void**>(&attributesA)},
        {"GetFileAttributesW", reinterpret_cast<void*>(&hookAttributesW), reinterpret_cast<void**>(&attributesW)},
        {"GetFileAttributesExA", reinterpret_cast<void*>(&hookAttributesExA), reinterpret_cast<void**>(&attributesExA)},
        {"GetFileAttributesExW", reinterpret_cast<void*>(&hookAttributesExW), reinterpret_cast<void**>(&attributesExW)},
    };
    void* targets[std::size(hooks)]{};
    std::size_t created{};
    bool ok = kernel32 != nullptr;
    for (std::size_t item = 0; ok && item < std::size(hooks); ++item) {
        targets[item] = reinterpret_cast<void*>(GetProcAddress(kernel32, hooks[item].name));
        ok = targets[item] && MH_CreateHook(targets[item], hooks[item].detour, hooks[item].original) == MH_OK;
        if (ok) ++created;
        else log("Mods: cannot hook kernel32!%s.", hooks[item].name);
    }
    // Enabled one by one: MH_ApplyQueued would also apply hooks other modules have queued.
    for (std::size_t item = 0; ok && item < std::size(hooks); ++item) {
        ok = MH_EnableHook(targets[item]) == MH_OK;
        if (!ok) log("Mods: cannot enable the kernel32!%s hook.", hooks[item].name);
    }
    if (!ok) {
        // Only this module's own hooks: a refused one may belong to someone else.
        for (std::size_t item = 0; item < created; ++item) { MH_DisableHook(targets[item]); MH_RemoveHook(targets[item]); }
        index.redirects.clear();  // Members are served without file hooks.
    }
    return ok;
}
}
