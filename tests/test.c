// Runs the app against a small stand-in for GTA VI: memory mapped at the game's real addresses, with tiny jumps where
// its functions are. app.c, spawn.c and the cave's real machine code run unchanged. It proves the app's own logic, not
// that the addresses are right: only a console can show that.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdlib.h>
#include "phone_desktop.h"
#include "app_gen.h"
#include "../cave/cave.h"
#include "../tune.h"
#include "../odd.h"

typedef uint64_t u64;
struct ctx { u64 *args, *ret; int argc; };
#define SLOTS 64
#define STRIDE 0x800
static uint8_t *const VEH = (uint8_t *)0x20000000, *const PED = (uint8_t *)0x20100000, *const INFO = (uint8_t *)0x20110000;
static uint32_t *const STATE = (uint32_t *)0x20120000;
static u64 *const POOL = (u64 *)0x20130000;
static uint8_t *const CODE = (uint8_t *)0x20140000;
enum { PLAYER_REF = 0x1000, VEH_REF = 0x2000 };

// ---- the workshop's tables ----
enum { tok_stock_body = 0x1001, tok_stock_wheel, tok_exhaust1, tok_exhaust2, tok_exhaust_other_car, tok_spoiler, tok_wheel_same, tok_wheel_bolts, tok_wheel_offroad,
       tok_disabled, tok_black = 0x2001, tok_red, tok_red2, tok_red_z2, tok_red_z3, tok_red_coat, tok_blue, tok_trim_red };
struct data { uint8_t a[0x2e0]; uint32_t preset; uint8_t b[0x20]; uint32_t n; u64 *list; u64 on[300]; };
_Static_assert(offsetof(struct data, preset) == 0x2e0 && offsetof(struct data, n) == 0x304 && offsetof(struct data, list) == 0x308, "layout");
static struct data *const DATA = (struct data *)0x20800000;
static uint8_t *const RES = (uint8_t *)0x20300000;          // the resource base; entries at any offset from it
static uint32_t res_n = 64;
static uint8_t *res(int n) { uint8_t *p = RES + res_n; res_n += (n + 15) & ~15; assert(res_n < 0x400000); return p; }
static void set(uint8_t *p, int at, u64 v, int n) { memcpy(p + at, &v, n); }
struct table { uint32_t n, off[70000]; uint8_t head[0x20]; } *tab[4];
static uint8_t *entry(int t, u64 vt, uint32_t id, uint8_t *def, int size) {
    uint8_t *e = res(size); set(e, 0, vt, 8); set(e, 0x10, (u64)def, 8); e[0x19] = 1; set(e, 0x1c, id, 4);
    tab[t]->off[tab[t]->n++] = (uint32_t)(e - RES); set(tab[t]->head, 0x14, tab[t]->n, 4); return e;
}
static uint8_t *small_entry[0x3000]; static struct { uint32_t tok; uint8_t *e; } big_entry[12000]; static int nbig;
static uint8_t **slot(uint32_t t) { if (t < 0x3000) return &small_entry[t]; for (int i = 0; i < nbig; i++) if (big_entry[i].tok == t) return &big_entry[i].e; assert(nbig < 12000); big_entry[nbig].tok = t; return &big_entry[nbig++].e; }
static uint8_t *part(uint32_t tok, uint32_t cat, uint32_t label, u64 flags) {
    uint8_t *d = res(0x48); set(d, 0x0c, cat, 4); set(d, 0x10, label, 4); set(d, 0x40, flags, 8);
    return *slot(tok) = entry(0, 0xa515b30, tok, d, 0x78);
}
static void bolted(uint32_t tok, int n) { uint32_t *t = (uint32_t *)res(64); for (int i = 0; i < 8; i++) t[i] = i < n + 1 ? 16 : 3; uint8_t *e = *slot(tok); set(e, 0x48, 8, 4); set(e, 0x50, (u64)t, 8); e[0x71] = 1; }
static void colour(uint32_t tok, uint32_t cat, uint32_t id) {
    uint8_t *e = part(tok, cat, 0, 0), *refs = res(32), *link = res(32), *ref = res(32);
    set(ref, 0, id & 1 ? 0xa514238 : 0xa5141b8, 8); set(ref, 0x10, id, 4); set(link, 0x10, (u64)ref, 8); set(refs, 8, (u64)link, 8); set(e, 0x30, (u64)refs, 8); e[0x70] = 1;
}
static void paint_def(uint32_t id, int r, int g, int b, uint32_t family) { uint8_t *d = res(0x20); d[0x14] = r; d[0x15] = g; d[0x16] = b; set(d, 0x18, family, 4); set(d, 0x1c, 0x5d2e645e, 4); entry(1, 0xa515be0, id, d, 0x20); }
static void kit(u64 model, const uint32_t *t, int n) { uint8_t *d = res(0x30), *l = res(n * 4); memcpy(l, t, n * 4); set(d, 0x20, n, 4); set(d, 0x28, (u64)l, 8); set(entry(2, 0xa516330, 9, d, 0x30), 0x28, model, 8); }
static void fit_token(int car, uint32_t tok) { DATA[car].on[DATA[car].n++] = (u64)*slot(tok); }
static int is_on(int car, uint32_t tok) { for (uint32_t i = 0; i < DATA[car].n; i++) if (DATA[car].on[i] == (u64)*slot(tok)) return 1; return 0; }
#define CAT_WHEELS 0x5fbd8e4d
#define CAT_EXHAUST 0x80116e55
#define CAT_SPOILER 0x8cb81681
#define CAT_BODY 0xd418625e

