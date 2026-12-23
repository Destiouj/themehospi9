/* Native Mac OS 9 Toolbox shell, window, menus, events, and timer for ThemeHospi9. */
#include "mac9_sys.h"
#include "mac9_net_glue.h"
#include "version.h"
extern "C" {
#include "core/core.h"
}

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    kMenuApple = 128,
    kMenuFile = 129,
    kFileFullscreen = 1,
    kFileCheckUpdates = 3,
    kFileChooseVersion = 4,
    kFileQuit = 6,
    kPlainDBoxProc = 2,
    kEventQueueSize = 256
};

typedef struct {
    uint32_t hi;
    uint32_t lo;
} ThWide;

extern "C" pascal void Microseconds(ThWide *us);

static bool g_inited = false;
static bool g_updater_running = true;
static WindowPtr g_win = NULL;
static bool g_fullscreen = false;
static int g_win_w = 640;
static int g_win_h = 480;
static char g_caption[128] = "ThemeHospi9";
static bool g_cursor_visible = true;
static uint64_t g_start_us = 0;

static short g_app_vref = 0;
static long g_app_dirid = 0;

static int g_last_mouse_x = -1;
static int g_last_mouse_y = -1;
static int g_mouse_down_btn = 0;
static bool g_shift_down = false;

static inline bool mac_vk_down(const uint8_t *km, int vk)
{
    return (km[vk >> 3] & (1u << (vk & 7))) != 0;
}

static void push_mouse_motion_if_changed(int mx, int my)
{
    if (mx != g_last_mouse_x || my != g_last_mouse_y) {
        Mac9Event mv;
        memset(&mv, 0, sizeof(mv));
        mv.type = MAC9_EV_MOUSEMOTION;
        mv.x = mx;
        mv.y = my;
        mv.xrel = (g_last_mouse_x >= 0) ? (mx - g_last_mouse_x) : 0;
        mv.yrel = (g_last_mouse_y >= 0) ? (my - g_last_mouse_y) : 0;
        g_last_mouse_x = mx;
        g_last_mouse_y = my;
        Mac9_PushEvent(&mv);
    }
}

static Mac9Event g_ev_q[kEventQueueSize];
static int g_ev_head = 0;
static int g_ev_tail = 0;

static uint64_t raw_us(void)
{
    ThWide w;
    Microseconds(&w);
    return ((uint64_t)w.hi << 32) | (uint64_t)w.lo;
}

extern "C" uint64_t Mac9_GetMicroseconds(void)
{
    uint64_t now = raw_us();
    return (now >= g_start_us) ? (now - g_start_us) : 0;
}

extern "C" uint32_t Mac9_GetTicks(void)
{
    return (uint32_t)(Mac9_GetMicroseconds() / 1000ULL);
}

extern "C" void Mac9_ToPStr(const char *s, Str255 out)
{
    if (!s) {
        out[0] = 0;
        return;
    }
    size_t n = strlen(s);
    if (n > 255)
        n = 255;
    out[0] = (unsigned char)n;
    if (n > 0)
        memcpy(out + 1, s, n);
}

extern "C" void Mac9_PushEvent(const Mac9Event *ev)
{
    if (!ev)
        return;
    int next = (g_ev_tail + 1) % kEventQueueSize;
    if (next == g_ev_head)
        return;
    g_ev_q[g_ev_tail] = *ev;
    g_ev_tail = next;
}

extern "C" bool Mac9_PollEvent(Mac9Event *out_ev)
{
    if (g_ev_head == g_ev_tail)
        return false;
    if (out_ev)
        *out_ev = g_ev_q[g_ev_head];
    g_ev_head = (g_ev_head + 1) % kEventQueueSize;
    return true;
}

static void push_quit_event(void)
{
    Mac9Event e;
    memset(&e, 0, sizeof(e));
    e.type = MAC9_EV_QUIT;
    Mac9_PushEvent(&e);
}

