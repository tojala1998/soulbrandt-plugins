/* noburden.c: a native Soulbrandt plugin (docs/143 section 8) that lifts the item-burden limit, and makes the Ring
 * of Herculean Strength give Strength instead (its old effect, more item burden, means nothing once the limit is gone).
 *
 * THE RING (part 2 below). While the ring (101) is worn, Strength counts RING_STR_BONUS more in the game's weapon
 * calculations: the requirement checks (two-handing multiplies Strength by 1.5 inside them, the bonus too), attack
 * rating and its scaling, and the two menus that show requirements. Those read Strength straight from the stored
 * stat (PGD + 0x54), the same value soul level, the level-up screen and the save use, so the plugin can't just raise
 * the stat. For each of those functions it adds the bonus, runs the game's function, and puts the real value back.
 * A lock keeps two threads from doing that at once, and the save's copy of the stats takes the same lock, so a save
 * never sees the bonus. The status screen still shows the real Strength and soul level.
 *
 * THE LIMIT (part 1).
 *
 * The item burden is how much the carried inventory may weigh (not the equip burden, which slows the player down).
 * Over it, the game refuses pickups. Addresses are BLUS30443's, from Soulbrandt's recompiled code.
 *
 * The limit is one float in the player's game data (PGD + 0x498). Every accept/refuse check reads it there: add-item
 * 0x008FB4F0 (pickups, gifts, stockpile withdrawals), the "would it fit" check 0x008F9B58, and the menus. The game
 * sets it in one place, the character sync 0x002D8388, as base burden (0x0022E3A8, from the stats) times the
 * effects' multiplier (0x00377348: the Ring of Herculean Strength's x1.5), and writes the base alone to PGD + 0x49C,
 * which only the ring's remove and swap checks read (0x00732050, 0x00737A68). Two screens work the limit out the
 * same way themselves (the status page row 0x007E1D98 and the equipment preview 0x00826508); only those three call
 * the base and the multiplier. So the plugin makes the base return NOBURDEN_LIMIT and the multiplier x1.0: the sync
 * and both screens get the new limit, and the ring's old effect is gone. As a backstop, a hook on the sync and a
 * frame call put NOBURDEN_LIMIT in both fields, for the local player only; they only ever raise them, and a value at
 * or above NOBURDEN_LIMIT (the game's own "not set yet" 100,000,000) is left alone.
 *
 * Nothing else is touched: no items, stats, flags, saves or network. The limit isn't saved in USER.DAT. Removing the
 * plugin gives the game's own limit back at the next sync; see README.md before removing it while over that limit.
 *
 * Free of the C library: it links with nothing. BLUS30443 (the US disc) only. Every guest pointer is range-checked
 * before it is read or written, and anything doubtful means doing nothing. */
#include "des_plugin.h"

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif

typedef unsigned int u32;
typedef unsigned char u8;

/* the MSVC runtime defines this when a program uses floating point; with no runtime linked, the linker needs it here */
#ifdef _WIN32
int _fltused = 0;
#endif

/* The new limit. The level-up screen shows the limit as a whole number; 4 digits should fit the menus (to check in
 * the game). The game's own "not set yet" value is 100,000,000. build.ps1 -Limit <n> changes it. */
#ifndef NOBURDEN_LIMIT
#define NOBURDEN_LIMIT 9999.0f
#endif

/* addresses of the US disc */
#define BURDEN_SET  0x002D8388u   /* character -> game data sync; writes PGD + 0x498 (r3 = the character) */
#define PGD_ROOT    0x01B4EF9Cu   /* the player's game data: *(*this + 8) (docs/47 section 1.1) */
#define CHR_MAN     0x01B3D6E0u   /* *(*this + 0x1BC) = the local player's character */
#define CHR_PGD     0x49Cu        /* a character's game data */
#define PGD_LIMIT   0x498u        /* the item-burden limit, float (base x ring) */
#define PGD_BASE    0x49Cu        /* the limit without the ring, float: read only by the ring's remove/swap checks */
#define PGD_STR     0x54u         /* Strength, the copy the game uses (u32) */
/* 18 x u32: the item id in each equipment slot, rings in 11 and 12. The save writer 0x0091ABA0 writes the equipment
 * object at PGD + 0x128 (0x008F5628) after the stats: its slot pointers (+0x20) land at the save's 0x238, then
 * 0x0025D488 writes +0x70's block, whose ids (+0x10) land at the save's 0x28C, where the save editor reads them. */
