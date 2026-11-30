<!-- SPDX-License-Identifier: Apache-2.0 -->

# API reference — nexora-compress

Exact declarations below are reproduced from public headers; headers are canonical. Existing C symbols are retained.

## structural_compression.h

`include/structural_compression.h` is canonical.

```c
#ifndef STRUCTURAL_COMPRESSION_H
#define STRUCTURAL_COMPRESSION_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define SC_HEADER_SIZE 16u
typedef struct { uint8_t label, arity; } sc_token;
typedef struct { uint32_t max_tokens; uint16_t max_depth, max_unique_nodes; } sc_config;
typedef enum { SC_OK=0, SC_ERR_ARGUMENT, SC_ERR_CONFIG, SC_ERR_ARENA, SC_ERR_OUTPUT, SC_ERR_TREE, SC_ERR_FORMAT, SC_ERR_OVERFLOW } sc_status;
typedef enum { SC_MODE_RAW=0, SC_MODE_DAG=1 } sc_mode;
typedef struct { sc_mode mode; uint32_t raw_bytes, encoded_bytes, unique_nodes; int32_t savings; } sc_metrics;
typedef struct { uint64_t completed_encodes, completed_decodes, raw_fallbacks, dag_emits; size_t arena_high_water; } sc_stats;
typedef struct sc_ctx { uint32_t _magic; sc_config config; void *_nodes, *_token_stack, *_stage, *_frames, *_marks; size_t _arena_size; sc_stats _stats; } sc_ctx;
sc_status sc_memory_requirements(sc_config config, size_t *bytes, size_t *alignment);
sc_status sc_init(sc_ctx *ctx, void *arena, size_t arena_size, sc_config config);
sc_status sc_measure(sc_ctx *ctx, const sc_token *tokens, uint32_t count, size_t *required, sc_metrics *metrics);
sc_status sc_encode(sc_ctx *ctx, const sc_token *tokens, uint32_t count, uint8_t *out, size_t capacity, size_t *written, sc_metrics *metrics);
sc_status sc_probe(const uint8_t *encoded, size_t bytes, uint16_t *token_count, sc_mode *mode);
sc_status sc_decode(sc_ctx *ctx, const uint8_t *encoded, size_t bytes, sc_token *tokens_out, size_t capacity, size_t *written);
void sc_reset(sc_ctx *ctx);
sc_status sc_get_stats(const sc_ctx *ctx, sc_stats *stats);
/* CRC-32/ISO-HDLC: reflected polynomial 0xEDB88320, init/final XOR FFFFFFFF; CRC("123456789")=CBF43926. */
#ifdef __cplusplus
}
#endif
#endif

```
