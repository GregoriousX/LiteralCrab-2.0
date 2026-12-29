// SPDX-License-Identifier: GPL-3.0-only
// [ToyBoxes] Enabled: Toy Box Share with Toy Boxes from the toyboxes folder and web servers.
//
// DI2 Gold uses LevelSelectMenu/PlaysetSelectMenu, not DI1's ToyboxSelectMenu path.
// Imported content is converted into native DI2 sets: ERR<n> (empty set body), EHRR<n>
// (set header), SRR<n>A/SHRR<n>A/SCRR<n>A (world 0 data/header/screenshot). A means
// world slot zero, not a double-buffer generation. Native sets 0..300 take precedence.
// The verified CSaveGame::TotalSets branch grows in memory; the native GameLoad list
// populates SaveInfo records, preserving their indices for loading and screenshots.
// Built-in menu patches filter those records into local and server catalogues offline,
// and keep them out of the ordinary save/load lists, which show only real player saves.
// All imported files remain in the plugin cache; virtual writes are refused. No player
// save or installed archive is rewritten.
// Only the game executable's imports are redirected, so asset mods' kernel32 hooks still apply.
// The work at startup runs on a background thread; the game waits for it only at its first
// listing of the save folder, and the hooks do one prefix comparison per call otherwise.
#include "toybox_share.hpp"
#include "imports.hpp"
#include "toybox_profile.hpp"
#include "toyboxes/library.hpp"
#include "toyboxes/server.hpp"
#include "toyboxes/cache.hpp"
#include "toyboxes/save_file.hpp"
#include "mods/lua_mods.hpp"
#include <atomic>
#include <cstring>
#include <cwchar>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

namespace crabe::di2 {

namespace {
    // The native Toy Box set namespace ends at 300 in the supported PC image.
    constexpr std::uint32_t firstVirtualSlot = ToyBoxProfile::firstVirtualSlot;
    constexpr const char* setPrefixes[5] = {"SRR", "SHRR", "SCRR", "ERR", "EHRR"};

    using Library = std::vector<toyboxes::Toybox>;
    bool active{};
    std::uint32_t* setLimit{};
    std::wstring emptyBody;
    std::uint32_t emptyBodySize{};
    SRWLOCK libraryLock = SRWLOCK_INIT;
    std::shared_ptr<const Library> library;  // Published under libraryLock; slots never move.
    std::vector<std::uint64_t> hidden;       // Signatures deleted in this session.
    HANDLE ready{}, serversDone{};
    // How long the game's first listing of the save folder waits for the servers at startup.
    constexpr DWORD serverWait = 5000;
    std::atomic<bool> saveFolderKnown{};
    char saveFolder[MAX_PATH]{};             // "...\savedgame\win32\" as the game passes it.
    std::size_t saveFolderLength{};
    std::wstring gameFolder, cacheFolder;
    std::vector<std::wstring> servers;
    toyboxes::ServerLimits serverLimits;
    std::size_t maximum = 5000;
    mods::LuaApi catalogueApi;

    ImportPatch findFirstImport, findNextImport, findCloseImport, createFileImport, attributesImport,
        attributesExImport, deleteImport;

    std::shared_ptr<const Library> current() {
        AcquireSRWLockShared(&libraryLock);
        auto value = library;
        ReleaseSRWLockShared(&libraryLock);
        return value;
    }
    bool isHidden(std::uint64_t signature) {
        AcquireSRWLockShared(&libraryLock);
        bool found = false;
        for (const auto value : hidden) found = found || value == signature;
        ReleaseSRWLockShared(&libraryLock);
        return found;
    }
    bool setNativeLimit(std::size_t count) {
        DWORD old{};
        if (!setLimit || !VirtualProtect(setLimit,4,PAGE_EXECUTE_READWRITE,&old)) return false;
        InterlockedExchange(reinterpret_cast<volatile LONG*>(setLimit),static_cast<LONG>(firstVirtualSlot-1+count));
        VirtualProtect(setLimit,4,old,&old);
        FlushInstructionCache(GetCurrentProcess(),setLimit,4);
        return true;
    }
    // Slots never move during a session: a Toy Box keeps its slot when its package is renamed,
    // moved or mirrored again (it then points at the new cache files), one whose package is gone
    // is hidden, and new Toy Boxes are appended.
    void publish(Library fresh) {
        auto merged = std::make_shared<Library>();
        if (const auto old = current()) *merged = *old;
        std::vector<bool> placed(fresh.size());
        std::vector<std::uint64_t> gone;
        for (auto& existing : *merged) {
            bool found = false;
            for (std::size_t item = 0; !found && item < fresh.size(); ++item)
                if (!placed[item] && fresh[item].signature == existing.signature) {
                    existing = std::move(fresh[item]);
                    placed[item] = found = true;
                }
            if (!found) gone.push_back(existing.signature);
        }
        std::size_t added = 0;
        for (std::size_t item = 0; item < fresh.size(); ++item)
            if (!placed[item] && merged->size() < maximum) { merged->push_back(std::move(fresh[item])); ++added; }
        const auto count = merged->size();
        if (!setNativeLimit(count)) {
            log("Toy Box Share: native set limit unavailable; catalogue not published.");
            return;
        }
        AcquireSRWLockExclusive(&libraryLock);
        library = std::move(merged);
        hidden.insert(hidden.end(), gone.begin(), gone.end());
        ReleaseSRWLockExclusive(&libraryLock);
        if (!gone.empty()) log("Toy Box Share: %zu Toy Box(es) no longer available; hidden.", gone.size());
        if (added) {
            std::size_t online = 0;
            for (const auto& toybox : *current()) online += toybox.online;
            log("Toy Box Share: %zu Toy Box(es) in My Toy Boxes, %zu in Disney's Toy Boxes (slots %u..%zu).", count - online,
                online, firstVirtualSlot, firstVirtualSlot + count - 1);
        }
    }

