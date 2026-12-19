/* spectate.c: a native Soulbrandt plugin (docs/143 section 8). v1.1.0 (see README.md).
 *
 * While the local player is dead in seamless co-op and another player stands, the game's own camera follows that
 * player, and the map around them is drawn. Only for a death in a boss fight (as the game's own watch: a death
 * elsewhere comes back within seconds anyway): Soulbrandt's scripts set event flag 19994 from the boss's health bar
 * to its clearing (des_seamless_scripts.cpp's boss_fight), a flag past the game's last, which the setter 0x005086F8
 * ignores; a hook on that setter sees it. When the local player is back, or the other player is gone or dead,
 * everything is the game's again.
 *
 * How (all from the recompiled BLUS30443 code; Soulbrandt docs/41 section 2.1 for the camera):
 *   - The camera: the frame step calls the camera manager's update 0x00115370 with r5 = the character to follow and
 *     r7 = whether the camera takes the stick. While spectating, the hook passes the other player's character (as
 *     the local game holds it) in r5 and 1 in r7, so the game's follow camera (ChrExFollowCam) follows them with its
 *     own right-stick orbit, camera collision and R3 reset. Nothing is written; the next call without the swap
 *     hands the camera back, and it eases back to the player's body.
 *   - The map: what is drawn comes from the collision ("hit") the player stands on, *(chr + 0x3A4), which the frame
 *     step puts in the map manager's +0xC0. For each display-mask rebuild (0x00350A50) while spectating, +0xC0 is
 *     the other player's hit, and the player's goes back after it: their surroundings are drawn and lit. The same
 *     masks wake characters, so enemies near the other player run in this game too, as they would if the local
 *     player stood there.
 *   - Lock-on: the lock-on update (0x00384210) takes its own character from 0x00294758, which returns *(ChrMan +
 *     0x204) when set (nothing in the game sets it) or else the player. For that call only, +0x204 is the other
 *     player's character, so lock-on picks targets around them and never them.
 *
 * It never touches HP, flags, saves or the network. The other player's game needs nothing (it can have the plugin
 * too, to watch this player). BLUS30443 only. Free of the C library: it links with nothing. Every guest pointer is
 * range-checked before it is read or written. */
#include "des_plugin.h"

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

#ifdef _WIN32
int _fltused = 0;
#endif

/* addresses of the US disc */
#define CHR_MAN     0x01B3D6E0u   /* *(*this + 0x1BC) = the player's character; the others' vector at +0x1A0..+0x1A4 */
#define CAM_UPDATE  0x00115370u   /* the camera manager's update: r3 manager, r5 the character, r7 stick on, f1 dt */
#define MAP_MASKS   0x00350A50u   /* the map manager's display-mask rebuild: r3 the map manager */
#define LOCK_UPDATE 0x00384210u   /* the lock-on update: r3 the lock-on manager, f1 dt */
#define FLAG_SET    0x005086F8u   /* the event flags' set: r3 the flags, r4 the flag, r5 the value */
#define FIGHT_FLAG  19994u        /* Soulbrandt's boss-fight marker: on with the boss's health bar, off at its clearing */

#define CHR_HP      0x3C4u        /* the character's HP (int) */
#define CHR_HIT     0x3A4u        /* the hit (collision part) the character stands on */
#define START_DELAY 60u           /* frames between the death and taking the camera */
#ifndef BOSS_ONLY
#define BOSS_ONLY   1             /* only for a death in a boss fight */
#endif
#define FOLLOW_MAP  1             /* draw the other player's surroundings while spectating */
#ifndef SOLO_TEST
#define SOLO_TEST   0             /* with no other player standing, follow the nearest living enemy (testing alone) */
#endif
#define ENEMY_VT    0x0185AF98u   /* an enemy's vtable; enemies are in the array at *(ChrMan + 0xC) (des_dev.cpp) */
#define SOLO_RANGE  80.0f         /* metres */
#ifndef TEST_KEYS
#define TEST_KEYS   0             /* F8: watch the nearest enemy (or the other player) while alive; F9: the next one out */
#endif
#define TEST_RANGE  200.0f        /* metres, for F8 and F9 */
#define VK_TOGGLE   0x77          /* F8 */
#define VK_NEXT     0x78          /* F9 */
#ifndef VERBOSE
#define VERBOSE     0             /* log the counters every 30 frames while spectating (testing) */
#endif
#define VERSION     "1.1.0"

#if TEST_KEYS
__declspec(dllimport) short __stdcall GetAsyncKeyState(int vKey);   /* user32 (user32.lib made from user32.def) */
#endif

