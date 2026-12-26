// Writing down how the game itself registers a vehicle. Three of its natives get a jump to cave/rec.c at their start,
// for as long as this runs: the one that puts the registered mark on a vehicle, the one that reads it, and the one that
// makes a vehicle the player's. Each time, the script functions that led there go into register.txt.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "phone.h"
#include "proto.h"
#include "game.h"
#include "own_in.h"
#include "rec.h"
#include "cave/rec.h"
#include "app_gen.h"
#include "cave/rec_code.h"

#ifndef REC_SITES
#define REC_SITES const
#endif
static REC_SITES struct { const char *name, *tag; uint64_t at; } SITES[3] = {
    {"puts the registered mark on", "meinauto.r0", 0x6f23360}, {"reads the registered mark", "meinauto.r1", 0x6f22b90}, {"makes it the player's", "meinauto.r2", 0x71bd0e0}};
#define STUB 80
static FILE *g_f;
static uint64_t g_data; static int g_data_pid;

void rec_path(char *p, unsigned n) { snprintf(p, n, "%s/register.txt", phone_dir()); }
static void w(const char *f, ...) { va_list a; va_start(a, f); vfprintf(g_f, f, a); va_end(a); }
static int r8(uint64_t at, uint64_t *v) { return !at || rd(at, v, 8); }
static void hex(const char *what, uint64_t at, uint32_t n) {
    uint8_t b[0x400]; if (n > sizeof b) n = sizeof b;
    w("%s, %#llx:", what, (unsigned long long)at);
    if (!at || rd(at, b, n)) { w(" can't be read\n"); return; }
    for (uint32_t i = 0; i < n; i++) w("%s%02x", i % 32 ? (i % 4 ? "" : " ") : "\n  ", b[i]);
    w("\n");
}

// How many bytes of whole instructions (5 or more) start the function, when all of them work at any address. 0: don't touch it.
int rec_whole(const uint8_t *b, int max) {
    int i = 0;
    while (i < 5) {
        const uint8_t *p = b + i; int n = 0, rex = (p[0] & 0xf0) == 0x40; const uint8_t *q = p + rex;
        if (q[0] >= 0x50 && q[0] <= 0x57) n = 1;                                              // push
        else if ((q[0] == 0x89 || q[0] == 0x8b || q[0] == 0x31 || q[0] == 0x85) && q[1] >= 0xc0) n = 2;      // register to register
        else if ((q[0] == 0x89 || q[0] == 0x8b) && (q[1] & 0xc0) == 0x40 && (q[1] & 7) != 4) n = 3;         // [register + byte]
        else if ((q[0] == 0x89 || q[0] == 0x8b) && !(q[1] & 0xc0) && (q[1] & 7) != 4 && (q[1] & 7) != 5) n = 2;
        else if (q[0] == 0x83 && q[1] >= 0xc0) n = 3;                                         // and / sub register, byte
        else if (q[0] == 0x83 && (q[1] & 0xc0) == 0x40 && (q[1] & 7) != 4) n = 4;             // cmp [register + byte], byte
        else if (q[0] == 0x81 && q[1] >= 0xc0) n = 6;
        else return 0;
        i += n + rex;
        if (i > max) return 0;
    }
    return i;
}
// The jump's target: keep the arguments, note, put them back, the function's own first instructions, and on into it.
int rec_stub(uint8_t *s, uint64_t at, uint64_t note, int site, uint64_t data, const uint8_t *orig, int whole, uint64_t back) {
    static const uint8_t save[] = {0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51, 0x50, 0x41, 0x52, 0x41, 0x53}, load[] = {0x41, 0x5b, 0x41, 0x5a, 0x58, 0x41, 0x59, 0x41, 0x58, 0x59, 0x5a, 0x5e, 0x5f};
    int n = 0; int32_t rel;
    memcpy(s, save, sizeof save); n += sizeof save;                                       // 9 pushes; rec lines the stack up itself
    s[n++] = 0xbe; memcpy(s + n, &site, 4); n += 4;                                       // mov esi, site
    s[n++] = 0x48; s[n++] = 0xba; memcpy(s + n, &data, 8); n += 8;                        // mov rdx, data
    s[n++] = 0xe8; rel = (int32_t)(note - (at + n + 4)); memcpy(s + n, &rel, 4); n += 4;  // call rec
    memcpy(s + n, load, sizeof load); n += sizeof load;
    memcpy(s + n, orig, whole); n += whole;
    s[n++] = 0xe9; rel = (int32_t)(back + whole - (at + n + 4)); memcpy(s + n, &rel, 4); n += 4;
    return n;
}

