/* The SDL3 implementation's shared parts: the one window and what is shown in it. */
#ifndef PLAT_SDL_INTERNAL_H
#define PLAT_SDL_INTERNAL_H

#include "../platform.h"
#include <SDL3/SDL.h>

/* The game has one window, full screen on its own (virtual) desktop: the client area is the
 * screen, at 0,0. The desktop is 640x480 at 32 bits until the display sets a mode
 * (DirectDraw's exclusive mode), as on the test display the reference runs use. */
struct PlatWindow {
    SDL_Window *sdl;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    int tex_w, tex_h;
    int log_w, log_h; /* (ours) the frame's size the texture shows (twice it with the HD renderer) */
    PlatWndProc proc;
    char title[256];
    int exists, visible, minimized, active;
    PlatPoint origin;     /* the drawing origin (SetViewportOrgEx) */
    int invalid, erase;   /* a paint is due, with the background erased */
};

extern struct PlatWindow g_window;
extern PlatWndProc g_class_proc;

/* the screen's size and depth now: the desktop's, or the display mode's */
void sdl_screen_mode(uint32_t *w, uint32_t *h, uint32_t *depth);
void sdl_video_init(void); /* SDL's video, once */
/* shows the screen: the display's front surface, or the desktop (now: at once; else when a
 * frame is due) */
void sdl_present(int now);
void sdl_present_if_due(void);
/* the window's GDI drawing target: fills and scrolls, in client pixels */
void sdl_screen_fill(const PlatRect *r, uint32_t colorref);
void sdl_screen_scroll(int32_t dx, int32_t dy, const PlatRect *r);
/* the window was made: its renderer and texture follow the screen's mode */
void sdl_display_window_ready(void);
/* the display is in exclusive mode (DirectDraw's surfaces are shown, not GDI's drawing) */
int sdl_display_exclusive(void);
/* frames are not held to the screen's refresh ($DOMINION_NO_VSYNC: the tests) */
int sdl_no_vsync(void);

/* (ours) the HD renderer's twins (plat_hd.c) */
void hd_fill(const void *bits, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t color);
void hd_copy(const void *dbits, int32_t dx, int32_t dy, const void *sbits, int32_t sx, int32_t sy, int32_t w, int32_t h);
void hd_parallel(void (*fn)(int part), int parts); /* on all processor cores; back when done */
const uint32_t *hd_compose(const uint32_t *frame, const uint8_t *bits, int32_t pitch, uint32_t w, uint32_t h,
                           const uint32_t *lut, uint32_t scale);

#endif
