// Registering a vehicle as Jason's or Lucia's own. First everything is only read and compared: the script engine, the
// story's scripts and its vehicle service have to be exactly what the registration was worked out on (the Xbox version
// 1.0.2.1, the same scripts as 01.002.001 as far as this can tell). One thing different: nothing is called.
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "phone.h"
#include "proto.h"
#include "game.h"
#include "own_in.h"
#include "cave/own.h"
#include "cave/own_code.h"

#define N_DECOR_GET_INT 0x6f22b90ull       // (entity, name) -> int
#define N_WHO           0x707c8d0ull       // (player) -> their character
#define JASON 0x072b3ff4u
#define LUCIA 0xd058819fu
#define DECOR_SERIAL 0x45eebd7du           // on a registered vehicle: its serial
#define STORY_CODE 0x9d2547u               // how long the shared script is in the version this was worked out on

const uint32_t NAMES[NPROGRAMS] = {0x08d17348, 0xc3607fd5, 0x0e8e47d1, 0xb6cb0ceb, 0x48391b87};
static struct { int pid, checked; uint64_t code, data, thread, tls; struct own o; } g;

static int rd64(uint64_t at, uint64_t *v) { return !at || (at & 7) || rd(at, v, 8); }
static int rd32(uint64_t at, uint32_t *v) { return !at || (at & 3) || rd(at, v, 4); }
static void line(struct own_job *j, const char *what, const char *found) {
    if (j->lines < OWN_LINES) { snprintf(j->line[j->lines][0], 64, "%s", what); snprintf(j->line[j->lines++][1], 64, "%s", found); }
    phone_log("own: %s: %s", what, found);
}
static const char *who_is(uint32_t w) { return w == JASON ? "Jason" : w == LUCIA ? "Lucia" : NULL; }

// The code at `at` is `want`; "?" is a byte that may differ.
static int code_is(uint64_t at, const char *want) {
    uint8_t b[80]; int n = 0;
    if (rd(at, b, sizeof b)) return 0;
    for (const char *s = want; *s; n++) {
        if (*s == '?') s++;
        else { unsigned v; if (sscanf(s, "%2x", &v) != 1 || v != b[n]) return 0; s += 2; }
        while (*s == ' ') s++;
    }
    return 1;
}
static int engine_ok(void) {
    return code_is(F_SCRIPT_CALL, "55 48 89 E5 41 57 41 56 41 55 41 54 53 48 83 EC 18 49 89 F4 64 48 8B 34 25 00 00 00 00 48 8B 47 08 48 89 FB 80 BE ? ? ? ? 00 44 8B B8")
        && code_is(F_SCRIPT_CALL + 0x10c, "4D 8B B4 24 80 FE FF FF 49 89 9C 24 80 FE FF FF E8")
        && code_is(F_HEAP_ENTER, "55 48 89 E5 41 57 41 56 41 55 41 54 53 48 83 EC 28 4C 8B 2D ? ? ? ? 48 83 3D ? ? ? ? 00 89 F3 49 89 FC 49 8B 45 00 48 89 45 D0 74 2B")
        && code_is(F_HEAP_LEAVE, "55 48 89 E5 41 57 41 56 41 55 41 54 53 48 83 EC 18 48 8B 05 ? ? ? ? 48 83 3D ? ? ? ? 00 48 89 FB 48 8B 00 48 89 45 D0 44 8B 37");
}