    bool worldInstalled(const std::string& world) {
        if (world.empty() || world.size() > 64 || world.find_first_of("\\/.:") != std::string::npos) return false;
        const auto path = gameFolder + L"assets\\worlds\\" + std::wstring(world.begin(), world.end()) + L".zip";
        return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    }
    std::vector<toyboxes::Source> roots() {
        std::vector<toyboxes::Source> result{{gameFolder + L"toyboxes",false}};
        if (!servers.empty()) result.push_back({cacheFolder + L"\\servers",true});
        return result;
    }
    DWORD WINAPI worker(void*) {
        try {
            publish(toyboxes::buildLibrary(roots(), cacheFolder, &worldInstalled, &log, maximum));
            SetEvent(ready);
            // The first listing waits briefly for the servers. Packages that arrive later appear at the
            // game's next listing, after any save, or at the next start.
            CreateDirectoryW((cacheFolder + L"\\servers").c_str(), nullptr);
            if (toyboxes::syncServers(servers, cacheFolder + L"\\servers", &log, serverLimits))
                publish(toyboxes::buildLibrary(roots(), cacheFolder, &worldInstalled, &log, maximum, false));
        } catch (const std::exception& error) {
            log("Toy Box Share: library worker failed: %s.", error.what());
        } catch (...) { log("Toy Box Share: library worker failed; native saves retained."); }
        SetEvent(ready);
        SetEvent(serversDone);
        return 0;
    }