static const des_plugin_api* A;
static des_game_fn s_orig_cam, s_orig_map, s_orig_lock, s_orig_flag;

/* ---- guest memory ---- */
static int word_ok(u32 a)
{
    return ((a >= 0x00010000u && a < 0x50000000u) || (a >= 0x5A000000u && a < 0x80000000u) ||
            (a >= 0xD0000000u && a < 0xE0000000u)) && !(a & 3u);
}
static u32 rd(u32 a)
{
    if (!word_ok(a)) return 0;
    const u8* p = (const u8*)A->guest(a);
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | (u32)p[3];
}
static void wr(u32 a, u32 v)
{
    if (!word_ok(a)) return;
    u8* p = (u8*)A->guest(a);
    p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v;
}

/* ---- the game's objects ---- */
static u32 player_chr(void) { return rd(rd(CHR_MAN) + 0x1BC); }
/* another player's character that stands (its game data's +0x49C, HP at +0xC, as the port's dead_copies_tick reads it) */
static u32 other_player(u32 me)
{
    const u32 man = rd(CHR_MAN);
    const u32 pb = rd(man + 0x1A0), pe = rd(man + 0x1A4);
    if (!word_ok(pb) || pe < pb || pe - pb > 0x40u) return 0;
    for (u32 q = pb; q < pe; q += 4) {
        const u32 p = rd(q);
        if (!word_ok(p) || p == me) continue;
        const u32 gd = rd(p + 0x49C);
        if (word_ok(gd) && (int)rd(gd + 0xC) > 0) return p;
    }
    return 0;
}

#if SOLO_TEST || TEST_KEYS
static float rdf(u32 a) { u32 v = rd(a); float f; __builtin_memcpy(&f, &v, 4); return f; }
static int chr_pos(u32 chr, float* p)   /* *(*(chr + 0x20) + 0x10) + 0x10: x, y, z (des_options.cpp's player_pos) */
{
    u32 t = rd(chr + 0x20);
    if (!word_ok(t) || !word_ok(t = rd(t + 0x10))) return 0;
    p[0] = rdf(t + 0x10); p[1] = rdf(t + 0x14); p[2] = rdf(t + 0x18);
    for (int i = 0; i < 3; i++) if (!(p[i] > -100000.0f && p[i] < 100000.0f)) return 0;
    return 1;
}
static float dist2(u32 a, u32 b)   /* squared distance, or -1 */
{
    float p[3], q[3];
    if (!chr_pos(a, p) || !chr_pos(b, q)) return -1.0f;
    return (q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) + (q[2] - p[2]) * (q[2] - p[2]);
}
static int enemy_alive(u32 c) { return word_ok(c) && rd(c) == ENEMY_VT && (int)rd(c + CHR_HP) > 0; }
/* the nearest living enemy farther than sqrt(min_d2) and within range of the player's body (des_dev.cpp's
   DES_WARP_CLEAR walks the same list) */
static u32 nearest_enemy(u32 me, float min_d2, float range)
{
    const u32 list = rd(rd(CHR_MAN) + 0xC);
    if (!word_ok(list)) return 0;
    u32 best = 0;
    float bd = range * range;
    for (u32 i = 0; i < 64; i++) {
        const u32 c = rd(list + 4 * i);
        if (c == me || !enemy_alive(c)) continue;
        const float d = dist2(me, c);
        if (d < 0.0f || d <= min_d2) continue;
        if (d < bd) { bd = d; best = c; }
    }
    return best;
}
#endif

/* ---- state, set by the frame call and read by the hooks (all on the game's main thread) ---- */
static int s_active, s_solo;
static int s_fight;           /* a boss fight is on in this game (FIGHT_FLAG), until it's over, a load or a revival */
static int s_fight_death;     /* the player died while it was on */
static int s_was_dead;        /* the player was dead (for the revival) */
static u32 s_me, s_friend;
static unsigned s_frames, s_dead, s_logged;
static unsigned s_cam_swaps, s_cam_other, s_map_adds, s_map_skips;
static u32 s_cam_seen;   /* r5 the camera manager got while spectating, when it wasn't the player (for the log) */
static int s_skip_logged;   /* the first map skip of a spectate was logged */
#if TEST_KEYS
static int s_test;   /* F8 is on */
static short s_keys;   /* the test keys' last state (bit 0 F8, bit 1 F9) */
#endif
static unsigned s_stick_copies, s_lock_calls;     /* calls the player's stick input went to the followed character's manipulator */
static int s_stick_x, s_stick_y;    /* the biggest stick input copied since the last log, x100 */

