/* The game logic, 0x1007f73e-0x10085bae: saved games. A saved game is a file of chunks
 * (type, size including this 8-byte header, data), written and read with the mmio file
 * functions through the handle at +0xe028; a chunk being read is in the buffer at +0xe024.
 * Messages for the player go to +0xdea. Not reached by a test. */
#include <stdio.h> /* SEEK_SET and the rest */
#include "iso_core.h"
#include "aicommand.h"
#include "scenario.h"
#include "sdlexec.h"
#include "terrain.h"
#include "dlist.h"
#include "unitcreate.h"
#include "msgbox.h"
#include "projectile.h"
#include "healthbar.h"
#include "mining.h"
#include "weapons.h"
#include "structcmd.h"
#include "mainplant.h"
#include "combat.h"
#include "objects.h"
#include "clut.h"
#include "movement.h"
#include "power.h"
#include "lineofsight.h"
#include "radarmap.h"
#include "intfwave.h"
#include "status.h"
#include "screen.h"
#include "playerstate.h"
#include "walls.h"
#include "misc.h"
#include "unitbusy.h"
#include "savegame.h"
#include "aitables.h"
#include "netresume.h"
#include "skirmish.h"
#include "crt.h"
#include "platform.h"
#include "strfmt.h"
#include "dispexp.h"

#define FILE_H IP(PlatMmio, 0xe028)
#define FILE_H_SET(v_) IP_SET(PlatMmio, 0xe028, v_)
#define BUF IP(uint8_t *, 0xe024)
#define BUF_SET(v_) IP_SET(uint8_t *, 0xe024, v_)
#define MSG ((char *)(g_iso + 0xdea))
#define S(a) ((const char *)ORIG_PTR(a))
#define orig_strstr crt_strstr
#define g_rand crt_rand
#define orig_strcpy crt_strcpy
#define orig_strlen crt_strlen
#define orig_memcpy memcpy

/* 0x1007f73e: player `p` lost: every other player still in (+0x1b93) that is not its ally,
 * when both were in the game (+0x1b6d), has beaten it (+0x2fa9 + p) */
void __cdecl player_beaten_mark(uint32_t p)
{
    for (uint8_t q = 0; q < 8; q++)
        if (q != p && I(int32_t, q * ISO_PLAYER_SIZE + 0x1b93) && !(I(uint8_t, q * ISO_PLAYER_SIZE + 0x1ba0) & 1u << (p & 0x1f)) &&
            I(uint8_t, q * ISO_PLAYER_SIZE + 0x1b6d) && I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b6d))
            I(uint8_t, q * ISO_PLAYER_SIZE + p + 0x2fa9) = 1;
}

/* 0x1007f870: a save slot name must contain the extension (0x101475e4) not right after a
 * backslash; otherwise "Invalid savegame slot %s" */
int32_t __cdecl save_slot_valid(const char *name)
{
    int ok = 1;
    if (!name) {
        ok = 0;
    } else {
        const char *e = orig_strstr(name, S(0x101475e4));
        if (!e || e[-1] == '\\')
            ok = 0;
    }
    if (!ok) {
        str_printf(MSG, S(0x101475e8), name);
        DebugStr(MSG);
    }
    return ok;
}

/* 0x1007f92c, 0x1007f99f: the saved game is created (written) or opened (read) */
int32_t __cdecl save_create(const char *name)
{
    if (!save_slot_valid(name))
        return 0;
    FILE_H_SET(plat_mmio_open((char *)name, 0x1002));
    if (!FILE_H) {
        DebugStr(S(0x10147604));
        return 0;
    }
    return 1;
}
int32_t __cdecl save_open(const char *name)
{
    if (!save_slot_valid(name))
        return 0;
    FILE_H_SET(plat_mmio_open((char *)name, 0));
    if (!FILE_H) {
        DebugStr(S(0x10147640));
        return 0;
    }
    return 1;
}

/* 0x1007fa22: the file is closed (whether one was open) */
int32_t __cdecl save_close(void)
{
    int open = FILE_H != 0;
    if (open) {
        plat_mmio_close(FILE_H);
        FILE_H_SET(0);
    }
    return open;
}

/* 0x1007fa78, 0x1007faaa: the chunk buffer */
void *__cdecl save_buf_alloc(uint32_t size)
{
    BUF_SET(winmalloc(size, 1));
    return BUF;
}
int32_t __cdecl save_buf_free(void)
{
    winfree(BUF);
    BUF_SET(0);
    return 1;
}

/* 0x1007fadf: a chunk (+4 its size) is written */
int32_t __cdecl save_chunk_write(const int32_t *chunk)
{
    if (!FILE_H) {
        DebugStr(S(0x1014765c));
        return 0;
    }
    if (!chunk[1] || !chunk[0]) {
        DebugStr(S(0x10147678));
        return 0;
    }
    G(int32_t, 0x101475dc) = plat_mmio_write(FILE_H, (char *)chunk, chunk[1]);
    if (chunk[1] != G(int32_t, 0x101475dc)) {
        DebugStr(S(0x10147694));
        return 0;
    }
    DebugStr(S(0x101476b0), G(int32_t, 0x101475dc), chunk[0]);
    return 1;
}

/* 0x1007fbb1: the next chunk's header, the file staying where it is: its type in `type`
 * and its size; at the end type 0x29a and 0; a short header 0 and type 0 */
int32_t __cdecl save_chunk_peek(int32_t *type)
{
    int32_t head[2] = {0, 0};
    LONG at = plat_mmio_seek(FILE_H, 0, SEEK_CUR);
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, (HPSTR)head, 8);
    if (G(int32_t, 0x101475d8) == 8) {
        plat_mmio_seek(FILE_H, at, SEEK_SET);
        *type = head[0];
        return head[1];
    }
    if (G(int32_t, 0x101475d8) == 0) {
        *type = 0x29a;
        return 0;
    }
    DebugStr(S(0x101476d8));
    str_printf(MSG, S(0x101476f4));
    *type = 0;
    return 0;
}

/* 0x1007fc82: the next chunk read whole into a new buffer: its type (0 on errors) */
int32_t __cdecl save_chunk_read(void)
{
    int32_t type = 0;
    if (!FILE_H) {
        DebugStr(S(0x10147710));
        str_printf(MSG, S(0x1014772c));
        return 0;
    }
    int32_t size = save_chunk_peek(&type);
    if (!size)
        return type;
    BUF_SET(save_buf_alloc((uint32_t)size));
    if (!BUF) {
        str_printf(MSG, S(0x10147750), size);
        return 0;
    }
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, (HPSTR)BUF, size);
    if (size != G(int32_t, 0x101475d8)) {
        DebugStr(S(0x10147770));
        str_printf(MSG, S(0x1014778c), type, size);
        return 0;
    }
    DebugStr(S(0x101477b4), G(int32_t, 0x101475d8), type);
    return type;
}

/* 0x1007fdc7: the header chunk (type 10, "FGSD") */
int32_t __cdecl save_write_header(void)
{
    DebugStr(S(0x101477dc));
    int32_t c[3] = {10, 0xc, 0x44534746};
    return save_chunk_write(c);
}

/* 0x1007fe08: whether a header chunk is "FGSD" */
int32_t __cdecl save_check_header(const uint8_t *chunk)
{
    DebugStr(S(0x101477f4));
    str_printf(MSG, S(0x10147810));
    return P(int32_t, chunk, 8) == 0x44534746;
}

/* 0x1007fe68: the energy walls chunk (type 0x35c: the segment table's length, then the
 * table +0xe123) */
int32_t __cdecl save_write_walls(void)
{
    DebugStr(S(0x1014782c));
    int32_t c[3] = {0x35c, 0xc, I(int32_t, 0xe11f) * 0x86};
    if (!save_chunk_write(c)) {
        DebugStr(S(0x10147848));
        return 0;
    }
    G(int32_t, 0x101475dc) = plat_mmio_write(FILE_H, (char *)IP(uint8_t *, 0xe123), c[2]);
    if (c[2] != G(int32_t, 0x101475dc)) {
        DebugStr(S(0x1014786c));
        return 0;
    }
    return 1;
}

/* 0x1007ff27: the segment table read back (the length from the chunk): segments in state
 * 1 become 2, and their +10 is cleared */
int32_t __cdecl save_read_walls(const uint8_t *chunk)
{
    DebugStr(S(0x10147884));
    str_printf(MSG, S(0x101478a0));
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, (HPSTR)IP(uint8_t *, 0xe123), P(int32_t, chunk, 8));
    if (P(int32_t, chunk, 8) != G(int32_t, 0x101475d8)) {
        DebugStr(S(0x101478bc));
        return 0;
    }
    for (int32_t i = 0; i < I(int32_t, 0xe11f); i++) {
        uint8_t *g = IP(uint8_t *, 0xe123) + i * 0x86;
        if (P(int32_t, g, 0) == 1)
            P(int32_t, g, 0) = 2;
        P(int32_t, g, 10) = 0;
    }
    return 1;
}

