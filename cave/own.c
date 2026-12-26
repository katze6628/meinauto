/* Has the game's story register a vehicle as the player's own, the way its own shop does: by calling the story's script
 * functions. Runs in the game. Position independent, no data of its own; everything it needs is in struct own (own.h).
 *
 * A script function can't be called from inside a native: the script engine is in the middle of an instruction. So the
 * native call only arms: it finds the engine's script_call on the stack (frame pointers; the call to the interpreter
 * returns to script_call+0x121) and has it return to `thunk`. There the script is at rest, on its own thread, and `body`
 * does one step. Nothing of the game's code is changed. (That this is the right moment, and the script_call, heap and
 * thread layout: ScriptHook VI's PS5 port. The functions and their order: its personal-vehicle registration.) */
#include "own.h"
#define FN __attribute__((used, noinline, section(".text.cave")))
#define INLINE static inline __attribute__((always_inline))
#define AT64(b, off) (*(volatile u64 *)((u64)(b) + (off)))
#define AT32(b, off) (*(volatile u32 *)((u64)(b) + (off)))
struct ctx { u64 *args, *ret; int argc, pad; };
struct fn { u32 offset, pad; u64 program; };

/* +0: the native-style entry. +16: where script_call returns to; own.c (the app) writes the data block's address in. */
__asm__(".section .text.cave,\"ax\",@progbits\n"
        "own_entry: jmp own_arm\n.balign 16, 0xcc\n"
        "own_thunk: sub $8, %rsp\n push %rax\n movabs $0x1122334455667788, %rdi\n call own_body\n"
        " mov %rax, 8(%rsp)\n pop %rax\n ret\n.balign 16, 0xcc\n");

/* args: 0  look: a[1] = struct look *, filled in with the script running now
 *       1  arm:  struct own *, script_call, thunk. ret[0]: 0 armed, else ARM_*. The script has to be the one in struct own
 *       2  read: from, to, how many 8-byte words. For the scripts themselves: they're in the part of the memory that
 *                FruitBasket won't read for an app. Only for what a running script has linked: that is sure to be there. */
__attribute__((force_align_arg_pointer)) FN static void own_arm(struct ctx *c) {
    u64 *a = c->args, *r = c->ret, fs, t, *fp = __builtin_frame_address(0), *hit = 0;
    __asm__("movq %%fs:0, %0" : "=r"(fs));
    t = AT64(fs, -0x180);
    r[0] = r[1] = r[2] = 0;
    if (a[0] == 2) {
        volatile u64 *from = (u64 *)a[1], *to = (u64 *)a[2];
        for (u64 i = 0; i < a[3]; i++) to[i] = from[i];
        r[0] = 1; return;
    }
    if (!t) { r[0] = ARM_THREAD; return; }
    if (a[0] == 0) {
        struct look *l = (struct look *)a[1];
        l->thread = t; l->tls = fs; l->instance = AT64(t, 8); l->statics = AT64(t, 0x18); l->root = AT64(t, 0x20);
        l->id = l->instance ? AT32(l->instance, 0x350) : 0;
        return;
    }
    struct own *d = (struct own *)a[1];
    if (AT64(t, 8) != d->instance || AT64(t, 0x20) != d->root) { r[0] = ARM_THREAD; return; }
    if (d->armed) { r[0] = ARM_BUSY; return; }
    for (int i = 0; i < 64; i++) {
        u64 *up = (u64 *)fp[0];
        if ((u64)up <= (u64)fp || (u64)up - (u64)fp > 0x8000 || ((u64)up & 7)) break;
        if (fp[1] == a[2] + 0x121) hit = up;      /* fp is the interpreter's frame, up is script_call's: the outermost counts */
        fp = up;
    }
    if (!hit) { r[0] = ARM_STACK; return; }
    d->orig = hit[1]; d->thread = t; d->done = 0; d->armed = 1;
    hit[1] = a[3];
}

