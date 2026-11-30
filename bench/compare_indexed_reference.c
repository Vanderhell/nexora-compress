#define _POSIX_C_SOURCE 200809L
#include "../tests/reference_tree_codec.c"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static sc_token tokens[2047];
static uint8_t indexed_frame[SC_HEADER_SIZE + 2u * 2047u];
static uint8_t reference_frame[SC_HEADER_SIZE + 2u * 2047u];
static uint64_t indexed_ns[101], linear_ns[101];
static uint32_t rng = 0xC0DEC008u;
typedef struct { uint16_t id, count, depth; } linear_slot;
static ref_node linear_nodes[8192];
static linear_slot linear_stack[2047];

static uint32_t next_random(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static uint32_t emit_perfect(uint32_t depth, int random_labels, uint32_t *pos) {
    uint32_t left, right;
    if (depth == 0) {
        tokens[(*pos)++] = (sc_token){ random_labels ? (uint8_t)next_random() : 0x31, 0 };
        return 1;
    }
    left = emit_perfect(depth - 1, random_labels, pos);
    right = emit_perfect(depth - 1, random_labels, pos);
    (void)left; (void)right;
    tokens[(*pos)++] = (sc_token){ random_labels ? (uint8_t)next_random() : 0x72, 2 };
    return 1;
}

static uint64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) abort();
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

static void sort(uint64_t *v) {
    for (size_t i = 1; i < 101; ++i) {
        uint64_t x = v[i];
        size_t j = i;
        while (j && v[j - 1] > x) { v[j] = v[j - 1]; --j; }
        v[j] = x;
    }
}

/* Former SC-008 lookup strategy with the current validation and frame work. */
static size_t linear_encode(const sc_token *input, uint32_t n, uint8_t *out,
                            unsigned *mode, unsigned *unique) {
    size_t sp = 0, pos = 16, raw = 16u + 2u * n, dag = 20u;
    uint16_t u = 0, root = 0;
    uint32_t i;
    for (i = 0; i < n; ++i) {
        uint8_t ar = input[i].arity;
        uint16_t left = 0, right = 0, count = 1, depth = 1, id;
        int found = -1;
        if (ar > 2 || sp < ar) abort();
        if (ar) {
            linear_slot q = linear_stack[--sp];
            left = q.id; count = (uint16_t)(count + q.count);
            depth = (uint16_t)(q.depth + 1u);
        }
        if (ar == 2) {
            linear_slot q = linear_stack[--sp];
            right = left; left = q.id;
            count = (uint16_t)(count + q.count);
            if ((uint16_t)(q.depth + 1u) > depth) depth = (uint16_t)(q.depth + 1u);
        }
        for (uint16_t j = 0; j < u; ++j) {
            ref_node *q = &linear_nodes[j];
            if (q->label == input[i].label && q->arity == ar &&
                (ar == 0 || q->left == left) && (ar < 2 || q->right == right)) {
                found = j; break;
            }
        }
        if (found < 0) {
            if (u >= 8192) abort();
            id = u++;
            linear_nodes[id] = (ref_node){ input[i].label, ar,
                ar ? (int)left : -1, ar == 2 ? (int)right : -1 };
        } else id = (uint16_t)found;
        linear_stack[sp++] = (linear_slot){ id, count, depth };
    }
    if (sp != 1) abort();
    root = linear_stack[0].id;
    for (i = 0; i < u; ++i) dag += 2u + 2u * linear_nodes[i].arity;
    *mode = dag < raw ? 1u : 0u; *unique = u;
    out[0]='S'; out[1]='C'; out[2]='0'; out[3]='8'; out[4]=1; out[5]=(uint8_t)*mode;
    put16(out+6,n); put32(out+8,(unsigned)((*mode ? dag : raw)-16u)); put32(out+12,0);
    if (*mode) {
        put16(out+pos,u); put16(out+pos+2u,root); pos+=4u;
        for (i = 0; i < u; ++i) {
            ref_node *q=&linear_nodes[i]; out[pos++]=q->label; out[pos++]=q->arity;
            if (q->arity) { put16(out+pos,(unsigned)q->left); pos+=2u; }
            if (q->arity==2) { put16(out+pos,(unsigned)q->right); pos+=2u; }
        }
        pos=dag;
    } else {
        for (i=0;i<n;++i) { out[pos++]=input[i].label; out[pos++]=input[i].arity; }
    }
    {
        unsigned c = 0xffffffffu;
        for (i = 0; i < 12; ++i) c = crc_byte(c, out[i]);
        for (i = 16; i < pos; ++i) c = crc_byte(c, out[i]);
        put32(out + 12, c ^ 0xffffffffu);
    }
    return pos;
}