    // A virtual slot file: its library entry and file index, or null.
    struct Virtual {
        std::shared_ptr<const Library> library;
        const toyboxes::Toybox* toybox{};
        int file{};
        bool available{};
    };
    bool samePrefix(const char* a, const char* b, std::size_t length) noexcept {
        for (std::size_t i = 0; i < length; ++i) {
            char ca = a[i], cb = b[i];
            if (!ca || !cb) return false;
            if (ca == '/') ca = '\\';
            if (cb == '/') cb = '\\';
            if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca + 32);
            if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb + 32);
            if (ca != cb) return false;
        }
        return true;
    }
    bool saveProfileFolder(const char* path, std::string_view& folder) noexcept {
        if (!path || !saveFolderKnown.load(std::memory_order_acquire)) return false;
        const auto parentLength = saveFolderLength - 6; // user0\, user1\, ... or win32\.
        if (!samePrefix(path, saveFolder, parentLength) ||
            strnlen_s(path, saveFolderLength + 1) < saveFolderLength + 1)
            return false;
        const auto user = path + parentLength;
        if ((!(!_strnicmp(user, "user", 4) && user[4] >= '0' && user[4] <= '3') && _strnicmp(user, "win32", 5)) ||
            (user[5] != '\\' && user[5] != '/'))
            return false;
        const char* name = path + saveFolderLength;
        if (std::strchr(name, '\\') || std::strchr(name, '/')) return false;
        folder = std::string_view(path, saveFolderLength);
        return true;
    }
    bool nativeSlotExists(unsigned slot, std::string_view folder) {
        const auto first=reinterpret_cast<HANDLE(WINAPI*)(LPCSTR,LPWIN32_FIND_DATAA)>(findFirstImport.original);
        const auto next=reinterpret_cast<BOOL(WINAPI*)(HANDLE,LPWIN32_FIND_DATAA)>(findNextImport.original);
        const auto close=reinterpret_cast<BOOL(WINAPI*)(HANDLE)>(findCloseImport.original);
        for (const auto prefix : setPrefixes) {
            const auto name=std::string(prefix)+std::to_string(slot);
            WIN32_FIND_DATAA data{};
            const auto handle=first((std::string(folder)+name+"*").c_str(),&data);
            if (handle==INVALID_HANDLE_VALUE) continue;
            bool collision=false;
            do {
                const auto suffix=std::string_view(data.cFileName).substr(name.size());
                if (suffix.empty() || (suffix.size()==1 &&
                    ((suffix[0]>='A' && suffix[0]<='Z') || (suffix[0]>='a' && suffix[0]<='z')))) {
                    collision=true; break;
                }
            } while(next(handle,&data));
            close(handle);
            if (collision) return true;
        }
        return false;
    }
    unsigned saveSlot(const char* name, int& file, char& letter) noexcept {
        const char* digits;
        if (!_strnicmp(name,"EHRR",4)) { file=1; digits=name+4; }
        else if (!_strnicmp(name,"ERR",3)) { file=3; digits=name+3; }
        else if (!_strnicmp(name,"SHRR",4)) { file=1; digits=name+4; }
        else if (!_strnicmp(name,"SCRR",4)) { file=2; digits=name+4; }
        else if (!_strnicmp(name,"SRR",3)) { file=0; digits=name+3; }
        else return 0;
        if (*digits < '0' || *digits > '9') return 0;
        unsigned long slot = 0;
        const char* end = digits;
        while (*end >= '0' && *end <= '9') {
            slot = slot * 10 + static_cast<unsigned long>(*end - '0');
            if (slot > 1000000u) return 0;
            ++end;
        }
        // DI2 letters are world slots, not A/B generations. Serve only world A (slot 0),
        // plus the set header; reserve other worlds against accidental writes.
        letter=static_cast<char>(*end >= 'a' && *end <= 'z' ? *end-32 : *end);
        if (*end && (!(letter >= 'A' && letter <= 'Z') || end[1])) return 0;
        return static_cast<unsigned>(slot);
    }
    bool parseName(const char* name, Virtual& out) {
        char letter{};
        int file{};
        const auto slot = saveSlot(name, file, letter);
        if (slot < firstVirtualSlot) return false;
        out.library = current();
        if (!out.library || slot - firstVirtualSlot >= out.library->size()) return false;
        out.toybox = &(*out.library)[slot - firstVirtualSlot];
        out.file = file;
        out.available = file==3 || !_strnicmp(name,"EHRR",4) ? !letter : letter=='A';
        return true; // Namespace ownership includes hidden slots and absent screenshots.
    }

    // Listings of the save folder in progress, by find handle, plus per-profile native slot
    // collision sets invalidated when native save files are created or deleted.
    using Slots = std::unordered_set<unsigned>;
    using Signatures = std::unordered_set<std::uint64_t>;
    struct ProfileSlots {
        std::string key;
        std::string folder;
        std::shared_ptr<const Slots> slots;
        std::uint64_t generation{};
    };
    struct Scan {
        HANDLE handle{};
        std::string folder;
        std::shared_ptr<const Library> library;
        std::shared_ptr<Slots> real = std::make_shared<Slots>();
        Signatures hidden;
        FILETIME timestamp{};
        void remember(const char* name) {
            int file{};
            char letter{};
            const auto slot = saveSlot(name, file, letter);
            if (slot >= firstVirtualSlot) real->insert(slot);
        }
        std::size_t next{};
        bool appending{};
    };
    std::mutex scanLock;
    std::vector<Scan> scans;
    std::vector<ProfileSlots> profileSlots;
    // Lua receives slot numbers only. Use the profile whose native listing just finished.
    // This index is for menus only. File operations still check the live profile on disk.
    std::string catalogueFolder;

    Signatures hiddenSet() {
        Signatures result;
        AcquireSRWLockShared(&libraryLock);
        result.reserve(hidden.size());
        for (const auto value : hidden) result.insert(value);
        ReleaseSRWLockShared(&libraryLock);
        return result;
    }
    std::string normalizeProfileKey(std::string_view folder) {
        std::string key(folder);
        for (char& ch : key) {
            if (ch == '/') ch = '\\';
            else if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + 32);
        }
        if (!key.empty() && key.back() != '\\') key.push_back('\\');
        return key;
    }
    ProfileSlots& profileEntry(std::string_view folder) {
        const auto key = normalizeProfileKey(folder);
        for (auto& item : profileSlots)
            if (item.key == key) {
                if (item.folder.empty()) item.folder.assign(folder);
                return item;
            }
        profileSlots.push_back({key, std::string(folder), nullptr, 0});
        return profileSlots.back();
    }
    void invalidateProfileSlots(std::string_view folder) {
        const DWORD lastError = GetLastError();
        {
            std::lock_guard guard(scanLock);
            auto& item = profileEntry(folder);
            item.slots.reset();
            ++item.generation;
        }
        SetLastError(lastError);
    }
    void noteProfileCollision(std::string_view folder, unsigned slot) {
        std::lock_guard guard(scanLock);
        auto& item = profileEntry(folder);
        if (item.slots && !item.slots->contains(slot)) {
            item.slots.reset();
            ++item.generation;
        }
    }
    std::shared_ptr<const Slots> scanNativeSlots(const std::string& folder) {
        const auto first = reinterpret_cast<HANDLE(WINAPI*)(LPCSTR, LPWIN32_FIND_DATAA)>(findFirstImport.original);
        const auto next = reinterpret_cast<BOOL(WINAPI*)(HANDLE, LPWIN32_FIND_DATAA)>(findNextImport.original);
        const auto close = reinterpret_cast<BOOL(WINAPI*)(HANDLE)>(findCloseImport.original);
        if (!first || !next || !close) return nullptr;
        WIN32_FIND_DATAA data{};
        const HANDLE handle = first((folder + "*.*").c_str(), &data);
        if (handle == INVALID_HANDLE_VALUE) return nullptr;
        auto found = std::make_shared<Slots>();
        do {
            int file{};
            char letter{};
            const auto slot = saveSlot(data.cFileName, file, letter);
            if (slot >= firstVirtualSlot) found->insert(slot);
        } while (next(handle, &data));
        close(handle);
        return found;
    }
    std::shared_ptr<const Slots> catalogueNativeSlots() {
        std::string folder;
        std::uint64_t generation{};
        {
            std::lock_guard guard(scanLock);
            if (catalogueFolder.empty() && saveFolderKnown.load(std::memory_order_acquire))
                catalogueFolder.assign(saveFolder, saveFolderLength);
            if (catalogueFolder.empty()) return nullptr;
            auto& item = profileEntry(catalogueFolder);
            if (item.slots) return item.slots;
            folder = item.folder;
            generation = item.generation;
        }
        auto scanned = scanNativeSlots(folder);
        if (!scanned) return nullptr;
        std::lock_guard guard(scanLock);
        auto& item = profileEntry(folder);
        if (!item.slots && item.generation == generation) item.slots = scanned;
        return item.slots ? item.slots : scanned;
    }

    // Hot path for every file the game opens: one length check and one prefix comparison.
    bool virtualPath(const char* path, Virtual& out) {
        std::string_view folder;
        if (!saveProfileFolder(path, folder) || !parseName(path + folder.size(), out)) return false;
        // A real file of that name (none is expected) wins.
        const auto slot = firstVirtualSlot + static_cast<unsigned>(out.toybox - out.library->data());
        if (!nativeSlotExists(slot, folder)) return true;
        noteProfileCollision(folder, slot);
        return false;
    }

    bool isSaveListing(const char* pattern) {
        const auto length = pattern ? std::strlen(pattern) : 0;
        if (length < 24 || length >= MAX_PATH) return false;
        char normalized[MAX_PATH]{};
        std::memcpy(normalized,pattern,length);
        for (std::size_t i=0;i<length;++i) if (normalized[i]=='/') normalized[i]='\\';
        const std::string_view text(normalized, length);
        const auto separator = text.find_last_of('\\', length - 5);
        if (separator == std::string_view::npos || _stricmp(normalized + length - 4, "\\*.*")) return false;
        const auto user = text.substr(separator + 1, length - separator - 5);
        const bool userFolder = user.size() == 5 && !_strnicmp(user.data(), "user", 4) && user[4] >= '0' && user[4] <= '3';
        if (!userFolder && !(user.size() == 5 && !_strnicmp(user.data(), "win32", 5))) return false;
        return separator >= 10 && !_strnicmp(normalized + separator - 10, "\\savedgame", 10);
    }
    FILETIME currentTimestamp() noexcept {
        SYSTEMTIME now{};
        FILETIME time{};
        GetSystemTime(&now);
        SystemTimeToFileTime(&now, &time);
        return time;
    }
    void fill(WIN32_FIND_DATAA* data, const char* name, std::uint32_t size, FILETIME timestamp) {
        std::memset(data, 0, sizeof(*data));
        data->dwFileAttributes = FILE_ATTRIBUTE_ARCHIVE;
        data->nFileSizeLow = size;
        data->ftCreationTime = data->ftLastAccessTime = data->ftLastWriteTime = timestamp;
        strcpy_s(data->cFileName, name);
    }

    HANDLE WINAPI findFirst(LPCSTR pattern, LPWIN32_FIND_DATAA data) {
        const HANDLE handle = reinterpret_cast<HANDLE(WINAPI*)(LPCSTR, LPWIN32_FIND_DATAA)>(findFirstImport.original)(pattern, data);
        if (handle == INVALID_HANDLE_VALUE || !data || !isSaveListing(pattern)) return handle;
        if (!saveFolderKnown.load(std::memory_order_acquire)) {
            AcquireSRWLockExclusive(&libraryLock);
            if (!saveFolderKnown.load(std::memory_order_relaxed)) {
            saveFolderLength = std::strlen(pattern) - 3;  // Keeps the trailing backslash.
            std::memcpy(saveFolder, pattern, saveFolderLength);
            saveFolder[saveFolderLength] = '\0';
            saveFolderKnown.store(true, std::memory_order_release);
            log("Toy Box Share: native save directory registered: %s.", saveFolder);
            }
            ReleaseSRWLockExclusive(&libraryLock);
        }
        if (!samePrefix(pattern, saveFolder, saveFolderLength - 6)) return handle;
        // The first listing waits for the library and, briefly, the servers; later ones never block.
        static std::atomic<bool> waited{};
        if (!waited.exchange(true)) {
            if (WaitForSingleObject(ready, 60000) != WAIT_OBJECT_0) log("Toy Box Share: library not ready; listing without it.");
            if (!servers.empty() && WaitForSingleObject(serversDone, serverWait) != WAIT_OBJECT_0)
                log("Toy Box Share: servers still downloading; their new Toy Boxes appear after a save or at the next start.");
        }
        Scan scan;
        scan.handle = handle;
        scan.folder.assign(pattern, std::strlen(pattern) - 3);
        scan.library = current();
        // Even an empty library needs the native slot index if server imports arrive later.
        static std::atomic<unsigned> noted{};
        if (scan.library && !scan.library->empty() && noted.fetch_add(1) < 4)
            log("Toy Box Share: directory scan includes %zu virtual native sets.", scan.library->size());
        scan.remember(data->cFileName);
        std::lock_guard guard(scanLock);
        if (catalogueFolder.empty()) catalogueFolder = scan.folder;
        scans.push_back(std::move(scan));
        return handle;
    }
    BOOL WINAPI findNext(HANDLE handle, LPWIN32_FIND_DATAA data) {
        if (!data) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
        const auto original = reinterpret_cast<BOOL(WINAPI*)(HANDLE, LPWIN32_FIND_DATAA)>(findNextImport.original);
        std::unique_lock guard(scanLock);
        Scan* scan{};
        for (auto& item : scans) if (item.handle == handle) scan = &item;
        if (!scan) {
            guard.unlock();
            return original(handle, data);
        }
        if (!scan->appending) {
            if (original(handle, data)) {
                scan->remember(data->cFileName);
                return TRUE;
            }
            if (GetLastError() != ERROR_NO_MORE_FILES) return FALSE;
            auto& profile = profileEntry(scan->folder);
            profile.folder = scan->folder;
            profile.slots = scan->real;
            ++profile.generation;
            catalogueFolder = scan->folder;
            scan->appending = true;
            if (scan->library && !scan->library->empty()) {
                scan->hidden = hiddenSet();
                scan->timestamp = currentTimestamp();
            }
        }
        if (!scan->library || scan->library->empty()) {
            SetLastError(ERROR_NO_MORE_FILES);
            return FALSE;
        }
        const auto& list = *scan->library;
        while (scan->next < list.size() * 5) {
            const auto index = scan->next / 5;
            const auto member = scan->next % 5;
            const auto slot = firstVirtualSlot + static_cast<unsigned>(index);
            const auto& toybox = list[index];
            if (member == 0 && (scan->real->contains(slot) || scan->hidden.contains(toybox.signature))) {
                scan->next += 5;
                continue;
            }
            const int file = member==0 ? 0 : member==2 ? 2 : member==3 ? 3 : 1;
            ++scan->next;
            const auto size=file==3 ? emptyBodySize : toybox.sizes[file];
            if (!size) continue;
            char name[32];
            sprintf_s(name, "%s%u%s", setPrefixes[member], slot, member>=3 ? "" : "A");
            fill(data, name, size, scan->timestamp);
            return TRUE;
        }
        SetLastError(ERROR_NO_MORE_FILES);
        return FALSE;
    }
    BOOL WINAPI findClose(HANDLE handle) {
        {
            std::lock_guard guard(scanLock);
            for (auto item = scans.begin(); item != scans.end(); ++item)
                if (item->handle == handle) { scans.erase(item); break; }
        }
        return reinterpret_cast<BOOL(WINAPI*)(HANDLE)>(findCloseImport.original)(handle);
    }
    HANDLE WINAPI createFile(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
        DWORD disposition, DWORD flags, HANDLE templateFile) {
        Virtual target;
        if (virtualPath(name, target)) {
            if ((access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA |
                    FILE_WRITE_ATTRIBUTES | FILE_WRITE_EA | WRITE_DAC | WRITE_OWNER | DELETE)) ||
                (flags & FILE_FLAG_DELETE_ON_CLOSE) || disposition != OPEN_EXISTING) {
                SetLastError(ERROR_ACCESS_DENIED);  // Catalogue Toy Boxes are read-only.
                return INVALID_HANDLE_VALUE;
            }
            if (!target.available || isHidden(target.toybox->signature) ||
                !(target.file==3 ? emptyBodySize : target.toybox->sizes[target.file])) {
                SetLastError(ERROR_FILE_NOT_FOUND); return INVALID_HANDLE_VALUE;
            }
            static std::atomic<unsigned> noted{};
            if (noted.fetch_add(1) < 12) log("Toy Box Share: virtual native read %s.", name);
            return CreateFileW(target.file==3 ? emptyBody.c_str() : target.toybox->files[target.file].c_str(),
                GENERIC_READ, FILE_SHARE_READ, security,
                OPEN_EXISTING, flags & ~FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        }
        const HANDLE handle = reinterpret_cast<HANDLE(WINAPI*)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE)>(
            createFileImport.original)(name, access, share, security, disposition, flags, templateFile);
        std::string_view folder;
        if (handle != INVALID_HANDLE_VALUE &&
            ((access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE)) ||
             (flags & FILE_FLAG_DELETE_ON_CLOSE) || disposition != OPEN_EXISTING) &&
            saveProfileFolder(name, folder)) {
            int file{};
            char letter{};
            if (saveSlot(name + folder.size(), file, letter) >= firstVirtualSlot)
                invalidateProfileSlots(folder);
        }
        return handle;
    }
    DWORD WINAPI attributes(LPCSTR name) {
        Virtual target;
        if (virtualPath(name, target)) {
            if (!target.available || isHidden(target.toybox->signature) ||
                !(target.file==3 ? emptyBodySize : target.toybox->sizes[target.file])) {
                SetLastError(ERROR_FILE_NOT_FOUND); return INVALID_FILE_ATTRIBUTES;
            }
            return GetFileAttributesW(target.file==3 ? emptyBody.c_str() : target.toybox->files[target.file].c_str());
        }
        return reinterpret_cast<DWORD(WINAPI*)(LPCSTR)>(attributesImport.original)(name);
    }
    BOOL WINAPI attributesEx(LPCSTR name, GET_FILEEX_INFO_LEVELS level, LPVOID data) {
        Virtual target;
        if (virtualPath(name, target)) {
            if (!target.available || isHidden(target.toybox->signature) ||
                !(target.file==3 ? emptyBodySize : target.toybox->sizes[target.file])) {
                SetLastError(ERROR_FILE_NOT_FOUND); return FALSE;
            }
            return GetFileAttributesExW(target.file==3 ? emptyBody.c_str() : target.toybox->files[target.file].c_str(), level, data);
        }
        return reinterpret_cast<BOOL(WINAPI*)(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID)>(attributesExImport.original)(name, level, data);
    }
    BOOL WINAPI deleteFile(LPCSTR name) {
        Virtual target;
        if (virtualPath(name, target)) {
            // Native deletion may visit data, header and screenshot separately.
            if (isHidden(target.toybox->signature)) return TRUE;
            if (!target.available || !(target.file==3 ? emptyBodySize : target.toybox->sizes[target.file])) {
                SetLastError(ERROR_FILE_NOT_FOUND); return FALSE;
            }
            // Deleting from the menu hides the Toy Box until the next start; its package stays.
            AcquireSRWLockExclusive(&libraryLock);
            hidden.push_back(target.toybox->signature);
            ReleaseSRWLockExclusive(&libraryLock);
            log("Toy Box Share: %s hidden for this session (remove its package to delete it).", target.toybox->name.c_str());
            return TRUE;
        }
        const BOOL removed = reinterpret_cast<BOOL(WINAPI*)(LPCSTR)>(deleteImport.original)(name);
        std::string_view folder;
        if (removed && saveProfileFolder(name, folder)) {
            int file{};
            char letter{};
            if (saveSlot(name + folder.size(), file, letter) >= firstVirtualSlot)
                invalidateProfileSlots(folder);
        }
        return removed;
    }
}

