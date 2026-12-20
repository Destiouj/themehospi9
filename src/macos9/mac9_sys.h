#ifndef THEMEHOSPI9_MAC9_SYS_H
#define THEMEHOSPI9_MAC9_SYS_H

#include <Multiverse.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum Mac9EventType {
    MAC9_EV_NONE = 0,
    MAC9_EV_QUIT,
    MAC9_EV_KEYDOWN,
    MAC9_EV_KEYUP,
    MAC9_EV_MOUSEBUTTONDOWN,
    MAC9_EV_MOUSEBUTTONUP,
    MAC9_EV_MOUSEMOTION,
    MAC9_EV_ACTIVE,
    MAC9_EV_TICK,
    MAC9_EV_MUSIC_OVER,
    MAC9_EV_CPCALL,
    MAC9_EV_MOVIE_OVER,
    MAC9_EV_SOUND_OVER
} Mac9EventType;

typedef struct Mac9Event {
    Mac9EventType type;
    int key_sym;
    uint32_t unicode;
    int button;
    int x;
    int y;
    int xrel;
    int yrel;
    int gain;
    void *data1;
    void *data2;
    int sound_channel;
} Mac9Event;

void Mac9_Init(void);
void Mac9_Quit(void);
void Mac9_ToPStr(const char *s, Str255 out);

WindowPtr Mac9_Window(void);
bool Mac9_CreateWindow(int width, int height, bool fullscreen);
void Mac9_SetCaption(const char *caption);
bool Mac9_IsFullscreen(void);
void Mac9_SetFullscreen(bool on);
void Mac9_ShowCursor(bool show);
void Mac9_FatalAlert(const char *msg);

uint32_t Mac9_GetTicks(void);
uint64_t Mac9_GetMicroseconds(void);

void Mac9_PushEvent(const Mac9Event *ev);
bool Mac9_PollEvent(Mac9Event *out_ev);
void Mac9_PumpToolboxEvents(void);

/* Path helpers: converts POSIX-style "CorsixTH/Lua/..." to Mac HFS FSSpec */
bool Mac9_ResolvePathToFSSpec(const char *path, FSSpec *out_spec);

#ifdef __cplusplus
}
#endif

#endif
