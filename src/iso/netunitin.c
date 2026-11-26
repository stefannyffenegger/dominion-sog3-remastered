/* The game logic, 0x100372ca-0x10037e57: in a network game, another player's unit turning
 * where it stands, and units built over the network: the request (handled by the host, or
 * outside a network game), its answer, and a new unit of another player's. */
#include "iso_core.h"
#include "engineexp.h"
#include "netflags.h"
#include "netunitin.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define post_msg ORIG(void(__cdecl *)(uint32_t, void *), 0x100f49c4) /* RtPostMsg */
#define message_box ORIG(void(__cdecl *)(int, const char *, const char *, int), 0x1005c515)
#define run_msg ORIG(int(__cdecl *)(uint32_t, void *), 0x100f48ec) /* RtRunMsg */
#define dp_destroy_player ORIG(uint32_t(__cdecl *)(uint32_t), 0x1011205c)
#define player_message ORIG(void(__cdecl *)(uint32_t, const char *, int), 0x1003ba11)
#define orig_sprintf ORIG(int(__cdecl *)(char *, const char *, ...), 0x100f6f40)
#define delete_unit ORIG(int32_t(__stdcall *)(uint8_t *, uint32_t, int32_t), 0x100ab4aa) /* IsoDeleteUnit */
#define unit_is_local ORIG(int(__cdecl *)(uint32_t), 0x10010a60)
#define unit_path_clear ORIG(void(__cdecl *)(uint32_t), 0x100e9c85)
#define unit_set_order_lock ORIG(void(__cdecl *)(uint32_t, uint8_t), 0x1009cc60)
#define unit_order ORIG(void(__cdecl *)(uint32_t, uint32_t, int32_t, int32_t), 0x1009cc91)
#define vector_new ORIG(int32_t(__cdecl *)(uint32_t, uint32_t), 0x100e98de)
#define vector_link ORIG(void(__cdecl *)(int32_t, int32_t, int32_t), 0x100d4450)
#define unit_path_follow ORIG(void(__cdecl *)(uint32_t, int32_t, uint32_t), 0x100e9260)
#define add_unit ORIG(uint32_t(__stdcall *)(uint8_t *, uint32_t, uint32_t, uint32_t, int32_t, uint32_t, uint32_t, \
                                            int32_t, uint32_t, uint32_t), 0x100aa140) /* IsoAddUnit */
#define WP(i) (I(uint8_t *, 0x1984) + (int32_t)(i) * 0x12)
#define BUILD_ERROR G(uint8_t, 0x1017df58)
#define MSG_BUILD_ANSWER 0xc41
#define GONE_ID(i) G(uint16_t, 0x1017bca8 + (i) * 2) /* units replaced lately, 10 slots */
#define GONE_AT(i) G(uint32_t, 0x1017bc00 + (i) * 4) /* and when (timeGetTime) */
#define SAY_BUF ((char *)ORIG_PTR(0x1017bbb0))

_Static_assert(sizeof(FaceInMsg) == 0xc && sizeof(BuildRequestMsg) == 0x1c && sizeof(BuildAnswerMsg) == 0xe,
               "message sizes");

#pragma pack(push, 1)
typedef struct {
    uint16_t zero0;
    uint32_t d908;      /* iso+0xd908 */
    uint8_t zero6[3];
    uint8_t two;        /* 2 */
    uint32_t kind, error;
    uint8_t zero12[0x10];
} BuildErrorPost;       /* 0x22 bytes */
#pragma pack(pop)
_Static_assert(sizeof(BuildErrorPost) == 0x22, "post size");

/* the build error to the interface, and its message box: each function has its own copy of
 * the texts; each title ("Build Error:") is 16 bytes before its text */
