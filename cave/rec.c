/* Notes who's calling: which script functions are on the script thread's own call stack right now, and with what. Only
 * reads the game, writes its own block. Runs at the start of three natives, so it's quick and gives up early. */
#include "rec.h"
typedef unsigned long long u64;
typedef unsigned int u32;
#define AT64(b, off) (*(volatile u64 *)((u64)(b) + (off)))
struct ctx { u64 *args, *ret; int argc, pad; };
#define COPY(to, from, n) do { volatile u64 *t_ = (u64 *)(to); volatile u64 *f_ = (u64 *)(from); for (u32 i_ = 0; i_ < (n); i_++) t_[i_] = f_[i_]; } while (0)

__attribute__((force_align_arg_pointer, section(".text.cave"))) void rec(struct ctx *c, u32 site, struct recs *d) {
    u64 fs, t, base = 0, cur = 0; u32 n = 0, at = 0;
    if (!d->on || c->argc <= 0 || (site < 2 && (c->argc < 3 || (u32)c->args[2] != REC_SERIAL))) return;
    __asm__("movq %%fs:0, %0" : "=r"(fs));
    t = AT64(fs, -0x180);
    if (t) {        /* the frames, when the thread looks the way it should */
        u64 end = AT64(t, 0x58); base = AT64(t, 0x40); cur = AT64(t, 0x48);
        if (base > 0x10000 && !(base & 7) && cur >= base && cur + 56 <= end && end - base <= 56 * 8192 && (cur - base) % 56 == 0) n = (u32)((cur - base) / 56) + 1;
    }
    if (site == 1) {        /* reading the mark happens all the time: each place in the scripts once */
        u64 key = (n ? AT64(cur, 0) ^ (n > 1 ? AT64(cur - 56, 0) << 20 : 0) : AT64(__builtin_frame_address(0), 8)) ^ t;
        u32 k = d->nseen;
        if (k >= REC_SEEN) return;
        for (u32 i = 0; i < k; i++) if (d->seen[i] == key) return;
        for (at = REC_KEEP; at < REC_MAX; at++) if (__sync_bool_compare_and_swap(&d->r[at].done, 0, 2)) break;
        if (at == REC_MAX) return;                    /* no room now: it'll come by again */
        k = __sync_fetch_and_add(&d->nseen, 1);
        if (k < REC_SEEN) d->seen[k] = key; else d->nseen = REC_SEEN;
    } else {
        for (; at < REC_MAX; at++) if (__sync_bool_compare_and_swap(&d->r[at].done, 0, 2)) break;
        if (at == REC_MAX) { d->lost++; return; }
    }
    struct rec *r = &d->r[at];
    r->seq = __sync_add_and_fetch(&d->n, 1);
    r->site = site; r->argc = (u32)c->argc; r->tls = fs; r->thread = t;
    COPY(r->args, c->args, c->argc > 8 ? 8 : (u32)c->argc);
    if (t) COPY(r->t, t, 20);
    r->frames = n > REC_FRAMES ? REC_FRAMES : n;
    if (n) {
        u64 low = AT64(t, 0x80), high = AT64(t, 0x88);
        for (u32 i = 0; i < r->frames; i++) {
            u64 f = cur - 56ull * i, a = AT64(f, 0x10);
            COPY(r->frame[i], f, 7);
            if (low > 0x10000 && a >= low && a + 8 * REC_CELLS <= high && !(a & 7) && high - low < 0x100000) COPY(r->cell[i], a, REC_CELLS);
        }
    }
    u64 *fp = __builtin_frame_address(0);
    for (u32 i = 0; i < 24; i++) {
        u64 *up = (u64 *)fp[0]; r->back[i] = fp[1];
        if ((u64)up <= (u64)fp || (u64)up - (u64)fp > 0x8000 || ((u64)up & 7)) break;
        fp = up;
    }
    __sync_synchronize();
    r->done = 1;
}
