/* The parts of the original engine runtime (Rtlib32.dll) that our modules call.
 * Signatures come from how the original modules call them; field names are ours. */
#ifndef DOMINION_RTLIB32_H
#define DOMINION_RTLIB32_H

#include <stdint.h>
#include "wintypes.h"
#include "ptr32.h" /* (the engine's 4-byte pointer members) */

/* 8-bit bitmap ("DIB") as the engine stores it. Only the fields we use are named.
 * Rows are stored bottom-up, like a Windows DIB. */
typedef struct RtDib {
    uint32_t unknown_00;
    int32_t width;       /* visible width; for font glyphs, the advance */
    uint32_t pitch;      /* bytes per row; text code also uses it as the usable width */
    uint32_t height;
    uint8_t unknown_10[0x10];
    PTR32_T(uint8_t *) bits; /* (PTR32_GET(uint8_t *, dib->bits)) */
} RtDib;
_Static_assert(sizeof(RtDib) == 0x24, "RtDib");

/* Resources are returned as handles: a pointer to the object pointer, an array of 4-byte
 * pointers ([1] is the sprite): read them with PTR32_AT(T *, handle, i). (On 64-bit the
 * handle is a void *, so the compiler finds a plain index.) */
#ifdef DOM_PTR32_WIDE
void *__cdecl RtGetResource(void *app, unsigned id);
#else
void **__cdecl RtGetResource(void *app, unsigned id);
#endif
const char *__cdecl RtGetString(void *app, unsigned id);
char *__cdecl RtGetVariableString(void *app, unsigned id); /* a script string variable */
void *__cdecl RtGetHSL(void *app); /* the app's sprite/screen object */
void *__cdecl RtGetHResfile(void *app); /* the app's resource file */
uint8_t *__stdcall ResLoadResource(void *rf, uint32_t id, uint32_t *size);
void __cdecl RtSetTileBackground(void *app, uint32_t map, int repaint);
void __cdecl DebugStr(const char *fmt, ...);
void __stdcall SpriteSetGraphicsQuality(void *hsl, int32_t *a, int32_t *b, int c, int d);
unsigned __cdecl RtSetBriefingScreenStatus(void *app, int on);
unsigned __cdecl RtMapPoint(void *app, POINT *pt);
unsigned __cdecl RtDirectDrawRect(void *app, int x1, int y1, int x2, int y2);
void __stdcall SpriteSetMergeDefault(void *hsl, int merge);
uint32_t __cdecl MemMgrSize(void);

uint8_t *__stdcall SpriteDibCreate(int w, int h, int clear, uint32_t bpp);
int __stdcall SpriteAppendBitmap(void *hsl, void *sprite, void *bitmap);
uint32_t __stdcall SpriteGetNumCels(void *sprite);
void __stdcall SpriteDibMerge(RtDib *dst, RtDib *src, int w, int h, int x, int y, int src_x,
                              int src_y);
void __stdcall SpriteDibColorMapMerge(RtDib *dst, RtDib *src, int w, int h, int x, int y,
                                      int src_x, int src_y, int unknown, int color_map);
void __stdcall SpriteDibSet(RtDib *dst, int x, int y, int w, int h, int color);
void __stdcall SpritePaintRect(void *hsl, RECT *rects, int count);

/* Application, window and display */
HWND __cdecl RtGetWindow(void *app);
HDC __cdecl RtGetDC(void *app);
void __cdecl RtGetDisplayMode(void *app, uint32_t *w, uint32_t *h, uint32_t *bpp, uint32_t *refresh);
unsigned __cdecl RtGetDirectDrawStats(void *app, void *a, void *b, void *buffers);
void __cdecl RtDominionService(void *app);
unsigned __cdecl RtFlipPages(void *app);
void __stdcall SpriteAnimate(void *hsl);
int __cdecl RtSetDisplayMode(void *app, uint32_t w, uint32_t h, uint32_t bpp, uint32_t refresh,
                             int unknown1, int unknown2, int unknown3);
void __cdecl RtPostMsg(void *app, const void *msg); /* msg: 0x22-byte record, see RtMsg */

/* "Game info": the engine calls info->hook(info->ctx) once per main-loop pass. */
typedef void(__stdcall *RtGameHook)(void *ctx);
typedef struct RtGameInfo {
    PTR32_T(void *) ctx;
    PTR32_T(RtGameHook) hook;
} RtGameInfo;
_Static_assert(sizeof(RtGameInfo) == 8, "RtGameInfo");
RtGameInfo *__cdecl RtGetGameInfo(void *app);
void __cdecl RtSetGameInfo(void *app, const RtGameInfo *info);