static uint64_t code_of(uint64_t program) { uint64_t c; return r8(program + 0xe8, &c) ? 0 : c; }
static void script(const char *what, uint64_t program) {
    uint32_t n = 0; uint64_t t = 0; static struct { uint64_t program; uint32_t name, statics, first, types; } e[512];
    w("%s: script %08x at %#llx, code at %#llx\n", what, name_of(program), (unsigned long long)program, (unsigned long long)code_of(program));
    hex("  header", program, 0x160);
    if (rd(program + 0x144, &n, 4) || r8(program + 0x148, &t) || !n || n > 512 || rd(t, e, n * 24)) { w("  imports can't be read (%u at %#llx)\n", n, (unsigned long long)t); return; }
    w("  %u imports:", n);
    for (uint32_t i = 0; i < n && i < 200; i++) w("%s%08x@%x", i % 8 ? " " : "\n    ", e[i].name, e[i].statics);
    w("\n");
}
static void about(void) {        // everything about the game that doesn't need a garage
    static uint64_t p[4096]; char b[32]; time_t t = time(NULL);
    w("Mein Auto: how the game registers a vehicle\ngame %s, app %s, time %ld\n\n== The script engine\n", phone_game_version(), APP_VERSION, (long)t);
    hex("script call", F_SCRIPT_CALL, 0x200); hex("heap enter", F_HEAP_ENTER, 0x140); hex("heap leave", F_HEAP_LEAVE, 0xc0);
    for (int i = 0; i < 3; i++) hex(SITES[i].name, SITES[i].at, 0x60);
    w("\n== Scripts the game has loaded\n"); hex("list", D_SCRIPTS, 0x80);
    int n = all_loaded(p, 4096); w("%d:", n);
    for (int i = 0; i < n; i++) w("%s%08x", i % 12 ? " " : "\n  ", name_of(p[i]));
    w("\n");
    for (int k = 0; k < NNAMES; k++) { snprintf(b, sizeof b, "needed %d (%08x)", k, NAMES[k]); uint64_t q = loaded(NAMES[k]); if (q) script(b, q); else w("%s: not loaded\n", b); }
    static const uint32_t also[] = {0x17ca1d94, 0x5b5eeffe};
    for (int k = 0; k < 2; k++) { uint64_t q = loaded(also[k]); if (q) script("also", q); else w("also %08x: not loaded\n", also[k]); }
    w("\n== Scripts running now\n");
    own_scripts(3);
    for (int i = 0; i < g_ncand; i++) {
        uint64_t in = 0; w("\nscript %08x, %d imports, has %02x\n", g_cand[i].name, g_cand[i].imports, g_cand[i].has);
        hex("  thread", g_cand[i].thread, 0xa0); r8(g_cand[i].thread + 8, &in); hex("  instance", in, 0x3c0);
        if (i < 12) script("  its first", g_cand[i].root);
    }
    if (g_ncand) hex("\nthe game thread's own block, its end", g_cand[0].tls - 0x400, 0x400);
    fflush(g_f);
}
static void moment(int i, const struct rec *m) {
    static uint64_t p[4096]; static int np; static double when;
    if (!np || phone_now() - when > 5) { np = all_loaded(p, 4096); when = phone_now(); }
    w("\n#%d the game %s   (%.1f s)\n  arguments:", i, SITES[m->site].name, phone_now());
    for (unsigned k = 0; k < m->argc && k < 8; k++) w(" %llx", (unsigned long long)m->args[k]);
    w("\n  game thread %#llx, script thread %#llx, first script %08x\n  thread:", (unsigned long long)m->tls, (unsigned long long)m->thread, name_of(m->t[4]));
    for (int k = 0; k < 20; k++) w("%s%llx", k % 8 ? " " : "\n    ", (unsigned long long)m->t[k]);
    w("\n  script functions, the last one first: %u\n", m->frames);
    for (unsigned k = 0; k < m->frames && k < REC_FRAMES; k++) {
        uint64_t pc = m->frame[k][0], prog = m->frame[k][1]; uint32_t name = name_of(prog); uint64_t code = name ? code_of(prog) : 0;
        if (!name) for (int x = 0; x < np && !name; x++) {        // which script is this in, then
            uint64_t c = code_of(p[x]); uint32_t len = 0; if (c && pc >= c && !rd(p[x] + 0xf8, &len, 4) && pc < c + len) { name = name_of(p[x]); code = c; }
        }
        w("    %08x+%llx  ", name, (unsigned long long)(pc - code));
        for (int x = 0; x < 7; x++) w(" %llx", (unsigned long long)m->frame[k][x]);
        w("\n      cells:");
        for (int x = 0; x < REC_CELLS; x++) w(" %llx", (unsigned long long)m->cell[k][x]);
        w("\n");
    }
    w("  game functions:"); for (int k = 0; k < 24 && m->back[k]; k++) w(" %llx", (unsigned long long)m->back[k]);
    w("\n"); fflush(g_f);
}