// ---- the game ----
static int last_in;
static int requests, releases, creates, deletes, loading = 3, refuse, appear = 1, seated = -1, seat_calls, seat_works = 1, traffic, away, pending = -1;
static float want[4]; static u64 want_model;
static void put_vehicle(int i, u64 model, float x, float y) {
    uint8_t *e = VEH + i * STRIDE; int16_t s[2] = {(int16_t)(x / 32), (int16_t)(y / 32)};
    float fx = x - 32 * s[0], fy = y - 32 * s[1]; uint32_t id = 0x40000 | i; u64 info = (u64)(INFO + i * 0x80);
    memset(e, 0, STRIDE); e[0x30] = 2;
    memcpy(e + 0x20, &info, 8); memcpy((void *)(info + 0x60), &model, 8);
    memcpy(e + 0x70, &fx, 4); memcpy(e + 0x74, &fy, 4); memcpy(e + 0x7c, s, 4); memcpy(e + 0x9c, &id, 4);
    memset(DATA + i, 0, sizeof *DATA); DATA[i].preset = 0x77; DATA[i].list = DATA[i].on;
    fit_token(i, tok_stock_body); fit_token(i, tok_stock_wheel); fit_token(i, tok_exhaust1); fit_token(i, tok_black);
    STATE[i] = 0x801ffff;
}
static int free_slot(void) { for (int i = 0; i < SLOTS; i++) if ((STATE[i] & 0x1ffff) != 0x1ffff) return i; assert(0); return -1; }
static void n_player(struct ctx *c) { assert(c->argc == 0); c->ret[0] = PLAYER_REF; c->ret[1] = 7; }
static void n_request(struct ctx *c) { assert(c->argc == 2 && !c->args[1]); requests++; want_model = c->args[0]; }
static void n_release(struct ctx *c) { assert(c->argc == 2 && c->args[0] == want_model); releases++; }
static void n_in(struct ctx *c) {
    assert(c->argc == 3 && c->args[0] == PLAYER_REF && c->args[1] == 7 && c->args[2] < 2);
    if (seated < 0 && c->args[2] && last_in >= 0) { c->ret[0] = VEH_REF + last_in; c->ret[1] = 9; return; }
    c->ret[0] = seated < 0 ? 0 : VEH_REF + seated; c->ret[1] = seated < 0 ? 0 : 9;
}
static void n_seat(struct ctx *c) {
    assert(c->argc == 5 && c->args[0] == PLAYER_REF && c->args[3] == 9 && c->args[4] == (u64)-1);
    seat_calls++; if (seat_works) seated = (int)(c->args[2] - VEH_REF);
}
static int f_create(uint8_t *q, uint8_t *out, int *status) {
    assert(((u64)__builtin_frame_address(0) & 15) == 0);      // the cave keeps the stack aligned
    u64 m; memcpy(&m, q, 8); assert(m == want_model && requests == releases + 1);
    for (int i = 0; i < 96; i++) assert(!out[i]);
    uint32_t v; memcpy(&v, q + 0x1c, 4); assert(v == 0xffffffff);
    float three; memcpy(&three, q + 0x54, 4); assert(three == 3.0f && q[0x3a] == 1 && q[0x45] == 1 && !q[0x3b] && !q[0x44]);
    creates++;
    if (loading-- > 0) { *status = 1; return -1; }
    if (refuse) { *status = 4; return -1; }
    memcpy(want, q + 0x20, 12); memcpy(want + 3, q + 0x30, 4);
    if (traffic) put_vehicle(free_slot(), m, 900, 900);        // the same model, far away, at the same moment
    pending = appear; *status = 5; return 17;
}
static void f_ref(uint8_t *e, u64 *ref, int two) { assert(two == 2); ref[0] = VEH_REF + (e - VEH) / STRIDE; ref[1] = 9; }
static uint8_t *f_entity(u64 *ref) {
    if (ref[1] != 9) return NULL;
    int i = (int)(ref[0] - VEH_REF); assert(i >= 0 && i < SLOTS);
    return (STATE[i] & 0x1ffff) == 0x1ffff ? VEH + i * STRIDE : NULL;
}
static void f_delete(uint8_t *e) { deletes++; STATE[(e - VEH) / STRIDE] = 0; }

