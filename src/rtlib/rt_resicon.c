/* The engine's cursors and icons, from the original's resources (Rtlib32_orig.dll, mapped
 * by our own loader). What LoadCursorA and LoadIconA did with the mapped module: the group
 * directory's best entry for the system's size, made into a cursor or icon. */
#include "orig.h"
#include "platform.h"

static HICON from_group(uint32_t group_type, uint32_t type, uint32_t id, BOOL icon, int cx, int cy)
{
    const uint8_t *image = (const uint8_t *)g_orig;
    BYTE *dir = (BYTE *)plat_image_resource(image, group_type, id, NULL);
    if (!dir)
        return NULL;
    int item = LookupIconIdFromDirectoryEx(dir, icon, cx, cy, LR_DEFAULTCOLOR);
    uint32_t size = 0;
    BYTE *bits = (BYTE *)plat_image_resource(image, type, (uint32_t)item, &size);
    return bits ? CreateIconFromResourceEx(bits, size, icon, 0x00030000, cx, cy, LR_DEFAULTCOLOR) : NULL;
}

HCURSOR rt_load_cursor(uint32_t id)
{
    return (HCURSOR)from_group(12, 1, id, FALSE, GetSystemMetrics(SM_CXCURSOR), GetSystemMetrics(SM_CYCURSOR));
}

HICON rt_load_icon(uint32_t id) { return from_group(14, 3, id, TRUE, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON)); }
