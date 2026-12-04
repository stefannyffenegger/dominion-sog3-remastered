/* The Windows types, structures and constants our modules use, as our own definitions, so
 * that no module includes Windows' headers (only the platform layer's win32/ does, and the
 * test-only ISO shell). The structures keep Windows' layout: the original's data and files
 * hold them. */
#ifndef WINTYPES_H
#define WINTYPES_H

#include <stddef.h>
#include <stdint.h>

/* Windows' calling conventions, which the original's functions and data use, as gcc spells
 * them elsewhere (the i386 System V ABI is cdecl, as Windows') */
#ifndef _WIN32
#define __stdcall __attribute__((stdcall))
#define __cdecl __attribute__((cdecl))
#endif
/* a C symbol's name in assembly: Windows' compilers put an underscore before it */
#ifdef _WIN32
#define ASM_SYM(name) "_" name
#else
#define ASM_SYM(name) name
#endif

#ifndef _WINDOWS_ /* (the ISO shell has Windows' own) */

#define WINAPI __stdcall
#define CALLBACK __stdcall
#define APIENTRY __stdcall
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define MAX_PATH 260
#define DLL_PROCESS_DETACH 0
#define DLL_PROCESS_ATTACH 1
#define DLL_THREAD_ATTACH 2
#define DLL_THREAD_DETACH 3

typedef int BOOL;
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;   /* (Windows: unsigned long, 32 bits) */
typedef int32_t LONG;
typedef uint32_t ULONG;
typedef unsigned int UINT;
typedef int INT;
typedef char CHAR;
typedef int16_t SHORT;
typedef uint16_t USHORT;
typedef size_t SIZE_T;
typedef intptr_t LPARAM;
typedef uintptr_t WPARAM;
typedef intptr_t LRESULT;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef char *HPSTR;
typedef BYTE *LPBYTE;
typedef DWORD *LPDWORD;
typedef LONG *LPLONG;
typedef WORD *LPWORD;
typedef int *LPINT;

/* handles: only passed around (the platform layer's own ones are its own types) */
typedef struct WtHandle__ *HANDLE;
typedef struct WtModule__ *HMODULE;
typedef HMODULE HINSTANCE;
typedef struct WtWindow__ *HWND;
typedef struct WtDc__ *HDC;
typedef struct WtGdi__ *HBITMAP, *HPALETTE, *HFONT, *HBRUSH, *HPEN, *HGDIOBJ, *HRGN;
typedef struct WtCursor__ *HCURSOR, *HICON;
typedef struct WtMenu__ *HMENU;
typedef HANDLE HLOCAL, HGLOBAL;
typedef UINT MMRESULT;

typedef struct tagRECT {
    LONG left, top, right, bottom;
} RECT, *LPRECT;
typedef const RECT *LPCRECT;
typedef struct tagPOINT {
    LONG x, y;
} POINT, *LPPOINT;
typedef struct tagSIZE {
    LONG cx, cy;
} SIZE, *LPSIZE;

typedef struct tagRGBQUAD {
    BYTE rgbBlue, rgbGreen, rgbRed, rgbReserved;
} RGBQUAD;
typedef struct tagPALETTEENTRY {
    BYTE peRed, peGreen, peBlue, peFlags;
} PALETTEENTRY, *LPPALETTEENTRY;
typedef struct tagLOGPALETTE {
    WORD palVersion, palNumEntries;
    PALETTEENTRY palPalEntry[1];
} LOGPALETTE;
#pragma pack(push, 2)
typedef struct tagBITMAPFILEHEADER {
    WORD bfType;
    DWORD bfSize;
    WORD bfReserved1, bfReserved2;
    DWORD bfOffBits;
} BITMAPFILEHEADER;
#pragma pack(pop)
typedef struct tagBITMAPINFOHEADER {
    DWORD biSize;
    LONG biWidth, biHeight;
    WORD biPlanes, biBitCount;
    DWORD biCompression, biSizeImage;
    LONG biXPelsPerMeter, biYPelsPerMeter;
    DWORD biClrUsed, biClrImportant;
} BITMAPINFOHEADER, *LPBITMAPINFOHEADER;
typedef struct tagBITMAPINFO {
    BITMAPINFOHEADER bmiHeader;
    RGBQUAD bmiColors[1];
} BITMAPINFO, *LPBITMAPINFO;
#define BI_RGB 0
#define BI_BITFIELDS 3

#pragma pack(push, 1)
typedef struct tWAVEFORMATEX {
    WORD wFormatTag, nChannels;
    DWORD nSamplesPerSec, nAvgBytesPerSec;
    WORD nBlockAlign, wBitsPerSample, cbSize;
} WAVEFORMATEX, *LPWAVEFORMATEX;
#pragma pack(pop)
#define WAVE_FORMAT_PCM 1

#define PC_RESERVED 0x01
#define RC_PALETTE 0x0100
#define DRIVE_CDROM 5
#define MB_ICONERROR 0x10
#define MB_ICONINFORMATION 0x40
#define JOY_BUTTON1 0x0001
#define JOY_BUTTON2 0x0002
#define JOY_BUTTON3 0x0004
#define JOY_BUTTON4 0x0008
#define JOY_BUTTON1CHG 0x0100
#define JOY_BUTTON2CHG 0x0200
#define JOY_BUTTON3CHG 0x0400
#define JOY_BUTTON4CHG 0x0800

#define LOWORD(l) ((WORD)((uintptr_t)(l) & 0xffff))
#define HIWORD(l) ((WORD)(((uintptr_t)(l) >> 16) & 0xffff))
#define LOBYTE(w) ((BYTE)((uintptr_t)(w) & 0xff))
#define HIBYTE(w) ((BYTE)(((uintptr_t)(w) >> 8) & 0xff))
#define MAKELONG(a, b) ((LONG)(((WORD)((uintptr_t)(a) & 0xffff)) | ((DWORD)((WORD)((uintptr_t)(b) & 0xffff))) << 16))
#define MAKEWORD(a, b) ((WORD)(((BYTE)((uintptr_t)(a) & 0xff)) | ((WORD)((BYTE)((uintptr_t)(b) & 0xff))) << 8))
#define RGB(r, g, b) ((DWORD)(((BYTE)(r) | ((WORD)((BYTE)(g)) << 8)) | (((DWORD)(BYTE)(b)) << 16)))

#endif /* _WINDOWS_ */

#endif
