/* Native Classic Mac OS 9 LuaFileSystem (lfs) implementation using File Manager. */
#include "mac9_sys.h"

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "../../LFS/lfs.h"

#include <string.h>
#include <stdlib.h>

#define MAC9_DIR_MT "mac9_lfs_dir"

typedef struct Mac9DirIter {
    short vref;
    long dirid;
    short index;
    int closed;
} Mac9DirIter;

static bool get_cat_info_for_spec(const FSSpec *spec, CInfoPBRec *pb)
{
    memset(pb, 0, sizeof(*pb));
    pb->hFileInfo.ioVRefNum = spec->vRefNum;
    pb->hFileInfo.ioDirID = spec->parID;
    pb->hFileInfo.ioNamePtr = (StringPtr)spec->name;
    pb->hFileInfo.ioFDirIndex = 0;
    return PBGetCatInfoSync(pb) == noErr;
}

static int l_attributes(lua_State *L)
{
    const char *path = luaL_checkstring(L, 1);
    const char *attr = luaL_optstring(L, 2, NULL);

    FSSpec spec;
    if (!Mac9_ResolvePathToFSSpec(path, &spec)) {
        lua_pushnil(L);
        lua_pushfstring(L, "cannot obtain information from file '%s'", path);
        return 2;
    }

    CInfoPBRec pb;
    if (!get_cat_info_for_spec(&spec, &pb)) {
        lua_pushnil(L);
        lua_pushfstring(L, "cannot obtain information from file '%s'", path);
        return 2;
    }

    bool is_dir = (pb.hFileInfo.ioFlAttrib & ioDirMask) != 0;
    const char *mode = is_dir ? "directory" : "file";
    lua_Number size = is_dir ? 0.0 : (lua_Number)pb.hFileInfo.ioFlLgLen;
    lua_Number mtime = is_dir ? (lua_Number)pb.dirInfo.ioDrMdDat : (lua_Number)pb.hFileInfo.ioFlMdDat;

    if (attr) {
        if (strcmp(attr, "mode") == 0) {
            lua_pushstring(L, mode);
            return 1;
        }
        if (strcmp(attr, "size") == 0) {
            lua_pushnumber(L, size);
            return 1;
        }
        if (strcmp(attr, "modification") == 0 || strcmp(attr, "change") == 0 || strcmp(attr, "access") == 0) {
            lua_pushnumber(L, mtime);
            return 1;
        }
        lua_pushnil(L);
        return 1;
    }

    lua_newtable(L);
    lua_pushstring(L, mode);
    lua_setfield(L, -2, "mode");
    lua_pushnumber(L, size);
    lua_setfield(L, -2, "size");
    lua_pushnumber(L, mtime);
    lua_setfield(L, -2, "modification");
    lua_pushnumber(L, mtime);
    lua_setfield(L, -2, "change");
    lua_pushnumber(L, mtime);
    lua_setfield(L, -2, "access");
    return 1;
}

static int l_dir_iter(lua_State *L)
{
    Mac9DirIter *d = (Mac9DirIter *)lua_touserdata(L, lua_upvalueindex(1));
    if (!d || d->closed)
        return 0;

    Str255 name;
    name[0] = 0;
    CInfoPBRec pb;
    memset(&pb, 0, sizeof(pb));
    pb.hFileInfo.ioVRefNum = d->vref;
    pb.hFileInfo.ioDirID = d->dirid;
    pb.hFileInfo.ioNamePtr = name;
    pb.hFileInfo.ioFDirIndex = d->index;

    OSErr err = PBGetCatInfoSync(&pb);
    if (err != noErr) {
        d->closed = 1;
        return 0;
    }
    d->index++;

    lua_pushlstring(L, (const char *)(name + 1), (size_t)name[0]);
    return 1;
}

static int l_dir(lua_State *L)
{
    const char *path = luaL_checkstring(L, 1);
    FSSpec spec;
    if (!Mac9_ResolvePathToFSSpec(path, &spec))
        return luaL_error(L, "cannot open %s: path not found", path);

    CInfoPBRec pb;
    if (!get_cat_info_for_spec(&spec, &pb) || !(pb.hFileInfo.ioFlAttrib & ioDirMask))
        return luaL_error(L, "cannot open %s: not a directory", path);

    Mac9DirIter *d = (Mac9DirIter *)lua_newuserdata(L, sizeof(Mac9DirIter));
    d->vref = spec.vRefNum;
    d->dirid = pb.dirInfo.ioDrDirID;
    d->index = 1;
    d->closed = 0;

    luaL_getmetatable(L, MAC9_DIR_MT);
    lua_setmetatable(L, -2);
    lua_pushcclosure(L, l_dir_iter, 1);
    return 1;
}

static int l_mkdir(lua_State *L)
{
    const char *path = luaL_checkstring(L, 1);
    FSSpec spec;
    if (!Mac9_ResolvePathToFSSpec(path, &spec)) {
        lua_pushnil(L);
        lua_pushliteral(L, "invalid path");
        return 2;
    }
    long created_id = 0;
    OSErr err = FSpDirCreate(&spec, smSystemScript, &created_id);
    if (err != noErr && err != dupFNErr) {
        lua_pushnil(L);
        lua_pushfstring(L, "FSpDirCreate failed (%d)", (int)err);
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

static int l_currentdir(lua_State *L)
{
    lua_pushliteral(L, ".");
    return 1;
}

static int l_chdir(lua_State *L)
{
    (void)L;
    lua_pushboolean(L, 1);
    return 1;
}

static int l_volume_list(lua_State *L)
{
    lua_newtable(L);
    lua_pushliteral(L, ".");
    lua_rawseti(L, -2, 1);
    return 1;
}

static const struct luaL_Reg mac9_lfs_funcs[] = {
    {"attributes", l_attributes},
    {"symlinkattributes", l_attributes},
    {"dir", l_dir},
    {"mkdir", l_mkdir},
    {"currentdir", l_currentdir},
    {"chdir", l_chdir},
    {"volumes", l_volume_list},
    {NULL, NULL}
};

int luaopen_lfs(lua_State *L)
{
    luaL_newmetatable(L, MAC9_DIR_MT);
    lua_pop(L, 1);
    luaL_register(L, "lfs", mac9_lfs_funcs);
    return 1;
}

int luaopen_lfs_ext(lua_State *L)
{
    return luaopen_lfs(L);
}
