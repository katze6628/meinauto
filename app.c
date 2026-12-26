// Mein Auto - the oddest vehicles in GTA VI, delivered in front of you.
// One list whose rows change with the place you're at. Page 1 looks the same as page 0: it's only there so Circle comes
// to us (PHONE_EV_PAGE(0)) instead of leaving the app. The game side is spawn.c, and tune.c for the one-off versions.
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "phone.h"
#include "app_gen.h"
#include "spawn.h"
#include "odd.h"
extern int g_any_time;
#include "own.h"
#include "rec.h"

#define ROWS 24
#define SETTLE_S 0.35      // new rows take a few frames to show: until then a press would mean the old ones
#define LOOK_S 2.5         // trying them all: how long each one stays
enum { AT_HOME, AT_LIST, AT_TRY, AT_CREDITS, AT_OWN, NPLACES };
enum { DO_NOTHING = -1, DO_SURPRISE = 1000, DO_AGAIN, DO_FAVORITES, DO_SEARCH, DO_TRY, DO_GET_IN, DO_REPLACE, DO_REMOVE,
       DO_TRY_NEW, DO_TRY_ALL, DO_TRY_STOP, DO_TRY_FAILED, DO_TRY_CLEAR, DO_CREDITS, DO_OWN, DO_OWN_CHECK, DO_OWN_REGISTER, DO_RECORD, DO_GROUP = 2000 };
// What this console showed about each one. It goes into seen.txt by name.
enum mark { NEW, WORKS, PARTLY, REFUSED, NOT_LOADED, NOT_SEEN, UNFINISHED, NMARKS };
static const char *const MARKS[NMARKS] = {"", "Works", "Works, not every part", "The game refused it", "Didn't load", "Didn't turn up", "Never finished last time"};
static struct { uint8_t mark, favorite; } g_know[NODD];

static int g_what[ROWS], g_rows, g_shown, g_focus, g_at, g_row_at[NPLACES], g_typing, g_clear_sure;
static double g_settle, g_opened;
static int g_view[NODD], g_n; static char g_title[48];
static int g_get_in, g_replace, g_again = -1;
static struct { int busy, id, item, removing, game; double since; struct spawn_job job; } g_order;
static struct { int on, stop, all, done, good; uint8_t tried[NODD]; double next; } g_try;

static struct { int busy, sure, ready_pid; struct own_job job; int recording, rec_shown; struct rec_job rec; } g_own;

// ---- what we know, on disk ----
static void path(char *p, size_t n, const char *ext) { snprintf(p, n, "%s/seen.txt%s", phone_dir(), ext); }
static void save(void) {
    char a[256], b[256]; path(a, sizeof a, ".new"); path(b, sizeof b, "");
    FILE *f = fopen(a, "w"); if (!f) { phone_log("can't write seen.txt"); return; }
    for (int i = 0; i < NODD; i++) if (g_know[i].mark || g_know[i].favorite) fprintf(f, "%d %d %s\n", g_know[i].mark, g_know[i].favorite, ODD[i].name);
    int ok = !ferror(f) && !fflush(f) && !fsync(fileno(f));
    if (fclose(f) || !ok || rename(a, b)) { remove(a); phone_log("couldn't save seen.txt"); }
}
static int by_name(const char *n) { for (int i = 0; i < NODD; i++) if (!strcmp(ODD[i].name, n)) return i; return -1; }
static void load(void) {
    char p[256], line[96]; path(p, sizeof p, "");
    FILE *f = fopen(p, "r"); if (!f) return;
    while (fgets(line, sizeof line, f)) {
        int m, fav, at = 0, i; line[strcspn(line, "\r\n")] = 0;
        if (sscanf(line, "%d %d %n", &m, &fav, &at) < 2 || !at || m < 0 || m >= NMARKS || (i = by_name(line + at)) < 0) continue;
        g_know[i].mark = (uint8_t)m; g_know[i].favorite = fav != 0;
    }
    fclose(f);
}
static int works(int i) { return g_know[i].mark == WORKS || g_know[i].mark == PARTLY; }
static int failed(int i) { return g_know[i].mark > PARTLY; }
static void mark(int i, enum mark m) {
    if ((m == REFUSED || m == NOT_LOADED || m == NOT_SEEN) && works(i)) return;     // it has worked here: this was the spot, not the vehicle
    if (g_know[i].mark == m) return;
    g_know[i].mark = m; save();
}
static int count(int first, int n, int (*is)(int)) { int k = 0; for (int i = first; i < first + n; i++) k += is(i); return k; }
static int is_favorite(int i) { return g_know[i].favorite; }

