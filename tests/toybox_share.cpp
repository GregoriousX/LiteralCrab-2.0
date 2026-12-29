// SPDX-License-Identifier: GPL-3.0-only
// The actual IAT detours driven by real Win32 files under this project's test directory.
#include "../src/toybox_share.cpp"
#include <filesystem>
#include <fstream>
#include <set>
#include <array>
#include <cstdio>
#include <iterator>
#include <string_view>
#ifdef LITERALCRAB_CATALOGUE_TESTS
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
static unsigned catalogueCount(const char* category) {
    auto* state=luaL_newstate();
    crabe::mods::LuaApi api;
    api.loadBuffer=&luaL_loadbuffer; api.pcall=&lua_pcall; api.toLString=&lua_tolstring;
    crabe::di2::bindToyBoxCatalogue(api);
    lua_pushcfunction(state,&crabe::di2::toyBoxCatalogue);lua_pushstring(state,category);
    const auto status=lua_pcall(state,1,1,0);
    const auto count=!status && lua_istable(state,-1) ? static_cast<unsigned>(lua_objlen(state,-1)) : UINT_MAX;
    lua_close(state);return count;
}
static int importedSlot(unsigned slot) {
    auto* state=luaL_newstate();
    crabe::mods::LuaApi api;
    api.loadBuffer=&luaL_loadbuffer; api.pcall=&lua_pcall; api.toLString=&lua_tolstring;
    crabe::di2::bindToyBoxCatalogue(api);
    lua_pushcfunction(state,&crabe::di2::toyBoxCatalogue);
    lua_pushstring(state,"imported");
    lua_pushinteger(state,static_cast<lua_Integer>(slot));
    const auto status=lua_pcall(state,2,1,0);
    const int result=!status && lua_isboolean(state,-1) ? lua_toboolean(state,-1) : -1;
    lua_close(state);
    return result;
}
static int toyBoxesHas(lua_State* state) { lua_pushboolean(state,std::string_view(luaL_checkstring(state,1))=="ToyBoxes"); return 1; }
static int ignoreLog(lua_State*) { return 0; }
// Runs the save-list patch on the game's own GameSaveLoadUGCBase bytecode and lists the
// given slots through the native callbacks. Returns the listed slots, "skip" without the
// optional installed fixture, or "error: ...".
static std::string savedListSlots(const char* catalogue,const std::vector<unsigned>& slots,bool viaGameLoad=false) {
    std::ifstream in(std::filesystem::path(LITERALCRAB_TEST_ROOT)/"installed/gamesaveloadugcbase-le.lua",std::ios::binary);
    if(!in) return "skip";
    const std::string code(std::istreambuf_iterator<char>(in),{});
    auto* state=luaL_newstate(); luaL_openlibs(state);
    crabe::mods::LuaApi api;
    api.loadBuffer=&luaL_loadbuffer; api.pcall=&lua_pcall; api.toLString=&lua_tolstring;
    crabe::di2::bindToyBoxCatalogue(api);
    std::string result;
    const auto fail=[&] { result="error: "+std::string(lua_tostring(state,-1) ? lua_tostring(state,-1) : "?"); };
    if(luaL_dostring(state,R"lua(
        platform='TARGET_WIN32'
        local base={}
        package.preload.ClassFactory=function() return {CreateClass=function(name,parent)
            return setmetatable({superClass=function() return parent end},{__index=parent}) end} end
        package.preload.MenuBase=function() return base end
        package.preload.FSM_Standard=function() return {} end
        UGC_GetClientPageSize=function() return 1,1,#Slots,1,#Slots,#Slots end
        LiteralCrab={}
    )lua")) fail();
    else {
        lua_getglobal(state,"LiteralCrab");
        lua_pushcfunction(state,&toyBoxesHas); lua_setfield(state,-2,"has");
        lua_pushcfunction(state,&crabe::di2::toyBoxCatalogue); lua_setfield(state,-2,"ToyBoxes");
        lua_pop(state,1);
        if(luaL_loadbuffer(state,code.data(),code.size(),"=GameSaveLoadUGCBase") || lua_pcall(state,0,1,0)) fail();
        else {
            // The catalogue patch runs on the base class itself and, from GameLoad, on its global.
            const auto patch=crabe::di2::toyBoxShareCataloguePatch;
            if(luaL_loadbuffer(state,patch.data(),patch.size(),"=save list") ) fail();
            else {
                if(viaGameLoad) lua_newtable(state); else lua_pushvalue(state,-2);
                lua_pushnil(state); lua_pushcfunction(state,&ignoreLog);
                if(lua_pcall(state,3,0,0)) fail();
                else {
                    lua_setglobal(state,"Class");
                    lua_pushstring(state,catalogue); lua_setglobal(state,"Catalogue");
                    lua_createtable(state,static_cast<int>(slots.size()),0);
                    for(std::size_t i=0;i<slots.size();++i) {
                        lua_pushinteger(state,static_cast<lua_Integer>(slots[i]));
                        lua_rawseti(state,-2,static_cast<int>(i+1));
                    }
                    lua_setglobal(state,"Slots");
                    if(luaL_dostring(state,R"lua(
                        local function noop() end
                        local menu=setmetatable({allowUpdate=true,listData={},selectedId=1,menuName='GameLoad',
                            SetFocus=noop,Rebuild=noop,UpdateDetailsPanelData=noop,RequestScreenShot=noop},{__index=Class})
                        if Catalogue~='' then menu.literalCrabCatalogue=Catalogue end
                        Class:ClearList(); menu:ClearList()
                        for indx,slot in ipairs(Slots) do
                            menu:UpdateListIndex({slotset=slot,indx=indx-1,name='Box'..slot,playset='ToyBox',timePlayed=0,slotlevel=0})
                        end
                        menu:UpdateUIList({count=#Slots,maxCount=#Slots})
                        local out={}
                        for _,row in ipairs(menu.listData) do out[#out+1]=tostring(row.slotset)..'@'..tostring(row.indx) end
                        return table.concat(out,',')..'/'..tostring(menu.clientTotalItems)
                    )lua")) fail();
                    else result=lua_tostring(state,-1);
                }
            }
        }
    }
    lua_close(state); return result;
}
static std::string savedList(const char* catalogue,bool viaGameLoad=false) {
    return savedListSlots(catalogue,{1,301},viaGameLoad);
}
#endif
namespace fs=std::filesystem;
using namespace crabe::di2;
static unsigned checks{};
static void check(bool ok,const char* label) {
    ++checks; if(!ok) { std::fprintf(stderr,"FAIL: %s\n",label); std::exit(1); }
}
static void write(const fs::path& file,const char* content) {
    fs::create_directories(file.parent_path()); std::ofstream(file,std::ios::binary)<<content;
}
static std::string readHandle(HANDLE handle) {
    char buffer[128]{}; DWORD count{};
    check(ReadFile(handle,buffer,sizeof(buffer),&count,nullptr)!=FALSE,"read virtual file");
    CloseHandle(handle); return {buffer,count};
}
static std::set<std::string> listing(const std::string& pattern) {
    WIN32_FIND_DATAA data{}; const auto handle=findFirst(pattern.c_str(),&data);
    check(handle!=INVALID_HANDLE_VALUE,"native folder enumeration");
    std::set<std::string> names{data.cFileName};
    unsigned budget=0;
    while(findNext(handle,&data)) { check(++budget<32,"enumeration terminates"); names.insert(data.cFileName); }
    check(GetLastError()==ERROR_NO_MORE_FILES,"correct find termination status");
    check(findClose(handle)!=FALSE,"close native enumeration");
    return names;
}
static unsigned listingCount(const std::string& pattern,unsigned budgetLimit=32768) {
    WIN32_FIND_DATAA data{}; const auto handle=findFirst(pattern.c_str(),&data);
    check(handle!=INVALID_HANDLE_VALUE,"large folder enumeration");
    unsigned count=1;
    while(findNext(handle,&data)) check(++count<budgetLimit,"large enumeration terminates");
    check(GetLastError()==ERROR_NO_MORE_FILES,"large enumeration termination status");
    check(findClose(handle)!=FALSE,"close large enumeration");
    return count;
}
static DWORD writeNativeSave(const fs::path& file,const char* content) {
    fs::create_directories(file.parent_path());
    const auto path=file.string();
    SetLastError(0);
    const auto handle=createFile(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    const DWORD status=GetLastError();
    check(handle!=INVALID_HANDLE_VALUE,"native save creation succeeds");
    DWORD written{};
    const auto size=static_cast<DWORD>(std::strlen(content));
    check(WriteFile(handle,content,size,&written,nullptr)!=FALSE && written==size,"native save payload written");
    CloseHandle(handle);
    return status;
}
int main() {
    Config off;
    check(installToyBoxShare(GetModuleHandleW(nullptr),off),"default feature doesn't install");
    check(!toyBoxShareActive(),"default has no virtual slots");
    Config requested; requested.toyBoxShare=true;
    check(!installToyBoxShare(GetModuleHandleW(nullptr),requested),"different executable refuses profile before file changes");
    findFirstImport.original=reinterpret_cast<void*>(&FindFirstFileA);
    findNextImport.original=reinterpret_cast<void*>(&FindNextFileA);
    findCloseImport.original=reinterpret_cast<void*>(&FindClose);
    createFileImport.original=reinterpret_cast<void*>(&CreateFileA);
    attributesImport.original=reinterpret_cast<void*>(&GetFileAttributesA);
    attributesExImport.original=reinterpret_cast<void*>(&GetFileAttributesExA);
    deleteImport.original=reinterpret_cast<void*>(&DeleteFileA);
    ready=CreateEventW(nullptr,TRUE,TRUE,nullptr);
    const auto root=fs::path(LITERALCRAB_TEST_ROOT)/("toybox-share-"+std::to_string(GetCurrentProcessId()));
    const auto folder=root/"SavedGame/user0";
    write(folder/"P0","real profile unchanged"); write(root/"cache/box.u","virtual data");
    write(root/"cache/box.uh","virtual header");
    auto slotPage=VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    check(slotPage!=nullptr,"slot-limit storage"); setLimit=static_cast<std::uint32_t*>(slotPage); *setLimit=300;
    crabe::toyboxes::Toybox box;
    box.name="Fixture"; box.signature=11; box.files[0]=(root/"cache/box.u").wstring();
    box.files[1]=(root/"cache/box.uh").wstring(); box.sizes[0]=12; box.sizes[1]=14;
    emptyBody=(root/"cache/body.bin").wstring(); write(root/"cache/body.bin","empty set body"); emptyBodySize=14;
    const auto late=root/"SavedGame/user2";
    write(late/"SRR301B","real slot before first download");
    write(late/"EHRR301","real header before first download");
    const auto created=root/"SavedGame/user3";
    write(created/"P0","third profile");
    servers={L"http://offline.invalid/"};
    publish({});
    const auto start=GetTickCount64();
    check(listing((created/"*.*").string()).count("P0"),"empty library records clean profile");
    check(GetTickCount64()-start<2000,"first listing does not wait for server sync");
    servers.clear();
    writeNativeSave(created/"SRR301A","newly saved before first download");
    check(listing((late/"*.*").string()).count("SRR301B"),"empty library records native slots");
    box.online=true;
    publish({box});
#ifdef LITERALCRAB_CATALOGUE_TESTS
    check(catalogueCount("server")==0 && importedSlot(301)==0,"late server entry cannot claim an existing set");
    if (const auto ordinary=savedList(""); ordinary!="skip")
        check(ordinary=="1@0,301@1/2","late download keeps the real save visible before a rescan");
#endif
    const auto lateRead=createFile((late/"SRR301B").string().c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    check(lateRead!=INVALID_HANDLE_VALUE && readHandle(lateRead)=="real slot before first download",
        "late download preserves real file reads");
    check(createFile((late/"SRR301A").string().c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr)==INVALID_HANDLE_VALUE,
        "late download never exposes virtual world alongside real slot");
    writeNativeSave(late/"SRR301C","companion world on real slot");
    check(deleteFile((late/"SRR301C").string().c_str())!=FALSE,"real slot companion world remains writable and deletable");
    {
        std::lock_guard guard(scanLock);
        catalogueFolder=(created/"").string();
    }
#ifdef LITERALCRAB_CATALOGUE_TESTS
    check(catalogueCount("server")==0 && importedSlot(301)==0,"newly created native save invalidates empty-scan cache");
    if (const auto ordinary=savedList(""); ordinary!="skip")
        check(ordinary=="1@0,301@1/2","newly created native save stays visible before a rescan");
#endif
    box.online=false;
    listing((folder/"*.*").string());
    publish({box}); check(*setLimit==301,"verified native set capacity includes virtual set");
#ifdef LITERALCRAB_CATALOGUE_TESTS
    check(catalogueCount("local")==1 && catalogueCount("server")==0 && importedSlot(301)==1,
        "native catalogue separates source categories");
    if (const auto reversed=savedListSlots("",{301,1}); reversed!="skip")
        check(reversed=="1@1/1","imported-first ordering preserves native SaveInfo index");
#endif
    const auto pattern=(folder/"*.*").string();
    check(isSaveListing(pattern.c_str()),"DI2 user0 listing recognized");
    check(!isSaveListing((root/"Other/user0/*.*").string().c_str()),"unrelated listing untouched");
    check(!isSaveListing((root/"SavedGame/user9/*.*").string().c_str()),"invalid user context refused");
    const auto names=listing(pattern);
    check(names.count("P0") && names.count("SRR301A") && names.count("SHRR301A") && names.count("EHRR301") && names.count("ERR301") && !names.count("SCRR301A"),
        "native DI2 set and world files without missing screenshot");
    const auto secondFolder=root/"SavedGame/user1";
    write(secondFolder/"P0","second profile unchanged");
    check(listing((secondFolder/"*.*").string()).count("SRR301A")!=0,"second local user gets matching virtual listing");
    const auto secondRead=createFile((secondFolder/"SRR301A").string().c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    check(secondRead!=INVALID_HANDLE_VALUE && readHandle(secondRead)=="virtual data","secondary user resolves virtual files");
    check(createFile((secondFolder/"SRR301A").string().c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr)==INVALID_HANDLE_VALUE,
        "secondary user virtual namespace is write protected");
    for(const char* name:{"SRR301A"}) {
        const auto path=(folder/name).string();
        const auto handle=createFile(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        check(handle!=INVALID_HANDLE_VALUE && readHandle(handle)=="virtual data","first world reads the cache");
        check(attributes(path.c_str())!=INVALID_FILE_ATTRIBUTES,"virtual file attributes");
    }
    check(attributes((folder/"SRR301B").string().c_str())==INVALID_FILE_ATTRIBUTES,"world B is absent, never aliases world A");
    check(createFile((folder/"SRR301B").string().c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr)==INVALID_HANDLE_VALUE && GetLastError()==ERROR_ACCESS_DENIED,"absent worlds stay write protected");
    for(const char* name:{"EHRR301","ERR301"}) {
        const auto h=createFile((folder/name).string().c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
        check(h!=INVALID_HANDLE_VALUE,"native set header and body resolve"); if(h!=INVALID_HANDLE_VALUE) CloseHandle(h);
    }
    WIN32_FILE_ATTRIBUTE_DATA metadata{};
    check(attributesEx((folder/"SHRR301A").string().c_str(),GetFileExInfoStandard,&metadata) && metadata.nFileSizeLow==14,
        "metadata comes from cache");
    for(DWORD access:std::array<DWORD,6>{GENERIC_WRITE,FILE_WRITE_ATTRIBUTES,FILE_WRITE_EA,DELETE,WRITE_DAC,WRITE_OWNER}) {
        const auto path=(folder/"SRR301A").string();
        check(createFile(path.c_str(),access,0,nullptr,OPEN_EXISTING,0,nullptr)==INVALID_HANDLE_VALUE &&
            GetLastError()==ERROR_ACCESS_DENIED,"virtual slot rejects all write and ownership requests");
    }
    for(const char* name:{"SRR301A","SCRR301A"}) {
        const auto path=(folder/name).string();
        check(createFile(path.c_str(),GENERIC_READ,0,nullptr,OPEN_ALWAYS,0,nullptr)==INVALID_HANDLE_VALUE &&
            GetLastError()==ERROR_ACCESS_DENIED,"missing virtual screenshot cannot create a real save file");
    }
    check(createFile((folder/"SRR301A").string().c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_FLAG_DELETE_ON_CLOSE,nullptr)==
        INVALID_HANDLE_VALUE && GetLastError()==ERROR_ACCESS_DENIED,"delete-on-close refused");
#ifdef LITERALCRAB_CATALOGUE_TESTS
    if(const auto ordinary=savedList(""); ordinary!="skip") {
        if(ordinary.rfind("error",0)==0) std::fprintf(stderr,"%s\n",ordinary.c_str());
        check(ordinary=="1@0/1","ordinary native save list keeps only player saves");
        check(savedList("local")=="1@0,301@1/2","catalogue instances still receive imported native sets");
        check(savedList("",true)=="1@0/1","GameLoad target also filters the shared save-list base class");
    }
    write(secondFolder/"SRR301B","second profile real save");
    write(secondFolder/"EHRR301","second profile header");
    const auto secondReal = listing((secondFolder/"*.*").string());
    check(secondReal.count("SRR301B") && !secondReal.count("SRR301A"),"second profile owns slot 301");
    check(catalogueCount("local")==0,"second profile collision hides the import");
    if (const auto ordinary=savedList(""); ordinary!="skip")
        check(ordinary=="1@0,301@1/2","second profile keeps its real save in the menu");
    check(listing(pattern).count("SRR301A") && catalogueCount("local")==1,"switching back restores the import");
    if (const auto ordinary=savedList(""); ordinary!="skip")
        check(ordinary=="1@0/1","first profile still filters the imported slot");
#endif
    check(deleteFile((folder/"SRR301A").string().c_str()),"delete hides the virtual box");
    check(deleteFile((folder/"SHRR301A").string().c_str()),"native multi-file deletion remains successful after hiding");
    check(fs::exists(root/"cache/box.u"),"menu delete retains cache and source");
    check(attributes((folder/"SRR301A").string().c_str())==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND,
        "hidden virtual data absent from reads");
    check(createFile((folder/"SRR301A").string().c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr)==INVALID_HANDLE_VALUE &&
        GetLastError()==ERROR_ACCESS_DENIED,"hiding never releases the virtual write namespace");
    check(!listing(pattern).count("SRR301A"),"hidden boxes removed from later listings");
#ifdef LITERALCRAB_CATALOGUE_TESTS
    check(catalogueCount("local")==0,"hidden slots excluded from native Lua catalogue");
#endif
    hidden.clear(); write(folder/"SRR301B","real slot wins");
    check(!listing(pattern).count("SHRR301A"),"real world collision excludes whole virtual box");
#ifdef LITERALCRAB_CATALOGUE_TESTS
    check(catalogueCount("local")==0,"real world collision excluded from native Lua catalogue");
#endif
#ifdef LITERALCRAB_CATALOGUE_TESTS
    if(const auto ordinary=savedList(""); ordinary!="skip")
        check(ordinary=="1@0,301@1/2","a real save in an imported slot stays in the ordinary list");
#endif
    auto handle=createFile((folder/"SRR301B").string().c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    check(handle!=INVALID_HANDLE_VALUE && readHandle(handle)=="real slot wins","real files override all virtual aliases");
    publish({box}); check(*setLimit==301,"refresh keeps stable slots");
    publish({}); check(*setLimit==301 && isHidden(11),"removed package doesn't recycle its slot");
    const auto profileHandle=CreateFileW((folder/"P0").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    check(readHandle(profileHandle)=="real profile unchanged","existing profile bytes unchanged");
    check(!fs::exists(folder/"SRR301A") && !fs::exists(folder/"SHRR301A") && !fs::exists(folder/"SCRR301A"),"no virtual files written in save folder");

    // Newly created native save in slot 302 after scanning user0, followed by late publication of slot 302.
    hidden.clear();
    fs::remove(folder/"SRR301B");
    publish({box});
    check(listing(pattern).count("SRR301A")!=0,"clean user0 restores virtual slot 301");
    check(writeNativeSave(folder/"SRR302A","new native save 302")==0,"initial creation of native slot 302");
    check(writeNativeSave(folder/"SRR302A","updated native save 302")==ERROR_ALREADY_EXISTS,
        "hook preserves ERROR_ALREADY_EXISTS on save overwrite");
    auto secondBox=box;
    secondBox.name="Server Second"; secondBox.signature=12; secondBox.online=true;
    publish({box,secondBox});
    check(*setLimit==302,"second virtual slot extends set limit");
    writeNativeSave(folder/"EHRR302","new native header 302");
#ifdef LITERALCRAB_CATALOGUE_TESTS
    check(catalogueCount("local")==1 && catalogueCount("server")==0 && importedSlot(301)==1 && importedSlot(302)==0,
        "newly created file hides colliding late import without rescan");
    if (const auto ordinary=savedListSlots("",{1,301,302}); ordinary!="skip")
        check(ordinary=="1@0,302@2/2","newly created slot 302 stays in ordinary list without rescan");
#endif
    // Secondary profile without slot 302 still receives the new virtual slot and write protection.
    fs::remove(secondFolder/"SRR301B"); fs::remove(secondFolder/"EHRR301");
    const auto secondNames=listing((secondFolder/"*.*").string());
    check(secondNames.count("SRR301A") && secondNames.count("SRR302A"),"other profile lists both virtual slots");
    check(createFile((secondFolder/"SRR302A").string().c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr)==INVALID_HANDLE_VALUE &&
        GetLastError()==ERROR_ACCESS_DENIED,"other profile keeps live write protection on slot 302");
#ifdef LITERALCRAB_CATALOGUE_TESTS
    check(catalogueCount("local")==1 && catalogueCount("server")==1 && importedSlot(302)==1,
        "other profile catalogue includes slot 302");
#endif
    // Switching back to user0 and deleting real slot 302 immediately restores virtual slot 302 and write protection.
    const auto user0With302=listing(pattern);
    check(user0With302.count("SRR301A") && user0With302.count("SRR302A") && !user0With302.count("SHRR302A"),
        "user0 listing keeps real slot 302 and excludes virtual alias");
    check(deleteFile((folder/"SRR302A").string().c_str())!=FALSE && deleteFile((folder/"EHRR302").string().c_str())!=FALSE,
        "deleting real slot 302 files succeeds");
    check(createFile((folder/"SRR302A").string().c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr)==INVALID_HANDLE_VALUE &&
        GetLastError()==ERROR_ACCESS_DENIED,"deleting real save immediately restores live virtual write protection");
#ifdef LITERALCRAB_CATALOGUE_TESTS
    check(catalogueCount("server")==1 && importedSlot(302)==1,
        "deleting real save invalidates collision cache before rescan");
#endif

    // Scale regression: 5,000 entries across directory scan, catalogue and ordinary save-list filtering.
    {
        writeNativeSave(folder/"SRR350B","real save among 5000 imports");
        Library large(5000,secondBox);
        for(unsigned i=0;i<5000;++i) {
            large[i].signature=11+i;
            large[i].online=(i!=0);
        }
        publish(std::move(large));
        check(*setLimit==5300,"set limit scales to 5,000 virtual slots");
        const auto scanStart=GetTickCount64();
        const auto totalFiles=listingCount(pattern);
        const auto scanMs=GetTickCount64()-scanStart;
        // Real entries: ".", "..", "P0", "SRR350B" (4) + 4,999 non-colliding virtual boxes * 4 files each = 20,000.
        check(totalFiles==20000 && scanMs<2000,"5,000-entry directory scan enumerates virtual files quickly");
#ifdef LITERALCRAB_CATALOGUE_TESTS
        const auto catStart=GetTickCount64();
        const auto serverCount=catalogueCount("server");
        const auto catMs=GetTickCount64()-catStart;
        // 4,999 online boxes minus 1 colliding native slot (350) = 4,998.
        check(serverCount==4998 && catMs<500,"5,000-entry catalogue query avoids per-slot filesystem searches");
        std::vector<unsigned> allSlots;
        allSlots.reserve(5001);
        allSlots.push_back(1);
        for(unsigned s=301;s<=5300;++s) allSlots.push_back(s);
        const auto filterStart=GetTickCount64();
        const auto filtered=savedListSlots("",allSlots);
        const auto filterMs=GetTickCount64()-filterStart;
        if(filtered!="skip")
            check(filtered=="1@0,350@50/2" && filterMs<1000,
                "5,000-entry ordinary save list keeps only player saves quickly");
#endif
        fs::remove(folder/"SRR350B");
    }

    active=true;
    void* slot=reinterpret_cast<void*>(&findFirst);
    findFirstImport.slot=&slot;
    findFirstImport.replacement=slot;
    startToyBoxShare(false);
    check(!toyBoxShareActive() && !ready && !setLimit && slot==findFirstImport.original,
        "Lua installation failure restores native imports before any worker starts");
    VirtualFree(slotPage,0,MEM_RELEASE);
    std::printf("PASS: %u Toy Box Share filesystem, protection and slot checks\n",checks);
}
