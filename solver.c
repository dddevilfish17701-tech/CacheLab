/*
 * solver.c - Cache Lab Bonus: reverse-engineer a mystery cache.
 *
 * Every cache_load is a real access that changes replacement state, so a
 * whole-set re-read would evict the very blocks being observed. Each probe
 * below therefore uses a fresh flush and reads back only one block; the
 * experiment is repeated and the results voted on.
 *
 *   b  : load block 0, probe offsets 1,2,4,...; first miss is 2^b.
 *   E  : stride 2^9 blocks maps every probe to set 0. For each position k,
 *        flush, load 16 blocks, read back only block k. The number of
 *        positions that survive equals E under LRU/FIFO and averages E
 *        under RANDOM.
 *   s  : for candidate stride 2^sc, flush, load 2E blocks, read back block
 *        0. With sc < s the blocks spread out and block 0 survives; with
 *        sc >= s they collide and block 0 is evicted. The first colliding
 *        sc is s.
 *   write_allocate: one store miss, then a load at the same address.
 *   policy: fill the set, touch block 0, bring in a new block, then read
 *        blocks 0 and 1. LRU keeps 0/evicts 1, FIFO the reverse; repeated
 *        runs separate both from RANDOM.
 */
#include "solver.h"

/* Address of the k-th block mapped to set 0 (stride 2^9 blocks). */
static uint32_t set0_addr(int k, int b)
{
    return (uint32_t)k << (9 + b);
}

void solve(void)
{
    const int REPS = 50;
    int b = 0, s = 0, E = 0, policy = POLICY_LRU, write_allocate = 0;
    int sc, k, t, rep;
    int evotes[16];
    int total;
    int K, step, mc;
    int n1;
    int lru_runs = 0, fifo_runs = 0;
    static const int ecand[9] = {1, 2, 3, 4, 5, 6, 8, 12, 16};
    int best_e, best_dist, dist, ci;

    for (k = 0; k < 16; k++)
        evotes[k] = 0;

    /* ---- b: block offset bits ---- */
    cache_flush();
    cache_load(0);
    while (b < 31 && cache_load(1u << b))
        b++;

    /* ---- E: associativity. Independent experiment per position. ---- */
    for (k = 0; k < 16; k++) {
        for (rep = 0; rep < REPS; rep++) {
            cache_flush();
            for (t = 0; t < 16; t++)
                cache_load(set0_addr(t, b));
            evotes[k] += cache_load(set0_addr(k, b));
        }
    }
    total = 0;
    for (k = 0; k < 16; k++)
        total += evotes[k];
    /* avg survivors = total/REPS; snap to the nearest allowed E value. */
    best_e = ecand[0];
    best_dist = total - REPS * best_e;
    if (best_dist < 0)
        best_dist = -best_dist;
    for (ci = 1; ci < 9; ci++) {
        dist = total - REPS * ecand[ci];
        if (dist < 0)
            dist = -dist;
        if (dist < best_dist) {
            best_dist = dist;
            best_e = ecand[ci];
        }
    }
    E = best_e;

    /* ---- s: set index bits ---- */
    K = 2 * E;
    for (sc = 1; sc <= 9; sc++) {
        step = 1 << (sc + b);
        mc = 0;
        for (rep = 0; rep < REPS; rep++) {
            cache_flush();
            for (k = 0; k < K; k++)
                cache_load((uint32_t)k * step);
            if (!cache_load(0))
                mc++;
        }
        if (mc >= REPS / 3) {        /* block 0 consistently evicted */
            s = sc;
            break;
        }
    }

    /* ---- write_allocate: two probes ---- */
    cache_flush();
    cache_store(0);
    write_allocate = cache_load(0);   /* hit only if the store miss allocated */

    /* ---- replacement policy ---- */
    if (E > 1) {
        for (rep = 0; rep < 60; rep++) {
            cache_flush();
            for (k = 0; k < E; k++)
                cache_load(set0_addr(k, b));
            cache_load(set0_addr(0, b));   /* touch block 0 */
            cache_load(set0_addr(E, b));   /* new block forces a replacement */
            /* Read only block 1: LRU evicted it, FIFO evicted block 0.
               Reading block 0 too would add another replacement under FIFO. */
            n1 = cache_load(set0_addr(1, b));
            if (n1)
                fifo_runs++;
            else
                lru_runs++;
        }
        if (lru_runs == 60)
            policy = POLICY_LRU;
        else if (fifo_runs == 60)
            policy = POLICY_FIFO;
        else
            policy = POLICY_RANDOM;
    }

    report(b, s, E, policy, write_allocate);
}
