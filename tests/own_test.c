#define _GNU_SOURCE
// own.c and the real machine code of cave/own.c against a small stand-in for the game's script engine: script_call and
// the heap switch are laid out byte for byte where the app looks at them, scripts run on a thread of their own, natives
// run inside them, and script objects move at every call. It shows the app's logic is right, not that the game's is.
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <unistd.h>
void fake_sc(void); void fake_enter(void); void fake_leave(void);
#define F_SCRIPT_CALL ((uint64_t)&fake_sc)
#define F_HEAP_ENTER ((uint64_t)&fake_enter)
#define F_HEAP_LEAVE ((uint64_t)&fake_leave)
static uint64_t store[16], store_rows[3 * 9]; static uint8_t store_bits[2];
#define D_SCRIPTS ((uint64_t)store)
static double clock_s;
static int nap(unsigned us) { clock_s += us / 1e6; return usleep(100); }
#define usleep nap
#include "../own.c"
#undef usleep

uint64_t heap_cell[2]; uint64_t *heap_ptr = heap_cell; int heap_depth; uint64_t heap_one = 1;
__asm__(".text\n.balign 16\n"
"fake_sc: push %rbp\n mov %rsp,%rbp\n push %r15\n push %r14\n push %r13\n push %r12\n push %rbx\n sub $0x18,%rsp\n .byte 0x49,0x89,0xf4\n mov %fs:0,%rsi\n"
" mov 8(%rdi),%rax\n .byte 0x48,0x89,0xfb\n .byte 0x80,0xbe,0,0,0,0,0\n .byte 0x44,0x8b,0xb8,0x50,3,0,0\n"
" mov %rsi,%r13\n mov %r12,%rsi\n mov %r13,%r12\n .org fake_sc+0x10c, 0x90\n"
" .byte 0x4d,0x8b,0xb4,0x24,0x80,0xfe,0xff,0xff,0x49,0x89,0x9c,0x24,0x80,0xfe,0xff,0xff,0xe8\n .long vm_run-.-4\n"
" mov %r14,-0x180(%r12)\n add $0x18,%rsp\n pop %rbx\n pop %r12\n pop %r13\n pop %r14\n pop %r15\n pop %rbp\n ret\n"
"fake_enter: push %rbp\n mov %rsp,%rbp\n push %r15\n push %r14\n push %r13\n push %r12\n push %rbx\n sub $0x28,%rsp\n mov heap_ptr(%rip),%r13\n cmpq $0,heap_one(%rip)\n"
" .byte 0x89,0xf3,0x49,0x89,0xfc,0x49,0x8b,0x45,0,0x48,0x89,0x45,0xd0,0x74,0x2b\n .fill 64,1,0x90\n cmp $2,%ebx\n jne 1f\n movl $7,(%r12)\n incl heap_depth(%rip)\n1: add $0x28,%rsp\n pop %rbx\n pop %r12\n pop %r13\n pop %r14\n pop %r15\n pop %rbp\n ret\n"
"fake_leave: push %rbp\n mov %rsp,%rbp\n push %r15\n push %r14\n push %r13\n push %r12\n push %rbx\n sub $0x18,%rsp\n mov heap_ptr(%rip),%rax\n cmpq $0,heap_one(%rip)\n"
" .byte 0x48,0x89,0xfb,0x48,0x8b,0,0x48,0x89,0x45,0xd0,0x44,0x8b,0x37\n cmp $7,%r14d\n jne 1f\n decl heap_depth(%rip)\n1: add $0x18,%rsp\n pop %rbx\n pop %r12\n pop %r13\n pop %r14\n pop %r15\n pop %rbp\n ret\n");