static int car_of(struct ctx *c) { assert(c->args[1] == 9); int i = (int)(c->args[0] - VEH_REF); assert(i >= 0 && i < SLOTS && (STATE[i] & 0x1ffff) == 0x1ffff); return i; }
static int stubborn, fits_n, offs_n, repairs, washes, text_loads, paint_hidden;
static void n_fit(struct ctx *c) {
    int i = car_of(c); uint32_t t = (uint32_t)c->args[2]; assert(c->argc == 3 && *slot(t)); fits_n++;
    if (t == (uint32_t)stubborn) return;
    uint32_t cat; memcpy(&cat, *(uint8_t **)(*slot(t) + 0x10) + 0x0c, 4);
    if (t >= 0x2000 && t < 0x3000) {      // paint goes over the paint that was there
        if (paint_hidden) return;
        for (uint32_t k = 0; k < DATA[i].n; k++) { uint32_t o; memcpy(&o, *(uint8_t **)((uint8_t *)DATA[i].on[k] + 0x10) + 0x0c, 4); if (o == cat) { DATA[i].on[k] = (u64)*slot(t); return; } }
    }
    fit_token(i, t);
}
static void n_off(struct ctx *c) { int i = car_of(c); offs_n++; assert(is_on(i, (uint32_t)c->args[2])); for (uint32_t k = 0; k < DATA[i].n; k++) if (DATA[i].on[k] == (u64)*slot((uint32_t)c->args[2])) { DATA[i].on[k] = DATA[i].on[--DATA[i].n]; return; } }
static int owns, own_true, styles_put;
static void n_own(struct ctx *c) { assert(c->argc == 3 && c->args[2] < 2); car_of(c); owns++; own_true += (int)c->args[2]; }
static int shield = -1;
static void n_shield(struct ctx *c) { assert(c->argc == 3 && c->args[2] < 2); car_of(c); shield = (int)c->args[2]; }
static void n_style(struct ctx *c) { assert(c->argc == 3 && c->args[2] == 9); car_of(c); styles_put++; }
static void n_repair(struct ctx *c) { assert(c->argc == 2); car_of(c); repairs++; }
static void n_wash(struct ctx *c) { assert(c->argc == 2); car_of(c); washes++; }
static void n_text_ready(struct ctx *c) { assert(c->args[0] == 0x990cafbc); c->ret[0] = text_loads > 0; }
static void n_text_load(struct ctx *c) { assert(c->args[0] == 0x990cafbc); text_loads++; }
static u64 f_data(uint32_t handle) { return (u64)&DATA[handle & 0x1ffff]; }
static const char *f_label(u64 *lang, uint32_t label) { assert(*lang == 0xffffffff00000000ull); return label == 0x501 ? "Uitlaat <b>Sport</b> ~r~XL" : label == 0x502 ? "Een heel lange naam voor een onderdeel van dit \xc3\xa9\xc3\xa9n" : NULL; }

