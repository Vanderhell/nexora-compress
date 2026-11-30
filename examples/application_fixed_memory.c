/* Synthetic repeated subtree sequence, not an application benchmark. */
#include "structural_compression.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    sc_ctx context;
    union { max_align_t align; unsigned char bytes[32768]; } arena;
    const sc_config config = {32u, 16u, 24u};
    const sc_token input[] = {
        {10u,0u},{11u,0u},{12u,2u},
        {10u,0u},{11u,0u},{12u,2u},
        {13u,2u}
    };
    sc_token decoded[16];
    uint8_t frame[128];
    sc_metrics metrics;
    size_t need, alignment, written, count;
    if (sc_memory_requirements(config, &need, &alignment) != SC_OK ||
        need > sizeof arena.bytes || (uintptr_t)arena.bytes % alignment != 0u) return 1;
    if (sc_init(&context, arena.bytes, sizeof arena.bytes, config) != SC_OK) return 2;
    if (sc_encode(&context, input, 7u, frame, sizeof frame, &written, &metrics) != SC_OK ||
        sc_decode(&context, frame, written, decoded, 16u, &count) != SC_OK ||
        count != 7u) return 3;
    printf("synthetic tree encoded as %s; frame bytes=%zu\n",
           metrics.mode == SC_MODE_DAG ? "DAG" : "RAW", written);
    return 0;
}
