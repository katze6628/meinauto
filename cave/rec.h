/* What rec.c (the app) and cave/rec.c share: what the game's script did when it used one of three natives. */
#pragma once
#define REC_MAX 10           /* room for so many at a time: the app empties them (FruitBasket has 64 KB for all apps) */
#define REC_KEEP 3           /* the first ones aren't for merely reading the mark */
#define REC_FRAMES 10
#define REC_CELLS 8
#define REC_SEEN 64
struct rec {
    unsigned done, site, argc, frames;                   /* done: 0 free, 2 being written, 1 for the app */
    unsigned seq, pad;
    unsigned long long tls, thread, args[8], t[20];      /* the script thread's first 0xa0 bytes */
    unsigned long long frame[REC_FRAMES][7], cell[REC_FRAMES][REC_CELLS], back[24];
};
struct recs {
    unsigned magic, on, n, nseen, lost, pad;
    unsigned char orig[3][16];                           /* the game's own bytes at the three sites */
    unsigned long long seen[REC_SEEN];
    struct rec r[REC_MAX];
};
#define REC_MAGIC 0x4d524543
#define REC_SERIAL 0x45eebd7dull                         /* the mark a registered vehicle carries */
