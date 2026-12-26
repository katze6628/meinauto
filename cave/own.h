/* What the app and cave/own.c share: one block of the game's memory. */
#pragma once
typedef unsigned long long u64;
typedef unsigned int u32;
typedef unsigned char u8;
enum { P_SHARED, P_STORY, P_VEHICLES, P_LISTS, P_NATIVE, NPROGRAMS };
enum { OWN_LOOK, OWN_REGISTER, OWN_FINISH };
enum { ARM_OK, ARM_THREAD, ARM_BUSY, ARM_STACK };
enum { OWN_OK, OWN_NO_SERVICE, OWN_NO_GARAGE, OWN_NOT_AT_REST, OWN_BROKEN };
struct own {
    u64 orig, thread, script_call, heap_enter, heap_leave;
    u64 instance, root;              /* the story's script: one thread object serves many, so it's known by these */
    u64 services;                    /* where the story keeps its services object */
    u64 program[NPROGRAMS];
    u64 car[2], item[2];
    u32 op, who, armed, done, broken, result, in_use, tracked, cars, calls, last, pad;
};
struct look { u64 thread, tls, instance, statics, root, id; };
#define OWN_THUNK 16
#define OWN_DATA_AT 23               /* the data block's address in the thunk's code */