static void stop(const char* why)
{
    if (s_active)
        A->log("spectate", "stopped: %s (camera swapped %u times, map swapped %u times)", why, s_cam_swaps, s_map_adds);
    s_active = 0;
    s_solo = 0;
    s_skip_logged = 0;
    s_friend = 0;
    s_dead = 0;
}

static void frame(void* user)
{
    (void)user;
    s_frames++;
    const u32 me = player_chr();
    if (!word_ok(me)) { stop("the player's character is gone"); s_fight = 0; s_was_dead = 0; return; }
    const int hp = (int)rd(me + CHR_HP);
    if (hp > 0 && s_was_dead) {   /* back: whatever fight there was is over (a reload or the kill's revival) */
        s_was_dead = 0;
        s_fight = 0;
        s_logged &= ~4u;
    }
    if (hp <= 0 && hp >= -100000 && !s_was_dead) { s_was_dead = 1; s_fight_death = s_fight; }
    u32 other = other_player(me);
    int solo = 0;

#if TEST_KEYS
    /* F8 and F9, on the key going down (the window needn't be in front: a test build only) */
    const short keys = (short)((GetAsyncKeyState(VK_TOGGLE) < 0 ? 1 : 0) | (GetAsyncKeyState(VK_NEXT) < 0 ? 2 : 0));
    const short pressed = (short)(keys & ~s_keys);
    s_keys = keys;
    if (pressed & 1) {
        s_test = !s_test;
        if (!s_test) stop("F8 off");
        else A->log("spectate", "F8 on: watching %s", other ? "the other player" : "the nearest enemy");
    }
    if (s_test) {
        u32 t = other;
        if (!t) {
            if (pressed & 2) {   /* the next enemy out from the one watched, back to the nearest after the last */
                const float d = s_active && s_solo ? dist2(me, s_friend) : -1.0f;
                t = nearest_enemy(me, d, TEST_RANGE);
                if (!t) t = nearest_enemy(me, -1.0f, TEST_RANGE);
            } else if (s_active && s_solo && enemy_alive(s_friend)) {
                t = s_friend;
            } else {
                t = nearest_enemy(me, -1.0f, TEST_RANGE);
            }
        }
        if (!t) {
            if (!(s_logged & 2u)) { s_logged |= 2u; A->log("spectate", "F8: no living enemy within %u m", (unsigned)TEST_RANGE); }
            if (s_active) stop("nobody to watch");
            return;
        }
        s_logged &= ~2u;
        if (s_active && me != s_me) stop("the player's character changed (a load)");
        if (!s_active) {
            s_active = 1; s_me = me;
            s_cam_swaps = s_cam_other = s_map_adds = s_map_skips = s_stick_copies = s_lock_calls = 0; s_cam_seen = 0;
        }
        if (t != s_friend) {
            const float d = dist2(me, t);
            A->log("spectate", "F8: following %s 0x%08X, %d m away (its hit 0x%08X; the player's 0x%08X)",
                   other ? "the other player" : "enemy", t, d > 0.0f ? (int)__builtin_sqrtf(d) : -1, rd(t + CHR_HIT),
                   rd(me + CHR_HIT));
            s_friend = t;
            s_solo = !other;
        }
        if (s_frames % 30u == 0)
        {
            A->log("spectate", "following 0x%08X: its hit 0x%08X; camera swaps %u (other r5 %u, last 0x%08X); stick copies %u, "
                   "biggest yaw %d pitch %d (x100); lock-on calls %u; map swaps %u, skips %u",
                   s_friend, rd(s_friend + CHR_HIT), s_cam_swaps, s_cam_other, s_cam_seen, s_stick_copies, s_stick_x,
                   s_stick_y, s_lock_calls, s_map_adds, s_map_skips);
            s_stick_x = s_stick_y = 0;
        }
        return;
    }
#endif

#if SOLO_TEST
    if (!other && hp <= 0) {   /* testing alone: keep the enemy picked while it lives, else the nearest */
        if (s_active && s_solo && enemy_alive(s_friend))
            other = s_friend;
        else
            other = nearest_enemy(me, -1.0f, SOLO_RANGE);
        solo = other != 0;
    }
#endif

    if (!s_active) {
        if (hp > 0 || hp < -100000) { s_dead = 0; return; }
        if (BOSS_ONLY && !solo && !s_fight_death && !s_fight) {
            if (!(s_logged & 4u)) { s_logged |= 4u; A->log("spectate", "the player died outside a boss fight: not spectating"); }
            return;
        }
        if (s_dead == 0) A->log("spectate", "the player died; watching the other player in %u frames if still dead", START_DELAY);
        if (++s_dead < START_DELAY) return;
        if (!other) {
            if (!(s_logged & 1u)) { s_logged |= 1u; A->log("spectate", "nobody else standing here: not spectating"); }
            return;
        }
        s_logged &= ~1u;
        s_active = 1; s_me = me; s_friend = other; s_solo = solo;
        s_cam_swaps = s_cam_other = s_map_adds = s_map_skips = s_stick_copies = s_lock_calls = 0; s_cam_seen = 0;
        A->log("spectate", "started: following %s 0x%08X (its hit 0x%08X; the player's 0x%08X)",
               solo ? "the nearest enemy (solo test)" : "the other player's character", other, rd(other + CHR_HIT),
               rd(me + CHR_HIT));
        return;
    }

    if (hp > 0) { stop("the player is back"); return; }
    if (me != s_me) { stop("the player's character changed (a load)"); return; }
    if (!other) { stop(s_solo ? "no living enemy near" : "the other player is gone or down"); return; }
    if (other != s_friend) {
        A->log("spectate", "now following %s 0x%08X", solo ? "the nearest enemy" : "character", other);
        s_friend = other;
        s_solo = solo;
    }
#if VERBOSE
    if (s_frames % 30u == 0)
    {
        A->log("spectate", "following 0x%08X: its hit 0x%08X; camera swaps %u (other r5 %u, last 0x%08X); stick copies %u, "
               "biggest yaw %d pitch %d (x100); lock-on calls %u; map swaps %u, skips %u",
               s_friend, rd(s_friend + CHR_HIT), s_cam_swaps, s_cam_other, s_cam_seen, s_stick_copies, s_stick_x,
               s_stick_y, s_lock_calls, s_map_adds, s_map_skips);
        s_stick_x = s_stick_y = 0;
    }
#endif
}