/* 0x100a4161: logs the state (debug output only, empty in the release) */
void __cdecl save_state_log(void) {}

/* 0x1008004d: the state chunk (type 0x14: the first 0xe12f bytes of the game state), then
 * the energy walls when there are any */
int32_t __cdecl save_write_state(void)
{
    static uint8_t c[8 + 0xe12f];
    DebugStr(S(0x101478d8));
    P(int32_t, c, 0) = 0x14;
    P(int32_t, c, 4) = 0xe137;
    orig_memcpy(c + 8, g_iso, 0xe12f);
    int32_t r = save_chunk_write((const int32_t *)c);
    if (IP(uint8_t *, 0xe123))
        save_write_walls();
    save_state_log();
    return r;
}

/* 0x10084859: the map path chunk (type 0x1e: +0x1994, 0x104 bytes) */
int32_t __cdecl save_write_map_path(void)
{
    int32_t c[0x43] = {0x1e, 0x10c};
    orig_strcpy((char *)(c + 2), (const char *)(g_iso + 0x1994));
    int32_t r = save_chunk_write(c);
    if (!r)
        DebugStr(S(0x10148c88));
    return r != 0;
}

/* 0x100848e7: the map named in the chunk is loaded (without its scripts) */
int32_t __cdecl save_read_map_path(const uint8_t *chunk)
{
    return scenario_load(g_iso, (const char *)(chunk + 8), 0, 0) == 0;
}

/* 0x10084956: the script data chunk (type 400, packed: the byte 0x101347c8, the record
 * count +0xc2e9 and their length, then the records +0xc2e5, 0x5a bytes each) */
int32_t __cdecl save_write_sdl(void)
{
    uint8_t c[0x11];
    uint32_t n = I(uint16_t, 0xc2e9), len = n * 0x5a;
    DebugStr(S(0x10148ce8));
    P(int32_t, c, 0) = 400;
    P(int32_t, c, 4) = 0x11;
    c[8] = G(uint8_t, 0x101347c8);
    orig_memcpy(c + 9, &n, 4);
    orig_memcpy(c + 13, &len, 4);
    if (!save_chunk_write((const int32_t *)c)) {
        DebugStr(S(0x10148d00));
        return 0;
    }
    G(int32_t, 0x101475dc) = plat_mmio_write(FILE_H, (char *)IP(uint8_t *, 0xc2e5), (LONG)len);
    if ((int32_t)len != G(int32_t, 0x101475dc)) {
        DebugStr(S(0x10148d20));
        return 0;
    }
    DebugStr(S(0x10148d38), G(int32_t, 0x101475dc));
    return 1;
}

/* 0x10084a3f: the script records read back into a new table, then run again: the event
 * kinds 0x32, 0x3c, 0x46, 0x50 and 0x5a (unless their second word is 5, 10, 0x14, 0x46 or
 * 0x50) through `sdl_exec` (a failure frees the table: 0); of the others, the first
 * (byte 0x101347c8) records' names (+10, when not empty) become the 30 entries at +0x1860 */
int32_t __cdecl save_read_sdl(const uint8_t *chunk)
{
    int32_t n, len;
    orig_memcpy(&n, chunk + 9, 4);
    orig_memcpy(&len, chunk + 13, 4);
    DebugStr(S(0x10148d54));
    str_printf(MSG, S(0x10148d6c));
    if (n * 0x5a != len) {
        DebugStr(S(0x10148d84));
        return 0;
    }
    if (IP(uint8_t *, 0xc2e5))
        winfree(IP(uint8_t *, 0xc2e5));
    IP_SET(uint8_t *, 0xc2e5, winmalloc((uint32_t)len, 1));
    I(int16_t, 0xc2e9) = (int16_t)n;
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, (HPSTR)IP(uint8_t *, 0xc2e5), len);
    if (len != G(int32_t, 0x101475d8)) {
        DebugStr(S(0x10148dc4));
        return 0;
    }
    DebugStr(S(0x10148de4), G(int32_t, 0x101475d8), n);
    DebugStr(S(0x10148e18));
    for (int i = 0; i < 0x1e; i++)
        I(uint32_t, 0x1860 + i * 4) = 0;
    uint8_t names = 0;
    G(uint8_t, 0x101347c8) = chunk[8];
    for (uint32_t r = 0; (int32_t)r < (int32_t)I(uint16_t, 0xc2e9); r++) {
        uint8_t *rec = IP(uint8_t *, 0xc2e5) + r * 0x5a;
        int32_t a = P(int32_t, rec, 0), b = P(int32_t, rec, 4);
        if ((a == 0x5a || a == 0x32 || a == 0x3c || a == 0x46 || a == 0x50) && b != 5 && b != 10 && b != 0x14 && b != 0x46 &&
            b != 0x50) {
            if (!sdl_exec(r)) {
                winfree(IP(uint8_t *, 0xc2e5));
                IP_SET(uint8_t *, 0xc2e5, 0);
                return 0;
            }
        } else if (G(uint8_t, 0x101347c8)) {
            G(uint8_t, 0x101347c8)--;
            if (orig_strlen((const char *)(IP(uint8_t *, 0xc2e5) + r * 0x5a + 10)))
                I(uint32_t, 0x1860 + names++ * 4) = (uint32_t)(uintptr_t)(IP(uint8_t *, 0xc2e5) + r * 0x5a + 10);
        }
    }
    return 1;
}

/* 0x100846c9: the AI databases chunk (type 600), the AI writing them after it (command 0xd) */
int32_t __cdecl save_write_ai(void)
{
    DebugStr(S(0x10148b48));
    /* (ours) no AI in this game: none made, or a network game without computer players
     * (whose AI does nothing, ai_command refusing) */
    if (!GP(char *, 0x1018b604) || (I(int32_t, 0x175) && !skirmish_net_ai()))
        return 1;
    int32_t c[3] = {600, 0xc, 0};
    if (!save_chunk_write(c)) {
        DebugStr(S(0x10148b64));
        return 0;
    }
    LONG from = plat_mmio_seek(FILE_H, 0, SEEK_END);
    if (!ai_data_write((int32_t)(intptr_t)FILE_H)) /* (ours) as ai_command(0xd), which refuses in a network game */
        return 0;
    DebugStr(S(0x10148ba8), plat_mmio_seek(FILE_H, 0, SEEK_END) - from);
    return 1;
}

/* 0x100847ac: the AI reads its databases back (command 10) */
int32_t __cdecl save_read_ai(const uint8_t *chunk)
{
    (void)chunk;
    DebugStr(S(0x10148bc8));
    str_printf(MSG, S(0x10148be4));
    /* (ours) not through ai_command, which refuses in a network game without computer
     * players: a resumed network game reads the saved AI all the same */
    if (!ai_data_read((int32_t)(intptr_t)FILE_H)) {
        DebugStr(S(0x10148c44));
        return 0;
    }
    return 1;
}

/* a chunk of `type` whose data (`len` bytes at `data`) follows its 12-byte header (the
 * length at +8); the debug lines given */
static int32_t write_blob(int32_t type, const void *data, int32_t len, uint32_t name, uint32_t bad_head, uint32_t bad_data,
                          uint32_t done)
{
    DebugStr(S(name));
    int32_t c[3] = {type, 0xc, len};
    if (!save_chunk_write(c)) {
        DebugStr(S(bad_head));
        return 0;
    }
    G(int32_t, 0x101475dc) = plat_mmio_write(FILE_H, (char *)data, len);
    if (len != G(int32_t, 0x101475dc)) {
        DebugStr(S(bad_data));
        return 0;
    }
    if (done)
        DebugStr(S(done), G(int32_t, 0x101475dc));
    return 1;
}

/* 0x10084471: the sector grid chunk (type 300: +0xc2f9 bytes of +0xc2eb) */
int32_t __cdecl save_write_sectors(void)
{
    return write_blob(300, IP(uint8_t *, 0xc2eb), I(int32_t, 0xc2f9), 0x10148a10, 0x10148a2c, 0x10148a50, 0x10148a70);
}

/* 0x10084536: the sector grid read back, keeping only each sector's bytes +0x1a-+0x1c
 * (+0xc2f1 sectors of 0x1e bytes); the size must match */