// ---- the story ----
#define CAR0 0x77
#define CAR1 0x9
static uint8_t *prog[NPROGRAMS], *root, *other_root; static uint64_t statics[0x2000];
static uint8_t th[2][0x100], inst[2][0x400]; static _Thread_local uint8_t tls_room[0x400];
static uint8_t objs[8][0x200]; static int flip;
static uint64_t *services, *manager;
static uint32_t car_serial, in_use, tracked, who = JASON; static int lag, grants, finishes, calls_n, breaks, last_known = 1, moved, refuse_grant, in_native, stop_now, pid = 1, seated_in = 1;
static uint64_t car_item[2] = {0x51, 0x52}; static uint64_t entry_obj[2], detail[8], list_obj[2], garage_obj[2];
static void set32(uint8_t *p, int at, uint32_t v) { memcpy(p + at, &v, 4); }
static void set64(uint8_t *p, int at, uint64_t v) { memcpy(p + at, &v, 8); }
static uint64_t type(int p, uint32_t n) { uint64_t t; memcpy(&t, prog[p] + 0x30, 8); return t + 0x88ull * n; }
static void move(void) {      // the collector: every object is somewhere else, what was there is gone
    flip = (flip + 1) % 4; if (services) { memset(services, 0xee, 0x60); memset(manager, 0xee, 0x130); }
    services = (void *)objs[flip * 2]; manager = (void *)objs[flip * 2 + 1]; memset(services, 0, 0x60); memset(manager, 0, 0x130);
    services[0] = type(P_STORY, 0x41a) | 5ull << 56; services[0x58 / 8] = (uint64_t)manager; manager[0] = type(P_VEHICLES, 0x4d1) | 3ull << 56; set32((uint8_t *)manager, 0x124, who);
    statics[(0x100 + 0x4868) / 8] = (uint64_t)services; moved++;
}
static struct { volatile int state; uint64_t fn, a[16], r[3]; int n; uint32_t script; } rq;
static void serve(void) {     // PLAYER_PED_ID, as FruitBasket hooks it
    uint64_t fs, t; __asm__("mov %%fs:0,%0" : "=r"(fs)); t = *(uint64_t *)(fs - 0x180);
    uint32_t id = *(uint32_t *)(*(uint64_t *)(t + 8) + 0x350);
    if (rq.state != 1 || (rq.script && rq.script != id)) return;
    rq.state = 2; in_native = 1; struct { uint64_t *a, *r; int n, p; } c = {rq.a, rq.r, rq.n, 0}; ((void (*)(void *))rq.fn)(&c); in_native = 0; rq.state = 3;
}
__attribute__((used, force_align_arg_pointer)) long vm_run(uint64_t t, uint64_t *f, uint32_t argc, uint64_t *a, uint64_t *ret, uint32_t retc) {
    uint8_t *state = (uint8_t *)(t + 0x10); uint8_t *p = (uint8_t *)f[1]; uint32_t at = (uint32_t)f[0];
    uint64_t fs; __asm__("mov %%fs:0,%0" : "=r"(fs)); assert(*(uint64_t *)(fs - 0x180) == t && *state == 1);
    if (p == root || p == other_root) { assert(!heap_depth); if (p == other_root) serve();       /* the story itself never makes the hooked call */ *state = 2; return 0x1234; }
    assert(!in_native && heap_depth == 1 && t == (uint64_t)th[0]); calls_n++;
    if (breaks && --breaks == 0) { *state = 3; return 0; }
#define IS(P, A, N, R) (p == prog[P] && at == (A) && (assert(argc == (N) && retc == (R)), 1))
    if (IS(P_VEHICLES, 0x2373f9, 2, 1)) { assert(a[0] == (uint64_t)manager && a[1] == who); ret[0] = tracked ? tracked : 0xffffffff; }
    else if (IS(P_VEHICLES, 0x4c5b7, 4, 1)) { assert(a[0] == (uint64_t)manager && a[1] == who && !a[3]); *(uint64_t *)a[2] = (uint64_t)garage_obj; ret[0] = 1; }
    else if (IS(P_SHARED, 0x6e0bd, 1, 2)) { assert(a[0] == (uint64_t)garage_obj); ret[0] = !in_use ? 0 : last_known ? car_item[0] : 0xdead; ret[1] = in_use ? car_item[1] : 0; }
    else if (IS(P_SHARED, 0x6f19f, 4, 1)) { *(uint64_t *)a[3] = (uint64_t)entry_obj; ret[0] = a[1] == car_item[0] && a[2] == car_item[1]; }
    else if (IS(P_SHARED, 0x2756b9, 1, 1)) { assert(a[0] == (uint64_t)entry_obj); detail[0] = type(P_NATIVE, 0x972); set32((uint8_t *)detail, 0x10, who); set32((uint8_t *)detail, 0x14, in_use); set32((uint8_t *)detail, 0x24, 1 << 11); ret[0] = (uint64_t)detail; }
    else if (IS(P_SHARED, 0x612cd5, 2, 1)) { *(uint64_t *)a[1] = (uint64_t)list_obj; ret[0] = 1; }
    else if (IS(P_LISTS, 0x81050, 1, 1)) { assert(a[0] == (uint64_t)list_obj); ret[0] = 3; }
    else if (IS(P_LISTS, 0x810a2, 2, 8)) { ret[0] = a[1] == 2 ? car_item[0] : 0x900 + a[1]; ret[1] = car_item[1]; }
    else if (IS(P_VEHICLES, 0x3b079c, 14, 0)) {
        static const uint64_t rest[11] = {0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0x8ddd3e99}; assert(a[0] == (uint64_t)manager && a[1] == CAR0 && a[2] == CAR1 && !memcmp(a + 3, rest, sizeof rest)); grants++;
        if (!refuse_grant) { car_serial = in_use = 4242; if (!lag) tracked = 4242; }
    } else if (IS(P_VEHICLES, 0x3a1a82, 9, 0)) { assert(a[0] == (uint64_t)manager && a[1] == CAR0 && a[2] == CAR1 && a[3] == 1 && a[4] == in_use && a[5] == car_item[0] && a[6] == car_item[1] && a[7] == tracked && a[8] == (tracked != 0)); finishes++; tracked = in_use; }
    else { printf("unknown function %x\n", at); abort(); }
    move(); *state = 2; return 0;
}
static void *scripts(void *x) {      // the game's script thread: two scripts, each once a frame
    (void)x; tls_room[0] = 1; memcpy(tls_room + 0x40, &(uint64_t[3]){(uint64_t)inst[0], 0x1234, (uint64_t)inst[1]}, 24);
    long (*sc)(void *, void *, uint32_t, uint64_t *, uint64_t *, uint32_t) = (void *)fake_sc;
    while (!stop_now) {
        for (int i = 1; i >= 0; i--) { uint64_t f[2] = {0x40, (uint64_t)(i ? other_root : root)}; th[i][0x10] = 1; long r = sc(th[i], f, 0, NULL, NULL, 0); assert(r == 0x1234 && th[i][0x10] == 2 && !heap_depth); }
        usleep(100);
    }
    return NULL;
}
static uint8_t *program(uint32_t name, uint32_t len, int types) { uint8_t *p = calloc(1, 0x200); set32(p, 0x10, name); p[0x18] = 111; set64(p, 0x30, (uint64_t)calloc(types, 0x88)); set64(p, 0xe8, (uint64_t)calloc(1, len)); set32(p, 0xf8, len); return p; }
static void before(int p, uint32_t at, uint16_t v) { uint64_t c; memcpy(&c, prog[p] + 0xe8, 8); memcpy((void *)(c + at - 2), &v, 2); }