// ---- finding the story ----
struct import { uint64_t program; uint32_t name, statics; };
static int import_of(uint64_t root, uint32_t name, struct import *out) {
    uint32_t n; uint64_t t; static struct { uint64_t program; uint32_t name, statics, first, types; } e[512];
    if (rd32(root + 0x144, &n) || !n || n > 512 || rd64(root + 0x148, &t) || !t || rd(t, e, n * 24)) return -1;
    for (uint32_t i = 0; i < n; i++) if (e[i].name == name) { out->program = e[i].program; out->name = name; out->statics = e[i].statics; return 0; }
    return -1;
}
static int is_type(uint64_t object, int program, uint32_t type) {
    uint64_t h, t; return !rd64(object, &h) && !rd64(g.o.program[program] + 0x30, &t) && (h & 0xffffffffffffffull) == t + 0x88ull * type;
}
// A script's functions follow each other, and each ends in a return: only a few different codes can stand right before one.
static int starts_ok(int *good, int *all) {
    static const struct { int program; uint32_t at; } f[] = {{P_SHARED, 0x6f19f}, {P_SHARED, 0x2756b9}, {P_SHARED, 0x6e0bd}, {P_SHARED, 0x612cd5}, {P_LISTS, 0x81050},
        {P_LISTS, 0x810a2}, {P_VEHICLES, 0x4c5b7}, {P_VEHICLES, 0x2373f9}, {P_VEHICLES, 0x3a1a82}, {P_VEHICLES, 0x3b079c}};
    uint16_t v[10]; int n = sizeof f / sizeof *f, used[10] = {0}; *good = 0; *all = n;
    for (int i = 0; i < n; i++) {
        uint64_t code; uint32_t len;
        if (rd64(g.o.program[f[i].program] + 0xe8, &code) || !code || rd32(g.o.program[f[i].program] + 0xf8, &len) || f[i].at + 16 > len || rd(code + f[i].at - 2, &v[i], 2)) return 0;
        phone_log("own: %08x+%x after %04x", NAMES[f[i].program], f[i].at, v[i]);
    }
    for (int kinds = 0; kinds < 3; kinds++) {     // how many of them the three most common codes cover
        int best = 0; uint16_t which = 0;
        for (int i = 0; i < n; i++) if (!used[i]) { int c = 0; for (int k = 0; k < n; k++) c += !used[k] && v[k] == v[i]; if (c > best) { best = c; which = v[i]; } }
        if (best < 2 && kinds) break;
        for (int i = 0; i < n; i++) if (!used[i] && v[i] == which) { used[i] = 1; (*good)++; }
    }
    return *good >= n - 2;
}
static int native(const char *what, uint64_t fn, const uint64_t *a, int n, uint64_t r[3], uint32_t script, int wait) {
    r[0] = r[1] = r[2] = 0;
    int st = phone_native(fn, a, n, r, PHONE_NATIVE_ANY_TIME | PHONE_NATIVE_WAIT(wait) | PHONE_NATIVE_SCRIPT(script));
    if (st) phone_log("own: %s: call failed (%d)", what, st);
    return st;
}
static enum own_code call_code(int st) { enum spawn_code c = call_error(st); return c == SP_HOST ? OC_HOST : c == SP_WRONG_GAME ? OC_WRONG_GAME : c == SP_AWAY ? OC_AWAY : OC_NOT_READY; }