int32_t __cdecl save_read_sectors(const uint8_t *chunk)
{
    int32_t len = P(int32_t, chunk, 8);
    DebugStr(S(0x10148a8c));
    str_printf(MSG, S(0x10148aa8));
    if (I(int32_t, 0xc2f9) != len) {
        DebugStr(S(0x10148ac4));
        return 0;
    }
    char *buf = winmalloc((uint32_t)len, 1);
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, buf, len);
    if (len != G(int32_t, 0x101475d8)) {
        DebugStr(S(0x10148b04));
        return 0; /* (the original keeps the buffer) */
    }
    DebugStr(S(0x10148b24), G(int32_t, 0x101475d8));
    for (int32_t i = 0; i < I(int32_t, 0xc2f1); i++)
        for (int k = 0x1c; k >= 0x1a; k--)
            P(uint8_t, IP(uint8_t *, 0xc2eb), k + i * 0x1e) = (uint8_t)buf[i * 0x1e + k];
    winfree(buf);
    return 1;
}

/* a table pointer (+`slot`) replaced by `len` bytes read from the file (the chunk's length
 * should be `want`: only a debug line otherwise) */
static int32_t read_blob_to(void *slot, /* (a 4-byte pointer field) */ int32_t len, int32_t want, uint32_t name, uint32_t name2, uint32_t bad_size,
                         uint32_t bad, uint32_t done)
{
    DebugStr(S(name));
    str_printf(MSG, S(name2));
    if (len != want)
        DebugStr(S(bad_size));
    if (PTR32_AT(uint8_t *, slot, 0))
        winfree(PTR32_AT(uint8_t *, slot, 0));
    PTR32_AT_SET(uint8_t *, slot, 0, winmalloc((uint32_t)len, 1));
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, (HPSTR)PTR32_AT(uint8_t *, slot, 0), len);
    int ok = len == G(int32_t, 0x101475d8);
    if (ok)
        DebugStr(S(done), G(int32_t, 0x101475d8));
    else
        DebugStr(S(bad));
    return ok;
}

#define read_blob(slot, ...) read_blob_to(&I(uint8_t *, slot), __VA_ARGS__)

/* 0x10083d1a, 0x10083dd8: the destination reservations chunk (type 0x28: 0x1600 bytes of
 * +0x18e8) */
int32_t __cdecl save_write_reserve(void)
{
    return write_blob(0x28, IP(uint8_t *, 0x18e8), 0x1600, 0x101484f8, 0x10148520, 0x10148544, 0x10148564);
}
int32_t __cdecl save_read_reserve(const uint8_t *chunk)
{
    return read_blob(0x18e8, P(int32_t, chunk, 8), 0x1600, 0x10148588, 0x101485b0, 0x101485d8, 0x1014861c, 0x10148640);
}

/* 0x100842ac, 0x1008436a: the path vectors chunk (type 0x32: 0x12000 bytes of +0x1984) */
int32_t __cdecl save_write_vectors(void)
{
    return write_blob(0x32, IP(uint8_t *, 0x1984), 0x12000, 0x101488e4, 0x101488fc, 0x1014891c, 0x10148938);
}
int32_t __cdecl save_read_vectors(const uint8_t *chunk)
{
    return read_blob(0x1984, P(int32_t, chunk, 8), 0x12000, 0x10148958, 0x10148970, 0x10148988, 0x101489c8, 0x101489e8);
}

/* 0x10083ad0: the map cells chunk (type 0x50: the map's cells, 4 bytes each, of +0x1904) */
int32_t __cdecl save_write_map(void)
{
    return write_blob(0x50, IP(uint8_t *, 0x1904), I(int32_t, 0x1a98) * I(int32_t, 0x1a9c) * 4, 0x101483c8, 0x101483dc,
                      0x101483fc, 0x10148418);
}

/* 0x10083ba5: the map cells read back: the chunk holds them, or twice as much (an older
 * save: the second half skipped) */
int32_t __cdecl save_read_map(const uint8_t *chunk)
{
    int32_t len = P(int32_t, chunk, 8), n = I(int32_t, 0x1a98) * I(int32_t, 0x1a9c) * 4;
    DebugStr(S(0x10148434));
    str_printf(MSG, S(0x10148450));
    if (len != n && len / 2 != n) {
        DebugStr(S(0x1014846c));
        return 0;
    }
    if (IP(uint8_t *, 0x1904))
        winfree(IP(uint8_t *, 0x1904));
    IP_SET(uint8_t *, 0x1904, winmalloc((uint32_t)n, 1));
    if (!IP(uint8_t *, 0x1904))
        return 0;
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, (HPSTR)IP(uint8_t *, 0x1904), n);
    if (len / 2 == n)
        plat_mmio_seek(FILE_H, n, SEEK_CUR);
    if (G(int32_t, 0x101475d8) != n) {
        DebugStr(S(0x101484b8));
        return 0;
    }
    DebugStr(S(0x101484d4), G(int32_t, 0x101475d8));
    return 1;
}

/* 0x100840e7, 0x100841a5: the timers chunk (type 0x3c: 0x340 bytes of +0xcd9e) */
int32_t __cdecl save_write_timers(void)
{
    return write_blob(0x3c, IP(uint8_t *, 0xcd9e), 0x340, 0x101487b0, 0x101487cc, 0x101487ec, 0x10148808);
}
int32_t __cdecl save_read_timers(const uint8_t *chunk)
{
    return read_blob(0xcd9e, P(int32_t, chunk, 8), 0x340, 0x10148824, 0x10148840, 0x1014885c, 0x1014889c, 0x101488bc);
}

/* 0x10083edf: the selections chunk (type 0x46: the block at +0x1938; ours is SEL_BLOCK bytes,
 * the original's 0x800) */
int32_t __cdecl save_write_selection(void)
{
    return write_blob(0x46, IP(uint8_t *, 0x1938), SEL_BLOCK, 0x1014866c, 0x10148688, 0x101486a8, 0x101486c8);
}

/* 0x10083f9d: the selections read back; each player's selection (+0x193c) is its part of the
 * block (the size message only when it differs; the result only when read). (Ours: the
 * block is always SEL_BLOCK bytes; an original save's 0x800, 0x200 a player, is spread to
 * that layout; the lists of players 5-8, which lay past its end, are emptied) */
int32_t __cdecl save_read_selection(const uint8_t *chunk)
{
    int32_t len = P(int32_t, chunk, 8);
    DebugStr(S(0x101486e8));
    str_printf(MSG, S(0x10148704));
    if (len != SEL_BLOCK && len != SEL_BLOCK_ORIGINAL)
        DebugStr(S(0x10148720));
    if (IP(uint8_t *, 0x1938))
        winfree(IP(uint8_t *, 0x1938));
    IP_SET(uint8_t *, 0x1938, winmalloc((uint32_t)(len > SEL_BLOCK ? len : SEL_BLOCK), 1));
    uint8_t *block = IP(uint8_t *, 0x1938);
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, (HPSTR)block, len);
    if (len != G(int32_t, 0x101475d8)) {
        DebugStr(S(0x10148764));
        return 0;
    }
    if (len == SEL_BLOCK_ORIGINAL) {
        for (int p = 3; p > 0; p--)
            memcpy(block + p * SEL_STRIDE, block + p * 0x200, 0x200);
        memset(block + 0x200, 0, SEL_BLOCK_ORIGINAL - 0x200);
        for (int p = 4; p < 8; p++)
            SELECTED_N(p) = 0; /* (the state chunk, read before, set them) */
    }
    for (int p = 0; p < 8; p++)
        IP_SET(uint8_t *, 0x193c + p * 4, block + p * SEL_STRIDE);
    DebugStr(S(0x10148784), G(int32_t, 0x101475d8));
    return 1;
}

/* 0x100836f4: the fog grid chunk (type 100: +0x17b5 bytes of +0x17a7) */
int32_t __cdecl save_write_fog(void)
{
    return write_blob(100, IP(uint8_t *, 0x17a7), I(int32_t, 0x17b5), 0x10148178, 0x10148190, 0x101481b0, 0x101481cc);
}

/* 0x100837b9: the fog grid read back; the size must match */
int32_t __cdecl save_read_fog(const uint8_t *chunk)
{
    if (I(int32_t, 0x17b5) != P(int32_t, chunk, 8)) {
        DebugStr(S(0x101481e8));
        str_printf(MSG, S(0x10148200));
        DebugStr(S(0x10148218));
        return 0;
    }
    return read_blob(0x17a7, P(int32_t, chunk, 8), P(int32_t, chunk, 8), 0x101481e8, 0x10148200, 0, 0x10148254, 0x10148274);
}

/* 0x100838c8, 0x100839a3: the mask data chunk (type 0x6e: the tile set's mask, +0x1960
 * +0x10, its width +0x24 times height +0x28) */