static void map(u64 at, size_t n) {      // page by page: two functions can share one
    for (u64 p = at & ~0xfffull; p < at + n; p += 0x1000) mmap((void *)p, 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
}
static void function(u64 at, void *fn) {   // push rbp; mov rbp, rsp; pop rbp; mov rax, fn; jmp rax
    uint8_t b[] = {0x55, 0x48, 0x89, 0xe5, 0x5d, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
    memcpy(b + 7, &fn, 8); map(at, 0x100); memcpy((void *)at, b, sizeof b);
}
#define PLAYER_ID 0x707c1d0ull
#define PLAYER_PTR 0xe0dbcb0ull
static uint32_t lacks(void) {      // a part only Lowrider Boomazoom has: this game has never heard of it
    for (int k = ODD[2].first; k < ODD[2].first + ODD[2].parts; k++) { int n = 0; for (unsigned i = 0; i < sizeof ODD_PARTS / 4; i++) n += ODD_PARTS[i] == ODD_PARTS[k]; if (n == 1) return ODD_PARTS[k]; }
    abort();
}
static int by_token(const void *a, const void *b) { uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return (x > y) - (x < y); }
static void game(void) {
    function(PLAYER_ID, n_player); function(0x70d1e10, n_request); function(0x70d6590, n_release); function(0x6eeeb50, n_in);
    function(0x6eed140, n_seat); function(0x71dd370, f_create); function(0xc962f0, f_ref); function(0xaccc70, f_entity); function(0x2cca6b0, f_delete);
    map((u64)VEH, 0x200000); map(PLAYER_PTR, 0x1000); map(0xdc27180, 0x1000);
    *(u64 *)PLAYER_PTR = (u64)PED; *(u64 *)0xdc27180 = (u64)POOL;
    POOL[0] = (u64)VEH; POOL[1] = STRIDE | (u64)SLOTS << 32; POOL[4] = (u64)STATE;
    float f[2] = {1, 0}, p[3] = {4, 8, 20}; int16_t s[2] = {-3, 5};       // at -92, 168, 20, facing east
    PED[0x30] = 3; memcpy(PED + 0x50, f, 8); memcpy(PED + 0x70, p, 12); memcpy(PED + 0x7c, s, 4);
    function(0x7193a60, n_fit); function(0x71a0790, n_off); function(0x7195430, n_repair); function(0x7191510, n_wash);
    static const u64 own[] = {0x6f521d0, 0x719ae40, 0x71beb60, 0x7195290, 0x71a3fa0, 0x71c2f80, 0x71b7530, 0x71c1dc0, 0x71c8820, 0x71a3c20, 0x71bd0e0, 0x71bd200, 0x71c71d0, 0x71bebc0};
    for (int i = 0; i < 14; i++) function(own[i], n_own);
    function(0x6f63a70, n_shield); function(0x71b2df0, n_style); function(0x7110690, n_text_ready); function(0x71104a0, n_text_load); function(0xa9cb50, f_data); function(0x3d1dc90, f_label);
    map((u64)DATA, 0x40000); map((u64)RES, 0x400000); map(0xea7dac0, 8); *(u64 *)0xea7dac0 = (u64)RES;
    static const u64 at[4] = {0xd065280, 0xd065210, 0xd065208, 0xe0ecdd8};
    for (int i = 0; i < 4; i++) { tab[i] = (struct table *)res(i ? 4096 : (int)sizeof(struct table)); set(tab[i]->head, 0x18, (u64)tab[i]->off, 8); map(at[i], 8); *(u64 *)at[i] = (u64)tab[i]->head; }
    part(tok_stock_body, CAT_BODY, 0, 0); part(tok_stock_wheel, CAT_WHEELS, 0, 4); part(tok_exhaust1, CAT_EXHAUST, 0x601, 0); part(tok_exhaust2, CAT_EXHAUST, 0x602, 0);
    part(tok_exhaust_other_car, CAT_EXHAUST, 0, 0); part(tok_spoiler, CAT_SPOILER, 0x603, 0); part(tok_wheel_same, CAT_WHEELS, 0, 4); part(tok_wheel_bolts, CAT_WHEELS, 0, 4); part(tok_wheel_offroad, CAT_WHEELS, 0, 0x40);
    part(tok_disabled, CAT_EXHAUST, 0, 0)[0x19] = 0;
    bolted(tok_stock_wheel, 5); bolted(tok_wheel_same, 5); bolted(tok_wheel_bolts, 4); bolted(tok_wheel_offroad, 5);
    colour(tok_black, 0xfdb508cb, 7); colour(tok_red, 0xfdb508cb, 8); colour(tok_red2, 0xfdb508cb, 9); colour(tok_red_z2, 0x96853611, 8); colour(tok_red_z3, 0x5a3d8325, 8);
    colour(tok_red_coat, 0xace68306, 8); colour(tok_blue, 0xfdb508cb, 10); colour(tok_trim_red, 0xe2a9482f, 8);
    paint_def(7, 5, 5, 5, 0x2a13d29a); paint_def(8, 168, 28, 34, 0x9872324c); paint_def(9, 60, 10, 14, 0x9872324c); paint_def(10, 20, 40, 200, 0x8a5573ea);
    static const uint32_t all[] = {tok_exhaust1, tok_exhaust2, tok_disabled}, more[] = {tok_spoiler, tok_stock_wheel, tok_stock_body}, other[] = {tok_exhaust_other_car};
    kit(ODD[0].hash, all, 3); kit(ODD[0].hash, more, 3); kit(ODD[1].hash, other, 1);
    // like the real one: tens of thousands of other parts, all sorted by token, with gaps
    { uint8_t *junk = res(0x78), *d = res(0x48); set(junk, 0, 0xa515b30, 8); set(junk, 0x10, (u64)d, 8); junk[0x19] = 1; set(junk, 0x1c, 0x4000, 4); set(d, 0x0c, 0x1234, 4);
      for (uint32_t i = tab[0]->n; i < 60000; i++) tab[0]->off[i] = (uint32_t)(junk - RES);
      tab[0]->n = 60000;
      // and every part of the one-off versions
      static uint32_t own[sizeof ODD_PARTS / 4]; int n = sizeof ODD_PARTS / 4; uint32_t LACKS = lacks(); memcpy(own, ODD_PARTS, sizeof own); qsort(own, n, 4, by_token);
      for (int i = 0; i < n; i++) if (!i || own[i] != own[i - 1]) { if (own[i] == LACKS) continue; assert(own[i] > 0x4000); part(own[i], 0x50000 + i, 0, 0); }
      set(tab[0]->head, 0x14, tab[0]->n, 4); }
    // labels: 0x601 has a text, 0x602 a long one, 0x603 none
    uint8_t *reg = res(0x120), *rows = res(3 * 0x30); set(reg, 0x110, (u64)rows, 8); set(reg, 0x118, 3, 2); map(0xe0edb10, 8); *(u64 *)0xe0edb10 = (u64)reg;
    for (int i = 0; i < 3; i++) { uint8_t *x = res(2 * 0x18), *v = res(4); set(rows, i * 0x30, 0x601 + i, 4); set(rows, i * 0x30 + 0x10, (u64)x, 8); set(rows, i * 0x30 + 0x18, i < 2 ? 2 : 0, 2);
        set(v, 0, 0x501 + i, 4); set(x, 0x18, 0x73186832, 4); set(x, 0x18 + 8, (u64)v, 8); set(x, 0x18 + 0x10, 1, 2); }
    put_vehicle(0, ODD[0].hash, -90, 168);                          // parked right here before anything is ordered
}

// ---- the SDK's console side ----
static long reads, natives, any_time; static volatile int hold; static int crawl; int __real_usleep(unsigned us); static int code_ok = 1, reads_ok = 1; static __thread int on_main; static volatile long extra_us;
static int g_read(uint64_t at, void *buf, uint32_t n) { if (!reads_ok) return PHONE_GAME_FAULT; reads += 1 + n / 4096; memcpy(buf, (void *)at, n); return PHONE_GAME_OK; }
static int g_write(uint64_t at, const void *buf, uint32_t n) { assert(at >= 0x20150000 && at + n <= 0x20154000); memcpy((void *)at, buf, n); return PHONE_GAME_OK; }
static int g_native(uint64_t fn, const uint64_t *args, int argc, uint64_t ret[3], unsigned flags) {
    u64 a[16] = {0}, r[4] = {0, 0, 0, 0x5afe}; assert(argc <= 16 && !on_main);
    if (flags & PHONE_NATIVE_ANY_TIME) any_time++;
    else if (away) return PHONE_NATIVE_TIMEOUT;
    natives++;
    while (hold && args && argc == 7) { __sync_bool_compare_and_swap(&hold, 1, 2); __real_usleep(500); }
    if (crawl && args && args[0] == 6) __sync_fetch_and_add(&extra_us, 30000000);
    if (args) memcpy(a, args, argc * 8);
    struct { struct ctx c; u64 room[8]; } c = {{a, r, argc}, {0}};
    ((void (*)(struct ctx *))fn)(&c.c);
    assert(r[3] == 0x5afe); memcpy(ret, r, 24);
    if (pending > 0 && --pending == 0) put_vehicle(free_slot(), want_model, want[0], want[1]);
    return PHONE_NATIVE_OK;
}
uint64_t __wrap_phone_code_alloc(const char *tag, uint32_t len, uint64_t near) { return code_ok ? (u64)CODE : 0; }
int __wrap_phone_code_status(void) { return code_ok ? PH_CODE_OK : PH_CODE_NOPOOL; }
int __wrap_phone_code_write(const char *tag, uint32_t off, const void *b, uint32_t n, const void *old) { assert(n == sizeof CAVE && strlen(tag) < 32); memcpy(CODE + off, b, n); return PH_CODE_OK; }
uint64_t __wrap_phone_sym(const char *n) { return !strcmp(n, "PLAYER_PED_ID") ? PLAYER_ID : !strcmp(n, "PLAYER_PED_PTR") ? PLAYER_PTR : 0; }
uint64_t __wrap_phone_data_alloc(const char *tag, uint32_t len) { assert(len == 0x4000); return 0x20150000; }
int __wrap_phone_syms_ready(void) { return 1; }
double __real_phone_now(void);
double __wrap_phone_now(void) { return __real_phone_now() + (on_main ? 0 : extra_us / 1e6); }
int __real_usleep(unsigned us);
int __wrap_usleep(unsigned us) {      // the worker's waits pass at once; a vehicle on its way turns up meanwhile
    if (!on_main) { __sync_fetch_and_add(&extra_us, us); if (pending > 0 && --pending == 0) put_vehicle(free_slot(), want_model, want[0], want[1]); }
    return __real_usleep(on_main ? us : 20);
}

// ---- the tests ----
static const struct desktop_screen *S; static int quiet;
static void settle(void) { assert(!desktop_wait_jobs(5000)); desktop_advance(500); desktop_advance(500); assert(requests == releases); }
static int says(const char *t) { if (quiet) return strstr(S->texts[TXT_STATUS], t) != NULL; if (strstr(S->texts[TXT_STATUS], t)) return 1; printf("status: \"%s\", wanted \"%s\"\n", S->texts[TXT_STATUS], t); return 0; }
static int near(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }
static int row_of(const char *t) { for (int i = 0; i < S->row_count; i++) if (!strcmp(S->rows[i].title, t)) return i; return -1; }
// Presses go through the list only, as on the phone: row by its title.
static void pick(const char *t) { desktop_advance(500); int r = row_of(t); if (r < 0) printf("no row \"%s\"\n", t); assert(r >= 0); desktop_event(PHONE_EV_ROW_FOCUS(r)); desktop_event(PHONE_EV_ROW(r)); }
static void up(void) { desktop_advance(700); desktop_event(PHONE_EV_PAGE(0)); desktop_advance(500); }
static void home(void) { while (S->page) up(); assert(!strcmp(S->texts[TXT_TITLE], "What shall it be?")); }
static void list(const char *t) { home(); pick(t); desktop_advance(500); assert(S->page == 1 && S->row_focus == 0); }
static const char *under(const char *t) { int r = row_of(t); assert(r >= 0); return S->rows[r].subtitle; }
static int has(const char *t, const char *u) { if (strstr(under(t), u)) return 1; printf("under %s: \"%s\", wanted \"%s\"\n", t, under(t), u); return 0; }
static int cars(void) { int n = 0; for (int i = 0; i < SLOTS; i++) n += (STATE[i] & 0x1ffff) == 0x1ffff; return n; }
static int newest(void) { int k = -1; for (int i = 0; i < SLOTS; i++) if ((STATE[i] & 0x1ffff) == 0x1ffff) { u64 m; memcpy(&m, (void *)(INFO + i * 0x80 + 0x60), 8); if (m == want_model && i) k = i; } return k; }
static void run_try(void) { for (int k = 0; k < 4000 && (row_of("Stop") >= 0 || row_of("Stopping after this one") >= 0); k++) { desktop_wait_jobs(5000); desktop_advance(500); } }

int main(void) {
    remove("seen.txt"); last_in = -1;
    on_main = 1; setvbuf(stdout, NULL, _IONBF, 0); game();
    desktop_start(); S = desktop_screen();
    desktop_caps(PH_CAP_EXT | PH_CAP_ROWS | PH_CAP_SHOWN | PH_CAP_NATIVE); desktop_phone(1, 1, 1);
    phone_pref_set_text("again", ""); phone_pref_set_text("busy", ""); phone_pref_set_int("get_in", 0); phone_pref_set_int("replace", 1);
    assert(!APP_NEVENTS);

    // without the game, on another version, with an old FruitBasket: nothing is touched and nothing is noted
    list("Golf carts"); assert(S->row_count == GROUPS[1].count);
    pick("Donk Caddy"); settle(); assert(says("story mode") && !requests);
    desktop_game(1, "01.002.002"); pick("Donk Caddy"); settle(); assert(says("01.002.001") && !requests);
    desktop_game_calls((struct desktop_game_calls){g_read, g_write, g_native}); desktop_game(2, "01.002.001");
    code_ok = 0; pick("Donk Caddy"); settle(); assert(says("Update FruitBasket") && !requests); code_ok = 1;
    assert(!strcmp(under("Donk Caddy"), "Lifted, on huge wheels"));

    // a plain one, 6 m ahead
    int c0 = cars();
    list("Scooters and a wheelchair"); pick("Boomazoom"); assert(says("Bringing Boomazoom")); settle();
    assert(says("Boomazoom is just ahead") && want_model == ODD[0].hash && near(want[0], -86) && near(want[1], 168) && has("Boomazoom", "Works. A plain") && cars() == c0 + 1);
    // a one-off version: every part goes on, and the plain one is gone
    loading = 0; pick("Donk Boomazoom"); settle(); assert(says("just ahead") && cars() == c0 + 1);
    { int v = newest(); assert(v > 0); for (int k = 0; k < ODD[1].parts; k++) assert(is_on(v, ODD_PARTS[ODD[1].first + k])); }
    pick("Lowrider Boomazoom"); settle(); assert(says("not every part") && has("Lowrider Boomazoom", "Works, not every part"));
    // seats: never in a wheelchair, and one the player sits in stays
    home(); pick("Get in right away"); desktop_advance(500); assert(has("Get in right away", "On"));
    list("Scooters and a wheelchair"); pick("Wheelchair"); settle(); assert(!seat_calls && says("just ahead") && near(want[0], -78));
    pick("Boomazoom"); settle(); assert(says("Have fun") && seat_calls == 1 && seated > 0);
    int d = deletes; pick("Donk Boomazoom"); settle(); assert(deletes == d); seated = -1;
    home(); pick("Get in right away"); desktop_advance(500);
    pick("The same again"); settle(); assert(says("Donk Boomazoom"));
    home(); pick("Take the last one away"); settle(); assert(says("Taken away")); pick("Take the last one away"); settle(); assert(says("nothing to take"));

    // things that go wrong are noted; but not over one that has worked
    list("Donks and lowriders");
    refuse = 1; pick("Charred Toros"); settle(); assert(says("refused Charred Toros") && has("Charred Toros", "The game refused it")); 
    list("Scooters and a wheelchair"); pick("Boomazoom"); settle(); assert(says("refused") && has("Boomazoom", "Works. ")); refuse = 0;
    list("Donks and lowriders");
    loading = 1 << 30; pick("Pink Gin Tulip"); settle(); assert(has("Pink Gin Tulip", "Didn't load")); loading = 0;
    appear = 0; pick("Blue Silk Walton"); settle(); assert(has("Blue Silk Walton", "Didn't turn up")); appear = 1;
    away = 1; pick("Sunrise Emperor"); assert(!desktop_wait_jobs(5000)); desktop_advance(500); assert(says("Keep the phone out") && !strstr(under("Sunrise Emperor"), "Didn't")); away = 0; requests = releases;
    pick("Charred Toros"); settle(); assert(has("Charred Toros", "Works. "));

    // favorites and search
    desktop_advance(500); desktop_event(PHONE_EV_ROW_LEFT(row_of("Charred Toros"))); desktop_advance(500); assert(says("is a favorite") && has("Charred Toros", "Favorite. Works. "));
    list("Favorites"); assert(S->row_count == 1 && row_of("Charred Toros") == 0);

    // surprise: only ones that haven't been here and haven't failed
    for (int k = 0; k < 12; k++) { home(); pick("Surprise me"); settle(); assert(says("just ahead") || says("not every")); assert(!strstr(S->texts[TXT_STATUS], "Pink Gin") && !strstr(S->texts[TXT_STATUS], "Blue Silk")); }

    // try them out, stop halfway, go on, all of them
    c0 = cars();
    home(); pick("What works on this console"); desktop_advance(500); pick("Try the ones not tried yet"); desktop_advance(500); assert(row_of("Stop") == 0);
    for (int k = 0; k < 40; k++) { desktop_wait_jobs(5000); desktop_advance(500); }
    { int r = requests; pick("Didn't work"); desktop_advance(500); assert(S->row_count == 2); pick("Pink Gin Tulip"); assert(says("Stop that first") || says("works") || says("Bringing")); (void)r; home(); pick("What works on this console"); desktop_advance(500); }
    pick("Stop"); run_try(); assert(row_of("Stop") < 0 && says("Stopped. "));
    pick("Try the ones not tried yet"); desktop_advance(500); run_try(); assert(says("Done. "));
    { char w[32]; snprintf(w, sizeof w, "%d of %d", NODD - 2, NODD); assert(!strcmp(under("Works"), w)); }
    assert(cars() <= c0 + 1);      // they went away again
    pick("Try all of them again"); desktop_advance(500); run_try(); { char w[40]; snprintf(w, sizeof w, "%d tried, %d worked", NODD, NODD); assert(says(w)); }
    // sitting in the last one: it doesn't pile up cars, it stops
    seated = newest(); c0 = cars(); pick("Try all of them again"); desktop_advance(500); run_try(); assert(says("Get out of it first") && cars() == c0); seated = -1;

    // the game goes down during one: noted, and left out of Surprise me
    list("Art on wheels"); hold = 1; pick("Anime Akane"); for (int k = 0; k < 4000 && hold != 2; k++) __real_usleep(500);
    assert(hold == 2); desktop_game(5, "01.002.001"); hold = 0; desktop_wait_jobs(5000); desktop_advance(500);
    assert(says("The game stopped during Anime Akane") && has("Anime Akane", "Never finished"));
    // it's all in the file
    { FILE *f = fopen("seen.txt", "r"); char l[96]; int n = 0, akane = 0, toros = 0; while (fgets(l, sizeof l, f)) { n++; akane |= !strcmp(l, "6 0 Anime Akane\n"); toros |= !strcmp(l, "1 1 Charred Toros\n"); } fclose(f); assert(n == NODD && akane && toros); }
    home(); pick("What works on this console"); desktop_advance(500); pick("Forget these results"); desktop_advance(500); pick("Press again to forget it"); desktop_advance(500); assert(!strncmp(under("Works"), "0 of", 4));
    list("Favorites"); assert(S->row_count == 1);
    for (int g = 0; g < NGROUPS_ODD; g++) { list(GROUPS[g].name); assert(S->row_count == GROUPS[g].count && S->row_count <= 24); }
    // making it your own: this stand-in has no script engine, so the check stops there and there's nothing to press (own_test.c has one)
    home(); pick("Make it your own"); desktop_advance(500); assert(S->row_count >= 1 && row_of("Register the one you're in") < 0);
    map(0x164c000, 0x5000); pick("Check first"); assert(!desktop_wait_jobs(5000)); desktop_advance(500); assert(says("It can't be done here") && has("The game's script engine", "Not the code") && row_of("Register the one you're in") < 0);
    desktop_advance(500); pick("Write down how a garage does it"); assert(!desktop_wait_jobs(5000)); desktop_advance(500); assert(says("Couldn't start or write") && row_of("Write down how a garage does it") == 0);
    home(); pick("Credits"); desktop_advance(500); assert(!strcmp(S->rows[0].title, "Based on Save Garage by NotHGM"));
    printf("ok: %d vehicles, %d deliveries\n", NODD, creates);
    return 0;
}
