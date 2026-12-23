#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../include/monad.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "bench") == 0) {
        static float slab[65536];
        static uint8_t out[32768];
        for (uint32_t i = 0u; i < 65536u; ++i) {
            slab[i] = (float)((int32_t)((i * 17u) % 128u) - 64) * 0.015625f;
        }
        uint32_t rounds = 64u;
        size_t wr = 0u;
        double t0 = now_ms();
        uint64_t acc = 0ULL;
        for (uint32_t r = 0u; r < rounds; ++r) {
            if (monad_echo_lattice(r, slab, 65536u, 16u, 0x5dc71a433757960cULL, out, sizeof(out), &wr, NULL) != 0) return 2;
            acc ^= ((uint64_t)out[40] << 8) ^ (uint64_t)wr;
        }
        double dt = now_ms() - t0;
        double f32_mb = ((double)rounds * 65536.0 * 4.0) / 1048576.0;
        double mb_s = f32_mb / (dt / 1000.0);
        printf("{\"status\":\"pass\",\"weights\":%u,\"f32_mib\":%.2f,\"folded_mib\":%.2f,\"ratio_x\":%.2f,\"elapsed_ms\":%.3f,\"mib_per_s\":%.2f,\"sink\":\"0x%016llx\"}\n",
               rounds * 65536u, f32_mb, ((double)rounds * (double)wr) / 1048576.0,
               ((double)(65536u * 4u)) / (double)wr, dt, mb_s, (unsigned long long)acc);
        return 0;
    }

    monad_selftest_report_t r;
    uint64_t h = monad_selftest(&r);
    printf("{\"status\":\"%s\",\"lattice_mod\":%u,\"good_thomas_n\":%u,\"rings\":%u,\"elems\":%u,"
           "\"encoded_bytes\":%u,\"resident_bytes\":%u,\"ring_rewind_errors\":%u,"
           "\"gt_parseval_ok\":%u,\"parseval_ok\":%u,\"tamper_refused\":%u,"
           "\"cos_q16\":%u,\"compression_q8\":%u,"
           "\"echo_digest\":\"0x%016llx\",\"gt_digest\":\"0x%016llx\",\"lattice_digest\":\"0x%016llx\"}\n",
           (h != 0ULL && r.ok == 1u) ? "pass" : "fail",
           r.lattice_mod, r.good_thomas_n, r.rings_run, r.elems_processed,
           r.encoded_bytes, r.resident_bytes, r.ring_rewind_errors,
           r.gt_parseval_ok, r.parseval_ok, r.tamper_refused,
           r.cos_q16, r.compression_q8,
           (unsigned long long)r.echo_digest, (unsigned long long)r.gt_digest, (unsigned long long)r.lattice_digest);
    return (h != 0ULL && r.ok == 1u) ? 0 : 1;
}
