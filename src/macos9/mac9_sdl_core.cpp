/* Native Mac OS 9 implementation of CorsixTH's "sdl", "sdl.wm", and "sdl.audio" Lua modules. */
#include "config.h"
#include "lua_sdl.h"
#include "th_lua.h"
#include "xmi2mid.h"
#include "mac9_sys.h"
#include "mac9_audio.h"

#include <string.h>
#include <strings.h>

static int l_init(lua_State *L)
{
    int argc = lua_gettop(L);
    for (int i = 1; i <= argc; ++i) {
        const char *s = luaL_checkstring(L, i);
        if (strcasecmp(s, "video") != 0 &&
            strcasecmp(s, "audio") != 0 &&
            strcasecmp(s, "timer") != 0 &&
            strcasecmp(s, "*") != 0) {
            luaL_argerror(L, i, "Expected SDL part name");
        }
    }
    Mac9_Init();
    luaT_addcleanup(L, Mac9_Quit);
    lua_pushboolean(L, 1);
    return 1;
}

struct fps_ctrl {
    bool limit_fps;
    bool track_fps;
    int q_front;
    int q_back;
    int frame_count;
    uint32_t frame_time[1024];

    void init()
    {
        limit_fps = true;
        track_fps = true;
        q_front = 0;
        q_back = 0;
        frame_count = 0;
    }

    void count_frame()
    {
        uint32_t now = Mac9_GetTicks();
        frame_time[q_front] = now;
        q_front = (q_front + 1) % (int)(sizeof(frame_time) / sizeof(*frame_time));
        if (q_front == q_back)
            q_back = (q_back + 1) % (int)(sizeof(frame_time) / sizeof(*frame_time));
        else
            ++frame_count;
        uint32_t cutoff = (now < 1000) ? 0 : (now - 1000);
        while (frame_time[q_back] < cutoff && q_back != q_front) {
            --frame_count;
            q_back = (q_back + 1) % (int)(sizeof(frame_time) / sizeof(*frame_time));
        }
    }
};

static void l_push_utf8(lua_State *L, uint32_t cp)
{
    uint8_t b[4];
    size_t n = 1;
    if (cp <= 0x7F) {
        b[0] = (uint8_t)cp;
    } else if (cp <= 0x7FF) {
        b[0] = (uint8_t)(0xC0 | (cp >> 6));
        b[1] = (uint8_t)(0x80 | (cp & 0x3F));
        n = 2;
    } else if (cp <= 0xFFFF) {
        b[0] = (uint8_t)(0xE0 | (cp >> 12));
        b[1] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (uint8_t)(0x80 | (cp & 0x3F));
        n = 3;
    } else {
        b[0] = (uint8_t)(0xF0 | (cp >> 18));
        b[1] = (uint8_t)(0x80 | ((cp >> 12) & 0x3F));
        b[2] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F));
        b[3] = (uint8_t)(0x80 | (cp & 0x3F));
        n = 4;
    }
    lua_pushlstring(L, reinterpret_cast<const char *>(b), n);
}