// ---- the SDK and spawn.c ----
int g_pid; uint64_t g_cave, g_player_id = 1, g_last[2];
static uint8_t *code_at; static struct own *data_at;
enum spawn_code setup(void) { g_pid = pid; return SP_OK; }
int stopped(void) { return pid != g_pid; }
int phone_game_pid(void) { return pid; }
double phone_now(void) { return clock_s += 0.001; }
#include <stdarg.h>
void phone_log(const char *f, ...) { if (!getenv("V")) return; va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
int phone_game_read(uint64_t at, void *b, uint32_t n) { struct iovec l = {b, n}, r = {(void *)at, n}; return process_vm_readv(getpid(), &l, 1, &r, 1, 0) == (ssize_t)n ? PHONE_GAME_OK : PHONE_GAME_FAULT; }
int phone_game_write(uint64_t at, const void *b, uint32_t n) { assert(at == (uint64_t)data_at && n == sizeof(struct own)); memcpy((void *)at, b, n); return PHONE_GAME_OK; }
uint64_t phone_data_alloc(const char *t, uint32_t n) { (void)t; return (uint64_t)(data_at = calloc(1, n)); }
uint64_t phone_code_alloc(const char *t, uint32_t n, uint64_t near) { (void)near; assert(strlen(t) < 32); return (uint64_t)(code_at = mmap(NULL, n, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0)); }
int phone_code_write(const char *t, uint32_t off, const void *b, uint32_t n, const void *old) { (void)t; (void)old; memcpy(code_at + off, b, n); return PH_CODE_OK; }
int phone_native(uint64_t fn, const uint64_t *a, int n, uint64_t r[3], unsigned flags) {
    assert(flags & PHONE_NATIVE_ANY_TIME); memcpy(rq.a, a, n * 8); rq.n = n; rq.fn = fn; rq.script = flags >> 16; rq.state = 1;
    for (int i = 0; rq.state != 3; i++) { if (i > 20000 && __sync_bool_compare_and_swap(&rq.state, 1, 0)) return PHONE_NATIVE_TIMEOUT; usleep(50); }
    memcpy(r, rq.r, 24); rq.state = 0; return PHONE_NATIVE_OK;
}
enum spawn_code call_error(int st) { return st == PHONE_NATIVE_TIMEOUT ? SP_AWAY : SP_NOT_READY; }
int code_is_there(const struct code *c, int n) { (void)c; (void)n; return 1; }
static uint32_t playing = JASON;
int call(const char *w, uint64_t fn, const uint64_t *a, int n, uint64_t r[3]) {
    (void)w; (void)n; r[0] = r[1] = r[2] = 0;
    if (fn == 1) { r[0] = 0x1000; r[1] = 7; }
    else if (fn == N_VEHICLE_PED_IS_IN) { if (seated_in) { r[0] = CAR0; r[1] = CAR1; } }
    else if (fn == N_WHO) r[0] = playing;
    else if (fn == N_DECOR_GET_INT) { assert(a[0] == CAR0 && a[1] == CAR1 && a[2] == DECOR_SERIAL); r[0] = car_serial ? car_serial : 0xffffffff; }
    else abort();
    return 0;
}
static struct own_job J;
static int go(enum own_op op) { J.op = op; own_run(&J); if (getenv("V")) { printf("-- %d\n", J.code); for (int i = 0; i < J.lines; i++) printf("   %s: %s\n", J.line[i][0], J.line[i][1]); } return J.code; }
static void fresh(void) { car_serial = tracked = 0; in_use = 0; grants = finishes = calls_n = lag = refuse_grant = 0; last_known = seated_in = 1; g_last[0] = CAR0; g_last[1] = CAR1; }

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    static const uint32_t len[NPROGRAMS] = {STORY_CODE, 0x100, 0x400000, 0x90000, 0x100};
    for (int p = 0; p < NPROGRAMS; p++) prog[p] = program(NAMES[p], len[p], 0xa00);
    root = program(0x5b5eeffe, 0x100, 1); other_root = program(0x1234, 0x100, 1);
    struct { uint64_t p; uint32_t name, st, f, n; } *im = calloc(8, 24), *im2 = calloc(8, 24);
    for (int p = 0; p < NPROGRAMS; p++) { im[p + 1].p = (uint64_t)prog[p]; im[p + 1].name = NAMES[p]; im[p + 1].st = p == P_SHARED ? 0x100 : 0; }
    im[P_LISTS + 1].name = 1; im[P_LISTS + 1].p = 0;
    store[2] = 9; store[7] = (uint64_t)store_rows; store[8] = 24; store[11] = (uint64_t)store_bits; store_rows[3 * 8] = (uint64_t)prog[P_LISTS]; store_bits[1] = 1; store_rows[0] = 0x123; store_bits[0] = 1;
    set32(root, 0x144, 6); set64(root, 0x148, (uint64_t)im); set32(other_root, 0x144, 1); set64(other_root, 0x148, (uint64_t)im2);
    before(P_SHARED, 0x6f19f, 0xa1a1); before(P_SHARED, 0x2756b9, 0xb2b2); before(P_SHARED, 0x6e0bd, 0xb2b2); before(P_SHARED, 0x612cd5, 0xa1a1); before(P_LISTS, 0x81050, 0xa1a1); before(P_LISTS, 0x810a2, 0xb2b2);
    before(P_VEHICLES, 0x4c5b7, 0xa1a1); before(P_VEHICLES, 0x2373f9, 0xb2b2); before(P_VEHICLES, 0x3a1a82, 0xc3c3); before(P_VEHICLES, 0x3b079c, 0xc3c3);
    for (int i = 0; i < 2; i++) { set64(th[i], 8, (uint64_t)inst[i]); set64(th[i], 0x20, (uint64_t)(i ? other_root : root)); set64(th[i], 0x18, (uint64_t)statics); set32(inst[i], 0x350, 0x50005 + i); set64(inst[i], 0, 0x77777770); set64(inst[i], 0x390, (uint64_t)th[i]); }
    move(); pthread_t t; pthread_create(&t, NULL, scripts, NULL);

    // looking changes nothing and calls nothing
    fresh(); assert(go(OWN_JOB_CHECK) == OC_READY && J.lines == 5 && !calls_n && !strcmp(J.line[4][1], "Ready, for Jason"));
    // not in the story (the main menu): it says what it did find
    { uint64_t f = 0; g.checked = 0; memcpy(&f, root + 0x148, 8); set32(root, 0x144, 0); assert(go(OWN_JOB_CHECK) == OC_NOT_HERE && !calls_n && J.lines >= 5 && strstr(J.line[1][1], "Not among the 2")); set32(root, 0x144, 6); }
    // anything different: nothing is called
    set32(prog[P_SHARED], 0xf8, 12345); assert(go(OWN_JOB_REGISTER) == OC_NOT_HERE && !calls_n); set32(prog[P_SHARED], 0xf8, STORY_CODE);
    for (int i = 0; i < 3; i++) before((int[]){P_SHARED, P_LISTS, P_VEHICLES}[i], (uint32_t[]){0x6f19f, 0x81050, 0x4c5b7}[i], (uint16_t)(0x111 * (i + 1)));
    assert(go(OWN_JOB_REGISTER) == OC_NOT_HERE && !calls_n); for (int i = 0; i < 3; i++) before((int[]){P_SHARED, P_LISTS, P_VEHICLES}[i], (uint32_t[]){0x6f19f, 0x81050, 0x4c5b7}[i], 0xa1a1);
    seated_in = 0; assert(go(OWN_JOB_REGISTER) == OC_NO_CAR && !calls_n); seated_in = 1;
    playing = LUCIA; assert(go(OWN_JOB_REGISTER) == OC_NOT_HERE && !calls_n); playing = JASON;
    // the story does it all at once
    assert(go(OWN_JOB_REGISTER) == OC_DONE && grants == 1 && !finishes && tracked == 4242 && !g_last[0]);
    assert(go(OWN_JOB_REGISTER) == OC_ALREADY && grants == 1);
    // its tracking lags behind; and the last car isn't known, so the whole garage is gone through
    fresh(); lag = 1; tracked = 17; last_known = 0; in_use = 17; assert(go(OWN_JOB_REGISTER) == OC_DONE && grants == 1 && finishes == 1);
    // the game says no: once is enough
    fresh(); refuse_grant = 1; in_use = 17; tracked = 17; assert(go(OWN_JOB_REGISTER) == OC_NOT_CONFIRMED && grants == 1 && !finishes);
    // as Lucia
    fresh(); who = playing = LUCIA; move(); assert(go(OWN_JOB_REGISTER) == OC_DONE && grants == 1);
    // a save was loaded: the statics are elsewhere
    { static uint64_t s2[0x2000]; memcpy(s2, statics, sizeof s2); uint64_t old = statics[(0x100 + 0x4868) / 8]; s2[(0x100 + 0x4868) / 8] = old; statics[(0x100 + 0x4868) / 8] = 0; set64(th[0], 0x18, (uint64_t)s2); assert(go(OWN_JOB_CHECK) == OC_READY && !strcmp(J.line[4][1], "Ready, for Lucia")); set64(th[0], 0x18, (uint64_t)statics); statics[(0x100 + 0x4868) / 8] = old; g.checked = 0; }
    // a script call that doesn't come back right: never again in this run of the game
    fresh(); breaks = 3; assert(go(OWN_JOB_REGISTER) == OC_BROKEN && !grants); int n = calls_n; assert(go(OWN_JOB_REGISTER) == OC_BROKEN && go(OWN_JOB_CHECK) == OC_BROKEN && calls_n == n);
    pid = 2; assert(go(OWN_JOB_REGISTER) == OC_DONE);
    stop_now = 1; pthread_join(t, NULL);
    printf("ok: own vehicle, %d script calls, objects moved %d times\n", calls_n, moved);
    return 0;
}