int32_t __cdecl save_write_mask(void)
{
    uint8_t *set = IP(uint8_t *, 0x1960);
    return write_blob(0x6e, PP(uint8_t *, set, 0x10), P(int32_t, set, 0x28) * P(int32_t, set, 0x24), 0x10148294, 0x101482ac,
                      0x101482cc, 0x101482e4);
}
int32_t __cdecl save_read_mask(const uint8_t *chunk)
{
    uint8_t *set = IP(uint8_t *, 0x1960);
    return read_blob_to(&P(uint8_t *, set, 0x10), P(int32_t, chunk, 8), P(int32_t, set, 0x28) * P(int32_t, set, 0x24),
                        0x10148300, 0x10148318, 0x10148330, 0x10148378, 0x10148398);
}

/* 0x100812c9, 0x10081328: the commander group chunk (type 0x32a: 0x140 bytes at
 * 0x1017c8a0); reading cannot fail */
int32_t __cdecl save_write_commander(void)
{
    uint8_t c[0x148];
    DebugStr(S(0x101479fc));
    P(int32_t, c, 0) = 0x32a;
    P(int32_t, c, 4) = 0x148;
    orig_memcpy(c + 8, ORIG_PTR(0x1017c8a0), 0x140);
    return save_chunk_write((const int32_t *)c);
}
int32_t __cdecl save_read_commander(const uint8_t *chunk)
{
    DebugStr(S(0x10147a1c));
    str_printf(MSG, S(0x10147a3c));
    return orig_memcpy(ORIG_PTR(0x1017c8a0), chunk + 8, 0x140) != 0;
}

/* 0x10081385: a key terrain chunk (type 0x334: type, sector, value) for each key terrain of
 * the list 0x10139e84; 0 when one cannot be written */
int32_t __cdecl save_write_key_terrain(void)
{
    DebugStr(S(0x10147a5c));
    int32_t c[5] = {0x334, 0x14};
    if (!GP(uint8_t *, 0x10139e84)) /* (ours: a network game has no list; the original faulted) */
        return 1;
    for (int32_t *k = dlist_first(GP(uint8_t *, 0x10139e84)); k; k = dlist_next(GP(uint8_t *, 0x10139e84), k)) {
        c[2] = k[0];
        c[3] = k[1];
        c[4] = k[2];
        if (!save_chunk_write(c))
            return 0;
    }
    return 1;
}

/* 0x10081422: a key terrain read back (`kt_add`) */
int32_t __cdecl save_read_key_terrain(const uint8_t *chunk)
{
    DebugStr(S(0x10147a78), P(uint32_t, chunk, 0xc));
    str_printf(MSG, S(0x10147a9c), P(uint32_t, chunk, 0xc));
    return kt_add(P(int32_t, chunk, 8), P(uint32_t, chunk, 0xc), P(int32_t, chunk, 0x10)) != 0;
}

/* 0x1008148c: an area of attack chunk (type 0x33e) for each AOA of the list 0x10139e80
 * (its words 1-8), each followed by a sector chunk (type 0x348) per sector of its list.
 * The sector chunk's last two words are left unset by the original (written as 0 here) */
int32_t __cdecl save_write_aoa(void)
{
    DebugStr(S(0x10147ac0));
    int32_t c[10] = {0x33e, 0x28}, sc[5] = {0x348, 0x14};
    if (!GP(uint8_t *, 0x10139e80)) /* (ours: a network game has no list; the original faulted) */
        return 1;
    for (int32_t *a = dlist_first(GP(uint8_t *, 0x10139e80)); a; a = dlist_next(GP(uint8_t *, 0x10139e80), a)) {
        for (int k = 1; k <= 8; k++)
            c[k + 1] = a[k];
        DebugStr(S(0x10147ad4), c[4]);
        if (!save_chunk_write(c))
            return 0;
        for (int32_t *q = dlist_first((uint8_t *)(uintptr_t)a[0]); q; q = dlist_next((uint8_t *)(uintptr_t)a[0], q)) {
            sc[2] = *q;
            if (!save_chunk_write(sc))
                return 0;
        }
    }
    return 1;
}

/* 0x100815ce: an AOA read back: a new one (`aoa_new`) with words 4-8 and 1 from the chunk,
 * kept in +0xe02c for its sector chunks */
int32_t __cdecl save_read_aoa(const uint8_t *chunk)
{
    DebugStr(S(0x10147af0));
    str_printf(MSG, S(0x10147b08));
    int32_t *a = aoa_new();
    if (a) {
        for (int k = 4; k <= 8; k++)
            a[k] = P(int32_t, chunk, 0x14 + (k - 4) * 4);
        a[1] = P(int32_t, chunk, 8);
        IP_SET(int32_t *, 0xe02c, a);
    }
    return a != 0;
}

/* 0x10081682: a sector added to the AOA being read (`aoa_add_sector`); 0 without one */
int32_t __cdecl save_read_aoa_sector(const uint8_t *chunk)
{
    if (!IP(int32_t *, 0xe02c)) {
        DebugStr(S(0x10147b3c));
        return 0;
    }
    aoa_add_sector(IP(int32_t *, 0xe02c), P(uint32_t, chunk, 8));
    DebugStr(S(0x10147b1c));
    return 1;
}

/* 0x100816f3: a unit chunk (type 200: the slot, then the unit's 0x3a9 bytes) */
int32_t __cdecl save_write_unit(int32_t id)
{
    static uint8_t c[0x3b5];
    if (id < 0 || id > 2000) {
        DebugStr(S(0x10147b98), id);
        return 0;
    }
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    if (!u) {
        DebugStr(S(0x10147bc0), id);
        return 0;
    }
    P(int32_t, c, 0) = 200;
    P(int32_t, c, 4) = 0x3b5;
    P(int32_t, c, 8) = id;
    orig_memcpy(c + 0xc, u, 0x3a9);
    return save_chunk_write((const int32_t *)c);
}

/* 0x100817c5: an APC's weapon list chunk (type 0xc9: the slot, the count +0x153, the
 * length (two bytes per cargo place, its type's +0xe0), then the list +0x173) */
int32_t __cdecl save_write_apc_list(int32_t id)
{
    DebugStr(S(0x10147bf0), id);
    if (id < 0 || id > 2000) {
        DebugStr(S(0x10147c1c), id);
        return 0;
    }
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    if (!u) {
        DebugStr(S(0x10147c50), id);
        return 0;
    }
    int32_t c[5] = {0xc9, 0x14, id, P(uint8_t, u, 0x153), P(int32_t, PP(uint8_t *, u, 0x32), 0xe0) * 2};
    if (!save_chunk_write(c)) {
        DebugStr(S(0x10147c88));
        return 0;
    }
    G(int32_t, 0x101475dc) = plat_mmio_write(FILE_H, (char *)PP(uint8_t *, u, 0x173), c[4]);
    if (c[4] != G(int32_t, 0x101475dc)) {
        DebugStr(S(0x10147cb0));
        return 0;
    }
    return 1;
}

/* 0x100818f5: an aircraft's flight record chunk ("HoverData", type 0x352: the slot, 0x124, then +0x39d's data) */
int32_t __cdecl save_write_hover(int32_t id)
{
    DebugStr(S(0x10147cd0), id);
    if (id < 0 || id > 2000) {
        DebugStr(S(0x10147cf8), id);
        return 0;
    }
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    if (!u) {
        DebugStr(S(0x10147d28), id);
        return 0;
    }
    int32_t c[4] = {0x352, 0x10, id, 0x124};
    if (!save_chunk_write(c)) {
        DebugStr(S(0x10147d5c));
        return 0;
    }
    G(int32_t, 0x101475dc) = plat_mmio_write(FILE_H, (char *)PP(uint8_t *, u, 0x39d), 0x124);
    if (G(int32_t, 0x101475dc) != 0x124) {
        DebugStr(S(0x10147d7c));
        return 0;
    }
    return 1;
}

/* 0x10081a0d: every unit's chunk, with its weapon list (+0x173) and hover data (+0x39d) */
int32_t __cdecl save_write_units(void)
{
    for (int32_t i = 0; i < 2000; i++) {
        uint8_t *u = IPA(uint8_t *, ISO_UNITS, i);
        if (!u)
            continue;
        if (!save_write_unit(i))
            return 0;
        if (P(int32_t, IPA(uint8_t *, ISO_UNITS, i), 0x173))
            save_write_apc_list(i);
        if (P(int32_t, IPA(uint8_t *, ISO_UNITS, i), 0x39d))
            save_write_hover(i);
    }
    return 1;
}