#define PGD_EQUIP   0x1A8u
/* The item-burden base (from the stats; r3 = game data, result in f1) and the effects' burden multiplier (f1: the
 * ring's x1.5). Only the burden sync and the two screens that show the limit call them, so making them return the
 * new limit and x1.0 makes every one of them show it; the ring's old effect is retired with it. */
#define BURDEN_BASE 0x0022E3A8u
#define BURDEN_MULT 0x00377348u
#define RING_ID     101u          /* the Ring of Herculean Strength */

/* Strength the ring adds while worn. build.ps1 -RingStr <n> changes it; 0 turns the ring part off. */
#ifndef RING_STR_BONUS
#define RING_STR_BONUS 5u
#endif
#define STR_MAX     99u           /* the bonus never takes Strength past the game's own cap */

/* The game's functions that read Strength for weapons. All read PGD + 0x54 and none tail-calls, so the value is put
 * back only after all its work is done. */
static const u32 kStrFns[] = {
    0x00227AC8u, 0x0022C448u, 0x0022C5E8u, 0x0022C880u, 0x0022CBB8u,   /* requirement checks, with the 1.5 for two */
    0x0022CDF0u, 0x0022D008u, 0x0022D1B8u, 0x0022D5E8u,                /* hands, one per kind of equipment use     */
    0x00229DC8u,                                                       /* attack rating and its scaling            */
    0x005A6DA8u,                                                       /* the requirement check the menus use      */
    0x007ECF60u,                                                       /* the weapon window's requirements         */
};
/* the register holding the game data each one works on (0: it loads the local player's itself) */
static const u32 kStrArg[] = { 3, 3, 3, 6, 3, 3, 3, 3, 3, 6, 4, 0 };
_Static_assert(sizeof kStrArg == sizeof kStrFns, "one argument register per Strength function");
/* The game's functions that copy the stats into the save: they wait while a boost is on (0 entries are skipped).
 * 0x0091ABA0 is the game data's save writer (its vtable +8), called from the save build 0x002112F8 through the
 * character writer 0x0090E4B0: it writes PGD + 8 (0x120 bytes, all the stats) and PGD + 0x2FC into the save. In play
 * the save runs on the main thread after it has waited for the character step, where the weapon functions run, so
 * the two can't overlap anyway; the lock makes sure of it on any other path. */
static const u32 kSnapshotFns[] = { 0x0091ABA0u };