// ---- which script is the story's ----
// The game keeps its script instances in the thread's TLS block. They're found there by what they are: an object of the
// same class as the one running now, with a script thread that points back at it.
struct cand g_cand[NCAND]; int g_ncand;
static struct { int pid, n; uint64_t thread[8], tls[8]; } g_learnt;
void own_learn(uint64_t thread, uint64_t tls) {
    if (g_learnt.pid != g_pid) { memset(&g_learnt, 0, sizeof g_learnt); g_learnt.pid = g_pid; }
    for (int i = 0; i < g_learnt.n; i++) if (g_learnt.thread[i] == thread) return;
    if (thread && g_learnt.n < 8) { g_learnt.thread[g_learnt.n] = thread; g_learnt.tls[g_learnt.n++] = tls; }
}
uint32_t name_of(uint64_t program) {     // 0: no script program there
    uint32_t n; uint16_t v; return !program || (program & 7) || rd(program + 0x18, &v, 2) || v != 111 || rd32(program + 0x10, &n) ? 0 : n;
}
int all_loaded(uint64_t *out, int max) {
    uint32_t n, stride; uint64_t at, bits; static uint8_t map[0x4000], row[0x4000]; int found = 0;
    if (rd32(D_SCRIPTS + 0x10, &n) || rd64(D_SCRIPTS + 0x38, &at) || rd32(D_SCRIPTS + 0x40, &stride) || rd64(D_SCRIPTS + 0x58, &bits) || !at || !bits) return 0;
    if (!n || n > sizeof map * 8 || stride < 8 || stride > 0x400 || rd(bits, map, (n + 7) / 8)) return 0;
    uint32_t per = sizeof row / stride;
    for (uint32_t i = 0; i < n; i += per) {
        uint32_t k = n - i < per ? n - i : per;
        if (rd(at + (uint64_t)i * stride, row, k * stride)) continue;
        for (uint32_t x = 0; x < k; x++) if (map[(i + x) >> 3] >> ((i + x) & 7) & 1) { uint64_t p; memcpy(&p, row + x * stride, 8); if (found < max && name_of(p)) out[found++] = p; }
    }
    return found;
}
uint64_t loaded(uint32_t name) {
    static uint64_t p[4096]; int n = all_loaded(p, 4096);
    for (int i = 0; i < n; i++) if (name_of(p[i]) == name) return p[i];
    return 0;
}
static uint64_t program_of(uint64_t root, uint32_t name) {      // among its imports, theirs, or what's loaded
    static struct { uint64_t program; uint32_t name, statics, first, types; } e[512]; struct import im; uint32_t n; uint64_t t;
    if (!import_of(root, name, &im) && im.program) return im.program;
    if (!rd32(root + 0x144, &n) && n && n <= 512 && !rd64(root + 0x148, &t) && t && !rd(t, e, n * 24))
        for (uint32_t i = 0; i < n; i++) if (e[i].program && e[i].program != root && !import_of(e[i].program, name, &im) && im.program) return im.program;
    return loaded(name);
}
static void candidate(uint64_t thread, uint64_t tls) {
    if (g_ncand == NCAND) return;
    for (int i = 0; i < g_ncand; i++) if (g_cand[i].thread == thread) return;
    uint64_t root = 0; uint32_t name = 0, n = 0; struct import im; int has = 0;
    if (rd64(thread + 0x20, &root) || !(name = name_of(root))) return;
    rd32(root + 0x144, &n);
    for (int p = 0; p < NPROGRAMS; p++) has |= (name == NAMES[p] || !import_of(root, NAMES[p], &im)) << p;
    phone_log("own: script %08x, %u imports, has %02x, thread %#llx", name, n, has, (unsigned long long)thread);
    g_cand[g_ncand].thread = thread; g_cand[g_ncand].tls = tls; g_cand[g_ncand].root = root; g_cand[g_ncand].name = name; g_cand[g_ncand].imports = (int)n; g_cand[g_ncand].step = 0; g_cand[g_ncand++].has = has;
}
static void look_around(uint64_t thread, uint64_t tls) {
    static uint64_t block[0x1000 / 8], in[0x80]; uint64_t own, vt; int at = -1;
    candidate(thread, tls);
    if (rd64(thread + 8, &own) || !own || rd64(own, &vt) || rd(own, in, sizeof in)) return;
    for (int i = 0x300 / 8; i < 0x80; i++) if (in[i] == thread) { at = i * 8; break; }
    int found = 0;
    for (int page = 1; page <= 32; page++) {
        if (rd((tls & ~0xfffull) - 0x1000ull * (page - 1), block, page == 1 ? (uint32_t)(tls & 0xff8) + 8 : 0x1000)) { if (page > 1) break; else continue; }
        int n = page == 1 ? (int)((tls & 0xff8) / 8) : 0x1000 / 8;
        for (int i = 0; i < n; i++) {
            uint64_t p = block[i], v, t = 0, back;
            if (p < 0x10000 || (p & 7) || p >> 47 || rd64(p, &v) || v != vt) continue;
            if (at >= 0 ? rd64(p + at, &t) || !t || rd64(t + 8, &back) || back != p : 1) continue;
            found++; candidate(t, tls);
        }
    }
    phone_log("own: thread %#llx: its instance keeps it at %#x, %d in its TLS block", (unsigned long long)tls, at, found);
}
static int service_of(int i, uint32_t *who) {       // sets up g.o for this script; 1 when its vehicle service is there
    uint64_t statics, s, m; struct import im; g_cand[i].step = 1;
    if (import_of(g_cand[i].root, NAMES[P_SHARED], &im) || rd64(g_cand[i].thread + 0x18, &statics) || !statics) return 0;
    g_cand[i].step = 2;
    for (int p = 0; p < NPROGRAMS; p++) if (!(g.o.program[p] = program_of(g_cand[i].root, NAMES[p]))) { phone_log("own: %08x: no %08x", g_cand[i].name, NAMES[p]); return 0; }
    g.o.services = statics + im.statics + 0x4868; g.thread = g_cand[i].thread; g.tls = g_cand[i].tls;
    int a = !rd64(g.o.services, &s) && s, b = a && is_type(s, P_STORY, 0x41a), c = b && !rd64(s + 0x58, &m) && is_type(m, P_VEHICLES, 0x4d1);
    phone_log("own: %08x: services %d %d %d", g_cand[i].name, a, b, c);
    g_cand[i].step = 3 + a + b + c;
    return c && !rd32(m + 0x124, who) && who_is(*who);
}
enum own_code own_prepare(void) {
    enum spawn_code c = setup();
    if (c != SP_OK) return c == SP_WRONG_GAME ? OC_WRONG_GAME : c == SP_HOST ? OC_HOST : OC_NOT_READY;
    if (g.pid != g_pid) memset(&g, 0, sizeof g);
    g.pid = g_pid;
    if (!engine_ok()) return OC_NOT_HERE;
    if (!g.data) {       // the code goes in once per run of the game
        static uint8_t code[sizeof OWN_CODE]; uint32_t h = 2166136261u; char tag[32];
        uint64_t data = phone_data_alloc("meinauto.own", sizeof(struct own)); if (!data) return OC_HOST;
        memcpy(code, OWN_CODE, sizeof code); memcpy(code + OWN_DATA_AT, &data, 8);
        for (unsigned i = 0; i < sizeof code; i++) h = (h ^ code[i]) * 16777619u;
        snprintf(tag, sizeof tag, "meinauto.o%08x", h);
        uint64_t at = phone_code_alloc(tag, sizeof code, 0);
        if (!at || phone_code_write(tag, 0, code, sizeof code, NULL) != PH_CODE_OK) return OC_HOST;
        g.code = at; g.data = data;
    }
    return OC_READY;
}
int own_scripts(double seconds) {
    uint64_t r[3], a[1] = {0}, tls[8]; int ntls = 0; double t0 = phone_now(); g_ncand = 0;
    while (phone_now() - t0 < seconds && !stopped()) {
        if (native("look", g.code, a, 1, r, 0, 5)) return -1;
        int known = !r[0] || !r[1]; for (int k = 0; k < ntls; k++) known |= tls[k] == r[1];
        if (!known && ntls < 8) { tls[ntls++] = r[1]; look_around(r[0], r[1]); } else if (r[0]) candidate(r[0], r[1]);
        usleep(25000);
    }
    return 0;
}
static enum own_code find_story(struct own_job *j) {
    uint64_t r[3], a[1] = {0}, tls[8]; int ntls = 0, st; uint32_t who; char b[64], t[64];
    g_ncand = 0;
    if (g_learnt.pid == g_pid) for (int i = 0; i < g_learnt.n; i++) candidate(g_learnt.thread[i], g_learnt.tls[i]);
    for (int i = 0; i < 40 && !stopped(); i++) {
        if ((st = native("look", g.code, a, 1, r, 0, 5))) return call_code(st);
        if (r[0] && r[1]) {
            int known = 0; for (int k = 0; k < ntls; k++) known |= tls[k] == r[1];
            if (!known && ntls < 8) { tls[ntls++] = r[1]; look_around(r[0], r[1]); } else candidate(r[0], r[1]);
        }
        for (int k = 0; k < g_ncand; k++) if ((g_cand[k].has & (1 << P_SHARED)) && service_of(k, &who)) return OC_READY;
        usleep(25000);
    }
    if (stopped()) return OC_CANCELLED;
    snprintf(b, sizeof b, "Not among the %d found on %d threads", g_ncand, ntls); line(j, "The story's script", b);
    int up = 0; for (int p = 0; p < NPROGRAMS; p++) up += loaded(NAMES[p]) != 0;
    snprintf(b, sizeof b, "%d of %d", up, NPROGRAMS); line(j, "Story scripts the game has loaded", b);
    for (int pass = 1; pass >= 0; pass--) for (int k = 0; k < g_ncand; k++) if ((g_cand[k].has != 0) == pass) {
        snprintf(t, sizeof t, "Script %08x", g_cand[k].name); snprintf(b, sizeof b, "%d imports, has %02x, step %d", g_cand[k].imports, g_cand[k].has, g_cand[k].step); line(j, t, b);
    }
    return OC_NOT_HERE;
}