static void run_case(const char *name, uint32_t n, uint16_t depth, int random_labels) {
    sc_config cfg = { n, depth, (uint16_t)n };
    sc_ctx ctx;
    sc_metrics metrics;
    size_t arena_size, alignment, written;
    uint8_t *allocation, *arena;
    uint64_t start, init_ns;
    unsigned ref_mode = 0, ref_unique = 0, linear_mode = 0, linear_unique = 0;
    size_t ref_size = 0, linear_size = 0;

    if (n == 2047) {
        uint32_t pos = 0;
        rng = 0xC0DEC008u;
        (void)emit_perfect(10, random_labels, &pos);
        if (pos != n) abort();
        if (!random_labels && strcmp(name, "near_unique_N2047") == 0)
            tokens[0].label ^= 0x5Au;
    } else {
        uint32_t pos = 0;
        (void)emit_perfect(5, random_labels, &pos);
        if (pos != n) abort();
    }
    if (sc_memory_requirements(cfg, &arena_size, &alignment) != SC_OK) abort();
    allocation = (uint8_t *)malloc(arena_size + alignment);
    if (!allocation) abort();
    arena = allocation + (alignment - (uintptr_t)allocation % alignment) % alignment;
    start = now_ns();
    if (sc_init(&ctx, arena, arena_size, cfg) != SC_OK) abort();
    init_ns = now_ns() - start;
    for (size_t i = 0; i < 101; ++i) {
        start = now_ns();
        linear_size = linear_encode(tokens, n, reference_frame, &linear_mode, &linear_unique);
        linear_ns[i] = now_ns() - start;
        start = now_ns();
        if (sc_encode(&ctx, tokens, n, indexed_frame, sizeof indexed_frame,
                      &written, &metrics) != SC_OK) abort();
        indexed_ns[i] = now_ns() - start;
        {
            int linear_matches = linear_size == written &&
                linear_mode == (unsigned)metrics.mode &&
                linear_unique == metrics.unique_nodes &&
                memcmp(reference_frame, indexed_frame, written) == 0;
        ref_size = ref_encode(tokens, n, reference_frame, &ref_mode, &ref_unique);
        if (!linear_matches || ref_size != written ||
            ref_mode != (unsigned)metrics.mode || ref_unique != metrics.unique_nodes ||
            memcmp(reference_frame, indexed_frame, written)) {
            fprintf(stderr, "%s canonical reference mismatch\n", name); abort();
        }
        }
    }
    sort(indexed_ns); sort(linear_ns);
    printf("%s,N=%u,U=%u,mode=%s,frame=%zu,arena=%zu,init_ns=%llu,"
           "linear_encode_ns[p50/p95/p99/max]=%llu/%llu/%llu/%llu,"
           "indexed_encode_ns[p50/p95/p99/max]=%llu/%llu/%llu/%llu,"
           "p50_speedup=%.3f,canonical=PASS\n",
           name, n, metrics.unique_nodes, metrics.mode == SC_MODE_DAG ? "DAG" : "RAW",
           written, arena_size, (unsigned long long)init_ns,
           (unsigned long long)linear_ns[50], (unsigned long long)linear_ns[95],
           (unsigned long long)linear_ns[99], (unsigned long long)linear_ns[100],
           (unsigned long long)indexed_ns[50], (unsigned long long)indexed_ns[95],
           (unsigned long long)indexed_ns[99], (unsigned long long)indexed_ns[100],
           indexed_ns[50] ? (double)linear_ns[50] / (double)indexed_ns[50] : 0.0);
    free(allocation);
}

int main(void) {
    puts("COMPARISON: original exact linear reference encoder vs hash-indexed SC-008; same inputs; full canonical frame equality required");
    run_case("exact_N63", 63, 16, 0);
    run_case("random_N63", 63, 16, 1);
    run_case("exact_N2047", 2047, 16, 0);
    run_case("near_unique_N2047", 2047, 16, 0);
    run_case("random_N2047", 2047, 16, 1);
    return 0;
}
