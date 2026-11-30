#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "structural_compression.h"
#include <stdio.h>
#include <stdlib.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif

#define MAX_N 256u
#define MAX_FRAME (SC_HEADER_SIZE + 2u * MAX_N)
#define SAMPLES 101u
#define BATCH 50u

static void sort(uint64_t *v, size_t n) {
    size_t i, j;
    for (i = 1; i < n; ++i) {
        uint64_t x = v[i];
        j = i;
        while (j && v[j - 1] > x) { v[j] = v[j - 1]; --j; }
        v[j] = x;
    }
}

static uint64_t monotonic_ns(void) {
#if defined(_WIN32)
    static LARGE_INTEGER frequency;
    LARGE_INTEGER now;
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    return (uint64_t)(now.QuadPart / frequency.QuadPart) * 1000000000ull +
           (uint64_t)(now.QuadPart % frequency.QuadPart) * 1000000000ull /
               (uint64_t)frequency.QuadPart;
#else
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) return 0;
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
#endif
}

static int run_case(sc_ctx *ctx, const char *name, const sc_token *tokens, uint32_t n,
                    uint8_t *encoded, sc_token *decoded) {
    sc_metrics m;
    size_t size, written, out_count;
    uint64_t enc_times[SAMPLES], dec_times[SAMPLES];
    size_t s;
    if (sc_measure(ctx, tokens, n, &size, &m) != SC_OK ||
        sc_encode(ctx, tokens, n, encoded, MAX_FRAME, &written, &m) != SC_OK ||
        sc_decode(ctx, encoded, written, decoded, MAX_N, &out_count) != SC_OK ||
        out_count != n) return 0;
    for (s = 0; s < SAMPLES; ++s) {
        unsigned i;
        uint64_t begin = monotonic_ns();
        for (i = 0; i < BATCH; ++i)
            if (sc_encode(ctx, tokens, n, encoded, MAX_FRAME, &written, NULL) != SC_OK) return 0;
        enc_times[s] = monotonic_ns() - begin;
        begin = monotonic_ns();
        for (i = 0; i < BATCH; ++i)
            if (sc_decode(ctx, encoded, written, decoded, MAX_N, &out_count) != SC_OK) return 0;
        dec_times[s] = monotonic_ns() - begin;
    }
    sort(enc_times, SAMPLES);
    sort(dec_times, SAMPLES);
    printf("%-20s N=%3u U=%3u/%-3u mode=%s raw_frame=%4u encoded=%4zu bits/token=%6.2f ",
           name, (unsigned)n, (unsigned)m.unique_nodes, (unsigned)n,
           m.mode == SC_MODE_DAG ? "DAG" : "RAW", (unsigned)m.raw_bytes,
           written, (8.0 * (double)written) / (double)n);
    printf("encode_us[p50/p95/p99/max]=%.2f/%.2f/%.2f/%.2f ",
           (double)enc_times[50] / (1000.0 * BATCH), (double)enc_times[95] / (1000.0 * BATCH),
           (double)enc_times[99] / (1000.0 * BATCH), (double)enc_times[100] / (1000.0 * BATCH));
    printf("decode_us[p50/p95/p99/max]=%.2f/%.2f/%.2f/%.2f\n",
           (double)dec_times[50] / (1000.0 * BATCH), (double)dec_times[95] / (1000.0 * BATCH),
           (double)dec_times[99] / (1000.0 * BATCH), (double)dec_times[100] / (1000.0 * BATCH));
    return 1;
}

int main(void) {
    sc_config cfg = {MAX_N, 256, 256};
    size_t arena_size, alignment;
    void *arena;
    sc_ctx ctx;
    sc_token tokens[MAX_N], decoded[MAX_N];
    uint8_t encoded[MAX_FRAME];
    unsigned i, p;
    if (sc_memory_requirements(cfg, &arena_size, &alignment) != SC_OK) return 2;
    printf("host benchmark: caller arena=%zu bytes (alignment=%zu); monotonic timer resolution; samples=%u, batch=%u\n",
           arena_size, alignment, SAMPLES, BATCH);
    arena = malloc(arena_size);
    if (!arena || sc_init(&ctx, arena, arena_size, cfg) != SC_OK) return 2;

    tokens[0] = (sc_token){ 42, 0 };
    if (!run_case(&ctx, "single node", tokens, 1, encoded, decoded)) return 3;

    for (i = 0; i < 64; ++i) tokens[i] = (sc_token){ (uint8_t)(i & 1u), i ? 1 : 0 };
    if (!run_case(&ctx, "deep unary", tokens, 64, encoded, decoded)) return 3;

    {
        struct walk_frame { unsigned depth, state; } walk[16];
        size_t top = 0;
        p = 0;
        walk[top++] = (struct walk_frame){ 4, 0 };
        while (top) {
            struct walk_frame *f = &walk[top - 1];
            if (f->depth == 0) {
                tokens[p++] = (sc_token){ 1, 0 };
                --top;
            } else if (f->state == 0) {
                f->state = 1;
                walk[top++] = (struct walk_frame){ f->depth - 1, 0 };
            } else if (f->state == 1) {
                f->state = 2;
                walk[top++] = (struct walk_frame){ f->depth - 1, 0 };
            } else {
                tokens[p++] = (sc_token){ 7, 2 };
                --top;
            }
        }
        if (!run_case(&ctx, "balanced binary", tokens, p, encoded, decoded)) return 3;
    }

    p = 0;
    for (i = 0; i < 6; ++i) {
        tokens[p++] = (sc_token){ 1, 0 };
        tokens[p++] = (sc_token){ 2, 0 };
        tokens[p++] = (sc_token){ 3, 2 };
        if (i) tokens[p++] = (sc_token){ 4, 2 };
    }
    if (!run_case(&ctx, "repeated motif", tokens, p, encoded, decoded)) return 3;

    p = 0;
    for (i = 0; i < 32; ++i) tokens[p++] = (sc_token){ (uint8_t)(i & 1u), 0 };
    for (i = 0; i < 31; ++i) tokens[p++] = (sc_token){ (uint8_t)((i + 1u) & 1u), 2 };
    if (!run_case(&ctx, "alternating labels", tokens, p, encoded, decoded)) return 3;

    free(arena);
    return 0;
}
