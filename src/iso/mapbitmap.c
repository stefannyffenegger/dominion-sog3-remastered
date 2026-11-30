/* The game logic, 0x100eacd0-0x100eb405: the whole map drawn piece by piece and saved as
 * DomMap<n>.BMP (the map editor's "capture map"). Not reached by a test. */
#include "iso_core.h"
#include "loop.h"
#include "status.h"
#include "mapbitmap.h"

#define MSG ((char *)(g_iso + 0xdea))

/* 0x100eb1b4: bitmap `bm` written to the first free DomMap<n>.BMP as an 8-bit DIB. As in
 * the original, the pixels are fetched right after the 40-byte header (over the colour
 * table) and the file header says they start at 0x36; 1, or 0 on a failure. */
int32_t __cdecl bitmap_save(HBITMAP bm, HDC dc)
{
    BITMAP info;
    if (!GetObjectA(bm, sizeof info, &info))
        return 0;
    uint32_t image = (uint32_t)((info.bmWidth + 3) / 4 * 4 * info.bmHeight);
    uint32_t size = image + 0x428;
    BITMAPINFO *bmi = winmalloc(size, 0);
    if (!bmi)
        return 0;
    bmi->bmiHeader.biSize = 0x28;
    bmi->bmiHeader.biWidth = info.bmWidth;
    bmi->bmiHeader.biHeight = info.bmHeight;
    bmi->bmiHeader.biPlanes = 1;
    bmi->bmiHeader.biBitCount = 8;
    bmi->bmiHeader.biCompression = 0;
    bmi->bmiHeader.biSizeImage = image;
    uint8_t head[14] = {0};
    head[0] = 'B';
    head[1] = 'M';
    *(uint32_t *)(head + 2) = size + 0xe;
    *(uint32_t *)(head + 10) = 0x36;
    if (!GetDIBits(dc, bm, 0, (uint16_t)bmi->bmiHeader.biHeight, (uint8_t *)bmi + (uint16_t)bmi->bmiHeader.biSize, bmi, 0)) {
        winfree(bmi);
        return 0;
    }
    char name[256];
    HANDLE f = INVALID_HANDLE_VALUE;
    for (int32_t n = 0; f == INVALID_HANDLE_VALUE; n++) {
        wsprintfA(name, (const char *)ORIG_PTR(0x1015b750), n);
        f = CreateFileA(name, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    DWORD done;
    WriteFile(f, head, 0xe, &done, NULL);
    WriteFile(f, bmi, size, &done, NULL);
    CloseHandle(f);
    return 1; /* (the original never frees the buffer) */
}

/* 0x100eacd0 (exported): the map (its tiles less the border) drawn screen by screen (the
 * screen size +0xd70e, +0xd72e the panel's height) and copied from the screen into one
 * bitmap, shrunk by 2, 4, ... when Windows cannot make it that big ("Unable to create
 * bitmap at 1:%d", cancel stops); then saved. The original's palette handling selects the
 * view DC's old palette everywhere, deletes it at the end, and frees neither the new
 * palette nor its buffer; DeleteDC is used on the screen DC. Kept as it is. */
void __cdecl IsoMap2BitmapC(uint8_t *iso)
{
    g_iso = iso;
    int32_t w = 0x500, h = 0x324;
    int32_t screen = I(int32_t, 0xd70e);
    if (screen == 800) {
        w = 800;
        h = I(int32_t, 0xd72e) + 600;
    } else if (screen == 0x280) {
        w = 0x280;
        h = I(int32_t, 0xd72e) + 0x1e0;
    } else if (screen == 0x400) {
        w = 0x400;
        h = I(int32_t, 0xd72e) + 0x300;
    } else if (screen == 0x500) {
        w = 0x500;
        h = I(int32_t, 0xd72e) + 0x400;
    }
    HDC view = I(HDC, 0xd7b3);
    LOGPALETTE *lp = winmalloc(0x408, 1);
    if (!lp)
        return;
    lp->palVersion = 0x300;
    lp->palNumEntries = 0x100;
    HPALETTE pal = SelectPalette(view, CreatePalette(lp), 0);
    SelectPalette(view, pal, 0);
    HDC sdc = GetDC(NULL);
    HDC mem = CreateCompatibleDC(sdc);
    SelectPalette(mem, pal, 0);
    RealizePalette(mem);
    int32_t mw = (I(int32_t, 0x1a9c) - 1) * 0x40, mh = (I(int32_t, 0x1a98) - 2) * 0x10;
    int32_t div = 1;
    HBITMAP bm = NULL;
    while (!(bm = CreateCompatibleBitmap(sdc, mw / div, mh / div))) {
        wsprintfA(MSG, (const char *)ORIG_PTR(0x1015b6a0), div);
        if (MessageBoxA(NULL, MSG, (const char *)ORIG_PTR(0x1015b6cc), 1) == 2)
            return;
        div <<= 1;
    }
    HGDIOBJ old = SelectObject(mem, bm);
    if (!old) {
        MessageBoxA(NULL, (const char *)ORIG_PTR(0x1015b6e4), (const char *)ORIG_PTR(0x1015b6d8), 0);
        return;
    }
    for (int32_t r = 0; r < (mh % h != 0) + mh / h; r++) {
        int32_t top = r * h, bottom = (r + 1) * h;
        if (mh < bottom) {
            top = mh - h;
            bottom = mh;
        }
        for (int32_t c = 0; c < (mw % w != 0) + mw / w; c++) {
            int32_t left = c * w, right = (c + 1) * w;
            if (mw < right) {
                left = mw - w;
                right = mw;
            }
            view_scroll_to(left + w / 2 - mw / 2, top + h / 2 - mh / 2);
            IsoDisplayLoop(g_iso);
            SetStretchBltMode(mem, 3);
            if (!StretchBlt(mem, left / div, top / div, (right - left) / div, (bottom - top) / div, sdc, 0, 0, right - left,
                            bottom - top, SRCCOPY)) {
                MessageBoxA(NULL, (const char *)ORIG_PTR(0x1015b70c), (const char *)ORIG_PTR(0x1015b700), 0);
                return;
            }
            wsprintfA(MSG, (const char *)ORIG_PTR(0x1015b71c), 0, 0, top, left, right - left, bottom - top);
            OutputDebugStringA(MSG);
        }
    }
    bitmap_save(bm, mem);
    SelectObject(mem, old);
    SelectPalette(mem, pal, 0);
    DeleteObject(SelectPalette(mem, pal, 0));
    DeleteObject(bm);
    DeleteDC(mem);
    DeleteDC(sdc);
}