static enum own_code check(struct own_job *j) {
again:
    j->lines = 0;
    char b[64];
    enum own_code p = own_prepare();
    if (p == OC_NOT_HERE) line(j, "The game's script engine", "Not the code this was made for");
    if (p != OC_READY) return p;
    line(j, "The game's script engine", "OK");
    if (!g.checked) {
        enum own_code f = find_story(j);
        if (f != OC_READY) return f;
    }
    line(j, "The story's script", "Found");
    uint32_t len = 0; rd32(g.o.program[P_SHARED] + 0xf8, &len);
    snprintf(b, sizeof b, len == STORY_CODE ? "The version this was made for" : "Another version (%u, not %u)", len, STORY_CODE);
    line(j, "Its scripts", b); if (len != STORY_CODE) return OC_NOT_HERE;
    int good, all, ok = starts_ok(&good, &all);
    snprintf(b, sizeof b, "%d of %d where they should be", good, all); line(j, "Its functions", b);
    if (!ok) return OC_NOT_HERE;
    uint64_t s = 0, m = 0; uint32_t who = 0;
    if (rd64(g.o.services, &s) || !is_type(s, P_STORY, 0x41a) || rd64(s + 0x58, &m) || !is_type(m, P_VEHICLES, 0x4d1) || rd32(m + 0x124, &who) || !who_is(who)) {
        if (g.checked) { g.checked = 0; goto again; }      // a save was loaded, say: find the story anew
        line(j, "Its vehicle service", "Not there right now"); return OC_NOT_HERE;
    }
    snprintf(b, sizeof b, "Ready, for %s", who_is(who)); line(j, "Its vehicle service", b);
    g.o.who = who; g.o.script_call = F_SCRIPT_CALL; g.o.heap_enter = F_HEAP_ENTER; g.o.heap_leave = F_HEAP_LEAVE;
    if (!g.checked) { if (phone_game_write(g.data, &g.o, sizeof g.o) != PHONE_GAME_OK) return OC_HOST; g.checked = 1; }
    return g.o.broken ? OC_BROKEN : OC_READY;
}