// ---- the list ----
static void status(const char *s) { phone_text(TXT_STATUS, s); }
static void statusf(const char *f, const char *name) { char b[128]; snprintf(b, sizeof b, f, name); status(b); }
static void row(int what, const char *name, const char *under) {
    if (g_rows == ROWS) return;
    g_what[g_rows] = what; phone_list_row(0, g_rows++, 0, name, under && *under ? under : " ");
}
static void item(int i) {
    char b[96];
    snprintf(b, sizeof b, "%s%s%s%s", g_know[i].favorite ? "Favorite. " : "", g_know[i].mark ? MARKS[g_know[i].mark] : "", g_know[i].mark ? ". " : "", ODD[i].what);
    row(i, ODD[i].name, b);
}
static void draw(void) {
    char b[96]; g_rows = 0;
    if (g_at == AT_LIST) {
        phone_text(TXT_TITLE, g_title);
        for (int i = 0; i < g_n; i++) item(g_view[i]);
        if (!g_n) row(DO_NOTHING, "Nothing here yet", " ");
    } else if (g_at == AT_OWN) {
        phone_text(TXT_TITLE, "Make it your own (experimental)");
        if (g_own.recording) {
            snprintf(b, sizeof b, "%d moments, %d vehicles registered", g_own.rec.moments, g_own.rec.registered);
            row(DO_RECORD, g_own.rec.stop ? "Finishing..." : "Stop writing it down", b);
            row(DO_NOTHING, "Now register a vehicle in a garage", "Put the phone away if you like, this goes on");
            return;
        }
        row(DO_RECORD, "Write down how a garage does it", "Then register one there yourself. Makes a .txt");
        row(DO_OWN_CHECK, g_own.busy ? "Busy..." : "Check first", "Only looks. Changes nothing in the game");
        if (g_own.ready_pid && g_own.ready_pid == phone_game_pid())
            row(DO_OWN_REGISTER, g_own.sure ? "Press again to register it" : "Register the one you're in", g_own.sure ? "The one you have now can leave the garage. Saved?" : "Save the game yourself first");
        for (int i = 0; !g_own.busy && i < g_own.job.lines; i++) row(DO_NOTHING, g_own.job.line[i][0], g_own.job.line[i][1]);
    } else if (g_at == AT_CREDITS) {
        phone_text(TXT_TITLE, "Credits");
        row(DO_NOTHING, "Based on Save Garage by NotHGM", "(https://github.com/NotHGM/save-garage)");
        row(DO_NOTHING, "A changed version, not the official one", "Only its lists of parts. NotHGM doesn't make or support this");
        row(DO_NOTHING, "FruitBasket by Nick's Works", "What this app runs on");
        row(DO_NOTHING, "XeMo, 0x6162", "The names of the vehicles' models");
        row(DO_NOTHING, "OpenLeonidaLoader, AlexZero", "How the game makes a vehicle");
        row(DO_NOTHING, "ScriptHook VI, VIctoryTrainer, Kerosene", "How the story registers a vehicle");
        row(DO_NOTHING, "GPL-3.0", "Not affiliated with Rockstar Games, Take-Two or Sony");
    } else if (g_at == AT_TRY) {
        int good = count(0, NODD, works), bad = count(0, NODD, failed);
        phone_text(TXT_TITLE, "What works on this console");
        if (g_try.on) { snprintf(b, sizeof b, "%d tried, %d of them worked", g_try.done, g_try.good); row(DO_TRY_STOP, g_try.stop ? "Stopping after this one" : "Stop", b); }
        else {
            snprintf(b, sizeof b, "%d left. Each shows for a moment, then goes", NODD - good - bad);
            row(DO_TRY_NEW, "Try the ones not tried yet", b); row(DO_TRY_ALL, "Try all of them again", " ");
        }
        snprintf(b, sizeof b, "%d of %d", good, NODD); row(DO_NOTHING, "Works", b);
        snprintf(b, sizeof b, "%d. Press to see which", bad); row(DO_TRY_FAILED, "Didn't work", b);
        row(DO_TRY_CLEAR, g_clear_sure ? "Press again to forget it" : "Forget these results", "Your favorites stay");
    } else {
        phone_text(TXT_TITLE, "What shall it be?");
        row(DO_SURPRISE, "Surprise me", "One you haven't had yet, if there is one");
        row(DO_AGAIN, "The same again", g_again < 0 ? "Nothing yet" : ODD[g_again].name);
        for (int g = 0; g < NGROUPS_ODD; g++) {
            snprintf(b, sizeof b, "%d, you've had %d", GROUPS[g].count, count(GROUPS[g].first, GROUPS[g].count, works)); row(DO_GROUP + g, GROUPS[g].name, b);
        }
        snprintf(b, sizeof b, "%d. Press Left on a vehicle to add it", count(0, NODD, is_favorite)); row(DO_FAVORITES, "Favorites", b);
        row(DO_SEARCH, "Search", " ");
        row(DO_OWN, "Make it your own", "Register the vehicle you're in. Experimental");
        row(DO_REMOVE, "Take the last one away", " ");
        snprintf(b, sizeof b, "%d of %d worked so far", count(0, NODD, works), NODD); row(DO_TRY, "What works on this console", b);
        row(DO_GET_IN, "Get in right away", g_get_in ? "On" : "Off");
        row(DO_REPLACE, "Take the last one away for a new one", g_replace ? "On" : "Off");
        row(DO_CREDITS, "Credits", " ");
    }
}
// More rows at once, fewer only when the selector has moved: it never stands on a row that's gone.
static void show(int focus) {
    g_focus = focus >= g_rows ? g_rows - 1 : focus < 0 ? 0 : focus;
    for (int i = g_rows; i < g_shown; i++) phone_list_row(0, i, 0, " ", " ");
    if (g_rows > g_shown) phone_list_count(0, g_shown = g_rows);
    phone_list_focus(0, g_focus); g_settle = phone_now() + SETTLE_S;
}
static void settle(double now) {
    if (!g_settle || now < g_settle) return;
    g_settle = 0;
    if (g_shown != g_rows) phone_list_count(0, g_shown = g_rows);
    phone_list_focus(0, g_focus);
}
static void go(int at) { g_at = at; g_opened = phone_now(); g_clear_sure = 0; g_own.sure = 0; draw(); show(g_row_at[at]); if (at != AT_HOME) phone_page(1); }
static void enter(int at) { g_row_at[at] = 0; go(at); }
static void redraw(void) { int n = g_rows; draw(); if (g_rows != n) show(g_focus); }
static void open_list(const char *name, const char *hint) { snprintf(g_title, sizeof g_title, "%s (%d)", name, g_n); if (!g_order.busy && !g_try.on) status(g_n ? hint : " "); enter(AT_LIST); }
static void open_those(const char *name, int (*is)(int), const char *hint) { g_n = 0; for (int i = 0; i < NODD && g_n < ROWS; i++) if (is(i)) g_view[g_n++] = i; open_list(name, hint); }
static void plain(const char *s, char *out, int size) { int n = 0; for (; *s && n < size - 1; s++) if (isalnum((unsigned char)*s)) out[n++] = (char)tolower((unsigned char)*s); out[n] = 0; }
static void search(const char *text) {
    char want[48], a[64], b[64], t[40];
    plain(text, want, sizeof want); if (!want[0]) return;
    g_n = 0;
    for (int i = 0; i < NODD && g_n < ROWS; i++) { plain(ODD[i].name, a, sizeof a); plain(ODD[i].what, b, sizeof b); if (strstr(a, want) || strstr(b, want)) g_view[g_n++] = i; }
    snprintf(t, sizeof t, "\"%.24s\"", want); open_list(t, "Cross brings it");
}