/* ---- the camera: follow the other player ---- */
/* a character's manipulator (its pad or AI controller): 0x00270110, *(*(chr + 0x20) + 0x174) (docs/41 1.2) */
static u32 manip_of(u32 chr)
{
    const u32 t = rd(chr + 0x20);
    return word_ok(t) ? rd(t + 0x174) : 0;
}
static int iabs100(u32 bits) { float f; __builtin_memcpy(&f, &bits, 4); f = f < 0 ? -f : f; return f < 10.0f ? (int)(f * 100.0f) : 999; }

static void my_cam(des_plugin_ctx* ctx)
{
    uint64_t* g = A->gpr(ctx);
    u32 saved[4], fin = 0;
    if (s_active && word_ok(s_friend)) {
        if ((u32)g[5] == s_me) {
            g[5] = s_friend;
            g[7] = 1;   /* the camera is active */
            s_cam_swaps++;
            /* The follow camera reads its stick input from the followed character's manipulator, +0x40 (pitch) and
               +0x44 (yaw) (docs/41 2.1, 0x00119B80): the player's stick goes in for this call, and the followed
               character's own values come back after it. */
            const u32 pm = manip_of(s_me), fm = manip_of(s_friend);
            if (word_ok(pm) && word_ok(fm) && pm != fm) {
                const u32 pin = (pm + 0x40) & ~0xFu;
                fin = (fm + 0x40) & ~0xFu;
                for (u32 i = 0; i < 4; i++) { saved[i] = rd(fin + 4 * i); wr(fin + 4 * i, rd(pin + 4 * i)); }
                const int y = iabs100(rd(pin)), x = iabs100(rd(pin + 4));
                if (y > s_stick_y) s_stick_y = y;
                if (x > s_stick_x) s_stick_x = x;
                s_stick_copies++;
            }
        } else {
            s_cam_other++;
            s_cam_seen = (u32)g[5];
        }
    }
    s_orig_cam(ctx);
    if (fin)
        for (u32 i = 0; i < 4; i++) wr(fin + 4 * i, saved[i]);
}

/* ---- the map: draw the other player's surroundings ---- */
/* The frame step (0x001431B8) puts the player's hit, *(*(ChrMan) + 0x1BC) + 0x3A4, in the map manager's +0xC0
   (0x00346AF8); the rebuild 0x00350A50 makes the display masks from it (and lights the place, 0x00356040). For the
   rebuild only, +0xC0 is the other player's hit; the player's goes back after it. */
