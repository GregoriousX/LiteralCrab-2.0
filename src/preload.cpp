// SPDX-License-Identifier: GPL-3.0-only
// The first world entry after a Windows start is slower because thousands of small asset
// archives come from the disk one at a time. Remember which archives the game opens and,
// in the next session, read them in the background while the menus are on screen.
// Only the Windows file cache changes: the game still opens and reads every file itself.
#include "preload.hpp"
#include "common.hpp"
#include "imports.hpp"
#include <algorithm>
#include <atomic>
#include <mutex>

namespace crabe::di2 {
bool ArchiveList::valid(std::string_view name) {
    if (name.size() < 5 || name.size() > 240 || name.substr(name.size() - 4) != ".zip" ||
        name.front() == '\\' || name.find("..") != std::string_view::npos) return false;
    for (const char ch : name)
        if (static_cast<unsigned char>(ch) < 32 || ch == ':' || ch == '/' || ch == '*' || ch == '?' ||
            ch == '"' || ch == '<' || ch == '>' || ch == '|' || (ch >= 'A' && ch <= 'Z')) return false;
    return true;
}
std::string ArchiveList::relative(std::string_view fullPath, std::string_view assets) {
    if (assets.empty() || fullPath.size() <= assets.size()) return {};
    std::string path(fullPath);
    for (char& ch : path) {
        if (ch == '/') ch = '\\';
        else if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + 32);
    }
    if (path.compare(0, assets.size(), assets) != 0) return {};
    path.erase(0, assets.size());
    return valid(path) ? path : std::string{};
}
bool ArchiveList::add(std::string name) {
    if (order.size() >= maximum || !valid(name) || !known.insert(name).second) return false;
    order.push_back(std::move(name));
    return true;
}
void ArchiveList::parse(std::string_view text) {
    while (!text.empty()) {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        add(std::string(line));
        if (end == std::string_view::npos) break;
        text.remove_prefix(end + 1);
    }
}
std::string ArchiveList::text() const {
    std::string result;
    for (const auto& name : order) { result += name; result += "\r\n"; }
    return result;
}

namespace {
constexpr unsigned long long largestFile = 64ull << 20;
struct WarmJob {
    const std::wstring* assets{};
    const std::vector<std::string>* names{};
    unsigned long long budget{};
    std::atomic<std::size_t> next{};
    std::atomic<unsigned long long> bytes{};
    std::atomic<unsigned> files{}, missing{}, skipped{};
};
void warm(WarmJob& job) {
    std::vector<char> buffer(256 * 1024);
    for (;;) {
        const auto index = job.next.fetch_add(1);
        if (index >= job.names->size()) return;
        const auto& name = (*job.names)[index];
        wchar_t wide[256]{};
        if (!MultiByteToWideChar(CP_ACP, 0, name.c_str(), -1, wide, 256)) { ++job.missing; continue; }
        const HANDLE file = CreateFileW((*job.assets + wide).c_str(), GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) { ++job.missing; continue; }
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 ||
            static_cast<unsigned long long>(size.QuadPart) > largestFile) ++job.skipped;
        else {
            const auto length = static_cast<unsigned long long>(size.QuadPart);
            if (job.bytes.fetch_add(length) + length > job.budget) {
                job.bytes.fetch_sub(length);
                ++job.skipped;
            } else {
                DWORD count{};
                while (ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr) && count) {}
                ++job.files;
            }
        }
        CloseHandle(file);
    }
}
DWORD WINAPI warmThread(void* context) {
    try { warm(*static_cast<WarmJob*>(context)); } catch (...) {}
    return 0;
}

ImportPatch openImport;
std::mutex listLock;
ArchiveList archives;
bool changed{};
std::string assetsNarrow;
std::wstring assetsWide, listPath;