// ---- orders, one at a time ----
static void try_end(const char *why) {
    char b[128]; g_try.on = 0; g_order.job.strict = 0;
    snprintf(b, sizeof b, "%s%d tried, %d worked", why, g_try.done, g_try.good); status(b); phone_log("trying: %s", b);
    redraw();
}
static void done(void *result, int st, void *arg) {
    (void)result; (void)arg;
    int i = g_order.item, right = 0, over = 0; enum spawn_code c = st == PHONE_JOB_DONE ? g_order.job.code : SP_CANCELLED;
    const char *name = i >= 0 ? ODD[i].name : "", *why = NULL; char b[128];
    g_order.busy = 0; phone_pref_set_text("busy", "");
    if (i >= 0 && phone_game_pid() != g_order.game) {     // the game closed or crashed meanwhile
        mark(i, UNFINISHED); statusf("The game stopped during %s", name);
        if (g_try.on) try_end("The game stopped. "); else redraw();
        return;
    }
    switch (c) {
    case SP_OK: case SP_INSIDE: right = 1; mark(i, WORKS); break;
    case SP_PARTLY: right = 1; mark(i, PARTLY); break;
    case SP_REFUSED: mark(i, REFUSED); why = "The game refused %s"; break;
    case SP_NOT_LOADED: mark(i, NOT_LOADED); why = "%s didn't load in time"; break;
    case SP_NOT_SEEN: mark(i, NOT_SEEN); why = "No %s turned up. Try somewhere open"; break;
    case SP_DELETED: why = "Taken away"; break;
    case SP_NONE: why = "There's nothing to take away"; break;
    case SP_IN_USE: over = 1; why = "Get out of it first"; break;
    case SP_NOT_READY: over = 1; why = "Load into story mode first"; break;
    case SP_WRONG_GAME: over = 1; why = "This needs GTA VI 01.002.001"; break;
    case SP_HOST: over = 1; why = "Update FruitBasket, then restart the game"; break;
    case SP_AWAY: over = 1; why = "Keep the phone out until it's there"; break;
    default: over = 1; why = "Stopped"; break;
    }
    if (g_try.on && i >= 0) {
        if (over) { snprintf(b, sizeof b, "%s. ", why); try_end(b); return; }
        g_try.done++; g_try.good += right; g_try.next = phone_now() + LOOK_S;
        snprintf(b, sizeof b, "%s: %s", name, right ? (c == SP_PARTLY ? "works, not every part" : "works") : "doesn't work"); status(b);
        redraw(); return;
    }
    if (right) {
        g_again = i; phone_pref_set_text("again", name);
        if (c == SP_INSIDE) statusf("%s. Have fun", name);
        else if (c == SP_PARTLY) statusf("%s is here, but not every part went on", name);
        else statusf("%s is just ahead of you", name);
    } else statusf(why, name);
    redraw();
}
static void own_done(void *result, int st, void *arg) {
    (void)result; (void)arg; g_own.busy = 0;
    enum own_code c = st == PHONE_JOB_DONE ? g_own.job.code : OC_CANCELLED; const char *s = "Stopped";
    switch (c) {
    case OC_READY: g_own.ready_pid = phone_game_pid(); s = "Everything it needs is there"; break;
    case OC_DONE: s = "The story says it's yours now"; break;
    case OC_ALREADY: s = "It's already yours"; break;
    case OC_NOT_CONFIRMED: s = "Asked, but the story didn't confirm it"; break;
    case OC_NO_CAR: s = "Sit in the vehicle and stay in it"; break;
    case OC_NOT_HERE: g_own.ready_pid = 0; s = "It can't be done here. See the list"; break;
    case OC_BROKEN: g_own.ready_pid = 0; s = "Went wrong. Don't save, restart the game"; break;
    case OC_AWAY: s = "Keep the phone out until it's done"; break;
    case OC_NOT_READY: s = "The story isn't ready for it. Try again"; break;
    case OC_WRONG_GAME: s = "This needs GTA VI 01.002.001"; break;
    case OC_HOST: s = "Update FruitBasket, then restart the game"; break;
    case OC_CANCELLED: break;
    }
    status(s); redraw();
}
static void rec_done(void *result, int st, void *arg) {
    (void)result; (void)arg; g_own.busy = g_own.recording = 0; g_any_time = 0;
    enum own_code c = st == PHONE_JOB_DONE ? g_own.rec.code : OC_CANCELLED; char b[96];
    if (c == OC_DONE) { snprintf(b, sizeof b, "register.txt is ready: %d moments, %d registered", g_own.rec.moments, g_own.rec.registered); status(b); }
    else status(c == OC_NOT_CONFIRMED ? "Couldn't watch, but register.txt helps too" : c == OC_WRONG_GAME ? "This needs GTA VI 01.002.001" : c == OC_HOST ? "FruitBasket has no room. Restart the game" : c == OC_NOT_READY ? "Load into story mode first"
              : c == OC_AWAY ? "The game didn't answer. Try again" : c == OC_NOT_HERE ? "Couldn't start or write register.txt" : "Stopped");
    redraw();
}
static void rec_press(void) {
    if (g_own.recording) { g_own.rec.stop = 1; redraw(); return; }
    if (g_own.busy) return;
    if (g_order.busy || g_try.on) { status("Wait for the vehicle first"); return; }
    memset(&g_own.rec, 0, sizeof g_own.rec); g_own.rec.code = OC_CANCELLED; g_any_time = 1;      // also with the phone away
    g_own.busy = g_own.recording = phone_job(rec_run, &g_own.rec, rec_done) > 0; g_own.rec_shown = -1;
    if (!g_own.busy) g_any_time = 0;
    status(g_own.busy ? "Writing it down. Go and register one" : "Couldn't start. Try again"); redraw();
}
static void own_start(enum own_op op) {
    if (g_own.busy) return;
    if (g_order.busy) { status("Wait for the vehicle first"); return; }
    g_own.sure = 0; g_own.job.op = op; g_own.job.code = OC_CANCELLED; g_own.job.lines = 0;
    g_own.busy = phone_job(own_run, &g_own.job, own_done) > 0;
    status(!g_own.busy ? "Couldn't start. Try again" : op == OWN_JOB_CHECK ? "Checking..." : "Registering it. Stay in it..."); redraw();
}
static int start(int i) {                        // i: which one, -1: take the last one away
    if (g_order.busy) return 0;
    if (g_own.busy) { status("Wait until that's done"); return 0; }
    struct spawn_job *j = &g_order.job; char b[96];
    memset(j, 0, sizeof *j); j->code = SP_CANCELLED; j->op = i < 0 ? SPAWN_DELETE : SPAWN_VEHICLE;
    if (i >= 0) {
        const struct odd *o = &ODD[i];
        j->model = o->hash; j->big = o->big; j->replace = g_replace || g_try.on; j->get_in = g_get_in && !g_try.on; j->strict = g_try.on;
        if (o->parts) { j->build.model = o->hash; j->build.n = o->parts; memcpy(j->build.token, ODD_PARTS + o->first, (size_t)o->parts * 4); }
        phone_pref_set_text("busy", o->name);
    }
    g_order.item = i; g_order.game = phone_game_pid(); g_order.since = phone_now();
    g_order.id = phone_job(spawn_run, j, done); g_order.busy = g_order.id > 0;
    if (!g_order.busy) { phone_pref_set_text("busy", ""); status("Couldn't start. Try again"); return 0; }
    if (i < 0) status("Taking it away..."); else { snprintf(b, sizeof b, "Bringing %s...", ODD[i].name); status(b); }
    return 1;
}
static void surprise(void) {
    int pool[NODD], n = 0;
    for (int pass = 0; pass < 2 && !n; pass++) for (int i = 0; i < NODD; i++) if (!failed(i) && i != g_again && (pass || !g_know[i].mark)) pool[n++] = i;
    if (n) start(pool[rand() % n]); else status("None of them has worked here yet");
}

