#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "lattice.inc"
#include "../src/monad_core.c"

static uint64_t fnv64(uint64_t h, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        h ^= (v >> (i * 8)) & 0xFFu;
        h *= 1099511628211ULL;
    }
    return h;
}

int main(void) {
    uint64_t digest = 1469598103934665603ULL;
    for (uint32_t i = 0; i < 4096u; i++) {
        uint32_t u0 = (i * 2654435761u) % MONAD_LATTICE_MODULUS;
        uint32_t w  = (i * 84013u + 17u) % MONAD_LATTICE_MODULUS;
        uint32_t st = (i * 193u + 1800u) & 0xFFFFu;

        monad_lattice s;
        memset(&s, 0, sizeof(s));
        s.u[i & 3u] = (int64_t)u0;
        const monad_lattice orig = s;

        lattice_step(&s, (int64_t)(i & 3u), (int64_t)w, (int64_t)st);
        const uint32_t ref_fwd = monad_lattice_step(u0, w, st);
        if (s.u[i & 3u] != (int64_t)ref_fwd) {
            fprintf(stderr, "forward mismatch at %u: got=%" PRId64 " ref=%u\n", i, s.u[i & 3u], ref_fwd);
            return 1;
        }
        digest = fnv64(digest, (uint64_t)s.u[i & 3u]);

        lattice_step_back(&s, (int64_t)(i & 3u), (int64_t)w, (int64_t)st);
        const uint32_t ref_rev = monad_lattice_rewind(ref_fwd, w, st);
        if (s.u[i & 3u] != (int64_t)u0 || ref_rev != u0 || memcmp(&s, &orig, sizeof(s)) != 0) {
            fprintf(stderr, "reverse mismatch at %u\n", i);
            return 2;
        }
    }
    printf("%zu bytes, 4096 monad lattice steps, %016" PRIx64 ", returned\n",
           sizeof(monad_lattice), digest);
    return 0;
}