// ---- one step in the game (cave/own.c) ----
static enum own_code step(uint32_t op) {
    uint64_t a[6] = {1, g.data, F_SCRIPT_CALL, g.code + OWN_THUNK, g.tls, g.thread}, r[3]; int st, rests = 0;
again:
    g.o.op = op; g.o.armed = g.o.done = 0;
    if (phone_game_write(g.data, &g.o, sizeof g.o) != PHONE_GAME_OK) return OC_NOT_READY;
    for (int t = 0; ; t++) {
        if ((st = native("arm", g.code, a, 6, r, 0, 5))) return call_code(st);
        if (r[0] == ARM_OK) break;
        phone_log("own: not armed (%llu)", (unsigned long long)r[0]);
        if (t == 100 || stopped()) return OC_NOT_READY;
        usleep(20000);
    }
    double t0 = phone_now(); struct own o;
    do {
        usleep(20000);
        if (phone_game_pid() != g_pid) return OC_CANCELLED;
        if (rd(g.data, &o, sizeof o)) return OC_NOT_READY;
    } while (!o.done && phone_now() - t0 < 10);
    if (!o.done) { g.o.broken = 1; phone_log("own: step %u never ran", op); return OC_BROKEN; }
    g.o = o;
    phone_log("own: step %u: %u, %u calls (last %x), in use %u, tracked %u, %u cars", op, o.result, o.calls, o.last, o.in_use, o.tracked, o.cars);
    if (o.result == OWN_NOT_AT_REST && ++rests < 20) { usleep(30000); goto again; }      // nothing was called
    return o.broken ? OC_BROKEN : o.result == OWN_OK ? OC_READY : OC_NOT_READY;
}
static enum own_code sit(uint64_t car[2]) {
    uint64_t ped[3], a[3] = {0}, r[3]; int st;
    if ((st = call("PLAYER_PED_ID", g_player_id, NULL, 0, ped))) return call_code(st);
    a[0] = ped[0]; a[1] = ped[1];
    if ((st = call("VEHICLE_PED_IS_IN", N_VEHICLE_PED_IS_IN, a, 3, r))) return call_code(st);
    car[0] = r[0]; car[1] = r[1];
    return r[0] || r[1] ? OC_READY : OC_NO_CAR;
}
static enum own_code serial_of(const uint64_t car[2], uint32_t *serial) {
    uint64_t a[3] = {car[0], car[1], DECOR_SERIAL}, r[3]; int st = call("DECOR_GET_INT", N_DECOR_GET_INT, a, 3, r);
    if (st) return call_code(st);
    *serial = (uint32_t)r[0] == 0xffffffff ? 0 : (uint32_t)r[0];
    return OC_READY;
}
static enum own_code enlist(struct own_job *j) {
    static const struct code need[] = {{"DECOR_GET_INT", N_DECOR_GET_INT, 1}, {"WHO", N_WHO, 1}};
    enum own_code c = check(j); uint64_t car[2], now[2], r[3], me[1] = {0}; uint32_t serial, before = 0; int asked = 0, finished = 0, st, misses = 0;
    if (c != OC_READY) return c;
    if (!code_is_there(need, 2)) return OC_WRONG_GAME;
    if ((c = sit(car)) != OC_READY) return c;
    if ((st = call("WHO", N_WHO, me, 1, r))) return call_code(st);
    if ((uint32_t)r[0] != g.o.who) { line(j, "You're playing", who_is((uint32_t)r[0]) ? who_is((uint32_t)r[0]) : "Someone else"); return OC_NOT_HERE; }
    g.o.car[0] = car[0]; g.o.car[1] = car[1];
    double t0 = phone_now(), at = 0;
    while (phone_now() - t0 < 15) {
        if (stopped()) return OC_CANCELLED;
        if (!asked && ((c = sit(now)) != OC_READY || memcmp(now, car, 16))) return c == OC_READY ? OC_NO_CAR : c;
        if ((c = step(OWN_LOOK)) == OC_BROKEN || c == OC_CANCELLED) return c;
        if (c != OC_READY) { if (!asked && ++misses == 5) return c; usleep(300000); continue; }
        if ((c = serial_of(car, &serial)) != OC_READY) { if (!asked) return c; usleep(300000); continue; }
        if (!asked) before = g.o.tracked;
        if (serial && serial == g.o.in_use) {
            if (g.o.tracked == serial) return asked ? OC_DONE : OC_ALREADY;
            // the garage has it, the story's tracking lags behind: finish that, once
            if (finished || (asked && phone_now() - at < 1)) { usleep(300000); continue; }
            if (g.o.tracked && g.o.tracked != before) return OC_NOT_CONFIRMED;
            finished = asked = 1;
            if ((c = step(OWN_FINISH)) != OC_READY) return c == OC_BROKEN || c == OC_CANCELLED ? c : OC_NOT_CONFIRMED;
        } else if (!asked) {
            asked = 1; at = phone_now();
            if ((c = step(OWN_REGISTER)) != OC_READY) return c;
        }
        usleep(300000);
    }
    return asked ? OC_NOT_CONFIRMED : OC_NOT_READY;
}
void *own_run(void *job) {
    struct own_job *j = job; j->lines = 0;
    j->code = j->op == OWN_JOB_CHECK ? check(j) : enlist(j);
    // it's the player's now: "take the last one away" isn't meant for it any more
    if ((j->code == OC_DONE || j->code == OC_ALREADY || j->code == OC_NOT_CONFIRMED) && !memcmp(g_last, g.o.car, 16)) g_last[0] = g_last[1] = 0;
    phone_log("own: %s: %d", j->op == OWN_JOB_CHECK ? "check" : "register", j->code);
    return NULL;
}