static void build_error(uint8_t kind, uint8_t error, const uint32_t *texts)
{
    BuildErrorPost p = {0};
    p.d908 = I(uint32_t, 0xd908);
    p.kind = kind;
    p.error = error;
    p.two = 2;
    post_msg(I(uint32_t, 0x180e), &p);
    if (error >= 1 && error <= 0x12)
        message_box(0, (const char *)ORIG_PTR(texts[error - 1]), (const char *)ORIG_PTR(texts[error - 1] - 0x10), 0);
}

/* 0x100372ca: a remote unit turned (net_send_face). Unless its type turns while moving
 * (+0xb4) and the message says it stays, it stops and stands at the place sent, facing `u7a`.
 * original: only -1 counts as no free path node */
uint32_t __cdecl net_receive_face(uint8_t *iso, int32_t from, const FaceInMsg *m)
{
    (void)from;
    g_iso = iso;
    uint32_t id = m->id;
    uint8_t *u = iso_unit(m->id);
    if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    if (P(int32_t, u, 0xc) >= 0x40 && P(int32_t, u, 0xc) <= 0x9f)
        return 0;
    if (unit_is_local(id))
        return 0;
    if (!P(int32_t, P(uint8_t *, u, 0x32), 0xb4) || m->dir) {
        if (P(int16_t, u, 0x113) > 0) {
            unit_path_clear(id);
            unit_set_order_lock(id, 0);
            unit_order(id, 0, 1, 0);
            P(uint8_t, u, 0x158) = 0;
        }
        P(uint16_t, u, U_X) = m->x;
        P(uint16_t, u, U_Y) = m->y;
        int16_t k = (int16_t)vector_new(P(uint8_t, u, 0x14), (uint8_t)P(int32_t, u, 0xc));
        if (k != -1) {
            uint8_t *w = WP(k);
            P(uint16_t, w, 4) = P(uint16_t, u, U_X);
            P(uint16_t, w, 6) = P(uint16_t, u, U_Y);
            P(uint8_t, w, 9) = m->u7a;
            P(uint16_t, w, 0xa) |= 0x100;
            P(uint8_t, u, 0x195) |= 1;
            P(uint32_t, w, 0) = m->serial;
            unit_path_follow(id, k, 1);
            vector_link(k, -3, 0);
        }
    }
    return 1;
}

static const uint32_t request_texts[18] = {
    0x101378a0, 0x101378c0, 0x101378e0, 0x101378fc, 0x1013791c, 0x10137940, 0x10137960, 0x10137984, 0x101379ac,
    0x101379d0, 0x10137a00, 0x10137a24, 0x10137a4c, 0x10137a78, 0x10137a94, 0x10137abc, 0x10137ae8, 0x10137b10,
};

/* 0x100376d0: a request to build a unit, from player `from` (its id plus 1), on the host or
 * outside a network game. The unit's time becomes now plus the network delay (written back
 * into the message). With flags bit 0 the requester gets the answer (0xc41, the build error
 * in 0x1017df58), and a request this player asked for shows the error here too. Returns the
 * new unit (0 or less when it failed), or what the send returns */
uint32_t __cdecl net_receive_build_request(uint8_t *iso, int32_t from, BuildRequestMsg *m)
{
    g_iso = iso;
    if (!I(int32_t, 0x148) && I(int32_t, 0x175))
        return 0;
    m->time = I(uint32_t, 0x17dd) + (I(uint32_t, 0x17dd) ? (uint32_t)net_delay() : 0);
    if ((m->flags & 1) && m->kind < 0x40)
        I(uint16_t, 0xd6cb + (int32_t)m->player * 2) = m->player_next;
    uint32_t r = add_unit(iso, m->player, m->kind, m->a4, (int16_t)m->x, (uint32_t)(int16_t)m->y, m->a7,
                          (int32_t)m->time, m->level, m->flags);
    if (m->flags & 1) {
        if (m->asked && I(int32_t, 0x1b65) + 1 == from)
            build_error(m->kind, BUILD_ERROR, request_texts);
        BuildAnswerMsg a;
        a.time = m->time;
        a.asked = m->asked;
        a.player = m->player;
        a.kind = m->kind;
        a.error = BUILD_ERROR;
        r = dp_send(I(uint32_t, 0x1816), (uint32_t)from, 1, MSG_BUILD_ANSWER, &a, sizeof a);
    }
    return r;
}