/* 0x1008347d: an APC's weapon list read back into its unit (count +0x153, list +0x173) */
int32_t __cdecl save_read_apc_list(const uint8_t *chunk)
{
    int32_t id = P(int32_t, chunk, 8);
    DebugStr(S(0x10147f88));
    str_printf(MSG, S(0x10147fa8));
    if (id < 0 || id > 2000) {
        DebugStr(S(0x10147fc8), id);
        return 0;
    }
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    if (!u) {
        DebugStr(S(0x10147ffc), id);
        return 0;
    }
    P(uint8_t, u, 0x153) = chunk[0xc];
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, (HPSTR)PP(uint8_t *, u, 0x173), P(int32_t, chunk, 0x10));
    if (P(int32_t, chunk, 0x10) != G(int32_t, 0x101475d8)) {
        DebugStr(S(0x10148034), id);
        return 0;
    }
    DebugStr(S(0x10148064), G(int32_t, 0x101475d8));
    return 1;
}

/* 0x100835a3: an aircraft's flight record read back (+0x39d), keeping the block's
 * first two words (on a short read they are left as read) */
int32_t __cdecl save_read_hover(const uint8_t *chunk)
{
    int32_t id = P(int32_t, chunk, 8);
    DebugStr(S(0x10148090));
    str_printf(MSG, S(0x101480a8));
    if (id < 0 || id > 2000) {
        DebugStr(S(0x101480c0), id);
        return 0;
    }
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    if (!u) {
        DebugStr(S(0x101480ec), id);
        return 0;
    }
    uint32_t *h = PP(uint32_t *, u, 0x39d), a = h[0], b = h[1];
    G(int32_t, 0x101475d8) = plat_mmio_read(FILE_H, (HPSTR)h, P(int32_t, chunk, 0xc));
    if (P(int32_t, chunk, 0xc) != G(int32_t, 0x101475d8)) {
        DebugStr(S(0x10148120), id);
        return 0;
    }
    h[0] = a;
    h[1] = b;
    DebugStr(S(0x1014814c), G(int32_t, 0x101475d8));
    return 1;
}


/* the parts of a saved unit copied back as they are (offset, length) */
static const uint16_t unit_copies[][2] = {
    {0xc, 0xc},    {0x2a, 0x3},   {0x2e, 0x3},   {0x42, 0x8},   {0x50, 0x12},  {0x66, 0x24},  {0x9a, 0x1e},
    {0xbe, 0x8},   {0xd6, 0x1b},  {0xf2, 0x8},   {0x106, 0x4},  {0x113, 0xe},  {0x123, 0x30}, {0x154, 0x7},
    {0x15d, 0x2},  {0x167, 0x8},  {0x177, 0x1},  {0x17d, 0x2},  {0x181, 0x12}, {0x195, 0x8},  {0x1a3, 0xa},
    {0x1b1, 0x2},  {0x1cf, 0x1c4}, {0x3a5, 0x4}};

#define COPY_BITS(off, type, mask) P(type, u, off) = (type)((P(type, u, off) & ~(type)(mask)) | (P(type, saved, off) & (type)(mask)))

/* 0x10081ae5: a unit read back (type 200): made again in its slot (`unit_create` with its
 * player, type, side, place, facing, level, and flag 2 for one still being built, '#'),
 * then the saved fields copied over it (the table above; a structure's +0xfa/+0xfc kept;
 * chosen bits of +0x3e, +0x10e, +0x112, +0x193 and +0x1cd; +0x10e bit 8 set for all but
 * buildings with occupants). Then: vanished units vanish again, selected ones get their
 * health bar, refineries (0x5c-0x5f) mine, structures show their damage (+0x147 2 or 3),
 * are shown (+0x50), take flag 27 back and their main plant; repair as saved; +0x3e bit 6
 * as saved, +0x153 cleared, the sprite at its level. A failed creation: "Read Unit chunk
 * ERROR" in a message box, 0 */
int32_t __cdecl save_read_unit(const uint8_t *chunk)
{
    static uint8_t saved[0x3a9];
    uint32_t slot = P(uint32_t, chunk, 8);
    orig_memcpy(saved, chunk + 0xc, 0x3a9);
    uint32_t id = unit_create(slot, P(uint8_t, saved, 0x14), P(uint32_t, saved, 0xc), P(uint8_t, saved, 0x16),
                              P(int16_t, saved, 0x52), (uint32_t)(int32_t)P(int16_t, saved, 0x54), P(uint8_t, saved, 0x79), 0,
                              P(uint8_t, saved, 0x30), 1, P(uint8_t, saved, 0x196) == '#' ? 2 : 0);
    if ((int32_t)id < 1) {
        DebugStr(S(0x10147df8), slot, P(uint32_t, saved, 0xc));
        str_printf(MSG, S(0x10147e44), slot, P(uint32_t, saved, 0xc));
        message_box(0, MSG, S(0x10147e90), 0);
        return 0;
    }
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    if (!u && (P(int32_t, saved, 0xc) < 0x88 || P(int32_t, saved, 0xc) > 0x9f)) {
        DebugStr(S(0x10147ea8), slot, P(uint32_t, saved, 0xc));
        str_printf(MSG, S(0x10147f0c), slot, P(uint32_t, saved, 0xc));
        message_box(0, MSG, S(0x10147f70), 0);
        return 0;
    }
    /* (a building with occupants may come back without a unit: the original then writes
     * through the null pointer; left out) */
    if (!u)
        return 1;
    for (unsigned k = 0; k < sizeof unit_copies / sizeof unit_copies[0]; k++)
        orig_memcpy(u + unit_copies[k][0], saved + unit_copies[k][0], unit_copies[k][1]);
    if (P(int32_t, u, 0xc) < 0x40 || P(int32_t, u, 0xc) > 0x9f)
        orig_memcpy(u + 0xfa, saved + 0xfa, 4);
    COPY_BITS(0x3e, uint32_t, 0xbfc73917u); /* bits 0-2, 4, 8, 11-13, 16-18, 22-29, 31 */
    COPY_BITS(0x10e, uint32_t, 0xfffffdffu); /* all but bit 9 */
    COPY_BITS(0x112, uint8_t, 3);
    COPY_BITS(0x193, uint16_t, 0xfff);
    COPY_BITS(0x1cd, uint16_t, 0x1fff);
    if (P(int32_t, saved, 0x10) < 0x88 || P(int32_t, saved, 0x10) > 0x9f)
        P(uint32_t, u, 0x10e) |= 0x100;
    else
        P(uint32_t, u, 0x10e) &= ~0x100u;
    COPY_BITS(0x3e, uint32_t, 0x300000u); /* bits 20, 21 */
    if (P(uint32_t, u, 0x3e) >> 16 & 1)
        unit_vanish(id);
    if (P(uint8_t, u, 0x2e))
        unit_health_bar(id, 1);
    if (P(int32_t, u, 0xc) > 0x5b && P(int32_t, u, 0xc) < 0x60)
        refinery_mine(id);
    if (P(int32_t, u, 0xc) > 0x3f && P(int32_t, u, 0xc) < 0xa0) {
        if (P(uint8_t, u, 0x147) == 2 || P(uint8_t, u, 0x147) == 3)
            unit_weapon_effects_all(id);
        if (P(int16_t, u, 0x50) > -1) {
            P(int16_t, u, 0x50) = -1;
            unit_show(u, 1);
        }
        if (P(uint32_t, u, 0x3e) >> 27 & 1)
            unit_set_flag1a(id, 1, 0);
        if (I(uint16_t, 0xd6cb + P(uint8_t, u, 0x14) * 2) == id)
            main_plant_set(id, 1, P(uint8_t, u, 0x14));
    }
    struct_set_repair(id, P(uint32_t, u, 0x3e) & 1, P(uint32_t, u, 0x3e) >> 1 & 1);
    COPY_BITS(0x3e, uint32_t, 0x40u);
    P(uint8_t, u, 0x153) = 0;
    SpriteSetLevel(IP(void *, ISO_HSL), PP(void *, u, 4), P(int16_t, u, 0x66));
    return 1;
}

/* 0x100800d8: the energy wells of a saved state (`saved`: the state chunk, its copy of the
 * game state at +8) placed again: each used one (state +0x14) made anew (place less 32/16,
 * oil +0xc, total +0x10, interval +0x1b, look +0xc340, quietly), then its state, frame
 * (+0x15), +0x27 and +0x17 restored; a full well (1) shows its frame and gets a new
 * sparkle animation (a copy of resource +0xd6ed in +0x1f/+0x23, one level above, posted
 * frames 0 to the last at speed 0x60), a draining one (2) its fill frame, an empty one (3)
 * the frames 5 to 5. Not reached by a test. */