// ---- trying them all ----
static void try_start(int all) {
    if (g_order.busy || g_own.busy) return;
    memset(&g_try, 0, sizeof g_try); g_try.on = 1; g_try.all = all;
    status("Stand somewhere open and keep the phone out"); g_try.next = phone_now() + 2; enter(AT_TRY);
}
static void try_tick(double now) {
    if (!g_try.on || g_order.busy || now < g_try.next) return;
    if (g_try.stop) { try_end("Stopped. "); return; }
    for (int i = 0; i < NODD; i++) {
        if (g_try.tried[i] || (!g_try.all && g_know[i].mark)) continue;
        g_try.tried[i] = 1; if (!start(i)) try_end(""); return;
    }
    try_end("Done. ");
}

static void press(int r) {
    if (r < 0 || r >= g_rows || g_settle) return;
    int w = g_what[r]; g_row_at[g_at] = r;
    if (w != DO_TRY_CLEAR) g_clear_sure = 0;
    if (w != DO_OWN_REGISTER) g_own.sure = 0;
    if (g_try.on && (w < DO_GROUP) && w != DO_TRY_STOP && w != DO_TRY && w != DO_FAVORITES && w != DO_TRY_FAILED && w != DO_CREDITS) { if (w != DO_NOTHING) status("Trying them out. Stop that first"); return; }
    if (w >= 0 && w < NODD) { start(w); return; }
    if (w >= DO_GROUP) { int g = w - DO_GROUP; g_n = 0; for (int i = 0; i < GROUPS[g].count; i++) g_view[g_n++] = GROUPS[g].first + i; open_list(GROUPS[g].name, "Cross brings it, Left makes it a favorite"); return; }
    switch (w) {
    case DO_SURPRISE: surprise(); break;
    case DO_AGAIN: if (g_again >= 0) start(g_again); else status("Pick one first"); break;
    case DO_FAVORITES: open_those("Favorites", is_favorite, "Cross brings it, Left takes it off"); break;
    case DO_SEARCH: g_typing = 1; if (phone_text_input("Find a vehicle", "", 24)) { g_typing = 0; status("Couldn't open the keyboard"); } break;
    case DO_REMOVE: start(-1); break;
    case DO_TRY: enter(AT_TRY); break;
    case DO_CREDITS: enter(AT_CREDITS); break;
    case DO_OWN: enter(AT_OWN); break;
    case DO_RECORD: rec_press(); break;
    case DO_OWN_CHECK: own_start(OWN_JOB_CHECK); break;
    case DO_OWN_REGISTER: if (g_own.busy) break; if (!g_own.sure) { g_own.sure = 1; redraw(); } else own_start(OWN_JOB_REGISTER); break;
    case DO_GET_IN: g_get_in = !g_get_in; phone_pref_set_int("get_in", g_get_in); redraw(); break;
    case DO_REPLACE: g_replace = !g_replace; phone_pref_set_int("replace", g_replace); redraw(); break;
    case DO_TRY_NEW: try_start(0); break;
    case DO_TRY_ALL: try_start(1); break;
    case DO_TRY_STOP: g_try.stop = 1; if (!g_order.busy) g_try.next = 0; redraw(); break;
    case DO_TRY_FAILED: open_those("Didn't work", failed, "Cross tries it again"); break;
    case DO_TRY_CLEAR:
        if (!g_clear_sure) { g_clear_sure = 1; redraw(); break; }
        for (int i = 0; i < NODD; i++) g_know[i].mark = NEW;
        g_clear_sure = 0; save(); status("Forgotten"); redraw(); break;
    }
}
static void left(int r) {
    if (r < 0 || r >= g_rows || g_settle || g_at != AT_LIST || g_what[r] < 0 || g_what[r] >= NODD) return;
    int i = g_what[r]; g_know[i].favorite = !g_know[i].favorite; save();
    if (!g_order.busy) statusf(g_know[i].favorite ? "%s is a favorite" : "%s is no longer a favorite", ODD[i].name);
    redraw();
}

