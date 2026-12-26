// What own.c and rec.c share.
#pragma once
#include <stdint.h>
#include "own.h"
#ifndef F_SCRIPT_CALL                      // (the tests have their own)
#define F_SCRIPT_CALL  0x164f2d0ull        // (thread, {offset, program} *, argc, args *, results *, how many)
#define F_HEAP_ENTER   0x164d160ull        // (saved *, which)
#define F_HEAP_LEAVE   0x164cca0ull        // (saved *)
#endif
#define NCAND 40
struct cand { uint64_t instance, thread, root, statics; uint32_t id, name; int imports, has, step; };
extern struct cand g_cand[NCAND]; extern int g_ncand;     // the scripts found
extern const uint32_t NAMES[];                            // the five the registration needs
#define NNAMES 5
enum own_code own_prepare(void);                          // the game's there, our code is in
int own_scripts(double seconds);                          // looks for the scripts that run now, into g_cand: 0, or -1
void own_learn(const struct cand *c);                     // a script worth a look next time (instance, thread, root, statics)
struct program { uint64_t at; uint32_t name, nimports, len; uint64_t code, types, imports; };
struct import { uint64_t program; uint32_t name, statics, first, types; };
// Both only for a script that runs now, or one that it has linked.
const struct program *program_at(uint64_t at);            // NULL: not a script
int imports_of(uint64_t program, struct import *out, int max);
int read_script(uint64_t at, void *out, uint32_t n);      // 0: read. Anything in a script's own memory