void __cdecl save_restore_wells(const uint8_t *saved)
{
#define SW(i, off) (saved + 8 + 0x1097 + (i) * 0x2b + (off))
    for (int i = 0; i < 0x28; i++) {
        if (!*SW(i, 0x14))
            continue;
        uint8_t *w = g_iso + 0x1097 + i * 0x2b;
        P(uint8_t, w, 0x14) = 0;
        IsoAddEnergyWellC(g_iso, *(const int32_t *)SW(i, 4) - 0x20, *(const int32_t *)SW(i, 8) - 0x10,
                          *(const uint32_t *)SW(i, 0xc), *(const int32_t *)SW(i, 0x10), *(const int32_t *)SW(i, 0x1b),
                          I(uint16_t, 0xc340), 1);
        P(uint8_t, w, 0x14) = *SW(i, 0x14);
        P(uint8_t, w, 0x15) = *SW(i, 0x15);
        P(uint32_t, w, 0x27) = *(const uint32_t *)SW(i, 0x27);
        P(uint32_t, w, 0x17) = *(const uint32_t *)SW(i, 0x17);
        void *hsl = IP(void *, ISO_HSL), *spr = PP(void *, w, 0);
        SpriteEmptyQueue(hsl, spr);
        uint8_t st = P(uint8_t, w, 0x14);
        if (st == 1) {
            SpriteShow(hsl, spr, P(uint8_t, w, 0x15), 1);
            uint32_t res = RtCopy(IP(void *, ISO_APP), I(uint32_t, 0xd6ed));
            RtLoad(IP(void *, ISO_APP), res);
            PP_SET(void *, w, 0x1f, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), res), 1));
            P(uint32_t, w, 0x23) = res;
            void *sp = PP(void *, w, 0x1f);
            if (sp) {
                if (I(int32_t, 0x13c))
                    IsoSetBlitProc(g_iso, sp, 0x1f9);
                SpriteSetProcessMsgs(hsl, sp, 1);
                SpriteSetLevel(hsl, sp, P(int32_t, spr, 0x98) + 1);
                SpriteSetPosition(hsl, sp, P(int32_t, w, 4), P(int32_t, w, 8) - 6, 0);
                SpriteSendMessage(hsl, sp, 1, (const uint32_t *)ORIG_PTR(0x10157334));
                G(int32_t, 0x101572c4) = 0;
                G(int32_t, 0x101572c8) = (int32_t)SpriteGetNumCels(sp) - 1;
                G(int32_t, 0x101572cc) = 0x60;
                SpritePostMessage(hsl, sp, 4, (const uint32_t *)ORIG_PTR(0x101572c0));
                SpritePostMessage(hsl, sp, 4, (const uint32_t *)ORIG_PTR(0x10157338));
                I(uint32_t, 0x1858) = res;
            }
        } else if (st == 2) {
            well_fill_frame(w, 1, 0);
        } else if (st == 3) {
            G(int32_t, 0x101572c4) = 5;
            G(int32_t, 0x101572c8) = 5;
            G(int32_t, 0x101572cc) = 0;
            SpriteSendMessage(hsl, spr, 4, (const uint32_t *)ORIG_PTR(0x101572c0));
        }
    }
#undef SW
}

/* 0x10084d4b: the timers' callbacks point into the DLL; after loading they are set again
 * by the timer's kind (0x29a and 0x309: 0x100562c2, 0xee: 0x1005629c, 0xef: 0x1000fb28) */
void __cdecl save_fix_timers(void)
{
    DebugStr(S(0x10148e38));
    for (int i = 0; i < 0x20; i++) {
        uint8_t *t = IP(uint8_t *, 0xcd9e) + i * 0x1a;
        if (!P(uint16_t, t, 4) || !P(uint32_t, t, 10))
            continue;
        uint16_t k = P(uint16_t, t, 4);
        if (k == 0x29a || k == 0x309)
            P(uint32_t, t, 10) = (uint32_t)(uintptr_t)FN(0x100562c2);
        else if (k == 0xee)
            P(uint32_t, t, 10) = (uint32_t)(uintptr_t)FN(0x1005629c);
        else if (k == 0xef)
            P(uint32_t, t, 10) = (uint32_t)(uintptr_t)FN(0x1000fb28);
    }
}

/* 0x100804f4: the state chunk (type 0x14) read back (`saved`: the chunk; the state from
 * +8): checked for its size ("Invalid Saved Game File"), the movement reset, then the
 * saved fields copied over the live state (the four words at +0xd9ca all from the first,
 * as the original does), the clocks restarted, the cursor sprite (+0xcd8a) loaded again,
 * the wells placed again, each player's selection count kept and its selection list and
 * power grids reset, every unit slot emptied (the units come in their own chunks), the
 * effects list (0x4400 bytes) and the 0x400-byte table +0xd6e3 (all 0xff) made new, the
 * timers' callbacks set again, and the wall piece and segment tables grown to the saved
 * counts. 0 on failure */
