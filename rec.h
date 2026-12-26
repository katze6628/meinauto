// Writing down how the game registers a vehicle: what its scripts do meanwhile, into register.txt.
#pragma once
#include "own.h"
struct rec_job { volatile int stop, moments, registered; enum own_code code; int unhooked; };
void *rec_run(void *job);         // phone_job work: until stop, the game closes, or REC_LIMIT_S
void rec_path(char *p, unsigned n);
#define REC_LIMIT_S 1800