static int mac_keycode_to_sdlk(unsigned char vkey, unsigned char ch)
{
    switch (vkey) {
    case 0x35: return 27;  /* Escape */
    case 0x24: return 13;  /* Return */
    case 0x4C: return 271; /* KP_Enter */
    case 0x33: return 8;   /* Backspace */
    case 0x75: return 127; /* Forward Delete */
    case 0x30: return 9;   /* Tab */
    case 0x31: return 32;  /* Space */
    case 0x7E: return 273; /* Up */
    case 0x7D: return 274; /* Down */
    case 0x7C: return 275; /* Right */
    case 0x7B: return 276; /* Left */
    case 0x73: return 278; /* Home */
    case 0x77: return 279; /* End */
    case 0x74: return 280; /* PageUp */
    case 0x79: return 281; /* PageDown */
    case 0x7A: return 282; /* F1 */
    case 0x78: return 283; /* F2 */
    case 0x63: return 284; /* F3 */
    case 0x76: return 285; /* F4 */
    case 0x60: return 286; /* F5 */
    case 0x61: return 287; /* F6 */
    case 0x62: return 288; /* F7 */
    case 0x64: return 289; /* F8 */
    case 0x65: return 290; /* F9 */
    case 0x6D: return 291; /* F10 */
    case 0x67: return 292; /* F11 */
    case 0x6F: return 293; /* F12 */
    default: break;
    }
    if (ch >= 'A' && ch <= 'Z')
        return (int)(ch - 'A' + 'a');
    if (ch >= 32 && ch < 127)
        return (int)ch;
    return (int)ch;
}

static void create_window_internal(int w, int h, bool fs)
{
    if (g_win) {
        DisposeWindow(g_win);
        g_win = NULL;
    }
    g_win_w = w > 0 ? w : 640;
    g_win_h = h > 0 ? h : 480;

    Rect sr = qd.screenBits.bounds;
    Rect wr;
    short proc;
    if (fs) {
        wr.top = (short)(sr.top + 20);
        wr.left = sr.left;
        wr.bottom = sr.bottom;
        wr.right = sr.right;
        proc = kPlainDBoxProc;
    } else {
        short sw = (short)g_win_w;
        short sh = (short)g_win_h;
        if (sr.right - sr.left < sw + 8)
            sw = (short)(sr.right - sr.left - 8);
        if (sr.bottom - sr.top < sh + 44)
            sh = (short)(sr.bottom - sr.top - 44);
        short l = (short)((sr.left + sr.right - sw) / 2);
        short t = (short)((sr.top + sr.bottom - sh) / 2);
        if (t < 44) t = 44;
        if (l < 4) l = 4;
        SetRect(&wr, l, t, (short)(l + sw), (short)(t + sh));
        proc = noGrowDocProc;
    }

    Str255 title;
    Mac9_ToPStr(g_caption, title);
    g_win = NewCWindow(NULL, &wr, title, true, proc, (WindowPtr)-1, !fs, 0);
    if (g_win) {
        SetPort((GrafPtr)g_win);
        ForeColor(blackColor);
        BackColor(blackColor);
        Rect b;
        GetWindowPortBounds(g_win, &b);
        EraseRect(&b);
        BackColor(whiteColor);
    }
    g_fullscreen = fs;
}

extern "C" WindowPtr Mac9_Window(void) { return g_win; }
extern "C" bool Mac9_IsFullscreen(void) { return g_fullscreen; }

extern "C" bool Mac9_CreateWindow(int width, int height, bool fullscreen)
{
    create_window_internal(width, height, fullscreen);
    return g_win != NULL;
}

extern "C" void Mac9_SetCaption(const char *caption)
{
    if (!caption)
        return;
    if (strcmp(g_caption, caption) == 0)
        return;
    strncpy(g_caption, caption, sizeof(g_caption) - 1);
    g_caption[sizeof(g_caption) - 1] = '\0';
    if (g_win) {
        Str255 title;
        Mac9_ToPStr(g_caption, title);
        SetWTitle(g_win, title);
    }
}

extern "C" void Mac9_SetFullscreen(bool on)
{
    if (on == g_fullscreen && g_win != NULL)
        return;
    create_window_internal(g_win_w, g_win_h, on);
}