int32_t __cdecl save_read_state(const uint8_t *saved)
{
    DebugStr(S(0x101478f0));
    str_printf(MSG, S(0x10147908));
    if (P(int32_t, saved, 4) != 0xe137) {
        message_box(0, S(0x10147964), S(0x1014794c), 0);
        return 0;
    }
    IsoInitMoveProcess(g_iso);
    P(uint32_t, g_iso, 0x24) = P(uint32_t, saved, 0x2c);
    P(uint32_t, g_iso, 0x1093) = P(uint32_t, saved, 0x109b);
    P(uint32_t, g_iso, 0x114) = P(uint32_t, saved, 0x11c);
    P(uint32_t, g_iso, 0x118) = P(uint32_t, saved, 0x120);
    P(uint32_t, g_iso, 0x11c) = P(uint32_t, saved, 0x124);
    P(uint32_t, g_iso, 0x124) = P(uint32_t, saved, 0x12c);
    P(uint32_t, g_iso, 0x128) = P(uint32_t, saved, 0x130);
    P(uint32_t, g_iso, 0x12c) = P(uint32_t, saved, 0x134);
    P(uint32_t, g_iso, 0x130) = P(uint32_t, saved, 0x138);
    P(uint32_t, g_iso, 0x134) = P(uint32_t, saved, 0x13c);
    P(uint32_t, g_iso, 0x144) = P(uint32_t, saved, 0x14c);
    P(uint32_t, g_iso, 0x150) = P(uint32_t, saved, 0x158);
    P(uint32_t, g_iso, 0x158) = P(uint32_t, saved, 0x160);
    P(uint32_t, g_iso, 0x154) = 1;
    orig_memcpy(g_iso + 0x182, saved + 0x18a, 0x148);
    orig_memcpy(g_iso + 0x2ca, saved + 0x2d2, 0x620);
    orig_memcpy(g_iso + 0xf1e, saved + 0xf26, 0x148);
    P(uint16_t, g_iso, 0x1066) = P(uint16_t, saved, 0x106e);
    P(uint16_t, g_iso, 0x1068) = P(uint16_t, saved, 0x1070);
    P(uint8_t, g_iso, 0x106a) = P(uint8_t, saved, 0x1072);
    P(uint32_t, g_iso, 0x106b) = P(uint32_t, saved, 0x1073);
    P(uint32_t, g_iso, 0x106f) = P(uint32_t, saved, 0x1077);
    P(uint32_t, g_iso, 0x1073) = P(uint32_t, saved, 0x107b);
    P(uint32_t, g_iso, 0x17a3) = P(uint32_t, saved, 0x17ab);
    P(uint16_t, g_iso, 0x17ab) = P(uint16_t, saved, 0x17b3);
    P(uint32_t, g_iso, 0x17ad) = P(uint32_t, saved, 0x17b5);
    P(uint32_t, g_iso, 0x17b1) = P(uint32_t, saved, 0x17b9);
    P(uint32_t, g_iso, 0x17b5) = P(uint32_t, saved, 0x17bd);
    P(uint16_t, g_iso, 0x17b9) = P(uint16_t, saved, 0x17c1);
    P(uint32_t, g_iso, 0x17fa) = P(uint32_t, saved, 0x1802);
    P(uint32_t, g_iso, 0x17fe) = P(uint32_t, saved, 0x1806);
    P(uint32_t, g_iso, 0x1852) = P(uint32_t, saved, 0x185a);
    P(uint16_t, g_iso, 0x1856) = P(uint16_t, saved, 0x185e);
    P(uint16_t, g_iso, 0x1ac1) = 0;
    P(uint32_t, g_iso, 0x1b1b) = P(uint32_t, saved, 0x1b23);
    P(uint32_t, g_iso, 0x1b1f) = P(uint32_t, saved, 0x1b27);
    P(uint16_t, g_iso, 0x1ac1) = P(uint16_t, saved, 0x1ac9);
    P(uint16_t, g_iso, 0x1acb) = P(uint16_t, saved, 0x1ad3);
    P(uint32_t, g_iso, 0x1ad9) = P(uint32_t, saved, 0x1ae1);
    P(uint32_t, g_iso, 0x1ad5) = P(uint32_t, saved, 0x1add);
    P(uint32_t, g_iso, 0x1b65) = P(uint32_t, saved, 0x1b6d);
    orig_memcpy(g_iso + 0x1b69, saved + 0x1b71, 0xa308);
    P(uint8_t, g_iso, 0xbecd) = P(uint8_t, saved, 0xbed5);
    orig_memcpy(g_iso + 0xbfd9, saved + 0xbfe1, 0x104);
    orig_memcpy(g_iso + 0xc0dd, saved + 0xc0e5, 0x104);
    P(uint16_t, g_iso, 0xc2ef) = P(uint16_t, saved, 0xc2f7);
    P(uint32_t, g_iso, 0xc2f1) = P(uint32_t, saved, 0xc2f9);
    P(uint32_t, g_iso, 0xc2f5) = P(uint32_t, saved, 0xc2fd);
    P(uint32_t, g_iso, 0xc2f9) = P(uint32_t, saved, 0xc301);
    P(uint16_t, g_iso, 0xc2fd) = P(uint16_t, saved, 0xc305);
    P(uint32_t, g_iso, 0xc2ff) = P(uint32_t, saved, 0xc307);
    P(uint32_t, g_iso, 0xc307) = P(uint32_t, saved, 0xc30f);
    P(uint32_t, g_iso, 0xc30b) = P(uint32_t, saved, 0xc313);
    P(uint32_t, g_iso, 0xc30f) = P(uint32_t, saved, 0xc317);
    P(uint32_t, g_iso, 0xc313) = P(uint32_t, saved, 0xc31b);
    P(uint32_t, g_iso, 0xc317) = P(uint32_t, saved, 0xc31f);
    P(uint8_t, g_iso, 0xd696) = P(uint8_t, saved, 0xd69e);
    P(uint32_t, g_iso, 0xd697) = P(uint32_t, saved, 0xd69f);
    orig_memcpy(g_iso + 0xbfc1, saved + 0xbfc9, 8);
    P(uint32_t, g_iso, 0x1832) = P(uint32_t, saved, 0x183a);
    P(uint32_t, g_iso, 0x1836) = P(uint32_t, saved, 0x183e);
    P(uint32_t, g_iso, 0xd9ca) = P(uint32_t, saved, 0xd9d2);
    P(uint32_t, g_iso, 0xd9ce) = P(uint32_t, saved, 0xd9d2);
    P(uint32_t, g_iso, 0xd9d2) = P(uint32_t, saved, 0xd9d2);
    P(uint32_t, g_iso, 0xd9d6) = P(uint32_t, saved, 0xd9d2);
    orig_memcpy(g_iso + 0x183a, saved + 0x1842, 0x10);
    orig_memcpy(g_iso + 0xd65a, saved + 0xd662, 0x20);
    orig_memcpy(g_iso + 0xd6cb, saved + 0xd6d3, 0x10);
    P(uint32_t, g_iso, 0xd837) = P(uint32_t, saved, 0xd83f);
    P(uint32_t, g_iso, 0xd84f) = P(uint32_t, saved, 0xd857);
    P(uint32_t, g_iso, 0xd857) = P(uint32_t, saved, 0xd85f);
    P(uint32_t, g_iso, 0xd867) = P(uint32_t, saved, 0xd86f);
    P(uint32_t, g_iso, 0xd873) = P(uint32_t, saved, 0xd87b);
    P(uint32_t, g_iso, 0xd887) = P(uint32_t, saved, 0xd88f);
    P(uint32_t, g_iso, 0xd88f) = P(uint32_t, saved, 0xd897);
    P(uint32_t, g_iso, 0xd863) = P(uint32_t, saved, 0xd86b);
    P(uint32_t, g_iso, 0x17dd) = P(uint32_t, saved, 0x17e5);
    P(uint32_t, g_iso, 0xd893) = P(uint32_t, saved, 0xd89b);
    P(uint32_t, g_iso, 0xd897) = P(uint32_t, saved, 0xd89f);
    uint32_t now = iso_time_ms();
    I(uint32_t, 0xd83b) = now;
    I(uint32_t, 0xd84b) = now;
    I(uint32_t, 0xd853) = now;
    I(uint32_t, 0xd86f) = now;
    I(uint32_t, 0xd883) = now;
    I(uint32_t, 0xd877) = 0;
    I(uint32_t, 0xcd82) = P(uint32_t, saved, 0xcd8a);
    I(uint32_t, 0xcd86) = P(uint32_t, saved, 0xcd8e);
    I(uint32_t, 0xa0a) = P(uint32_t, saved, 0xa12);
    I(uint32_t, 0xa0e) = P(uint32_t, saved, 0xa16);
    I(uint32_t, 0xa12) = P(uint32_t, saved, 0xa1a);
    orig_memcpy(g_iso + 0xcd8a, saved + 0xcd92, 0x14);
    if (I(uint32_t, 0xcd8a)) {
        RtLoad(IP(void *, ISO_APP), I(uint32_t, 0xcd8e));
        IP_SET(void *, 0xcd96, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), I(uint32_t, 0xcd8e)), 1));
        if (!IP(void *, 0xcd96)) {
            I(uint32_t, 0xcd8a) = 0;
            return 0;
        }
        SpriteSetLevel(IP(void *, ISO_HSL), IP(void *, 0xcd96), 0x6144);
        IP_SET(uint8_t *, 0xcd92, PTR32_AT(uint8_t *, RtGetResource(IP(void *, ISO_APP), I(uint32_t, 0xcd8e) + 1), 0));
        if (!IP(uint8_t *, 0xcd92)) {
            I(uint32_t, 0xcd8a) = 0;
            return 0;
        }
        SpriteSetPosition(IP(void *, ISO_HSL), IP(void *, 0xcd96), 0,
                          (int)((P(uint32_t, IP(uint8_t *, 0xcd92), 0xc) >> 1) - (uint32_t)(I(int32_t, 0xd722) >> 1)) + 2 -
                              iso_free_shift(),
                          0);
    }
    save_restore_wells(saved);
    for (uint32_t p = 0; (int32_t)p < 8; p++) {
        I(uint32_t, 0x1b23 + p * 4) = P(uint32_t, saved, 0x1b2b + p * 4);
        IP_SET(uint8_t *, 0x193c + p * 4, IP(uint8_t *, 0x1938) + p * SEL_STRIDE);
        I(uint32_t, p * ISO_PLAYER_SIZE + 0x1ba6) = 0;
        I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b8b) = 0;
        I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b93) = 0;
        I(uint32_t, p * ISO_PLAYER_SIZE + 0x2e01) = 0;
        power_grids_clear(p);
    }
    orig_memcpy(g_iso + 0x8ea, saved + 0x8f2, 0x118);
    I(uint8_t, 0xc33f) = P(uint8_t, saved, 0xc347);
    for (int i = 1; i < 2000; i++)
        IPA_SET(uint8_t *, ISO_UNITS, i, 0);
    I(uint32_t, 0x1ad1) = 1;
    I(uint16_t, 0x1ac1) = 0;
    I(uint32_t, 0xd6df) = 0;
    if (IP(uint8_t *, 0xd6db)) {
        winfree(IP(uint8_t *, 0xd6db));
        IP_SET(uint8_t *, 0xd6db, 0);
    }
    IP_SET(uint8_t *, 0xd6db, winmalloc(0x4400, 1));
    if (!IP(uint8_t *, 0xd6db))
        return 0;
    if (IP(uint8_t *, 0xd6e3))
        winfree(IP(uint8_t *, 0xd6e3));
    IP_SET(uint8_t *, 0xd6e3, winmalloc(0x400, 1));
    for (int i = 0; i < 0x400; i++)
        IP(uint8_t *, 0xd6e3)[i] = 0xff;
    I(uint32_t, 0x1b47) = 0;
    save_fix_timers();
    I(uint32_t, 0x17cd) = 0;
    I(uint32_t, 0x140) = 0;
    int32_t had = I(int32_t, 0xe11b);
    I(int32_t, 0xe11b) = P(int32_t, saved, 0xe123);
    if (had < I(int32_t, 0xe11b) && !pieces_grow(had))
        return 0;
    had = I(int32_t, 0xe11f);
    I(int32_t, 0xe11f) = P(int32_t, saved, 0xe127);
    if (had < I(int32_t, 0xe11f)) {
        IP_SET(uint8_t *, 0xe123, winrealloc(IP(uint8_t *, 0xe123), (SIZE_T)(I(int32_t, 0xe11f) * 0x86), 1));
        if (!IP(uint8_t *, 0xe123))
            return 0;
    }
    save_state_log();
    return 1;
}

/* 0x10084ed7: the game saved as `name` (with `keep` 0 also remembered in +0xc0dd): a random
 * number is drawn, then the header, map path, script data, state (with the walls),
 * reservations, vectors, map cells, timers, selections, fog, mask, sector grid, AI
 * databases, commander group, areas of attack, key terrains and units are written; 0 at
 * the first failure. (The file is closed by the caller.) */
