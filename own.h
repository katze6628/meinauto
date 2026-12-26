// The player's own vehicle: registering the one they sit in with the story, through the story's own scripts (cave/own.c).
#pragma once
#include <stdint.h>
enum own_op { OWN_JOB_CHECK, OWN_JOB_REGISTER };
enum own_code {
    OC_READY,            // everything it needs is there
    OC_DONE, OC_ALREADY, // the story now names this vehicle, or did already
    OC_NOT_CONFIRMED,    // asked, but the story didn't name it in time
    OC_NO_CAR,           // the player isn't sitting in a vehicle
    OC_NOT_HERE,         // something it needs isn't as expected: nothing was called
    OC_BROKEN,           // a script call didn't come back right: only after a restart of the game again
    OC_AWAY, OC_NOT_READY, OC_WRONG_GAME, OC_HOST, OC_CANCELLED,
};
#define OWN_LINES 18
struct own_job {
    enum own_op op;
    enum own_code code;
    char line[OWN_LINES][2][64]; int lines;     // what it found, for the screen
};
void *own_run(void *job);                       // phone_job work