extern "C" void Mac9_ShowCursor(bool show)
{
    if (show && !g_cursor_visible) {
        ShowCursor();
        g_cursor_visible = true;
    } else if (!show && g_cursor_visible) {
        HideCursor();
        g_cursor_visible = false;
    }
}

extern "C" void Mac9_FatalAlert(const char *msg)
{
    Str255 p;
    Mac9_ToPStr(msg ? msg : "Unknown error", p);
    ParamText(p, (ConstStringPtr)"\p", (ConstStringPtr)"\p", (ConstStringPtr)"\p");
    InitCursor();
    g_cursor_visible = true;
    StopAlert(130, NULL);
    ExitToShell();
}

static void handle_menu(long choice)
{
    short menu = (short)((choice >> 16) & 0xFFFF);
    short item = (short)(choice & 0xFFFF);
    if (menu == kMenuApple) {
        if (item == 1) {
            Str255 pv;
            Mac9_ToPStr(THEMEHOSPI9_VERSION, pv);
            ParamText(pv, (ConstStringPtr)"\p", (ConstStringPtr)"\p", (ConstStringPtr)"\p");
            InitCursor();
            Alert(131, NULL);
            if (!g_cursor_visible)
                HideCursor();
        } else {
            Str255 da;
            GetMenuItemText(GetMenuHandle(kMenuApple), item, da);
            OpenDeskAcc(da);
        }
    } else if (menu == kMenuFile) {
        if (item == kFileFullscreen)
            Mac9_SetFullscreen(!g_fullscreen);
        else if (item == kFileCheckUpdates)
            Mac9Net_CheckUpdates();
        else if (item == kFileChooseVersion)
            Mac9Net_OpenVersions();
        else if (item == kFileQuit)
            push_quit_event();
    }
    HiliteMenu(0);
}

static void map_local_mouse(Point local_pt, int *out_x, int *out_y)
{
    if (!g_win) {
        *out_x = local_pt.h;
        *out_y = local_pt.v;
        return;
    }
    Rect wb;
    GetWindowPortBounds(g_win, &wb);
    int ww = wb.right - wb.left;
    int wh = wb.bottom - wb.top;
    int x = local_pt.h - wb.left;
    int y = local_pt.v - wb.top;
    if (ww > 0 && ww != g_win_w)
        x = (x * g_win_w) / ww;
    if (wh > 0 && wh != g_win_h)
        y = (y * g_win_h) / wh;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= g_win_w) x = g_win_w - 1;
    if (y >= g_win_h) y = g_win_h - 1;
    *out_x = x;
    *out_y = y;
}