void app_init(void) {
    char b[64];
    g_get_in = phone_pref_int("get_in", 0) != 0; g_replace = phone_pref_int("replace", 1) != 0;
    load();
    phone_pref_text("again", b, sizeof b, ""); g_again = by_name(b);
    phone_pref_text("busy", b, sizeof b, "");      // still there: the console or the app stopped during this one
    int i = by_name(b); if (i >= 0) { mark(i, UNFINISHED); phone_pref_set_text("busy", ""); }
    srand((unsigned)(phone_now() * 1000) ^ (unsigned)getpid());
    if (i >= 0) statusf("%s never finished last time", ODD[i].name); else status("Stand somewhere open");
    go(AT_HOME);
}
void app_tick(double now) {
    static int shown; settle(now); try_tick(now);
    if (g_own.recording && g_at == AT_OWN && g_own.rec_shown != g_own.rec.moments) { g_own.rec_shown = g_own.rec.moments; redraw(); }
    int s = (int)(now - g_order.since);
    if (g_order.busy && g_order.item >= 0 && s > 3 && s != shown) { char b[96]; shown = s; snprintf(b, sizeof b, "Bringing %s... %d s", ODD[g_order.item].name, s); status(b); }
}
void app_event(int ev) {
    if (PHONE_EV_IS_ROW(ev)) { press(PHONE_EV_ROW_OF(ev)); return; }
    if (PHONE_EV_IS_ROW_LEFT(ev)) { left(PHONE_EV_ROW_OF(ev)); return; }
    if (PHONE_EV_IS_ROW_FOCUS(ev)) { if (!g_settle) g_focus = PHONE_EV_ROW_OF(ev); return; }
    if (ev == PHONE_EV_PAGE(0)) {                // Circle: up. Right after a place opened it's an event from before
        if (g_at == AT_HOME) return;
        if (phone_now() - g_opened < 0.6) phone_page(1); else go(AT_HOME);
    } else if (ev == PHONE_EV_SHOWN) {
        if (g_at != AT_HOME) phone_page(1);
        g_settle = phone_now() + SETTLE_S;
    } else if (ev == PHONE_EV_TEXT) {
        char t[PHONE_TEXT_MAX * 3 + 1]; if (!g_typing) return;
        g_typing = 0; if (phone_text_input_result(t, sizeof t) == PHONE_TEXT_OK) search(t);
    }
}