static const uint32_t answer_texts[18] = {
    0x10137b68, 0x10137b88, 0x10137ba8, 0x10137bc4, 0x10137be4, 0x10137c08, 0x10137c28, 0x10137c4c, 0x10137c74,
    0x10137c98, 0x10137cc8, 0x10137cec, 0x10137d14, 0x10137d40, 0x10137d5c, 0x10137d84, 0x10137db0, 0x10137dd8,
};

/* 0x10037b5f: the answer to a build request: a request this player asked for shows the
 * error, if any */
uint32_t __cdecl net_receive_build_answer(uint8_t *iso, int32_t from, const BuildAnswerMsg *m)
{
    (void)from;
    g_iso = iso;
    if (m->asked)
        build_error(m->kind, m->error, answer_texts);
    return 1;
}

static const uint32_t new_unit_texts[18] = {
    0x10137f34, 0x10137f54, 0x10137f74, 0x10137f90, 0x10137fb0, 0x10137fd4, 0x10137ff4, 0x10138018, 0x10138040,
    0x10138064, 0x10138094, 0x101380b8, 0x101380e0, 0x1013810c, 0x10138128, 0x10138150, 0x1013817c, 0x101381a4,
};

/* 0x10037e57: a unit another player made (net_send_new_unit). A unit already in its slot is
 * deleted first, and noted with the time in the first free slot of ten (a slot older than
 * 2 seconds is taken over; the table is only written). When the unit cannot be added here,
 * the error is shown, the others are told, and this player leaves the game. Returns the
 * new unit, or 0 or less */
uint32_t __cdecl net_receive_new_unit(uint8_t *iso, int32_t from, const BuildRequestMsg *m)
{
    (void)from;
    if ((m->flags & 1) && m->kind < 0x40)
        I(uint16_t, 0xd6cb + (int32_t)m->player * 2) = m->player_next;
    if (iso_unit(m->id)) {
        int8_t i = 0;
        DWORD now = timeGetTime();
        for (; i <= 9 && GONE_ID(i); i++) {
            uint32_t age = now < GONE_AT(i) ? now - GONE_AT(i) - 1 : now - GONE_AT(i);
            if (age > 2000) {
                GONE_AT(i) = 0;
                GONE_ID(i) = 0;
                break;
            }
        }
        if (i < 10) {
            GONE_ID(i) = m->id;
            GONE_AT(i) = timeGetTime();
        }
        delete_unit(g_iso, m->id, 0);
    }
    I(uint32_t, 0x1ad1) = m->id;
    uint32_t r = add_unit(iso, m->player, m->kind, m->a4, (int16_t)m->x, (uint32_t)(int16_t)m->y, m->a7,
                          (int32_t)m->time, m->level, m->flags);
    if ((int32_t)r < 1) {
        uint8_t error = BUILD_ERROR;
        if (error >= 1 && error <= 0x12)
            message_box(0, (const char *)ORIG_PTR(new_unit_texts[error - 1]),
                        (const char *)ORIG_PTR(new_unit_texts[error - 1] - 0x10), 0);
        orig_sprintf(SAY_BUF, (const char *)ORIG_PTR(0x101381b4), (uint32_t)m->kind);
        player_message(I(uint32_t, 0x1b65), SAY_BUF, 0);
        dp_destroy_player(I(uint32_t, 0x1816));
        BuildErrorPost p = {0};
        p.d908 = I(uint32_t, 0x1aba);
        p.two = 3;
        run_msg(I(uint32_t, 0x180e), &p);
    }
    return r;
}