static int l_mainloop(lua_State *L)
{
    luaL_checktype(L, 1, LUA_TTHREAD);
    lua_State *dispatcher = lua_tothread(L, 1);
    fps_ctrl *fps_control = (fps_ctrl *)lua_touserdata(L, lua_upvalueindex(1));

    uint32_t last_tick = Mac9_GetTicks();
    Mac9Event e;

    for (;;) {
        Mac9_PumpToolboxEvents();
        Mac9Audio_PollFinished();

        uint32_t now = Mac9_GetTicks();
        bool do_timer = false;
        if (now - last_tick >= 30) {
            last_tick = now;
            do_timer = true;
        }

        bool do_frame = false;
        while (Mac9_PollEvent(&e)) {
            int nargs = 0;
            switch (e.type) {
            case MAC9_EV_QUIT:
                goto leave_loop;
            case MAC9_EV_KEYDOWN:
                lua_pushliteral(dispatcher, "keydown");
                lua_pushinteger(dispatcher, e.key_sym);
                l_push_utf8(dispatcher, e.unicode);
                nargs = 3;
                break;
            case MAC9_EV_KEYUP:
                lua_pushliteral(dispatcher, "keyup");
                lua_pushinteger(dispatcher, e.key_sym);
                nargs = 2;
                break;
            case MAC9_EV_MOUSEBUTTONDOWN:
                lua_pushliteral(dispatcher, "buttondown");
                lua_pushinteger(dispatcher, e.button);
                lua_pushinteger(dispatcher, e.x);
                lua_pushinteger(dispatcher, e.y);
                nargs = 4;
                break;
            case MAC9_EV_MOUSEBUTTONUP:
                lua_pushliteral(dispatcher, "buttonup");
                lua_pushinteger(dispatcher, e.button);
                lua_pushinteger(dispatcher, e.x);
                lua_pushinteger(dispatcher, e.y);
                nargs = 4;
                break;
            case MAC9_EV_MOUSEMOTION:
                lua_pushliteral(dispatcher, "motion");
                lua_pushinteger(dispatcher, e.x);
                lua_pushinteger(dispatcher, e.y);
                lua_pushinteger(dispatcher, e.xrel);
                lua_pushinteger(dispatcher, e.yrel);
                nargs = 5;
                break;
            case MAC9_EV_ACTIVE:
                lua_pushliteral(dispatcher, "active");
                lua_pushinteger(dispatcher, e.gain);
                nargs = 2;
                break;
            case MAC9_EV_MUSIC_OVER:
                lua_pushliteral(dispatcher, "music_over");
                nargs = 1;
                break;
            case MAC9_EV_CPCALL:
                if (luaT_cpcall(L, (lua_CFunction)e.data1, e.data2)) {
                    lua_pushliteral(L, "callback");
                    return 2;
                }
                nargs = 0;
                break;
            case MAC9_EV_TICK:
                do_timer = true;
                nargs = 0;
                break;
            case MAC9_EV_MOVIE_OVER:
                lua_pushliteral(dispatcher, "movie_over");
                nargs = 1;
                break;
            case MAC9_EV_SOUND_OVER:
                lua_pushliteral(dispatcher, "sound_over");
                lua_pushinteger(dispatcher, e.sound_channel);
                nargs = 2;
                break;
            default:
                nargs = 0;
                break;
            }
            if (nargs != 0) {
                if (lua_resume(dispatcher, nargs) != LUA_YIELD)
                    goto leave_loop;
                do_frame = do_frame || (lua_toboolean(dispatcher, 1) != 0);
                lua_settop(dispatcher, 0);
            }
        }

        if (do_timer) {
            lua_pushliteral(dispatcher, "timer");
            if (lua_resume(dispatcher, 1) != LUA_YIELD)
                break;
            do_frame = do_frame || (lua_toboolean(dispatcher, 1) != 0);
            lua_settop(dispatcher, 0);
        }

        if (do_frame || !fps_control->limit_fps) {
            if (fps_control->track_fps)
                fps_control->count_frame();
            lua_pushliteral(dispatcher, "frame");
            if (lua_resume(dispatcher, 1) != LUA_YIELD)
                goto leave_loop;
            lua_settop(dispatcher, 0);
        }

        if (do_frame || do_timer) {
            lua_gc(L, LUA_GCSTEP, 2);
        }
    }

leave_loop:
    int n = lua_gettop(dispatcher);
    if (lua_status(dispatcher) >= LUA_ERRRUN)
        n = 1;
    lua_checkstack(L, n);
    lua_xmove(dispatcher, L, n);
    return n;
}

static int l_track_fps(lua_State *L)
{
    fps_ctrl *ctrl = (fps_ctrl *)lua_touserdata(L, lua_upvalueindex(1));
    ctrl->track_fps = lua_isnone(L, 1) ? true : (lua_toboolean(L, 1) != 0);
    return 0;
}

static int l_limit_fps(lua_State *L)
{
    fps_ctrl *ctrl = (fps_ctrl *)lua_touserdata(L, lua_upvalueindex(1));
    ctrl->limit_fps = lua_isnone(L, 1) ? true : (lua_toboolean(L, 1) != 0);
    return 0;
}

static int l_get_fps(lua_State *L)
{
    fps_ctrl *ctrl = (fps_ctrl *)lua_touserdata(L, lua_upvalueindex(1));
    if (ctrl->track_fps)
        lua_pushinteger(L, ctrl->frame_count);
    else
        lua_pushnil(L);
    return 1;
}

static int l_get_ticks(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)Mac9_GetTicks());
    return 1;
}

static int l_modify_keyboardrepeat(lua_State *L)
{
    (void)L;
    lua_pushboolean(L, 1);
    return 1;
}

/* ---- sdl.wm ---- */

static int l_set_caption(lua_State *L)
{
    Mac9_SetCaption(luaL_checkstring(L, 1));
    return 0;
}

static int l_set_icon_win32(lua_State *L)
{
    lua_pushboolean(L, 0);
    return 1;
}

static int l_show_cursor(lua_State *L)
{
    Mac9_ShowCursor(lua_toboolean(L, 1) != 0);
    return 0;
}

static const struct luaL_reg sdl_wmlib[] = {
    {"setIconWin32", l_set_icon_win32},
    {"setCaption", l_set_caption},
    {"showCursor", l_show_cursor},
    {NULL, NULL}
};