extern "C" void Mac9_PumpToolboxEvents(void)
{
    EventRecord ev;
    while (WaitNextEvent(everyEvent, &ev, 0L, NULL)) {
        if (Mac9Net_HandleEvent(&ev))
            continue;
        switch (ev.what) {
        case mouseDown: {
            WindowPtr hw = NULL;
            short part = FindWindow(ev.where, &hw);
            if (part == inMenuBar) {
                MenuHandle fm = GetMenuHandle(kMenuFile);
                if (fm)
                    CheckItem(fm, kFileFullscreen, g_fullscreen);
                InitCursor();
                handle_menu(MenuSelect(ev.where));
                if (!g_cursor_visible)
                    HideCursor();
            } else if (part == inSysWindow) {
                SystemClick(&ev, hw);
            } else if (hw == g_win) {
                if (FrontWindow() != g_win) {
                    SelectWindow(g_win);
                } else if (part == inDrag) {
                    Rect lim = qd.screenBits.bounds;
                    InsetRect(&lim, 4, 4);
                    DragWindow(g_win, ev.where, &lim);
                } else if (part == inGoAway) {
                    if (TrackGoAway(g_win, ev.where))
                        push_quit_event();
                } else if (part == inContent) {
                    GrafPtr saved;
                    GetPort(&saved);
                    SetPort((GrafPtr)g_win);
                    Point local = ev.where;
                    GlobalToLocal(&local);
                    SetPort(saved);

                    int mx, my;
                    map_local_mouse(local, &mx, &my);
                    push_mouse_motion_if_changed(mx, my);

                    /* Classic Mac 1-button mouse mapping:
                     *   Ctrl+Click (Left/Right Control)   -> Right-click (button 3)
                     *   Option+Click (Left/Right Option)  -> Middle-click (button 2, drag map)
                     *   Click                             -> Left-click (button 1)
                     * Check both EventRecord.modifiers and GetKeys() for ADB/USB compatibility. */
                    KeyMap km;
                    GetKeys(km);
                    const uint8_t *kmb = reinterpret_cast<const uint8_t *>(&km);
                    bool ctrl_held = ((ev.modifiers & (0x1000u | 0x8000u)) != 0) ||
                                     mac_vk_down(kmb, 0x3B) || mac_vk_down(kmb, 0x3E);
                    bool opt_held  = ((ev.modifiers & (0x0800u | 0x4000u)) != 0) ||
                                     mac_vk_down(kmb, 0x3A) || mac_vk_down(kmb, 0x3D);
                    int btn = ctrl_held ? 3 : (opt_held ? 2 : 1);
                    g_mouse_down_btn = btn;

                    Mac9Event me;
                    memset(&me, 0, sizeof(me));
                    me.type = MAC9_EV_MOUSEBUTTONDOWN;
                    me.button = btn;
                    me.x = mx;
                    me.y = my;
                    Mac9_PushEvent(&me);
                }
            }
            break;
        }
        case mouseUp: {
            if (g_win && g_mouse_down_btn != 0) {
                GrafPtr saved;
                GetPort(&saved);
                SetPort((GrafPtr)g_win);
                Point local = ev.where;
                GlobalToLocal(&local);
                SetPort(saved);

                int mx, my;
                map_local_mouse(local, &mx, &my);

                Mac9Event me;
                memset(&me, 0, sizeof(me));
                me.type = MAC9_EV_MOUSEBUTTONUP;
                me.button = g_mouse_down_btn;
                me.x = mx;
                me.y = my;
                g_mouse_down_btn = 0;
                Mac9_PushEvent(&me);
            }
            break;
        }
        case keyDown:
        case autoKey: {
            unsigned char ch = (unsigned char)(ev.message & charCodeMask);
            unsigned char vk = (unsigned char)((ev.message & keyCodeMask) >> 8);
            if (ev.modifiers & cmdKey) {
                if (ch == 'q' || ch == 'Q') {
                    push_quit_event();
                } else if (ch == 'f' || ch == 'F') {
                    Mac9_SetFullscreen(!g_fullscreen);
                } else if (ch == 'u' || ch == 'U') {
                    Mac9Net_CheckUpdates();
                } else if (ch == 'v' || ch == 'V') {
                    Mac9Net_OpenVersions();
                } else {
                    handle_menu(MenuKey((short)ch));
                }
            } else {
                Mac9Event ke;
                memset(&ke, 0, sizeof(ke));
                ke.type = MAC9_EV_KEYDOWN;
                ke.key_sym = mac_keycode_to_sdlk(vk, ch);
                ke.unicode = (ch >= 32 && ch < 127) ? (uint32_t)ch : 0;
                Mac9_PushEvent(&ke);
            }
            break;
        }
        case keyUp: {
            unsigned char ch = (unsigned char)(ev.message & charCodeMask);
            unsigned char vk = (unsigned char)((ev.message & keyCodeMask) >> 8);
            Mac9Event ke;
            memset(&ke, 0, sizeof(ke));
            ke.type = MAC9_EV_KEYUP;
            ke.key_sym = mac_keycode_to_sdlk(vk, ch);
            Mac9_PushEvent(&ke);
            break;
        }
        case updateEvt:
            if ((WindowPtr)ev.message == g_win) {
                BeginUpdate(g_win);
                EndUpdate(g_win);
            }
            break;
        case activateEvt:
            if ((WindowPtr)ev.message == g_win) {
                Mac9Event ae;
                memset(&ae, 0, sizeof(ae));
                ae.type = MAC9_EV_ACTIVE;
                ae.gain = (ev.modifiers & activeFlag) ? 1 : 0;
                Mac9_PushEvent(&ae);
            }
            break;
        default:
            break;
        }
    }

    /* Pump HTTPS updater & version picker */
    Mac9Net_Pump();
    if (!g_updater_running) {
        g_updater_running = true;
        push_quit_event();
    }

    /* Sync Shift modifier state (Classic Mac OS does not post keyDown/keyUp for modifiers) */
    {
        KeyMap km;
        GetKeys(km);
        const uint8_t *kmb = reinterpret_cast<const uint8_t *>(&km);
        bool shift_now = mac_vk_down(kmb, 0x38) || mac_vk_down(kmb, 0x3C);
        if (shift_now != g_shift_down) {
            g_shift_down = shift_now;
            Mac9Event ke;
            memset(&ke, 0, sizeof(ke));
            ke.type = shift_now ? MAC9_EV_KEYDOWN : MAC9_EV_KEYUP;
            ke.key_sym = 304; /* SDLK_LSHIFT */
            Mac9_PushEvent(&ke);
        }
    }

    /* Poll mouse position for smooth hover & map scrolling */
    if (g_win && FrontWindow() == g_win) {
        GrafPtr saved;
        GetPort(&saved);
        SetPort((GrafPtr)g_win);
        Point pt;
        GetMouse(&pt);
        SetPort(saved);

        Rect wb;
        GetWindowPortBounds(g_win, &wb);
        if (pt.h >= wb.left && pt.h < wb.right && pt.v >= wb.top && pt.v < wb.bottom) {
            int mx, my;
            map_local_mouse(pt, &mx, &my);
            push_mouse_motion_if_changed(mx, my);
        }

        /* Never leave a mouse button stuck if released outside window */
        if (g_mouse_down_btn != 0 && !Button()) {
            int mx, my;
            map_local_mouse(pt, &mx, &my);
            Mac9Event me;
            memset(&me, 0, sizeof(me));
            me.type = MAC9_EV_MOUSEBUTTONUP;
            me.button = g_mouse_down_btn;
            me.x = mx;
            me.y = my;
            g_mouse_down_btn = 0;
            Mac9_PushEvent(&me);
        }
    }
}