int32_t __cdecl save_game(const char *name, int32_t keep)
{
    g_rand();
    if (!save_create(name))
        return 0;
    if (!keep)
        orig_strcpy((char *)(g_iso + 0xc0dd), name);
    return save_write_header() && netsave_write() && save_write_map_path() && save_write_sdl() && save_write_state() &&
           save_write_reserve() && save_write_vectors() && save_write_map() && save_write_timers() && save_write_selection() &&
           save_write_fog() && save_write_mask() && save_write_sectors() && save_write_ai() && save_write_commander() &&
           save_write_aoa() && save_write_key_terrain() && save_write_units();
}

/* 0x10085111: the open saved game read chunk by chunk until its end (each through its
 * reader; an unknown type only says so), +0x17f5 set to 1 (also after the state chunk,
 * which pauses the game and rebuilds the terrain analysis); a failed chunk shows "read
 * Save Game: Error" and gives 0. At the end: the power grids, bridges (0x8c, 0x98), power
 * marks, wall segments, the message queue, the view, the radar fog for the local player,
 * the radar, the sectors' +0x1b cleared, and the game unpaused: 1 */
int32_t __cdecl save_load_chunks(void)
{
    int more = 1, failed = 0;
    I(uint32_t, 0xe02c) = 0;
    I(uint32_t, 0x17f5) = 1;
    while (more && !failed) {
        uint32_t type = (uint32_t)save_chunk_read();
        const uint8_t *c = BUF;
        if (type)
            str_printf(MSG, S(0x10148e54), type);
        switch (type) {
        case 0:
            message_box(0, MSG, S(0x10148e74), 0);
            DebugStr(MSG);
            failed = 1;
            break;
        case 10: failed = !save_check_header(c); break;
        case 0x14:
            if (!save_read_state(c))
                failed = 1;
            netsave_after_state(); /* (ours) */
            IsoPauseGame(g_iso, 1, 1);
            I(uint32_t, 0x17f5) = 1;
            ta_init();
            break;
        case 0x1e: failed = !save_read_map_path(c); break;
        case 0x28: failed = !save_read_reserve(c); break;
        case 0x32: failed = !save_read_vectors(c); break;
        case 0x3c: failed = !save_read_timers(c); break;
        case 0x46: failed = !save_read_selection(c); break;
        case 0x50: failed = !save_read_map(c); break;
        case 100: failed = !save_read_fog(c); break;
        case 0x6e: failed = !save_read_mask(c); break;
        case 200: failed = !save_read_unit(c); break;
        case 0xc9: failed = !save_read_apc_list(c); break;
        case 300: failed = !save_read_sectors(c); break;
        case 400: failed = !save_read_sdl(c); break;
        case 600: failed = !save_read_ai(c); break;
        case 0x29a: more = 0; break;
        case 0x32a: failed = !save_read_commander(c); break;
        case 0x334: failed = !save_read_key_terrain(c); break;
        case 0x33e:
            if (!save_read_aoa(c)) {
                I(uint32_t, 0xe02c) = 0;
                failed = 1;
            }
            break;
        case 0x348: failed = !save_read_aoa_sector(c); break;
        case 0x352: failed = !save_read_hover(c); break;
        case 0x35c: failed = !save_read_walls(c); break;
        case 1000: failed = !netsave_read(c); break; /* (ours) */
        default:
            str_printf(MSG, S(0x10148e8c), type);
            message_box(0, MSG, S(0x10148ea8), 0);
            DebugStr(MSG);
            break;
        }
        save_buf_free();
        BUF_SET(0);
    }
    if (failed) {
        message_box(0, MSG, S(0x10148ec0), 0);
        return 0;
    }
    for (int i = 0; i < I(int32_t, 0x1b1b); i++)
        power_grid_update_x((uint16_t)i);
    for (int i = 0; i < I(int32_t, 0x1b43); i++) {
        uint32_t id = IP(uint32_t *, 0xd67a)[i];
        uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
        if (u && (P(int32_t, u, 0x10) == 0x8c || P(int32_t, u, 0x10) == 0x98))
            bridge_link(id, 0);
    }
    power_mark_all(1);
    wall_segments_refresh();
    intf_wave_queue_clear();
    view_scroll_to(I(int32_t, 0xcd82), I(int32_t, 0xcd86));
    IsoUpdateRadarFogBitmap(g_iso, (uint32_t)-(I(int32_t, 0xd6f1) >> 1), (uint32_t)-(I(int32_t, 0xd6f5) >> 1),
                            I(int32_t, 0xd6f1) >> 1, I(int32_t, 0xd6f5) >> 1, (uint8_t)(1 << (I(uint8_t, 0x1b65) & 0x1f)));
    SpriteRefreshRect(IP(void *, ISO_HSL), 0);
    radar_show(I(int32_t, 300));
    for (int i = 0; i < I(int32_t, 0xc2f1); i++)
        P(uint8_t, IP(uint8_t *, 0xc2eb), 0x1b + i * 0x1e) = 0;
    IsoPauseGame(g_iso, 0, 1);
    return 1;
}

/* 0x10085ab2 (exported): a saved game loaded: its name (string `name`, kept in +0xc1e1)
 * and file (string `file`) opened and read; with `flag`, +0xe030 is set. 0 when the file
 * cannot be opened ("open SaveGame File %s returned") */
int32_t __cdecl IsoLoadSavedGameC(uint8_t *iso, uint32_t name, uint32_t file, int32_t flag)
{
    g_iso_SET(iso);
    const char *n = RtGetString(IP(void *, ISO_APP), name);
    const char *f = RtGetString(IP(void *, ISO_APP), file);
    orig_strcpy((char *)(g_iso + 0xc1e1), n);
    if (!save_open(f)) {
        str_printf(MSG, S(0x10148f94), f);
        DebugStr(MSG);
        return 0;
    }
    int32_t r = save_load_chunks();
    if (flag)
        I(uint32_t, 0xe030) = 1;
    return r;
}

#define orig_strcat crt_strcat

/* 0x10085a0c (exported): the game saved as the file named by string `name`; the result */
int32_t __cdecl IsoSaveGameC(uint8_t *iso, uint32_t name)
{
    g_iso_SET(iso);
    int32_t r = save_game(RtGetString(IP(void *, ISO_APP), name), 0);
    save_close();
    return r;
}

/* 0x10085bae (exported): a quick save (`autosave` 0: to the last save, +0xc0dd, when there
 * is one) or an autosave, to [Dominion] LoadSaveDir of Dominion.ini plus "autosave.wsp"
 * (0x1017c600), said on the status line for 6 seconds. Once one is under way (0x101475e0)
 * nothing happens. The saving itself is left to the script handler 0x1017df54 (which calls
 * IsoCompleteQuickSave); without one it is dropped */
void __cdecl IsoQuickSaveGameC(uint8_t *iso, int32_t autosave)
{
    g_iso_SET(iso);
    char *path = (char *)ORIG_PTR(0x1017c600);
    if (G(int32_t, 0x101475e0))
        return;
    G(int32_t, 0x101475e0) = 1;
    int named = 0;
    if (!autosave) {
        status_text(S(0x10148ff4), 6000);
        if (orig_strlen((const char *)(g_iso + 0xc0dd))) {
            orig_strcpy(path, (const char *)(g_iso + 0xc0dd));
            named = 1;
        }
    } else {
        status_text(S(0x10148fe0), 6000);
    }
    if (!named) {
        plat_ini_string(S(0x1014902c), S(0x10149020), S(0x1014901c), path, 0x104, S(0x1014900c));
        orig_strcat(path, S(0x10149038));
        path_unescape(path);
    }
    if (!G(int32_t, 0x1017df54)) {
        G(int32_t, 0x101475e0) = 0;
        return;
    }
    uint8_t m[0x22] = {0};
    P(int32_t, m, 2) = G(int32_t, 0x1017df54);
    RtRunMsg(IP(void *, ISO_APP), m);
}

/* 0x10085d08 (exported): the quick save written (keeping the last save's name); the local
 * player hears 0x4f */
void __cdecl IsoCompleteQuickSaveC(uint8_t *iso)
{
    g_iso_SET(iso);
    save_game((const char *)ORIG_PTR(0x1017c600), 1);
    save_close();
    player_announce(I(uint32_t, 0x1b65), 0x4f, 1);
    G(int32_t, 0x101475e0) = 0;
}

/* 0x10085d6a (exported): whether the game was saved before (the length of +0xc0dd) */
uint32_t __cdecl IsoIsSaveGamePresentC(uint8_t *iso)
{
    g_iso_SET(iso);
    return orig_strlen((const char *)(iso + 0xc0dd));
}
