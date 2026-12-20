/* Mac OS 9 PowerPC entry point for ThemeHospi9 (CorsixTH v0.40). */
#include "config.h"
#include "main.h"
#include "bootstrap.h"
#include "mac9_sys.h"

#include <stdio.h>

int main(int argc, char **argv)
{
    Mac9_Init();

    bool bRun = true;
    while (bRun) {
        lua_State *L = luaL_newstate();
        if (!L) {
            Mac9_FatalAlert("Fatal error: Cannot open Lua state (out of memory).");
            return 1;
        }
        lua_atpanic(L, CorsixTH_lua_panic);
        luaL_openlibs(L);
        lua_settop(L, 0);
        lua_pushcfunction(L, CorsixTH_lua_stacktrace);
        lua_pushcfunction(L, CorsixTH_lua_main);

        lua_checkstack(L, argc);
        for (int i = 0; i < argc; ++i)
            lua_pushstring(L, argv[i]);

        if (lua_pcall(L, argc, 0, 1) != 0) {
            const char *err = lua_tostring(L, -1);
            if (!err)
                err = "Uncaught non-string Lua error";
            lua_pushcfunction(L, Bootstrap_lua_error_report);
            lua_insert(L, -2);
            if (lua_pcall(L, 1, 0, 0) != 0) {
                Mac9_FatalAlert(err);
            }
        }

        lua_getfield(L, LUA_REGISTRYINDEX, "_RESTART");
        bRun = (lua_toboolean(L, -1) != 0);

        /* Run registered cleanups */
        lua_getfield(L, LUA_REGISTRYINDEX, "_CLEANUP");
        if (lua_type(L, -1) == LUA_TTABLE) {
            lua_pushnil(L);
            while (lua_next(L, -2)) {
                void (*fn)(void) = (void (*)(void))lua_touserdata(L, -1);
                if (fn)
                    fn();
                lua_pop(L, 1);
            }
        }
        lua_close(L);
    }

    Mac9_Quit();
    return 0;
}