bool toyBoxShareActive() noexcept { return active; }

void bindToyBoxCatalogue(const mods::LuaApi& api) {
    catalogueApi.loadBuffer=api.loadBuffer;
    catalogueApi.pcall=api.pcall;
    catalogueApi.toLString=api.toLString;
}

int __cdecl toyBoxCatalogue(lua_State* state) {
    try {
        std::size_t length{};
        const auto target=catalogueApi.toLString(state,1,&length);
        if (target && std::string_view(target,length)=="drag") {
            if (!(GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000)) return 0;
            const auto window = GetForegroundWindow();
            DWORD pid{};
            RECT client{};
            POINT point{};
            if (!window || !GetWindowThreadProcessId(window, &pid) || pid != GetCurrentProcessId() ||
                !GetClientRect(window, &client) || !GetCursorPos(&point) || !ScreenToClient(window, &point)) return 0;
            // Load Game uses a centred 16:9 canvas. Report track position in thousandths.
            const double scale = (std::min)(client.right / 2000.0, client.bottom / 1125.0);
            if (scale <= 0) return 0;
            const double x = (point.x - client.right * 0.5) / scale + 1000;
            const double y = (point.y - client.bottom * 0.5) / scale + 562.5;
            const int position = static_cast<int>((y - 323) * 1000 / 561);
            char source[64];
            const int size = sprintf_s(source, "return %d,%s", position,
                x >= 956 && x <= 991 && y >= 320 && y <= 887 ? "true" : "false");
            if (size < 0 || catalogueApi.loadBuffer(state,source,size,"=Toy Box drag") ||
                catalogueApi.pcall(state,0,2,0)) return 0;
            return 2;
        }
        const auto real = catalogueNativeSlots();
        if (target && std::string_view(target,length)=="imported") {
            // Ordinary save lists ask whether native sets are imported Toy Boxes. A real file
            // in that slot is a player save and stays listed.
            std::size_t slotLength{};
            const auto text=catalogueApi.toLString(state,2,&slotLength);
            if (text) {
                char* end{};
                const auto slot=std::strtoul(text,&end,10);
                const auto snapshot=current();
                const bool owned=end==text+slotLength && slot>=firstVirtualSlot && snapshot &&
                    slot-firstVirtualSlot<snapshot->size() &&
                    (!real || !real->contains(slot));
                const std::string_view source=owned ? "return true" : "return false";
                if (catalogueApi.loadBuffer(state,source.data(),source.size(),"=LiteralCrab Toy Box slot")) return 0;
                if (catalogueApi.pcall(state,0,1,0)) return 0;
                return 1;
            }
            std::string source="return {";
            if (const auto snapshot=current()) {
                source.reserve(16 + snapshot->size() * 12);
                char entry[24];
                for (std::size_t i=0;i<snapshot->size();++i) {
                    const auto slot=firstVirtualSlot+static_cast<unsigned>(i);
                    if (real && real->contains(slot)) continue;
                    sprintf_s(entry,"[%u]=true,",slot);
                    source+=entry;
                }
            }
            source+="}";
            if (catalogueApi.loadBuffer(state,source.data(),source.size(),"=LiteralCrab Toy Box slots")) return 0;
            if (catalogueApi.pcall(state,0,1,0)) return 0;
            return 1;
        }
        const bool online=target && std::string_view(target,length)=="server";
        std::string source="return {";
        if (const auto snapshot=current()) {
            const auto hiddenSignatures=hiddenSet();
            source.reserve(16 + snapshot->size() * 40);
            char suffix[24];
            for (std::size_t i=0;i<snapshot->size();++i) {
                const auto& box=(*snapshot)[i];
                if (box.online!=online || hiddenSignatures.contains(box.signature)) continue;
                const auto slot=firstVirtualSlot+static_cast<unsigned>(i);
                if (real && real->contains(slot)) continue;
                source+="{name=";
                source+=mods::luaQuote(box.name);
                sprintf_s(suffix,",slotset=%u},",slot);
                source+=suffix;
            }
        }
        source+="}";
        if (catalogueApi.loadBuffer(state,source.data(),source.size(),"=LiteralCrab Toy Box catalogue")) return 0;
        if (catalogueApi.pcall(state,0,1,0)) return 0;
        return 1;
    } catch (const std::exception& error) {
        log("Toy Box Share: catalogue failed: %s.",error.what());
        return 0;
    }
}