static int hook(int i, uint64_t note, struct recs *head) {       // 1: the jump is in
    uint8_t now[16], s[STUB], jump[5] = {0xe9}; int whole;
    if (rd(SITES[i].at, now, sizeof now)) { w("%s: can't be read\n", SITES[i].name); return 0; }
    if (now[0] != 0xe9) memcpy(head->orig[i], now, 16);          // (ours is still in when the app was closed meanwhile)
    if (!(whole = rec_whole(head->orig[i], 15))) { w("%s: starts in a way this can't handle, left alone\n", SITES[i].name); return 0; }
    uint64_t at = phone_code_alloc(SITES[i].tag, STUB, SITES[i].at);
    int64_t far = (int64_t)(at - SITES[i].at), far2 = (int64_t)(at - note), lim = 0x7ff00000;
    if (!at || far > lim || far < -lim || far2 > lim || far2 < -lim) { w("%s: no room near it (%d)\n", SITES[i].name, phone_code_status()); return 0; }
    int n = rec_stub(s, at, note, i, g_data, head->orig[i], whole, SITES[i].at), st = phone_code_write(SITES[i].tag, 0, s, (uint32_t)n, NULL);
    int32_t rel = (int32_t)(at - (SITES[i].at + 5)); memcpy(jump + 1, &rel, 4);
    if (st == PH_CODE_OK) { phone_game_write(g_data, head, offsetof(struct recs, seen)); st = phone_hook_write(SITES[i].tag, SITES[i].at, jump, head->orig[i], 5); }
    w("%s: %s (%d, %d bytes)\n", SITES[i].name, st == PH_CODE_OK ? "watching" : "couldn't be watched", st, whole);
    return st == PH_CODE_OK;
}
static void unhook(int i, const struct recs *head) {
    uint8_t now[5]; if (rd(SITES[i].at, now, 5) || now[0] != 0xe9) return;
    int st = phone_hook_write(SITES[i].tag, SITES[i].at, head->orig[i], now, 5); w("%s: let go (%d)\n", SITES[i].name, st);
}
static enum own_code record(struct rec_job *j) {
    static struct recs zero; struct recs *head = &zero; static struct rec m; char path[256]; int in[3], any = 0, told = 0; uint32_t h = 2166136261u; char tag[32];
    enum own_code c = own_prepare(); if (c != OC_READY) return c;
    rec_path(path, sizeof path); if (!(g_f = fopen(path, "w"))) { phone_log("can't write %s", path); return OC_NOT_HERE; }
    about();
    if (g_data_pid != g_pid) { g_data = phone_data_alloc("meinauto.rec", sizeof(struct recs)); g_data_pid = g_pid; }
    for (unsigned i = 0; i < sizeof REC_CODE; i++) h = (h ^ REC_CODE[i]) * 16777619u;
    snprintf(tag, sizeof tag, "meinauto.w%08x", h);
    uint64_t note = g_data ? phone_code_alloc(tag, sizeof REC_CODE, SITES[0].at) : 0;
    w("\n== Watching\n");
    if (!note || phone_code_write(tag, 0, REC_CODE, sizeof REC_CODE, NULL) != PH_CODE_OK) { w("no room in the game (%d)\n", phone_code_status()); g_data_pid = 0; fclose(g_f); return OC_HOST; }
    if (rd(g_data, head, offsetof(struct recs, seen)) || head->magic != REC_MAGIC) memset(head, 0, sizeof *head);
    head->magic = REC_MAGIC; head->on = 0; head->n = head->nseen = head->lost = 0;
    phone_game_write(g_data, head, sizeof *head);
    for (int i = 0; i < 3; i++) any += in[i] = hook(i, note, head);
    j->unhooked = 3 - any;
    uint32_t on = 1; phone_game_write(g_data + offsetof(struct recs, on), &on, 4); fflush(g_f);
    double t0 = phone_now();
    while (any && !j->stop && !stopped() && phone_now() - t0 < REC_LIMIT_S) {
        usleep(50000);
        for (;;) {                    // the oldest one first
            int next = -1; uint32_t low = 0, d[2], q;
            for (int i = 0; i < REC_MAX; i++) {
                uint64_t r = g_data + offsetof(struct recs, r) + sizeof m * i;
                if (!rd(r, d, 4) && d[0] == 1 && !rd(r + offsetof(struct rec, seq), &q, 4) && (next < 0 || q < low)) { next = i; low = q; }
            }
            if (next < 0) break;
            uint64_t r = g_data + offsetof(struct recs, r) + sizeof m * next; uint32_t none = 0;
            if (rd(r, &m, sizeof m) || phone_game_write(r, &none, 4) != PHONE_GAME_OK) break;
            if (m.site > 2) continue;
            moment(++told, &m); own_learn(m.thread, m.tls);
            j->moments = told; if (m.site == 0) j->registered++;
        }
    }
    if (phone_game_pid() == g_pid) {
        on = 0; phone_game_write(g_data + offsetof(struct recs, on), &on, 4);
        for (int i = 0; i < 3; i++) if (in[i]) unhook(i, head);
        w("\n== Scripts running at the end\n"); if (!phone_job_cancelled()) own_scripts(2);
        for (int i = 0; i < g_ncand; i++) w("script %08x, %d imports, has %02x, thread %#llx\n", g_cand[i].name, g_cand[i].imports, g_cand[i].has, (unsigned long long)g_cand[i].thread);
    } else w("\nthe game stopped\n");
    if (phone_game_pid() == g_pid && !rd(g_data + offsetof(struct recs, lost), &on, 4) && on) w("\n%u went by unwritten\n", on);
    w("\n%d moments, %d of them a vehicle being registered\n", j->moments, j->registered);
    int bad = ferror(g_f); bad |= fclose(g_f); g_f = NULL;
    return bad ? OC_NOT_HERE : any ? OC_DONE : OC_NOT_CONFIRMED;
}
void *rec_run(void *job) { struct rec_job *j = job; j->moments = j->registered = 0; j->code = record(j); return NULL; }