INLINE int is(struct own *d, u64 o, int program, u32 type) {
    return o > 0x10000 && !(o & 7) && (AT64(o, 0) & 0xffffffffffffffull) == AT64(d->program[program], 0x30) + 0x88ull * type;
}
/* The story's vehicle service for this character. Looked up again before every use: script objects move. */
INLINE u64 service(struct own *d) {
    u64 s = AT64(d->services, 0), m;
    if (!is(d, s, P_STORY, 0x41a)) return 0;
    m = AT64(s, 0x58);
    return is(d, m, P_VEHICLES, 0x4d1) && AT32(m, 0x124) == d->who ? m : 0;
}
FN static int run(struct own *d, int program, u32 at, u64 *args, u32 argc, u64 *ret, u32 retc) {
    struct fn f = {at, 0, d->program[program]};
    volatile u8 *state = (volatile u8 *)(d->thread + 0x10);
    if (d->broken) return 0;
    d->last = at; d->calls++;
    *state = 1;
    ((long (*)(u64, struct fn *, u32, u64 *, u64 *, u32))d->script_call)(d->thread, &f, argc, args, ret, retc);
    if (*state != 2) d->broken = 1;
    *state = 2;
    return !d->broken;
}
/* The serial an item of the garage was registered with, when it's this character's and the one in use. */
FN static u32 serial(struct own *d, u64 garage, u64 *id) {
    u64 item = 0, r = 0, v = 0;
    u64 a[4] = {garage, id[0], id[1], (u64)&item};
    if ((!id[0] && !id[1]) || !run(d, P_SHARED, 0x6f19f, a, 4, &r, 1) || !(u32)r || !item) return 0;
    if (!run(d, P_SHARED, 0x2756b9, &item, 1, &v, 1) || !is(d, v, P_NATIVE, 0x972) || AT32(v, 0x10) != d->who) return 0;
    return AT32(v, 0x24) & 1u << 11 ? AT32(v, 0x14) : 0;
}
FN static u32 look(struct own *d) {
    u64 m = service(d), r = 0, garage = 0, list = 0, n = 0;
    if (!m) return OWN_NO_SERVICE;
    u64 a[2] = {m, d->who};
    if (!run(d, P_VEHICLES, 0x2373f9, a, 2, &r, 1)) return OWN_BROKEN;
    d->tracked = (u32)r == 0xffffffff ? 0 : (u32)r;
    if (!(m = service(d))) return OWN_NO_SERVICE;
    u64 b[4] = {m, d->who, (u64)&garage, 0};
    r = 0;
    if (!run(d, P_VEHICLES, 0x4c5b7, b, 4, &r, 1)) return OWN_BROKEN;
    if (!(u32)r || !garage) return OWN_NO_GARAGE;
    d->item[0] = d->item[1] = 0;
    if (!run(d, P_SHARED, 0x6e0bd, &garage, 1, d->item, 2)) return OWN_BROKEN;
    if ((d->in_use = serial(d, garage, d->item))) return OWN_OK;
    if (d->broken) return OWN_BROKEN;
    int known = d->item[0] || d->item[1];          /* after loading a save the last one can be out of date: the whole list */
    u64 e[2] = {garage, (u64)&list};
    r = 0;
    if (!run(d, P_SHARED, 0x612cd5, e, 2, &r, 1) || !list || !run(d, P_LISTS, 0x81050, &list, 1, &n, 1)) return d->broken ? OWN_BROKEN : OWN_NO_GARAGE;
    d->cars = (u32)n;
    for (u32 i = 0; i < (u32)n && i < 128; i++) {
        u64 row[8], f[2] = {list, i};
        for (int k = 0; k < 8; k++) __asm__ volatile("movq $0, %0" : "=m"(row[k]));
        if (!run(d, P_LISTS, 0x810a2, f, 2, row, 8)) return OWN_BROKEN;
        if ((d->in_use = serial(d, garage, row))) { d->item[0] = row[0]; d->item[1] = row[1]; return OWN_OK; }
        if (d->broken) return OWN_BROKEN;
    }
    return known ? OWN_NO_GARAGE : OWN_OK;         /* known, yet not found: don't guess */
}
/* One step, on the story's script thread, right after a script function returned. Returns where script_call had to go. */
FN static u64 own_body(struct own *d) {
    u64 orig = d->orig; u32 saved[4], res = OWN_OK;
    d->calls = 0;
    if (AT32(d->thread, 0x10) << 24 != 2u << 24 || AT64(d->thread, 8) != d->instance || AT64(d->thread, 0x20) != d->root) res = OWN_NOT_AT_REST;
    else if (d->broken) res = OWN_BROKEN;
    else {
        ((void (*)(u32 *, u32))d->heap_enter)(saved, 2);
        if (d->op == OWN_LOOK) res = look(d);
        else {
            u64 m = service(d);
            if (!m) res = OWN_NO_SERVICE;
            else if (d->op == OWN_REGISTER) {
                u64 a[14];
                a[0] = m; a[1] = d->car[0]; a[2] = d->car[1]; a[3] = a[4] = a[5] = 0; a[6] = 1; a[7] = 0; a[8] = a[9] = 1; a[10] = a[11] = a[12] = 0; a[13] = 0x8ddd3e99;
                if (!run(d, P_VEHICLES, 0x3b079c, a, 14, 0, 0)) res = OWN_BROKEN;
            } else {
                u64 a[9];
                a[0] = m; a[1] = d->car[0]; a[2] = d->car[1]; a[3] = 1; a[4] = d->in_use; a[5] = d->item[0]; a[6] = d->item[1]; a[7] = d->tracked; a[8] = d->tracked != 0;
                if (!run(d, P_VEHICLES, 0x3a1a82, a, 9, 0, 0)) res = OWN_BROKEN;
            }
        }
        ((void (*)(u32 *))d->heap_leave)(saved);
    }
    d->result = res; d->armed = 0; d->done = 1;
    return orig;
}