/* The engine's DirectDraw objects (IDirectDraw2 *) */
void *__stdcall SpriteGetDDraw(void *hsl);
void __stdcall SpriteCreateDirectDrawSurfaces(void *hsl);
void __stdcall SpriteReleaseDirectDrawSurfaces(void *hsl);
void __stdcall SpriteCreateDirectDrawPalette(void *hsl);
void __stdcall SpriteReleaseDirectDrawPalette(void *hsl);
int __stdcall SpriteRealizePalette2(void *hsl, int force);

/* Objects (resources loaded or copied at run time) */
unsigned __cdecl RtCopy(void *app, unsigned id);
unsigned __cdecl RtDelete(void *app, unsigned id);
unsigned __cdecl RtLoad(void *app, unsigned id);
int __cdecl RtRunMsg(void *app, void *rec);

/* Sprites: msg is a list of count 32-bit values */
void __stdcall SpriteEmptyQueue(void *hsl, void *sprite);
void __stdcall SpriteHide(void *hsl, void *sprite, int erase);
void __stdcall SpritePostMessage(void *hsl, void *sprite, uint32_t count, const uint32_t *msg);
void __stdcall SpriteSendMessage(void *hsl, void *sprite, uint32_t count, const uint32_t *msg);
void __stdcall SpriteSetLevel(void *hsl, void *sprite, int32_t level);
void __cdecl SpriteSetProcessMsgs(void *hsl, void *sprite, int on);
void __stdcall SpriteShow(void *hsl, void *sprite, uint32_t cel, int redraw);
void __stdcall SpriteSetColorMap(void *hsl, void *sprite, uint32_t map);
void __stdcall SpriteSetBkgTransparent(void *hsl, int on);
void __stdcall SpriteSetSpotColor(void *hsl, int colour);
void __stdcall SpriteScroll(void *hsl, int dx, int dy, int blit);
void __stdcall SpriteGetScrollPos(void *hsl, int32_t *pos);
void *__stdcall SpriteGetComposeBuffer(void *hsl);
unsigned __cdecl RtRegisterCursorSprite(void *app, void *sprite);
void __cdecl RtSetScrollBox(void *app, const int32_t *box);
void __cdecl RtCaptureFrame(void *app, char *prefix, uint32_t n);
unsigned __cdecl RtFadeIn(void *app, unsigned arg);
unsigned __cdecl RtGetVar(void *app, int n);
unsigned __cdecl RtSetPos(void *app, unsigned id, int x, int y);
void __stdcall SpriteSetBlitFX(void *sprite, uint32_t fx, uint32_t arg);
int __stdcall SpriteLinePoint(int step, int steps, int x1, int y1, int x2, int y2, POINT *out);
int __stdcall SpriteCurvePoint(int step, int steps, int x1, int y1, int cx, int cy, int x2, int y2, POINT *out);
uint32_t __stdcall SpriteIsVisible(void *sprite);
int __stdcall NormalizeAngle(int a);
void *__stdcall winrealloc(const void *p, SIZE_T size, int zero);
int __stdcall GetAngle(int dx, int dy);
uint32_t *__cdecl RtGetShadowTable(void *app);
uint8_t *__cdecl RtGetHiliteTable(void *app);
unsigned __cdecl RtSetBlitLookupTable(void *app, int which, void *table);
void __stdcall SpriteSetSync(void *hsl, uint32_t on);
unsigned __cdecl RtUnload(void *app, unsigned id);
int __stdcall SpriteGetBounds(void *hsl, void *sprite, RECT *r);
uint32_t __stdcall SpriteHitDetect(void *s1, void *s2, int hidden1, int hidden2, int same_level);
int __stdcall SpriteIsPicked(void *hsl, void *sprite, int x, int y);
void __stdcall SpriteRefreshInterfaceArea(void *hsl, void *sprite);
void __stdcall SpriteRefreshRect(void *hsl, const RECT *r);
void __stdcall SpriteSetScrollPos(void *hsl, int x, int y);
unsigned __cdecl RtGetResType(void *app, unsigned id);
int __stdcall SpriteReplaceCellRange(void *hsl, void *src, void *dst, uint32_t from, uint32_t to, uint32_t n);
void __stdcall SpriteSetExtOffsets(void *hsl, void *sprite, void *offsets);
void __stdcall SpriteSetPosition(void *hsl, void *sprite, int x, int y, int redraw);
void *__stdcall winmalloc(SIZE_T size, int zero);
void *__stdcall winfree(const void *p);
unsigned __cdecl RtCursor(void *app, uint8_t id);
int __stdcall Cosine(int tenths); /* x 10000 */
int __stdcall Sine(int tenths);
void __cdecl SpriteSetFlip(void *hsl, void *sprite, uint32_t fx, uint32_t fy);
void __cdecl SpriteSetRedraw(void *hsl, void *sprite, uint32_t on, int update);

#endif