void record(const char* name) noexcept {
    try {
        char full[1024]{};
        const auto length = GetFullPathNameA(name, sizeof(full), full, nullptr);
        if (!length || length >= sizeof(full)) return;
        auto relative = ArchiveList::relative({full, length}, assetsNarrow);
        if (relative.empty()) return;
        std::lock_guard guard(listLock);
        if (archives.add(std::move(relative))) changed = true;
    } catch (...) {}
}
HANDLE WINAPI openFile(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
    DWORD disposition, DWORD flags, HANDLE templateFile) {
    const HANDLE file = reinterpret_cast<HANDLE(WINAPI*)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE)>(
        openImport.original)(name, access, share, security, disposition, flags, templateFile);
    if (file != INVALID_HANDLE_VALUE && name && access == GENERIC_READ && disposition == OPEN_EXISTING) {
        const DWORD error = GetLastError();
        record(name);
        SetLastError(error);
    }
    return file;
}
std::string readList() {
    const HANDLE file = CreateFileW(listPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    std::string text(4u << 20, '\0');
    DWORD count{};
    if (!ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &count, nullptr)) count = 0;
    CloseHandle(file);
    text.resize(count);
    return text;
}
bool writeList(const std::string& text) {
    const auto temporary = listPath + L".tmp";
    const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD count{};
    const bool written = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &count, nullptr) && count == text.size();
    CloseHandle(file);
    return written && MoveFileExW(temporary.c_str(), listPath.c_str(), MOVEFILE_REPLACE_EXISTING);
}
void run() {
    while (!firstPresentSeen()) Sleep(250);
    std::vector<std::string> names;
    {
        // Known names were added first, so the saved order is kept.
        std::lock_guard guard(listLock);
        names = archives.names();
    }
    MEMORYSTATUSEX memory{sizeof(memory)};
    GlobalMemoryStatusEx(&memory);
    const auto budget = (std::min)(memory.ullAvailPhys / 4, 1536ull << 20);
    const auto start = GetTickCount64();
    const auto result = warmArchives(assetsWide, names, budget, 4);
    log("Archive preload: %u of %zu file(s), %llu MiB in %.1f s; %u missing, %u skipped.", result.files, names.size(),
        result.bytes >> 20, static_cast<double>(GetTickCount64() - start) / 1000, result.missing, result.skipped);
    // Save what this session opens. The game has no clean exit callback, so check now and then.
    for (bool reported = false;; Sleep(10000)) {
        std::string text;
        std::size_t count{};
        {
            std::lock_guard guard(listLock);
            if (!changed) continue;
            changed = false;
            text = archives.text();
            count = archives.names().size();
        }
        const bool saved = writeList(text);
        if (!reported) {
            if (saved) log("Archive preload: remembering %zu archive(s) for the next start.", count);
            else log("Archive preload: cannot save the list (Win32 %lu).", GetLastError());
            reported = true;
        }
    }
}
DWORD WINAPI worker(void*) {
    try { run(); } catch (...) { log("Archive preload: stopped after an error. The game is not affected."); }
    return 0;
}
}

WarmResult warmArchives(const std::wstring& assets, const std::vector<std::string>& names,
                        unsigned long long budget, unsigned threads) {
    WarmJob job;
    job.assets = &assets;
    job.names = &names;
    job.budget = budget;
    HANDLE handles[8]{};
    unsigned count{};
    for (; count < (std::min)(threads, 8u); ++count) {
        handles[count] = CreateThread(nullptr, 0, &warmThread, &job, 0, nullptr);
        if (!handles[count]) break;
        SetThreadPriority(handles[count], THREAD_PRIORITY_BELOW_NORMAL);
    }
    if (!count) warmThread(&job);
    else WaitForMultipleObjects(count, handles, TRUE, INFINITE);
    for (unsigned index = 0; index < count; ++index) CloseHandle(handles[index]);
    return {job.files, job.missing, job.skipped, job.bytes};
}
void installPreload(HMODULE host) {
    if (!config().preloadArchives) {
        log("Archive preload: disabled.");
        return;
    }
    try {
        wchar_t path[1024]{};
        const auto length = GetModuleFileNameW(host, path, 1024);
        const wchar_t* slash = length && length < 1024 ? wcsrchr(path, L'\\') : nullptr;
        if (!slash) return;
        assetsWide.assign(path, static_cast<std::size_t>(slash + 1 - path));
        assetsWide += L"assets\\";
        char narrow[2048]{};
        if (!WideCharToMultiByte(CP_ACP, 0, assetsWide.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr)) return;
        assetsNarrow = narrow;
        for (char& ch : assetsNarrow) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + 32);
        listPath = std::wstring(pluginDirectory()) + L"LiteralCrab.preload.txt";
        archives.parse(readList());
        const auto known = archives.names().size();
        if (!openImport.install(host, "KERNEL32.dll", "CreateFileA", reinterpret_cast<void*>(&openFile))) return;
        const HANDLE thread = CreateThread(nullptr, 0, &worker, nullptr, 0, nullptr);
        if (!thread) {
            openImport.remove();
            log("Archive preload: background thread refused (Win32 %lu).", GetLastError());
            return;
        }
        SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
        CloseHandle(thread);
        log("Archive preload: %zu archive(s) known from earlier sessions.", known);
    } catch (...) {
        log("Archive preload: could not start. The game is not affected.");
    }
}
}
