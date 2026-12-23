#ifndef MONAD_H
#define MONAD_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __wasm__
#define MONAD_EXPORT __attribute__((visibility("default")))
#else
#define MONAD_EXPORT
#endif

#define MONAD_MAGIC_U32            0x31444e4du
#define MONAD_LATTICE_MODULUS      1474560000u
#define MONAD_GOOD_THOMAS_RING     840u
#define MONAD_RING_LEN             256u
#define MONAD_PBIT_SLAB_BYTES      237600u
#define MONAD_RING_ARENA_BYTES     65536u
#define MONAD_RESIDENT_BYTES       (MONAD_PBIT_SLAB_BYTES + MONAD_RING_ARENA_BYTES)

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t layer_idx;
    uint32_t n_elems;
    uint32_t n_rings;
    uint32_t top_k;
    uint32_t lattice_mod;
    uint32_t flags;
    uint64_t seed_key;
    uint64_t seal_lo;
    uint64_t seal_hi;
} monad_echo_hdr_t;

_Static_assert(sizeof(monad_echo_hdr_t) == 56u, "monad_echo_hdr_t must be 56 b");

typedef struct {
    uint32_t ok;
    uint32_t lattice_mod;
    uint32_t good_thomas_n;
    uint32_t rings_run;
    uint32_t elems_processed;
    uint32_t encoded_bytes;
    uint32_t resident_bytes;
    uint32_t ring_rewind_errors;
    uint32_t gt_parseval_ok;
    uint32_t parseval_ok;
    uint32_t tamper_refused;
    uint32_t cos_q16;
    uint32_t gt_max_err_q24;
    uint32_t compression_q8;
    uint64_t echo_digest;
    uint64_t gt_digest;
    uint64_t lattice_digest;
} monad_selftest_report_t;

_Static_assert(sizeof(monad_selftest_report_t) == 80u, "monad_selftest_report_t must be 80 b");

MONAD_EXPORT uint32_t monad_resident_slab_bytes(void);
MONAD_EXPORT uint32_t monad_lattice_step(uint32_t u, uint32_t omega, uint32_t steps);
MONAD_EXPORT uint32_t monad_lattice_rewind(uint32_t u, uint32_t omega, uint32_t steps);

MONAD_EXPORT int32_t monad_echo_lattice(
    uint32_t      layer_idx,
    const float  *weights_f32,
    uint32_t      n_elems,
    uint32_t      top_k_per_ring,
    uint64_t      seed_key,
    uint8_t      *out_buf,
    size_t        out_cap,
    size_t       *out_written,
    float        *out_cos
);

MONAD_EXPORT int32_t monad_reconstruct_lattice(
    const uint8_t    *echo_buf,
    size_t            echo_len,
    uint64_t          seed_key,
    float            *out_weights,
    uint32_t          out_cap,
    monad_echo_hdr_t *hdr_out
);

MONAD_EXPORT int32_t monad_echo_bf16_slab(
    uint32_t       layer_idx,
    const uint8_t *raw_bf16,
    uint32_t       n_elems,
    uint32_t       top_k_per_ring,
    uint64_t       seed_key,
    uint8_t       *out_buf,
    size_t         out_cap,
    size_t        *out_written,
    float         *out_cos,
    uint32_t      *out_tamper_ok
);

MONAD_EXPORT uint64_t monad_selftest(monad_selftest_report_t *rep_out);
MONAD_EXPORT monad_selftest_report_t *monad_report_ptr(void);

#ifdef __cplusplus
}
#endif

#endif
