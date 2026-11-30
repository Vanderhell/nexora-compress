#include "structural_compression.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    sc_ctx context;
    union { max_align_t align; unsigned char bytes[32768]; } arena;
    const sc_config config = {32u, 16u, 24u};
    const sc_token input[] = {{1u,0u},{2u,0u},{3u,2u},{1u,0u},{2u,0u},{3u,2u},{4u,2u}};
    sc_token output[16];
    uint8_t encoded[128];
    size_t need, alignment, written, decoded;
    sc_metrics metrics;
    if (sc_memory_requirements(config, &need, &alignment) != SC_OK ||
        need > sizeof arena.bytes || (uintptr_t)arena.bytes % alignment != 0u) return 1;
    if (sc_init(&context, arena.bytes, sizeof arena.bytes, config) != SC_OK) return 2;
    if (sc_encode(&context, input, 7u, encoded, sizeof encoded, &written, &metrics) != SC_OK ||
        sc_decode(&context, encoded, written, output, 16u, &decoded) != SC_OK ||
        decoded != 7u) return 3;
    printf("mode=%d bytes=%zu roundtrip=%s\n", (int)metrics.mode, written,
           "verified by decoded token count");
    return 0;
}