static void my_map(des_plugin_ctx* ctx)
{
#if FOLLOW_MAP
    if (s_active && word_ok(s_friend)) {
        const u32 mm = (u32)A->gpr(ctx)[3];
        const u32 hit = rd(s_friend + CHR_HIT), mine = word_ok(mm) ? rd(mm + 0xC0) : 0;
        if (word_ok(mm) && word_ok(hit) && word_ok(mine)) {
            if (hit != mine) {
                wr(mm + 0xC0, hit);
                s_map_adds++;
                s_orig_map(ctx);
                if (rd(mm + 0xC0) == hit) wr(mm + 0xC0, mine);
                return;
            }
        } else {
            s_map_skips++;
            if (!s_skip_logged) {
                s_skip_logged = 1;
                A->log("spectate", "map: skipped (map manager 0x%08X; the watched character's hit 0x%08X; the player's 0x%08X)",
                       mm, hit, mine);
            }
        }
    }
#endif
    s_orig_map(ctx);
}

/* ---- lock-on: around the watched character ---- */
/* The lock-on update 0x00384210 (r3 the lock-on manager, *(TOC - 0x7EFC); called from the character updates at
   0x002993DC and 0x002A6470) takes its own character from 0x00294758(ChrMan): *(ChrMan + 0x204) if set, else the
   player at +0x1BC. Nothing in the game sets +0x204. For this call only, it is the watched character: the search
   runs around them and skips them, and the target goes to the camera manager (+0x80, flag +0x90) as usual. */
static void my_lock(des_plugin_ctx* ctx)
{
    const u32 man = rd(CHR_MAN);
    if (s_active && word_ok(s_friend) && word_ok(man)) {
        const u32 old = rd(man + 0x204);
        wr(man + 0x204, s_friend);
        s_lock_calls++;
        s_orig_lock(ctx);
        wr(man + 0x204, old);
        return;
    }
    s_orig_lock(ctx);
}

/* ---- the boss fight: Soulbrandt's marker flag ---- */
static void my_flag(des_plugin_ctx* ctx)
{
    const uint64_t* g = A->gpr(ctx);
    if ((u32)g[4] == FIGHT_FLAG) {
        const int on = (u32)g[5] != 0;
        if (on != s_fight) A->log("spectate", on ? "a boss fight began" : "the boss fight is over");
        s_fight = on;
    }
    s_orig_flag(ctx);
}

static int streq(const char* a, const char* b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

EXPORT int des_plugin_init(const des_plugin_api* api)
{
    if (api->version < 1 || !api->on_frame) return 1;
    A = api;
    if (!streq(api->disc, "BLUS30443")) {
        api->log("spectate", "made for the US disc (BLUS30443), not %s: not used", api->disc);
        return 1;
    }
    des_game_fn cam = api->find(CAM_UPDATE), map = api->find(MAP_MASKS);
    if (!cam || !map || api->hook(cam, my_cam, &s_orig_cam) != 0) {
        api->log("spectate", "could not hook the camera manager: not used");
        return 1;
    }
    if (api->hook(map, my_map, &s_orig_map) != 0) {
        api->unhook(cam);
        api->log("spectate", "could not hook the map's display masks: not used");
        return 1;
    }
    des_game_fn lock = api->find(LOCK_UPDATE);
    if (!lock || api->hook(lock, my_lock, &s_orig_lock) != 0) {
        api->unhook(map);
        api->unhook(cam);
        api->log("spectate", "could not hook the lock-on update: not used");
        return 1;
    }
    des_game_fn flag = api->find(FLAG_SET);
    if (BOSS_ONLY && (!flag || api->hook(flag, my_flag, &s_orig_flag) != 0)) {
        api->unhook(lock);
        api->unhook(map);
        api->unhook(cam);
        api->log("spectate", "could not hook the event flags' set (for boss fights): not used");
        return 1;
    }
    if (api->on_frame(frame, 0) != 0) {
        if (BOSS_ONLY) api->unhook(flag);
        api->unhook(lock);
        api->unhook(map);
        api->unhook(cam);
        api->log("spectate", "could not ask for frame calls: not used");
        return 1;
    }
    api->log("spectate", "v" VERSION " loaded: while you are dead in co-op%s, the camera follows the other player%s%s%s (%u-frame delay)",
             BOSS_ONLY ? " in a boss fight" : "", FOLLOW_MAP ? ", with their surroundings and lock-on" : "", SOLO_TEST ? "; alone, the nearest enemy" : "",
             TEST_KEYS ? "; F8 watch, F9 next enemy" : "", START_DELAY);
    return 0;
}
