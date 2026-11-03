// SPDX-License-Identifier: GPL-3.0-only
// Exercise production compilation, ownership and Lua patches without running DI2.
#include "../src/character_customization.cpp"
#include "character_freedom_data.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
using namespace crabe::di2;
using namespace crabe::mods;
namespace {
LuaApi api;
void check(bool value,const char* reason) {
    if (!value) { std::printf("FAIL: %s\n",reason); std::exit(1); }
}
void capture(const char* format,...) { (void)format; }
int run(lua_State* state,const std::string& code,const char* name="",int results=0) {
    int status=crabe::mods::loadBuffer(state,code.data(),code.size(),name);
    if (!status) status=lua_pcall(state,0,results,0);
    if (status) std::printf("Lua error: %s\n",lua_tostring(state,-1));
    return status;
}
void execute(lua_State* state,const char* code) {
    if (luaL_dostring(state,code)) {
        std::printf("Lua assertion: %s\n",lua_tostring(state,-1)); std::exit(1);
    }
}
std::string packet(unsigned id,const std::string& rows) {
    return "Data={Type='Customization',Databases={{Type='Customization',Version=0.3,DBName='Avatar',ID="+
        std::to_string(id)+",Keep=7,Records={"+rows+"}}}}";
}
const std::string core=packet(2,
    "Categories={{UID=10,name='Body'}},Prebuilt={{UID=100,name='Native',Keep=true,groups={{10,200,-1}}}},"
    "Items={{UID=200,name='NativeItem'}},Materials={{UID=300,name='NativeMaterial',setName='NativeSet'}}");
const std::string visitorRows=
    "Prebuilt={{UID=101,name='CrystalVisitor',groups={{10,201,-1}}}},"
    "Items={{UID=201,name='CrystalItem',categories={10},groupCategoryID=10,materialUID=301,"
    "pieceUID=-1,locatorID=-1,defaultColorUID=-1,colorSetUID=-1}},"
    "Materials={{UID=301,name='CrystalMaterial',setName='BodySet'}}";
void synthetic(const std::string& visitor=visitorRows) {
    customizationSources={{{"core",core},{"cars",packet(62,"Prebuilt={},Items={},Materials={}")},
        {"incredibles",packet(107,"Prebuilt={},Items={},Materials={}")},
        {"loneranger",packet(47,"Prebuilt={},Items={},Materials={}")},
        {"monsters",packet(77,"Prebuilt={},Items={},Materials={}")},
        {"pirates",packet(92,"Prebuilt={},Items={},Materials={}")},
        {"toybox",packet(17,visitor)+"; HiddenCustomizationGlobal=true"},
        {"toystory",packet(32,"Prebuilt={},Items={},Materials={}")}}};
    compileCustomization=api.loadBuffer; customizationTop=api.getTop;
    restoreCustomizationTop=api.setTop; customizationString=api.toLString;
    customizationBoolean=api.pushBoolean; customizationLog=&capture;
    customizationOwnership.clear(); customizationOwnershipCommitted=false;
    api.adapters={{"CharacterCustomization",&originalCharacterCustomization},
        {"CommitCharacterCustomization",&commitCharacterCustomization},
        {"OwnsCharacterCustomization",&ownsCharacterCustomization}};
}
void configureRuntime() {
    Index patches; addCharacterFreedomPatches(patches);
    check(configure(api,std::move(patches),&capture,false),"production Lua runtime configured");
}
lua_State* patched(const std::string& source,const char* name="") {
    auto* state=luaL_newstate();
    check(run(state,source,name)==0,"patch executes in bare native data state");
    luaL_openlibs(state);
    return state;
}
std::string sourceFor(std::string_view package) {
    for (const auto& source : customizationSources) if (source.package==package) return source.bytes;
    return {};
}
void refusal(const std::string& bad) {
    synthetic(bad); configureRuntime(); auto* state=patched(core);
    execute(state,"assert(#Data.Databases[1].Records.Prebuilt==1 and #Data.Databases[1].Records.Items==1 and #Data.Databases[1].Records.Materials==1)");
    check(!customizationOwnershipCommitted,"refusal leaves ownership uncommitted");
    lua_close(state);
}
}
int main() {
    auto* library=luaL_newstate(); luaL_openlibs(library);
    api.loadBuffer=&luaL_loadbuffer; api.getTop=&lua_gettop; api.setTop=&lua_settop;
    api.pushValue=&lua_pushvalue; api.insert=&lua_insert; api.pushClosure=&lua_pushcclosure;
    api.pcall=&lua_pcall; api.toLString=&lua_tolstring; api.pushBoolean=&lua_pushboolean;
    for (const char* name : {"_G","table","string","math"}) {
        lua_getglobal(library,name); lua_pushnil(library);
        while (lua_next(library,-2)) {
            if (lua_type(library,-2)==LUA_TSTRING && lua_iscfunction(library,-1)) {
                std::string qualified=!std::strcmp(name,"_G") ? "" : std::string(name)+".";
                qualified+=lua_tostring(library,-2);
                api.library.push_back({qualified,lua_tocfunction(library,-1)});
            }
            lua_pop(library,1);
        }
        lua_pop(library,1);
    }
    lua_close(library);
    synthetic(); configureRuntime();
    auto* before=patched(packet(17,visitorRows));
    execute(before,"assert(#Data.Databases[1].Records.Prebuilt==1)");lua_close(before);
    auto* state=patched(core);
    execute(state,"assert(Data.Databases[1].ID==2 and Data.Databases[1].Keep==7 and #Data.Databases[1].Records.Prebuilt==2 and Data.Databases[1].Records.Prebuilt[1].Keep and HiddenCustomizationGlobal==nil)");
    check(ownsCustomizationRecord("Prebuilt","101") && ownsCustomizationRecord("I","201") &&
        ownsCustomizationRecord("M","301") && ownsCustomizationRecord("P","100") &&
        ownsCustomizationRecord("Categories","10"),"Core owns native and visitor UIDs");
    check(run(state,"return Data","@cust__lua.lua",1)==0,"Core patch repeats safely");lua_settop(state,0);
    execute(state,"assert(#Data.Databases[1].Records.Prebuilt==2)");
    auto* later=patched(packet(17,visitorRows)+"; Data.Databases[2]={DBName='Other',Keep=true}");
    execute(later,"assert(Data.Databases[1].ID==17 and Data.Databases[1].Keep==7 and #Data.Databases[1].Records.Prebuilt==0 and #Data.Databases[1].Records.Items==0 and #Data.Databases[1].Records.Materials==0 and Data.Databases[2].Keep)");
    // A native file-ID unload of the later packet has no visitor rows to remove.
    execute(state,"assert(Data.Databases[1].Records.Prebuilt[2].name=='CrystalVisitor')");
    lua_close(later);lua_close(state);
    later=patched(packet(1,
        "Categories={{UID=10,name='Body'}},Prebuilt={{UID=100,name='Native'}},"
        "Items={{UID=200,name='NativeItem'}},Materials={{UID=300,name='NativeMaterial'}}"));
    execute(later,"local r=Data.Databases[1].Records; assert(Data.Databases[1].ID==1 and #r.Categories==0 and #r.Prebuilt==0 and #r.Items==0 and #r.Materials==0)");
    lua_close(later);
    check(commitCustomizationPlan("M:301,P:101,I:201,C:10,P:100,I:200,M:300"),"same normalized ownership plan accepted");
    check(!commitCustomizationPlan("P:102"),"ownership cannot change after publication");
    check(ownsCustomizationRecord("P","101") && !ownsCustomizationRecord("P","102"),"changed plan refused atomically");
    for (const auto* bad : {"","P:0","P:-1","p:1","P:1,","P:1,P:01","P:2147483648","P:1.5"}) {
        std::vector<std::uint64_t> rows;
        check(!parseCustomizationPlan(bad,rows),"malformed ownership refused");
    }
    std::vector<std::uint64_t> embeddedNulRows;
    constexpr char embeddedNul[]="P:1\0,I:2";
    check(!parseCustomizationPlan(std::string_view(embeddedNul,sizeof(embeddedNul)-1),embeddedNulRows),
        "embedded NUL in ownership plan refused");
    std::vector<std::uint64_t> boundary;
    check(parseCustomizationPlan("P:2147483647,I:2147483647",boundary),"UID boundaries and separate kinds retained");
    refusal("Prebuilt={{UID=101,name='CrystalVisitor',groups={{10,999,-1}}}},Items={},Materials={}");
    refusal("Prebuilt={{UID=100,name='WrongName',groups={{10,200,-1}}}},Items={},Materials={}");
    refusal("Prebuilt={},Items={{UID=-1,name='Broken'}},Materials={}");
    synthetic();configureRuntime();
    state=patched(core+"; Data.Databases[1].Records.Materials[2]={UID=301,name='CrystalMaterial',setName='Modded'}");
    execute(state,"assert(Data.Databases[1].Records.Materials[2].setName=='Modded' and #Data.Databases[1].Records.Materials==2)");
    lua_close(state);
    state=patched("DataMap={Playset={},Zone={_core_={Files={'Original'}}}}","@coredatamap.lua");
    execute(state,"assert(#DataMap.Zone._core_.Files==4 and DataMap.Zone._core_.Files[1]=='Original' and DataMap.Zone._core_.Files[2]=='GameDB|gamedb/core/cust_avatar__lua.lua|1|cust' and DataMap.Zone._core_.Files[3]=='Audio|rumpusvehicles.fev' and DataMap.Zone._core_.Files[4]=='Audio|rumpuscarbody.fev')");
    check(run(state,"return DataMap","@coredatamap.lua",1)==0,"Core residency request repeats safely");
    lua_settop(state,0);execute(state,"assert(#DataMap.Zone._core_.Files==4)");lua_close(state);

    const char* exe=std::getenv("DI2_EXE");
    const auto gameDb=std::filesystem::path(exe && exe[0] ? exe : "DisneyInfinity2.exe").parent_path()/"assets"/"gamedb";
    if (std::filesystem::exists(gameDb/"core"/"core.zip")) {
        api.adapters.clear();
        check(bindCharacterCustomization(api,gameDb.wstring(),&capture),"real installed CRC-checked sources bind");
        configureRuntime(); state=patched(sourceFor("core"));
        execute(state,R"lua(
            local r=Data.Databases[1].Records
            assert(Data.Databases[1].ID==2 and #r.Categories==2 and #r.Prebuilt==29 and #r.Items==81 and #r.Materials==60)
            local names={}
            for _,row in ipairs(r.Prebuilt) do names[row.name]=row end
            for _,character in ipairs({'Perry','McQueen','Bob','LoneRanger','Sullivan','JackSparrow','MickeyMouse','Buzz'}) do
                assert(names['Avatar_'..character..'_Exclusive'])
            end
            local function unique(rows) local ids={} for _,row in ipairs(rows) do assert(not ids[row.UID]);ids[row.UID]=true end return ids end
            local items,materials,categories=unique(r.Items),unique(r.Materials),unique(r.Categories)
            unique(r.Prebuilt)
            for _,row in ipairs(r.Prebuilt) do for _,group in ipairs(row.groups) do
                assert(categories[group[1]] and (group[2]==-1 or items[group[2]]))
            end end
            for _,row in ipairs(r.Items) do if row.materialUID and row.materialUID~=-1 then assert(materials[row.materialUID]) end end
        )lua");
        lua_close(state);
        for (const auto* package : {"cars","incredibles","loneranger","monsters","pirates","toybox","toystory"}) {
            later=patched(sourceFor(package));
            execute(later,"local r=Data.Databases[1].Records; assert(Data.Databases[1].ID~=2 and #(r.Prebuilt or {})==0 and #(r.Items or {})==0 and #(r.Materials or {})==0)");
            lua_close(later);
        }
        for (const auto* package : {"core","cars","incredibles","loneranger","monsters","pirates","toybox","toystory"}) {
            crabe::mods::zip::Archive full((gameDb/package/(std::string(package)+".zip")).wstring());
            const auto* member=full.find("cust__lua.lua");check(member!=nullptr,"native full customization packet exists");
            later=patched(full.read(*member));
            execute(later,"local found=false; for _,db in ipairs(Data.Databases) do if db.DBName=='Avatar' then found=true; assert(db.ID~=2 and #(db.Records.Categories or {})==0 and #(db.Records.Prebuilt or {})==0 and #(db.Records.Items or {})==0 and #(db.Records.Materials or {})==0) end end; assert(found and #Data.Databases>1)");
            lua_close(later);
        }
        crabe::mods::zip::Archive startup((gameDb.parent_path()/"startup2.zip").wstring());
        const auto* map=startup.find("gamedb/core/coredatamap.lua");check(map!=nullptr,"native Core residency map exists");
        state=patched(startup.read(*map));
        execute(state,"local count=0; for _,file in ipairs(DataMap.Zone._core_.Files) do if file=='GameDB|gamedb/core/cust_avatar__lua.lua|1|cust' then count=count+1 end end; assert(count==1)");
        lua_close(state);
        std::puts("PASS: installed Crystal customization closure, native full packet and persistent ownership");
    } else std::puts("SKIP: installed customization archives absent");
    std::puts("PASS: customization compiler, private globals, atomic merge, native precedence and cross-state ownership");
    return 0;
}
