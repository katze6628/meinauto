// What own.c and rec.c share.
#pragma once
#include <stdint.h>
#include "own.h"
#ifndef F_SCRIPT_CALL                      // (the tests have their own)
#define F_SCRIPT_CALL  0x164f2d0ull        // (thread, {offset, program} *, argc, args *, results *, how many)
#define F_HEAP_ENTER   0x164d160ull        // (saved *, which)
#define F_HEAP_LEAVE   0x164cca0ull        // (saved *)
#define D_SCRIPTS      0xdc2f518ull        // every script program loaded: +0x10 slots, +0x38 -> them, +0x40 how far apart, +0x58 -> a bit each: in use
#endif
#define NCAND 40
struct cand { uint64_t thread, tls, root; uint32_t name; int imports, has, step; };
extern struct cand g_cand[NCAND]; extern int g_ncand;     // the scripts found
extern const uint32_t NAMES[];                            // the five the registration needs
#define NNAMES 5
enum own_code own_prepare(void);                          // the game's there, our code is in
int own_scripts(double seconds);                          // looks for the scripts that run now, into g_cand: 0, or -1
void own_learn(uint64_t thread, uint64_t tls);            // a script thread worth a look, next time
uint32_t name_of(uint64_t program);                       // 0: no script program there
int all_loaded(uint64_t *programs, int max);              // every script the game has loaded
uint64_t loaded(uint32_t name);