int luaopen_sdl_wm(lua_State *L)
{
    lua_newtable(L);
    luaL_register(L, NULL, sdl_wmlib);
    return 1;
}

/* ---- sdl.audio ---- */

static int l_audio_init(lua_State *L)
{
    int freq = luaL_optint(L, 1, 22050);
    int chans = luaL_optint(L, 2, 2);
    if (!Mac9Audio_Init(freq, chans)) {
        lua_pushboolean(L, 0);
        lua_pushliteral(L, "Mac OS 9 Sound Manager init failed");
        return 2;
    }
    luaT_addcleanup(L, Mac9Audio_Shutdown);
    lua_pushboolean(L, 1);
    return 1;
}

static int l_transcode_xmi(lua_State *L)
{
    size_t iLength = 0, iMidLength = 0;
    const unsigned char *pData = luaT_checkfile(L, 1, &iLength);
    unsigned char *pMidData = TranscodeXmiToMid(pData, iLength, &iMidLength);
    if (!pMidData) {
        lua_pushnil(L);
        lua_pushliteral(L, "Unable to transcode XMI to MIDI");
        return 2;
    }
    lua_pushlstring(L, (const char *)pMidData, iMidLength);
    delete[] pMidData;
    return 1;
}

static int l_music_load(lua_State *L)
{
    /* Return a lightweight dummy music handle so CorsixTH audio.lua does not error */
    lua_newtable(L);
    return 1;
}

static int l_music_async_dispatch(lua_State *L)
{
    int ref = (int)(intptr_t)lua_touserdata(L, 1);
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    luaL_unref(L, LUA_REGISTRYINDEX, ref);
    if (lua_isfunction(L, -1)) {
        lua_newtable(L);
        lua_call(L, 1, 0);
    }
    return 0;
}

static int l_music_load_async(lua_State *L)
{
    if (lua_isfunction(L, 2)) {
        lua_pushvalue(L, 2);
        int ref = luaL_ref(L, LUA_REGISTRYINDEX);
        Mac9Event ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = MAC9_EV_CPCALL;
        ev.data1 = (void *)l_music_async_dispatch;
        ev.data2 = (void *)(intptr_t)ref;
        Mac9_PushEvent(&ev);
    }
    return 0;
}

static int l_music_play(lua_State *L)
{
    lua_pushboolean(L, 1);
    return 1;
}

static int l_music_stub_noop(lua_State *L)
{
    (void)L;
    return 0;
}

static int l_music_stub_false(lua_State *L)
{
    lua_pushboolean(L, 0);
    return 1;
}

static const struct luaL_reg sdl_audiolib[] = {
    {"init", l_audio_init},
    {"transcodeXmiToMid", l_transcode_xmi},
    {"loadMusic", l_music_load},
    {"loadMusicAsync", l_music_load_async},
    {"playMusic", l_music_play},
    {"stopMusic", l_music_stub_noop},
    {"pauseMusic", l_music_stub_false},
    {"resumeMusic", l_music_stub_false},
    {"setMusicVolume", l_music_stub_noop},
    {NULL, NULL}
};

int luaopen_sdl_audio(lua_State *L)
{
    lua_newtable(L);
    luaL_register(L, NULL, sdl_audiolib);
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "loaded");
    return 1;
}

/* ---- sdl root ---- */

static const struct luaL_reg sdllib[] = {
    {"init", l_init},
    {"getTicks", l_get_ticks},
    {"modifyKeyboardRepeat", l_modify_keyboardrepeat},
    {NULL, NULL}
};

static const struct luaL_reg sdllib_with_upvalue[] = {
    {"mainloop", l_mainloop},
    {"getFPS", l_get_fps},
    {"trackFPS", l_track_fps},
    {"limitFPS", l_limit_fps},
    {NULL, NULL}
};

int luaopen_sdl(lua_State *L)
{
    fps_ctrl *ctrl = (fps_ctrl *)lua_newuserdata(L, sizeof(fps_ctrl));
    ctrl->init();
    luaL_register(L, "sdl", sdllib);
    for (const luaL_Reg *r = sdllib_with_upvalue; r->name; ++r) {
        lua_pushvalue(L, -2);
        lua_pushcclosure(L, r->func, 1);
        lua_setfield(L, -2, r->name);
    }

#define LOAD_EXTRA(name, fn) \
    luaT_pushcfunction(L, fn); \
    lua_call(L, 0, 1); \
    lua_setfield(L, -2, name)

    LOAD_EXTRA("audio", luaopen_sdl_audio);
    LOAD_EXTRA("wm", luaopen_sdl_wm);

#undef LOAD_EXTRA

    return 1;
}