static void posix_to_hfs(const char *path, char *out, size_t cap)
{
    if (!out || cap == 0)
        return;
    out[0] = '\0';
    if (!path || !*path)
        return;

    /* If already an HFS path (contains ':' and no '/' or '\\'), keep as-is */
    if (strchr(path, ':') && !strchr(path, '/') && !strchr(path, '\\')) {
        strncpy(out, path, cap - 1);
        out[cap - 1] = '\0';
        return;
    }

    /* Split into path components, collapsing '.' and resolving '..' */
    const char *parts[32];
    size_t lens[32];
    int nparts = 0;
    int up_count = 0;

    const char *p = path;
    while (*p) {
        while (*p == '/' || *p == '\\')
            ++p;
        if (!*p)
            break;
        const char *start = p;
        while (*p && *p != '/' && *p != '\\')
            ++p;
        size_t len = (size_t)(p - start);
        if (len == 1 && start[0] == '.') {
            continue;
        }
        if (len == 2 && start[0] == '.' && start[1] == '.') {
            if (nparts > 0)
                --nparts;
            else
                ++up_count;
            continue;
        }
        if (nparts < 32) {
            parts[nparts] = start;
            lens[nparts] = len;
            ++nparts;
        }
    }

    size_t pos = 0;
    if (pos + 1 < cap)
        out[pos++] = ':';
    for (int i = 0; i < up_count && pos + 1 < cap; ++i)
        out[pos++] = ':';
    for (int i = 0; i < nparts; ++i) {
        if (i > 0 && pos + 1 < cap)
            out[pos++] = ':';
        for (size_t j = 0; j < lens[i] && pos + 1 < cap; ++j)
            out[pos++] = parts[i][j];
    }
    out[pos] = '\0';
}

