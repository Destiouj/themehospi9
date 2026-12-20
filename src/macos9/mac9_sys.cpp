/* Native Mac OS 9 Toolbox shell, window, menus, events, and timer for ThemeHospi9. */
#include "mac9_sys.h"
#include "version.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    kMenuApple = 128,
    kMenuFile = 129,
    kFileFullscreen = 1,
    kFileQuit = 3,
    kPlainDBoxProc = 2,
    kEventQueueSize = 256
};

typedef struct {
    uint32_t hi;
    uint32_t lo;
} ThWide;

extern "C" pascal void Microseconds(ThWide *us);

static bool g_inited = false;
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
                    int btn = ((ev.modifiers & (optionKey | 0x1000)) != 0) ? 3 : 1;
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
            if (mx != g_last_mouse_x || my != g_last_mouse_y) {
                Mac9Event me;
                memset(&me, 0, sizeof(me));
                me.type = MAC9_EV_MOUSEMOTION;
                me.x = mx;
                me.y = my;
                me.xrel = (g_last_mouse_x >= 0) ? (mx - g_last_mouse_x) : 0;
                me.yrel = (g_last_mouse_y >= 0) ? (my - g_last_mouse_y) : 0;
                g_last_mouse_x = mx;
                g_last_mouse_y = my;
                Mac9_PushEvent(&me);
            }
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

typedef struct Mac9File {
    short refNum;
    bool writable;
} Mac9File;

static int mac9_file_read(void *cookie, char *buf, int n)
{
    Mac9File *f = (Mac9File *)cookie;
    if (!f || n <= 0)
        return 0;
    long count = (long)n;
    OSErr err = FSRead(f->refNum, &count, buf);
    if (err == noErr || err == eofErr)
        return (int)count;
    return -1;
}

static int mac9_file_write(void *cookie, const char *buf, int n)
{
    Mac9File *f = (Mac9File *)cookie;
    if (!f || !f->writable || n <= 0)
        return 0;
    long count = (long)n;
    OSErr err = FSWrite(f->refNum, &count, buf);
    if (err == noErr)
        return (int)count;
    return -1;
}

static fpos_t mac9_file_seek(void *cookie, fpos_t offset, int whence)
{
    Mac9File *f = (Mac9File *)cookie;
    if (!f)
        return (fpos_t)-1;
    short mode = fsFromStart;
    if (whence == SEEK_CUR)
        mode = fsFromMark;
    else if (whence == SEEK_END)
        mode = fsFromLEOF;
    OSErr err = SetFPos(f->refNum, mode, (long)offset);
    if (err != noErr)
        return (fpos_t)-1;
    long pos = 0;
    if (GetFPos(f->refNum, &pos) != noErr)
        return (fpos_t)-1;
    return (fpos_t)pos;
}

static int mac9_file_close(void *cookie)
{
    Mac9File *f = (Mac9File *)cookie;
    if (!f)
        return 0;
    short ref = f->refNum;
    free(f);
    return (FSClose(ref) == noErr) ? 0 : -1;
}

extern "C" FILE *Mac9_FOpen(const char *filename, const char *mode)
{
    if (!filename || !mode || !*filename)
        return NULL;

    bool want_write = (mode[0] == 'w' || mode[0] == 'a' || strchr(mode, '+') != NULL);
    bool create_if_missing = (mode[0] == 'w' || mode[0] == 'a');
    bool truncate = (mode[0] == 'w');
    bool append = (mode[0] == 'a');
    bool binary = (strchr(mode, 'b') != NULL);

    char hfs[512];
    posix_to_hfs(filename, hfs, sizeof(hfs));
    if (hfs[0] == '\0' || (hfs[0] == ':' && hfs[1] == '\0'))
        return NULL;

    Str255 ps;
    Mac9_ToPStr(hfs, ps);

    FSSpec spec;
    OSErr err = FSMakeFSSpec(g_app_vref, g_app_dirid, ps, &spec);
    if (err == fnfErr) {
        if (!create_if_missing)
            return NULL;
        OSType ftype = binary ? 'BINA' : 'TEXT';
        err = FSpCreate(&spec, 'TH9P', ftype, smSystemScript);
        if (err != noErr)
            return NULL;
    } else if (err != noErr) {
        return NULL;
    }

    short refNum = 0;
    SInt8 perm = want_write ? fsRdWrPerm : fsRdPerm;
    err = FSpOpenDF(&spec, perm, &refNum);
    if (err != noErr)
        return NULL;

    if (truncate) {
        SetEOF(refNum, 0);
        SetFPos(refNum, fsFromStart, 0);
    } else if (append) {
        SetFPos(refNum, fsFromLEOF, 0);
    }

    Mac9File *mf = (Mac9File *)malloc(sizeof(Mac9File));
    if (!mf) {
        FSClose(refNum);
        return NULL;
    }
    mf->refNum = refNum;
    mf->writable = want_write;

    FILE *fp = funopen(mf,
                       mac9_file_read,
                       want_write ? mac9_file_write : NULL,
                       mac9_file_seek,
                       mac9_file_close);
    if (!fp) {
        FSClose(refNum);
        free(mf);
        return NULL;
    }
    return fp;
}

extern "C" FILE *Mac9_FReopen(const char *filename, const char *mode, FILE *stream)
{
    if (stream)
        fclose(stream);
    return Mac9_FOpen(filename, mode);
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

extern "C" void Mac9_Init(void)
{
    if (g_inited)
        return;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();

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
    g_inited = true;
}

extern "C" void Mac9_Quit(void)
{
    Mac9_ShowCursor(true);
    if (g_win) {
        DisposeWindow(g_win);
        g_win = NULL;
    }
    g_inited = false;
}