static const des_plugin_api* A;
static des_game_fn s_orig_set;
static u32 s_hook_writes, s_frame_writes, s_last_game_limit, s_logged_game_limit;
static u32 s_frames;
static u32 s_ring_on, s_logged_ring = 2, s_logged_r1 = ~0u, s_logged_r2 = ~0u, s_boosts, s_odd;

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
static void wr(u32 a, u32 v)   /* one aligned 32-bit store, as the game's own stfs */
{
    if (!word_ok(a)) return;
    const u32 be = __builtin_bswap32(v);
    __builtin_memcpy(A->guest(a), &be, 4);
}
static u32 fbits(float f) { u32 v; __builtin_memcpy(&v, &f, 4); return v; }
static float bitsf(u32 v) { float f; __builtin_memcpy(&f, &v, 4); return f; }
static int streq(const char* a, const char* b)
{
    if (!a || !b) return 0;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

/* ---- the game's objects ---- */
static u32 local_pgd(void)
{
    const u32 root = rd(PGD_ROOT);
    return word_ok(root) ? rd(root + 8) : 0;
}
static u32 local_chr(void)
{
    const u32 man = rd(CHR_MAN);
    return word_ok(man) ? rd(man + 0x1BC) : 0;
}

/* ---- PART 2: the ring's Strength ---- */

#if !defined(_WIN32) || !defined(__x86_64__)
#error "thread_id() reads the x64 Windows thread block: build for x86_64-pc-windows-msvc"
#endif
/* the native thread's id, from the Windows thread block (no library needed) */
static u32 thread_id(void)
{
    unsigned long long v;
    __asm__ volatile("movq %%gs:0x48, %0" : "=r"(v));
    return (u32)v;
}

/* One lock, re-entrant on the thread that holds it: a boost (Strength raised, then put back) and a save's copy of
 * the stats never overlap. */
static volatile u32 s_owner, s_depth;
static void lock(void)
{
    const u32 me = thread_id();
    if (__atomic_load_n(&s_owner, __ATOMIC_ACQUIRE) == me) { s_depth++; return; }
    u32 none = 0;
    while (!__atomic_compare_exchange_n(&s_owner, &none, me, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
        none = 0;
        __builtin_ia32_pause();
    }
    s_depth = 1;
}
static void unlock(void)
{
    if (--s_depth == 0) __atomic_store_n(&s_owner, 0u, __ATOMIC_RELEASE);
}

static int ring_worn(u32 pgd)
{
    for (u32 slot = 11; slot <= 12; slot++) {
        const u32 id = rd(pgd + PGD_EQUIP + slot * 4u);
        if (id == RING_ID || id == (0x20000000u | RING_ID)) return 1;
    }
    return 0;
}

static u32 s_boost_pgd, s_boost_old, s_boost_new;
/* With the lock held, outermost call only. `arg` is the game data the function works on (0: it loads the local
 * player's itself); another character's data (a co-op friend's copy) gets no bonus. */
static void boost_on(u32 arg)
{
    s_boost_pgd = 0;
    if (!RING_STR_BONUS) return;
    const u32 pgd = local_pgd();
    if (!word_ok(pgd) || (arg && arg != pgd) || !ring_worn(pgd)) return;
    const u32 old = rd(pgd + PGD_STR);
    if (old < 1u || old >= STR_MAX) return;   /* not a stat, or already at the cap */
    const u32 nw = old + RING_STR_BONUS > STR_MAX ? STR_MAX : old + RING_STR_BONUS;
    wr(pgd + PGD_STR, nw);
    s_boost_pgd = pgd; s_boost_old = old; s_boost_new = nw;
    s_boosts++;
}
static void boost_off(void)
{
    if (!s_boost_pgd) return;
    const u32 cur = rd(s_boost_pgd + PGD_STR);
    if (cur == s_boost_new) wr(s_boost_pgd + PGD_STR, s_boost_old);
    else {
        /* Something changed Strength during the call (nothing should). If it built on the boosted value (a raise),
         * take the bonus back off so it can't be saved; a value set outright (below ours) is the game's. */
        s_odd++;
        if (cur > s_boost_new) wr(s_boost_pgd + PGD_STR, cur - (s_boost_new - s_boost_old));
    }
    s_boost_pgd = 0;
}
static void str_call(des_plugin_ctx* ctx, des_game_fn orig, u32 arg_reg)
{
    const u32 arg = arg_reg ? (u32)A->gpr(ctx)[arg_reg] : 0u;
    lock();
    const int outer = s_depth == 1;
    if (outer) boost_on(arg);
    orig(ctx);
    if (outer) boost_off();
    unlock();
}
static void snapshot_call(des_plugin_ctx* ctx, des_game_fn orig)
{
    lock();
    orig(ctx);
    unlock();
}

/* one wrapper per hooked function (a hook passes no user data) */
#define N_STR (sizeof kStrFns / sizeof kStrFns[0])
static des_game_fn s_str_orig[N_STR];
#define STR_WRAP(i) static void str_##i(des_plugin_ctx* c) { str_call(c, s_str_orig[i], kStrArg[i]); }
STR_WRAP(0) STR_WRAP(1) STR_WRAP(2) STR_WRAP(3) STR_WRAP(4) STR_WRAP(5)
STR_WRAP(6) STR_WRAP(7) STR_WRAP(8) STR_WRAP(9) STR_WRAP(10) STR_WRAP(11)
static const des_game_fn kStrWrap[] = { str_0, str_1, str_2, str_3, str_4, str_5, str_6, str_7, str_8, str_9,
                                        str_10, str_11 };
_Static_assert(sizeof kStrWrap / sizeof kStrWrap[0] == N_STR, "one wrapper per Strength function");

#define N_SNAP (sizeof kSnapshotFns / sizeof kSnapshotFns[0])
static des_game_fn s_snap_orig[N_SNAP];
#define SNAP_WRAP(i) static void snap_##i(des_plugin_ctx* c) { snapshot_call(c, s_snap_orig[i]); }
SNAP_WRAP(0)
static const des_game_fn kSnapWrap[] = { snap_0 };
_Static_assert(sizeof kSnapWrap / sizeof kSnapWrap[0] == N_SNAP, "one wrapper per snapshot function");

/* ---- PART 1: the limit ---- */

/* Raises one float field if it holds a game value (a positive number below ours). Returns 1 when it wrote. */
static int lift_field(u32 at, u32* game_value)
{
    const float cur = bitsf(rd(at));
    if (!(cur > 0.0f && cur < NOBURDEN_LIMIT)) return 0;   /* ours already, the game's 100,000,000, or not a number */
    if (game_value) *game_value = (u32)cur;
    wr(at, fbits(NOBURDEN_LIMIT));
    return 1;
}

/* Raises the limit and the ring's base in the local player's game data. Returns 1 when it wrote either. */
static int lift(void)
{
    const u32 pgd = local_pgd();
    if (!word_ok(pgd)) return 0;
    const int a = lift_field(pgd + PGD_LIMIT, &s_last_game_limit);
    const int b = lift_field(pgd + PGD_BASE, 0);
    return a | b;
}

/* the burden base and multiplier: the game's code, then the plugin's result */
static des_game_fn s_orig_base, s_orig_mult;
static void my_base(des_plugin_ctx* ctx) { s_orig_base(ctx); A->fpr(ctx)[1] = (double)NOBURDEN_LIMIT; }
static void my_mult(des_plugin_ctx* ctx) { s_orig_mult(ctx); A->fpr(ctx)[1] = 1.0; }

/* the hook on the sync: the game's code first, then the limit */
static void my_set(des_plugin_ctx* ctx)
{
    const u32 chr = (u32)A->gpr(ctx)[3];
    s_orig_set(ctx);
    if (!word_ok(chr) || chr != local_chr()) return;   /* another player's copy in co-op: leave it */
    if (rd(chr + CHR_PGD) != local_pgd()) return;       /* (the setter's game data is the character's; check anyway) */
    s_hook_writes += lift();
}

/* the backstop, and a log line when the game's own value changes (once a second at most) */
static void frame(void* user)
{
    (void)user;
    s_frames++;
    s_frame_writes += lift();
    const u32 pgd = local_pgd();
    s_ring_on = word_ok(pgd) && ring_worn(pgd);
    lock();   /* the real Strength, not one mid-boost */
    const u32 str = word_ok(pgd) ? rd(pgd + PGD_STR) : 0;
    unlock();
    if (str) {   /* a character is loaded */
        const u32 r1 = rd(pgd + PGD_EQUIP + 11u * 4u), r2 = rd(pgd + PGD_EQUIP + 12u * 4u);
        if (s_ring_on != s_logged_ring || r1 != s_logged_r1 || r2 != s_logged_r2) {
            s_logged_ring = s_ring_on; s_logged_r1 = r1; s_logged_r2 = r2;
            A->log("noburden", "rings worn: %u, %u. Ring of Herculean Strength %s: Strength %u (+%u in weapon "
                   "calculations while worn; %u boosts so far, %u odd)", r1, r2, s_ring_on ? "on" : "off", str,
                   RING_STR_BONUS, s_boosts, s_odd);
        }
    }
    if (s_frames % 60u == 0 && s_last_game_limit != s_logged_game_limit) {
        s_logged_game_limit = s_last_game_limit;
        A->log("noburden", "item-burden limit %u -> %u (writes: %u by the hook, %u by the frame call)",
               s_last_game_limit, (u32)NOBURDEN_LIMIT, s_hook_writes, s_frame_writes);
    }
}

EXPORT int des_plugin_init(const des_plugin_api* api)
{
    if (api->version < 1 || api->size < sizeof(des_plugin_api) || !api->log || !api->find || !api->hook ||
        !api->unhook || !api->guest || !api->gpr || !api->on_frame)
        return 1;
    A = api;
    if (!streq(api->disc, "BLUS30443")) {
        api->log("noburden", "made for the US disc (BLUS30443), not %s: not used", api->disc ? api->disc : "?");
        return 1;
    }
    des_game_fn set = api->find(BURDEN_SET);
    if (!set || api->hook(set, my_set, &s_orig_set) != 0) {
        api->log("noburden", "could not hook the burden sync at 0x%08X: not used", BURDEN_SET);
        return 1;
    }
    /* the limit as the game works it out (the screens too); without these the sync hook and the frame call still
     * hold the real limit, only the two screens show the game's own value */
    u32 shown = 0;
    if (api->fpr) {
        des_game_fn f = api->find(BURDEN_BASE);
        if (f && api->hook(f, my_base, &s_orig_base) == 0) shown++;
        f = api->find(BURDEN_MULT);
        if (f && api->hook(f, my_mult, &s_orig_mult) == 0) shown++;
    }
    if (shown != 2) api->log("noburden", "could not hook the burden base/multiplier (%u of 2): the status row and the "
                             "equipment menu may show the game's own limit", shown);
    /* the save's copies first: if one can't be hooked, the ring part stays off */
    u32 snaps = 0, strs = 0;
    int ring_ok = RING_STR_BONUS > 0;
    for (u32 i = 0; ring_ok && i < N_SNAP; i++) {
        if (!kSnapshotFns[i]) continue;
        des_game_fn f = api->find(kSnapshotFns[i]);
        if (f && api->hook(f, kSnapWrap[i], &s_snap_orig[i]) == 0) snaps++;
        else {
            api->log("noburden", "could not hook the save's copy at 0x%08X: the ring part stays off", kSnapshotFns[i]);
            ring_ok = 0;
        }
    }
    for (u32 i = 0; ring_ok && i < N_STR; i++) {
        des_game_fn f = api->find(kStrFns[i]);
        if (f && api->hook(f, kStrWrap[i], &s_str_orig[i]) == 0) strs++;
        else api->log("noburden", "could not hook the Strength function at 0x%08X (it keeps the plain Strength)",
                      kStrFns[i]);
    }
    if (api->on_frame(frame, 0) != 0) {
        for (u32 i = 0; i < N_STR; i++) if (s_str_orig[i]) api->unhook(api->find(kStrFns[i]));
        for (u32 i = 0; i < N_SNAP; i++) if (s_snap_orig[i]) api->unhook(api->find(kSnapshotFns[i]));
        if (s_orig_base) api->unhook(api->find(BURDEN_BASE));
        if (s_orig_mult) api->unhook(api->find(BURDEN_MULT));
        api->unhook(set);
        api->log("noburden", "could not ask for frame calls: not used");
        return 1;
    }
    api->log("noburden", "loaded: item-burden limit raised to %u; Ring of Herculean Strength +%u Strength "
             "(%u of %u weapon functions hooked, %u save copies guarded)", (u32)NOBURDEN_LIMIT,
             ring_ok ? RING_STR_BONUS : 0u, strs, (u32)N_STR, snaps);
    return 0;
}