namespace {
    struct Import { ImportPatch* patch; const char* name; void* detour; };
    const Import imports[] = {
        {&findFirstImport, "FindFirstFileA", reinterpret_cast<void*>(&findFirst)},
        {&findNextImport, "FindNextFileA", reinterpret_cast<void*>(&findNext)},
        {&findCloseImport, "FindClose", reinterpret_cast<void*>(&findClose)},
        {&createFileImport, "CreateFileA", reinterpret_cast<void*>(&createFile)},
        {&attributesImport, "GetFileAttributesA", reinterpret_cast<void*>(&attributes)},
        {&attributesExImport, "GetFileAttributesExA", reinterpret_cast<void*>(&attributesEx)},
        {&deleteImport, "DeleteFileA", reinterpret_cast<void*>(&deleteFile)},
    };
    void undoShareImports() {
        for (const auto& item : imports) item.patch->remove();
        CloseHandle(ready);
        CloseHandle(serversDone);
        ready = serversDone = nullptr;
        setLimit = nullptr;
    }
}

bool installToyBoxShare(HMODULE host, const Config& options) {
    if (!options.toyBoxShare) return true;
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!codeMatches(base + ToyBoxProfile::slotFormatter, ToyBoxProfile::slotFormatterPattern) ||
        !codeMatches(base + ToyBoxProfile::setLimit,ToyBoxProfile::setLimitPattern) ||
        !callsTo(base,ToyBoxProfile::setLimitCaller,ToyBoxProfile::totalSets) ||
        !codeMatches(base + ToyBoxProfile::setPrefix,ToyBoxProfile::setPrefixPattern) ||
        !codeMatches(base + ToyBoxProfile::versionWriter, ToyBoxProfile::versionPattern) ||
        !codeMatches(base + ToyBoxProfile::directoryReader, ToyBoxProfile::directoryPattern) ||
        !codeMatches(base + ToyBoxProfile::ugcHeaderReader, ToyBoxProfile::ugcPattern) ||
        !codeMatches(base + ToyBoxProfile::legacyReader, ToyBoxProfile::legacyPattern)) {
        log("Toy Box Share: native save profile differs; nothing changed.");
        return false;
    }
    gameFolder = pluginDirectory();
    cacheFolder = gameFolder + L"toyboxes\\.cache";
    if (!toyboxes::safeCachePath(cacheFolder)) {
        log("Toy Box Share: REFUSED unsafe cache path; native saves retained."); return false;
    }
    CreateDirectoryW((gameFolder + L"toyboxes").c_str(), nullptr);
    CreateDirectoryW(cacheFolder.c_str(), nullptr);
    SetFileAttributesW(cacheFolder.c_str(), FILE_ATTRIBUTE_HIDDEN);
    emptyBody=cacheFolder+L"\\empty-set-body.bin";
    if (!toyboxes::safeCachePath(emptyBody)) return false;
    const auto body=toyboxes::pcFile(toyboxes::encode(std::string("zoneglobal =\r\n{\r\n}\r\n")+'\0'));
    const auto bodyHandle=CreateFileW(emptyBody.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr);
    DWORD written{};
    const bool bodyReady=bodyHandle!=INVALID_HANDLE_VALUE &&
        WriteFile(bodyHandle,body.data(),static_cast<DWORD>(body.size()),&written,nullptr) && written==body.size();
    if (bodyHandle!=INVALID_HANDLE_VALUE) CloseHandle(bodyHandle);
    if (!bodyReady) { log("Toy Box Share: cannot prepare native set body."); return false; }
    emptyBodySize=written;
    for (std::size_t start = 0; start < options.toyBoxServers.size();) {
        auto end = options.toyBoxServers.find_first_of(L" ;,\t", start);
        if (end == std::wstring::npos) end = options.toyBoxServers.size();
        if (end > start) servers.push_back(options.toyBoxServers.substr(start, end - start));
        start = end + 1;
    }
    maximum = options.toyBoxMaximum;
    serverLimits.maxPackage = static_cast<std::uint64_t>(options.toyBoxServerPackageMB) << 20;
    serverLimits.maxMirror = static_cast<std::uint64_t>(options.toyBoxServerMirrorMB) << 20;
    ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    serversDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ready || !serversDone) {
        if (ready) CloseHandle(ready);
        if (serversDone) CloseHandle(serversDone);
        ready=serversDone=nullptr;
        return false;
    }
    for (const auto& item : imports)
        if (!item.patch->install(host, "KERNEL32.dll", item.name, item.detour)) {
            undoShareImports();
            log("Toy Box Share: the game's %s import was not found; nothing changed.", item.name);
            return false;
        }
    setLimit=reinterpret_cast<std::uint32_t*>(base+ToyBoxProfile::setLimit+1);
    active = true;
    return true;
}

void startToyBoxShare(bool scriptsReady) {
    if (!active) return;
    HANDLE thread{};
    if (scriptsReady && catalogueApi.loadBuffer) {
        thread = CreateThread(nullptr, 0, &worker, nullptr, 0, nullptr);
        if (!thread) log("Toy Box Share: background thread refused (Win32 %lu).", GetLastError());
    } else {
        log("Toy Box Share: Lua menu filters unavailable. Native saves only.");
    }
    if (!thread) {
        undoShareImports();
        active = false;
        return;
    }
    SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
    CloseHandle(thread);
    char folder[MAX_PATH * 3]{};
    WideCharToMultiByte(CP_UTF8, 0, gameFolder.c_str(), -1, folder, sizeof(folder), nullptr, nullptr);
    log("Toy Box Share: enabled; Toy Boxes from %stoyboxes%s.", folder,
        servers.empty() ? "" : " and the configured servers");
}
}