extern "C" FILE *Mac9_FOpen(const char *filename, const char *mode)
{
    if (!filename)
        return fopen(filename, mode);
    char hfs[512];
    posix_to_hfs(filename, hfs, sizeof(hfs));
    const char *target = hfs[0] ? hfs : filename;

    /* On Classic Mac OS 9, ensure new files exist via FSpCreate before fopen("w"/"a") */
    if (mode && (strchr(mode, 'w') || strchr(mode, 'a'))) {
        FSSpec spec;
        Str255 ps;
        Mac9_ToPStr(target, ps);
        OSErr err = FSMakeFSSpec(g_app_vref, g_app_dirid, ps, &spec);
        if (err == fnfErr) {
            OSType ftype = strchr(mode, 'b') ? 'BINA' : 'TEXT';
            FSpCreate(&spec, 'TH9P', ftype, smSystemScript);
        }
    }

    FILE *f = fopen(target, mode);
    if (!f && target[0] == ':' && !strchr(target + 1, ':')) {
        /* Fallback for top-level filename without leading colon */
        f = fopen(target + 1, mode);
    }
    if (f) {
        /* 64 KB stdio buffer cuts Mac OS 9 FSRead syscalls by ~64x */
        setvbuf(f, NULL, _IOFBF, 65536);
    }
    return f;
}

extern "C" FILE *Mac9_FReopen(const char *filename, const char *mode, FILE *stream)
{
    if (!filename)
        return freopen(filename, mode, stream);
    char hfs[512];
    posix_to_hfs(filename, hfs, sizeof(hfs));
    const char *target = hfs[0] ? hfs : filename;
    FILE *f = freopen(target, mode, stream);
    if (!f && target[0] == ':' && !strchr(target + 1, ':'))
        f = freopen(target + 1, mode, stream);
    return f;
}

extern "C" bool Mac9_ResolvePathToFSSpec(const char *path, FSSpec *out_spec)
{
    if (!path || !out_spec)
        return false;

    char hfs[512];
    posix_to_hfs(path, hfs, sizeof(hfs));
    if (hfs[0] == '\0' || (hfs[0] == ':' && hfs[1] == '\0')) {
        return FSMakeFSSpec(g_app_vref, g_app_dirid, (ConstStr255Param)"\p", out_spec) == noErr;
    }

    Str255 ps;
    Mac9_ToPStr(hfs, ps);
    OSErr err = FSMakeFSSpec(g_app_vref, g_app_dirid, ps, out_spec);
    return (err == noErr || err == fnfErr);
}

static void *mac9_heap_get(size_t n, unsigned how)
{
    (void)how;
    return (void *)NewPtr((Size)n);
}

static void mac9_heap_release(void *p)
{
    if (p)
        DisposePtr((Ptr)p);
}

static bool mac9_heap_resize(void *p, size_t n)
{
    if (!p)
        return false;
    SetPtrSize((Ptr)p, (Size)n);
    return MemError() == noErr;
}

extern "C" void Mac9_Init(void)
{
    if (g_inited)
        return;

    /* Enable O(1) 32KB-slab allocator before Lua & CorsixTH do 30,000+ small allocations */
    if (!au_heap_enabled()) {
        au_heap_enable(mac9_heap_get, mac9_heap_release);
        au_heap_set_resize(mac9_heap_resize);
    }

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();
    SetEventMask(everyEvent);

    Handle mbar = GetNewMBar(128);
    if (mbar) {
        SetMenuBar(mbar);
        AppendResMenu(GetMenuHandle(kMenuApple), 'DRVR');
        DrawMenuBar();
    }

    /* 0, 0 in FSMakeFSSpec resolves relative to the application directory */
    g_app_vref = 0;
    g_app_dirid = 0;
    g_start_us = raw_us();
    g_updater_running = true;
    g_inited = true;

    Mac9Net_Init(&g_updater_running);
}

extern "C" void Mac9_Quit(void)
{
    Mac9_ShowCursor(true);
    if (g_win) {
        DisposeWindow(g_win);
        g_win = NULL;
    }
    Mac9Net_Shutdown();
    g_inited = false;
}
