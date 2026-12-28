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
static int toyBoxesHas(lua_State* state) { lua_pushboolean(state,std::string_view(luaL_checkstring(state,1))=="ToyBoxes"); return 1; }
static int ignoreLog(lua_State*) { return 0; }
// Runs the save-list patch on the game's own GameSaveLoadUGCBase bytecode and lists slot 1
// (a player save) and slot 301 (the imported set) through the native callbacks. Returns the
// listed slots, "skip" without the optional installed fixture, or "error: ...".
static std::string savedList(const char* catalogue,bool viaGameLoad=false) {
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
        UGC_GetClientPageSize=function() return 1,1,2,1,2,2 end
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
                    if(luaL_dostring(state,R"lua(
                        local function noop() end
                        local menu=setmetatable({allowUpdate=true,listData={},selectedId=1,menuName='GameLoad',
                            SetFocus=noop,Rebuild=noop,UpdateDetailsPanelData=noop,RequestScreenShot=noop},{__index=Class})
                        if Catalogue~='' then menu.literalCrabCatalogue=Catalogue end
                        Class:ClearList(); menu:ClearList()
                        for indx,slot in ipairs({1,301}) do
                            menu:UpdateListIndex({slotset=slot,indx=indx-1,name='Box'..slot,playset='ToyBox',timePlayed=0,slotlevel=0})
                        end
                        menu:UpdateUIList({count=2,maxCount=2})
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
    ready=CreateEventW(nullptr,TRUE,TRUE,nullptr); serversDone=CreateEventW(nullptr,TRUE,TRUE,nullptr);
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
    publish({box}); check(*setLimit==301,"verified native set capacity includes virtual set");
#ifdef LITERALCRAB_CATALOGUE_TESTS
    check(catalogueCount("local")==1 && catalogueCount("server")==0,"native catalogue separates source categories");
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
    CloseHandle(ready);CloseHandle(serversDone);ready=serversDone=nullptr;
    setLimit=nullptr;VirtualFree(slotPage,0,MEM_RELEASE);
    std::printf("PASS: %u Toy Box Share filesystem, protection and slot checks\n",checks);
}
