#include "../include/monad.h"

#define MONAD_PI      3.14159265358979323846264338327950288
#define MONAD_TAU     6.28318530717958647692528676655900577
#define MONAD_HALF_PI 1.57079632679489661923132169163975144

static void m_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0u; i < n; ++i) p[i] = 0u;
}

static inline uint64_t m_mix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

static inline uint16_t m_rd_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t m_rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t m_rd_u64(const uint8_t *p) {
    return (uint64_t)m_rd_u32(p) | ((uint64_t)m_rd_u32(p + 4) << 32);
}

static inline void m_wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static inline void m_wr_u64(uint8_t *p, uint64_t v) {
    m_wr_u32(p, (uint32_t)(v & 0xffffffffULL));
    m_wr_u32(p + 4, (uint32_t)(v >> 32));
}

static inline float m_u32_to_f32(uint32_t u) {
    union { uint32_t u; float f; } v;
    v.u = u;
    return v.f;
}

static inline uint32_t m_f32_to_u32(float f) {
    union { uint32_t u; float f; } v;
    v.f = f;
    return v.u;
}

static inline int m_isfinite_f32(float f) {
    return ((m_f32_to_u32(f) & 0x7f800000u) != 0x7f800000u);
}

static inline double m_abs(double x) { return (x < 0.0) ? -x : x; }

static double m_sqrt(double x) {
    if (x <= 0.0) return 0.0;
    union { double d; uint64_t u; } v;
    v.d = x;
    int64_t e = (int64_t)((v.u >> 52) & 0x7ffULL) - 1023LL;
    int64_t he = (e >= 0) ? (e / 2) : ((e - 1) / 2);
    v.u = ((uint64_t)(he + 1023LL) << 52) | (v.u & 0x000fffffffffffffULL);
    double g = v.d;
    for (int i = 0; i < 8; ++i) g = 0.5 * (g + x / g);
    return g;
}

static void m_sincos(double x, double *out_s, double *out_c) {
    double qd = x / MONAD_TAU;
    int64_t q = (qd >= 0.0) ? (int64_t)(qd + 0.5) : (int64_t)(qd - 0.5);
    double r = x - (double)q * MONAD_TAU;
    double csign = 1.0;
    if (r > MONAD_HALF_PI) {
        r = MONAD_PI - r;
        csign = -1.0;
    } else if (r < -MONAD_HALF_PI) {
        r = -MONAD_PI - r;
        csign = -1.0;
    }
    double r2 = r * r;
    double s = r, st = r;
    for (int k = 1; k <= 10; ++k) {
        st = -st * r2 / (double)((2 * k) * (2 * k + 1));
        s = s + st;
    }
    double c = 1.0, ct = 1.0;
    for (int k = 1; k <= 10; ++k) {
        ct = -ct * r2 / (double)((2 * k - 1) * (2 * k));
        c = c + ct;
    }
    *out_s = s;
    *out_c = c * csign;
}

static void m_seal128(const uint8_t *buf, size_t n, uint64_t key, uint64_t *lo, uint64_t *hi) {
    uint64_t a = 0x4d4f4e414452494eULL ^ m_mix64(key);
    uint64_t b = 0x47534f4654535043ULL ^ m_mix64(key ^ 0x55aa55aa55aa55aaULL);
    size_t i = 0u;
    while (i + 8u <= n) {
        uint64_t w = m_rd_u64(buf + i);
        a = m_mix64(a ^ w ^ (uint64_t)i);
        b = m_mix64(b + w + a);
        i += 8u;
    }
    uint64_t tail = (uint64_t)n;
    for (size_t k = 0u; i + k < n; ++k) {
        tail ^= ((uint64_t)buf[i + k]) << ((k & 7u) * 8u);
    }
    a = m_mix64(a ^ tail);
    b = m_mix64(b ^ a ^ key);
    *lo = a;
    *hi = b;
}

static uint8_t g_pbit_cavity[MONAD_PBIT_SLAB_BYTES];
static uint8_t g_ring_arena[MONAD_RING_ARENA_BYTES];
static monad_selftest_report_t g_report;

static uint32_t g_twiddle_ready = 0u;
static double g_tw_re[MONAD_RING_LEN / 2u];
static double g_tw_im[MONAD_RING_LEN / 2u];

static void m_init_twiddles(void) {
    if (g_twiddle_ready) return;
    for (uint32_t k = 0u; k < MONAD_RING_LEN / 2u; ++k) {
        double ang = -(MONAD_TAU * (double)k) / (double)MONAD_RING_LEN;
        double s, c;
        m_sincos(ang, &s, &c);
        g_tw_re[k] = c;
        g_tw_im[k] = s;
    }
    g_twiddle_ready = 1u;
}

MONAD_EXPORT uint32_t monad_resident_slab_bytes(void) {
    return (uint32_t)(sizeof(g_pbit_cavity) + sizeof(g_ring_arena));
}

static void m_commit_cavity_ring(uint32_t layer_idx, uint64_t slo, uint64_t shi) {
    size_t slot = ((size_t)(layer_idx % 14850u)) * 16u;
    m_wr_u64(g_pbit_cavity + slot, slo);
    m_wr_u64(g_pbit_cavity + slot + 8u, shi);
    size_t rslot = ((size_t)(layer_idx & 4095u)) * 16u;
    m_wr_u64(g_ring_arena + rslot, slo ^ shi);
    m_wr_u64(g_ring_arena + rslot + 8u, (uint64_t)layer_idx);
}

MONAD_EXPORT uint32_t monad_lattice_step(uint32_t u, uint32_t omega, uint32_t steps) {
    uint64_t delta = ((uint64_t)steps * (uint64_t)omega) % (uint64_t)MONAD_LATTICE_MODULUS;
    return (uint32_t)(((uint64_t)u + delta) % (uint64_t)MONAD_LATTICE_MODULUS);
}

MONAD_EXPORT uint32_t monad_lattice_rewind(uint32_t u, uint32_t omega, uint32_t steps) {
    uint64_t delta = ((uint64_t)steps * (uint64_t)omega) % (uint64_t)MONAD_LATTICE_MODULUS;
    uint64_t inv = ((uint64_t)MONAD_LATTICE_MODULUS - delta) % (uint64_t)MONAD_LATTICE_MODULUS;
    return (uint32_t)(((uint64_t)u + inv) % (uint64_t)MONAD_LATTICE_MODULUS);
}

static void m_fft256(double *re, double *im, int inverse) {
    m_init_twiddles();
    const uint32_t n = MONAD_RING_LEN;
    for (uint32_t i = 1u, j = 0u; i < n; ++i) {
        uint32_t bit = n >> 1u;
        for (; j & bit; bit >>= 1u) j ^= bit;
        j ^= bit;
        if (i < j) {
            double tr = re[i]; re[i] = re[j]; re[j] = tr;
            double ti = im[i]; im[i] = im[j]; im[j] = ti;
        }
    }
    for (uint32_t len = 2u; len <= n; len <<= 1u) {
        uint32_t half = len >> 1u;
        uint32_t step = n / len;
        for (uint32_t i = 0u; i < n; i += len) {
            for (uint32_t j = 0u; j < half; ++j) {
                double wr = g_tw_re[j * step];
                double wi = inverse ? -g_tw_im[j * step] : g_tw_im[j * step];
                double ur = re[i + j];
                double ui = im[i + j];
                double vr = re[i + j + half] * wr - im[i + j + half] * wi;
                double vi = re[i + j + half] * wi + im[i + j + half] * wr;
                re[i + j]        = ur + vr;
                im[i + j]        = ui + vi;
                re[i + j + half] = ur - vr;
                im[i + j + half] = ui - vi;
            }
        }
    }
    if (inverse) {
        const double inv_n = 1.0 / (double)n;
        for (uint32_t i = 0u; i < n; ++i) {
            re[i] *= inv_n;
            im[i] *= inv_n;
        }
    }
}

static void m_small_dft(const double *in_r, const double *in_i, double *out_r, double *out_i, uint32_t L, int inverse) {
    double sgn = inverse ? 1.0 : -1.0;
    for (uint32_t k = 0u; k < L; ++k) {
        double sr = 0.0, si = 0.0;
        for (uint32_t j = 0u; j < L; ++j) {
            double ang = sgn * MONAD_TAU * (double)((j * k) % L) / (double)L;
            double s, c;
            m_sincos(ang, &s, &c);
            sr += in_r[j] * c - in_i[j] * s;
            si += in_r[j] * s + in_i[j] * c;
        }
        out_r[k] = sr;
        out_i[k] = si;
    }
}

static void m_good_thomas_840(const double *in_r, const double *in_i, double *out_r, double *out_i, int inverse) {
    static double ar[840], ai[840], br[840], bi[840];
    double tmp_in_r[8], tmp_in_i[8], tmp_out_r[8], tmp_out_i[8];

    for (uint32_t i3 = 0u; i3 < 3u; ++i3) {
        for (uint32_t i5 = 0u; i5 < 5u; ++i5) {
            for (uint32_t i7 = 0u; i7 < 7u; ++i7) {
                for (uint32_t i8 = 0u; i8 < 8u; ++i8) {
                    uint32_t n = (280u * i3 + 336u * i5 + 120u * i7 + 105u * i8) % 840u;
                    uint32_t idx = ((i3 * 5u + i5) * 7u + i7) * 8u + i8;
                    ar[idx] = in_r[n];
                    ai[idx] = in_i[n];
                }
            }
        }
    }
    for (uint32_t p = 0u; p < 105u; ++p) {
        m_small_dft(ar + p * 8u, ai + p * 8u, br + p * 8u, bi + p * 8u, 8u, inverse);
    }
    for (uint32_t i35 = 0u; i35 < 15u; ++i35) {
        for (uint32_t i8 = 0u; i8 < 8u; ++i8) {
            for (uint32_t i7 = 0u; i7 < 7u; ++i7) {
                uint32_t idx = (i35 * 7u + i7) * 8u + i8;
                tmp_in_r[i7] = br[idx]; tmp_in_i[i7] = bi[idx];
            }
            m_small_dft(tmp_in_r, tmp_in_i, tmp_out_r, tmp_out_i, 7u, inverse);
            for (uint32_t i7 = 0u; i7 < 7u; ++i7) {
                uint32_t idx = (i35 * 7u + i7) * 8u + i8;
                ar[idx] = tmp_out_r[i7]; ai[idx] = tmp_out_i[i7];
            }
        }
    }
    for (uint32_t i3 = 0u; i3 < 3u; ++i3) {
        for (uint32_t i78 = 0u; i78 < 56u; ++i78) {
            for (uint32_t i5 = 0u; i5 < 5u; ++i5) {
                uint32_t idx = (i3 * 5u + i5) * 56u + i78;
                tmp_in_r[i5] = ar[idx]; tmp_in_i[i5] = ai[idx];
            }
            m_small_dft(tmp_in_r, tmp_in_i, tmp_out_r, tmp_out_i, 5u, inverse);
            for (uint32_t i5 = 0u; i5 < 5u; ++i5) {
                uint32_t idx = (i3 * 5u + i5) * 56u + i78;
                br[idx] = tmp_out_r[i5]; bi[idx] = tmp_out_i[i5];
            }
        }
    }
    for (uint32_t i578 = 0u; i578 < 280u; ++i578) {
        for (uint32_t i3 = 0u; i3 < 3u; ++i3) {
            uint32_t idx = i3 * 280u + i578;
            tmp_in_r[i3] = br[idx]; tmp_in_i[i3] = bi[idx];
        }
        m_small_dft(tmp_in_r, tmp_in_i, tmp_out_r, tmp_out_i, 3u, inverse);
        for (uint32_t i3 = 0u; i3 < 3u; ++i3) {
            uint32_t idx = i3 * 280u + i578;
            ar[idx] = tmp_out_r[i3]; ai[idx] = tmp_out_i[i3];
        }
    }
    double scale = inverse ? (1.0 / 840.0) : 1.0;
    for (uint32_t k3 = 0u; k3 < 3u; ++k3) {
        for (uint32_t k5 = 0u; k5 < 5u; ++k5) {
            for (uint32_t k7 = 0u; k7 < 7u; ++k7) {
                for (uint32_t k8 = 0u; k8 < 8u; ++k8) {
                    uint32_t k = (280u * k3 + 336u * k5 + 120u * k7 + 105u * k8) % 840u;
                    uint32_t idx = ((k3 * 5u + k5) * 7u + k7) * 8u + k8;
                    out_r[k] = ar[idx] * scale;
                    out_i[k] = ai[idx] * scale;
                }
            }
        }
    }
}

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
) {
    if (!weights_f32 || !out_buf || !out_written || n_elems == 0u) return -1;
    if (top_k_per_ring < 4u) top_k_per_ring = 4u;
    if (top_k_per_ring > 64u) top_k_per_ring = 64u;

    uint32_t n_rings = (n_elems + MONAD_RING_LEN - 1u) / MONAD_RING_LEN;
    size_t ring_bytes = 4u + (size_t)top_k_per_ring * 4u;
    size_t needed = sizeof(monad_echo_hdr_t) + (size_t)n_rings * ring_bytes;
    if (out_cap < needed) return -2;

    double re[MONAD_RING_LEN], im[MONAD_RING_LEN], rec_re[MONAD_RING_LEN], rec_im[MONAD_RING_LEN];
    double mag2[129];
    uint8_t picked[129];

    uint8_t *dst = out_buf + sizeof(monad_echo_hdr_t);
    double dot = 0.0, na = 0.0, nb = 0.0;

    for (uint32_t r = 0u; r < n_rings; ++r) {
        uint32_t base = r * MONAD_RING_LEN;
        uint32_t rlen = (base + MONAD_RING_LEN <= n_elems) ? MONAD_RING_LEN : (n_elems - base);

        for (uint32_t i = 0u; i < MONAD_RING_LEN; ++i) {
            float v = (i < rlen) ? weights_f32[base + i] : 0.0f;
            re[i] = m_isfinite_f32(v) ? (double)v : 0.0;
            im[i] = 0.0;
        }

        m_fft256(re, im, 0);

        double max_comp = 1e-12;
        for (uint32_t b = 0u; b <= 128u; ++b) {
            double wt = (b == 0u || b == 128u) ? 1.0 : 2.0;
            mag2[b] = wt * (re[b] * re[b] + im[b] * im[b]);
            picked[b] = 0u;
        }

        uint8_t top_bins[64];
        for (uint32_t t = 0u; t < top_k_per_ring; ++t) {
            uint32_t best_b = 0u;
            double best_e = -1.0;
            for (uint32_t b = 0u; b <= 128u; ++b) {
                if (!picked[b] && mag2[b] > best_e) {
                    best_e = mag2[b];
                    best_b = b;
                }
            }
            picked[best_b] = 1u;
            top_bins[t] = (uint8_t)best_b;
            double ar = m_abs(re[best_b]);
            double ai = m_abs(im[best_b]);
            if (ar > max_comp) max_comp = ar;
            if (ai > max_comp) max_comp = ai;
        }

        float scale_f = (float)(max_comp / 127.0);
        if (scale_f < 1e-30f) scale_f = 1e-30f;
        double inv_scale = 1.0 / (double)scale_f;

        m_wr_u32(dst, m_f32_to_u32(scale_f));
        dst += 4u;

        if (out_cos) {
            for (uint32_t i = 0u; i < MONAD_RING_LEN; ++i) { rec_re[i] = 0.0; rec_im[i] = 0.0; }
        }

        for (uint32_t t = 0u; t < top_k_per_ring; ++t) {
            uint32_t b = top_bins[t];
            double qr_d = re[b] * inv_scale;
            double qi_d = (b == 0u || b == 128u) ? 0.0 : (im[b] * inv_scale);
            int32_t qr = (int32_t)((qr_d >= 0.0) ? (qr_d + 0.5) : (qr_d - 0.5));
            int32_t qi = (int32_t)((qi_d >= 0.0) ? (qi_d + 0.5) : (qi_d - 0.5));
            if (qr > 127) qr = 127;
            if (qr < -127) qr = -127;
            if (qi > 127) qi = 127;
            if (qi < -127) qi = -127;
            dst[0] = (uint8_t)b;
            dst[1] = (uint8_t)(r & 0xffu);
            dst[2] = (uint8_t)(int8_t)qr;
            dst[3] = (uint8_t)(int8_t)qi;
            dst += 4u;

            if (out_cos) {
                double vr = (double)qr * (double)scale_f;
                double vi = (double)qi * (double)scale_f;
                rec_re[b] = vr;
                rec_im[b] = vi;
                if (b > 0u && b < 128u) {
                    rec_re[MONAD_RING_LEN - b] = vr;
                    rec_im[MONAD_RING_LEN - b] = -vi;
                }
            }
        }

        if (out_cos) {
            m_fft256(rec_re, rec_im, 1);
            for (uint32_t i = 0u; i < rlen; ++i) {
                double a = (double)weights_f32[base + i];
                double b = rec_re[i];
                dot += a * b;
                na += a * a;
                nb += b * b;
            }
        }
    }

    uint8_t *hptr = out_buf;
    m_wr_u32(hptr + 0,  MONAD_MAGIC_U32);
    m_wr_u32(hptr + 4,  1u);
    m_wr_u32(hptr + 8,  layer_idx);
    m_wr_u32(hptr + 12, n_elems);
    m_wr_u32(hptr + 16, n_rings);
    m_wr_u32(hptr + 20, top_k_per_ring);
    m_wr_u32(hptr + 24, MONAD_LATTICE_MODULUS);
    m_wr_u32(hptr + 28, 1u);
    m_wr_u64(hptr + 32, seed_key);
    m_wr_u64(hptr + 40, 0ULL);
    m_wr_u64(hptr + 48, 0ULL);

    uint64_t slo = 0ULL, shi = 0ULL;
    m_seal128(out_buf, needed, seed_key ^ ((uint64_t)layer_idx << 32), &slo, &shi);
    m_wr_u64(hptr + 40, slo);
    m_wr_u64(hptr + 48, shi);
    m_commit_cavity_ring(layer_idx, slo, shi);

    *out_written = needed;
    if (out_cos) {
        *out_cos = (float)((na > 1e-30 && nb > 1e-30) ? (dot / (m_sqrt(na) * m_sqrt(nb))) : 1.0);
    }
    return 0;
}

MONAD_EXPORT int32_t monad_reconstruct_lattice(
    const uint8_t    *echo_buf,
    size_t            echo_len,
    uint64_t          seed_key,
    float            *out_weights,
    uint32_t          out_cap,
    monad_echo_hdr_t *hdr_out
) {
    if (!echo_buf || !out_weights || echo_len < sizeof(monad_echo_hdr_t)) return -1;

    monad_echo_hdr_t hdr;
    hdr.magic       = m_rd_u32(echo_buf + 0);
    hdr.version     = m_rd_u32(echo_buf + 4);
    hdr.layer_idx   = m_rd_u32(echo_buf + 8);
    hdr.n_elems     = m_rd_u32(echo_buf + 12);
    hdr.n_rings     = m_rd_u32(echo_buf + 16);
    hdr.top_k       = m_rd_u32(echo_buf + 20);
    hdr.lattice_mod = m_rd_u32(echo_buf + 24);
    hdr.flags       = m_rd_u32(echo_buf + 28);
    hdr.seed_key    = m_rd_u64(echo_buf + 32);
    hdr.seal_lo     = m_rd_u64(echo_buf + 40);
    hdr.seal_hi     = m_rd_u64(echo_buf + 48);

    if (hdr.magic != MONAD_MAGIC_U32 || hdr.version != 1u || hdr.lattice_mod != MONAD_LATTICE_MODULUS) return -2;
    if (hdr.seed_key != seed_key || hdr.n_elems > out_cap || hdr.top_k == 0u || hdr.top_k > 64u) return -3;

    size_t expected = sizeof(monad_echo_hdr_t) + (size_t)hdr.n_rings * (4u + (size_t)hdr.top_k * 4u);
    if (echo_len != expected) return -4;

    uint8_t htmp[56];
    for (size_t i = 0u; i < 40u; ++i) htmp[i] = echo_buf[i];
    for (size_t i = 40u; i < 56u; ++i) htmp[i] = 0u;

    uint64_t sk = seed_key ^ ((uint64_t)hdr.layer_idx << 32);
    uint64_t a = 0x4d4f4e414452494eULL ^ m_mix64(sk);
    uint64_t b = 0x47534f4654535043ULL ^ m_mix64(sk ^ 0x55aa55aa55aa55aaULL);
    size_t i = 0u;
    while (i + 8u <= expected) {
        uint64_t w = (i < 56u) ? m_rd_u64(htmp + i) : m_rd_u64(echo_buf + i);
        a = m_mix64(a ^ w ^ (uint64_t)i);
        b = m_mix64(b + w + a);
        i += 8u;
    }
    uint64_t tail = (uint64_t)expected;
    for (size_t k = 0u; i + k < expected; ++k) {
        uint8_t bv = (i + k < 56u) ? htmp[i + k] : echo_buf[i + k];
        tail ^= ((uint64_t)bv) << ((k & 7u) * 8u);
    }
    a = m_mix64(a ^ tail);
    b = m_mix64(b ^ a ^ sk);
    if (a != hdr.seal_lo || b != hdr.seal_hi) return -5;

    double re[MONAD_RING_LEN], im[MONAD_RING_LEN];
    const uint8_t *src = echo_buf + sizeof(monad_echo_hdr_t);

    for (uint32_t r = 0u; r < hdr.n_rings; ++r) {
        float scale_f = m_u32_to_f32(m_rd_u32(src));
        src += 4u;
        for (uint32_t j = 0u; j < MONAD_RING_LEN; ++j) { re[j] = 0.0; im[j] = 0.0; }
        for (uint32_t t = 0u; t < hdr.top_k; ++t) {
            uint32_t bin = src[0];
            int8_t qr = (int8_t)src[2];
            int8_t qi = (int8_t)src[3];
            src += 4u;
            if (bin <= 128u) {
                double vr = (double)qr * (double)scale_f;
                double vi = (double)qi * (double)scale_f;
                re[bin] = vr;
                im[bin] = vi;
                if (bin > 0u && bin < 128u) {
                    re[MONAD_RING_LEN - bin] = vr;
                    im[MONAD_RING_LEN - bin] = -vi;
                }
            }
        }
        m_fft256(re, im, 1);
        uint32_t base = r * MONAD_RING_LEN;
        uint32_t rlen = (base + MONAD_RING_LEN <= hdr.n_elems) ? MONAD_RING_LEN : (hdr.n_elems - base);
        for (uint32_t j = 0u; j < rlen; ++j) {
            out_weights[base + j] = (float)re[j];
        }
    }

    if (hdr_out) *hdr_out = hdr;
    return 0;
}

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
) {
    static _Thread_local float tmp_f32[65536];
    static _Thread_local float rec_f32[65536];
    if (!raw_bf16 || !out_buf || !out_written || n_elems == 0u || n_elems > 65536u) return -1;
    for (uint32_t i = 0u; i < n_elems; ++i) {
        uint16_t b16 = m_rd_u16(raw_bf16 + (size_t)i * 2u);
        float v = m_u32_to_f32(((uint32_t)b16) << 16u);
        tmp_f32[i] = m_isfinite_f32(v) ? v : 0.0f;
    }
    int32_t rc = monad_echo_lattice(layer_idx, tmp_f32, n_elems, top_k_per_ring, seed_key, out_buf, out_cap, out_written, out_cos);
    if (rc != 0) return rc;
    if (out_tamper_ok) {
        size_t mid = (*out_written) / 2u;
        out_buf[mid] ^= 0x01u;
        monad_echo_hdr_t hdr;
        int32_t trc = monad_reconstruct_lattice(out_buf, *out_written, seed_key, rec_f32, n_elems, &hdr);
        out_buf[mid] ^= 0x01u;
        *out_tamper_ok = (trc != 0) ? 1u : 0u;
    }
    return 0;
}

MONAD_EXPORT uint64_t monad_selftest(monad_selftest_report_t *rep_out) {
    m_zero(&g_report, sizeof(g_report));
    g_report.lattice_mod    = MONAD_LATTICE_MODULUS;
    g_report.good_thomas_n  = MONAD_GOOD_THOMAS_RING;
    g_report.resident_bytes = monad_resident_slab_bytes();

    uint64_t lat_h = 0x4d4f4e41445a4d31ULL;
    for (uint32_t i = 0u; i < 256u; ++i) {
        uint32_t u0 = (i * 5760001u + 1337u) % MONAD_LATTICE_MODULUS;
        uint32_t w  = (i * 84013u + 17u) % MONAD_LATTICE_MODULUS;
        uint32_t u_fwd = monad_lattice_step(u0, w, 1800u);
        uint32_t u_rev = monad_lattice_rewind(u_fwd, w, 1800u);
        if (u_rev != u0) g_report.ring_rewind_errors++;
        lat_h = m_mix64(lat_h ^ ((uint64_t)u_fwd << 32) ^ (uint64_t)u_rev);
    }
    g_report.lattice_digest = lat_h;

    static double gt_in_r[840], gt_in_i[840], gt_f_r[840], gt_f_i[840], gt_inv_r[840], gt_inv_i[840];
    double e_in = 0.0, e_out = 0.0;
    for (uint32_t i = 0u; i < 840u; ++i) {
        int32_t v = (int32_t)((i * 19u) % 64u) - 32;
        gt_in_r[i] = (double)v * 0.03125;
        gt_in_i[i] = (double)((int32_t)((i * 7u) % 32u) - 16) * 0.015625;
        e_in += gt_in_r[i] * gt_in_r[i] + gt_in_i[i] * gt_in_i[i];
    }
    m_good_thomas_840(gt_in_r, gt_in_i, gt_f_r, gt_f_i, 0);
    for (uint32_t i = 0u; i < 840u; ++i) e_out += gt_f_r[i] * gt_f_r[i] + gt_f_i[i] * gt_f_i[i];
    m_good_thomas_840(gt_f_r, gt_f_i, gt_inv_r, gt_inv_i, 1);
    double gt_max_err = 0.0;
    uint64_t gt_h = 0x474f4f4454483834ULL;
    for (uint32_t i = 0u; i < 840u; ++i) {
        double er = m_abs(gt_inv_r[i] - gt_in_r[i]);
        double ei = m_abs(gt_inv_i[i] - gt_in_i[i]);
        if (er > gt_max_err) gt_max_err = er;
        if (ei > gt_max_err) gt_max_err = ei;
        int32_t qr = (int32_t)(gt_f_r[i] * 1024.0);
        gt_h = m_mix64(gt_h ^ ((uint64_t)(uint32_t)qr | ((uint64_t)i << 32)));
    }
    g_report.gt_parseval_ok = (m_abs(e_out / 840.0 - e_in) < 1e-9 && gt_max_err < 1e-10) ? 1u : 0u;
    g_report.gt_max_err_q24 = (uint32_t)(gt_max_err * 16777216.0);
    g_report.gt_digest = gt_h;

    static float w_in[4096], w_rec[4096];
    static uint8_t echo_buf[8192];
    double ring_ein = 0.0, ring_ef = 0.0;
    for (uint32_t i = 0u; i < 4096u; ++i) {
        double t = (double)i * 0.02454369260617026;
        double s1, c1, s2, c2;
        m_sincos(t * 3.0, &s1, &c1);
        m_sincos(t * 11.0, &s2, &c2);
        double spike = ((i % 37u) == 0u) ? 0.35 : 0.0;
        w_in[i] = (float)(0.6 * c1 + 0.3 * s2 + spike);
    }
    double p_re[256], p_im[256];
    for (uint32_t i = 0u; i < 256u; ++i) { p_re[i] = (double)w_in[i]; p_im[i] = 0.0; ring_ein += p_re[i] * p_re[i]; }
    m_fft256(p_re, p_im, 0);
    for (uint32_t i = 0u; i < 256u; ++i) ring_ef += p_re[i] * p_re[i] + p_im[i] * p_im[i];
    g_report.parseval_ok = (m_abs(ring_ef / 256.0 - ring_ein) < 1e-9) ? 1u : 0u;

    uint64_t seed = 0x5dc71a433757960cULL;
    size_t wr = 0u;
    float cos_v = 0.0f;
    int32_t rc1 = monad_echo_lattice(0u, w_in, 4096u, 16u, seed, echo_buf, sizeof(echo_buf), &wr, &cos_v);
    monad_echo_hdr_t hdr;
    int32_t rc2 = monad_reconstruct_lattice(echo_buf, wr, seed, w_rec, 4096u, &hdr);

    uint32_t tamp = 0u;
    for (uint32_t t = 0u; t < 16u; ++t) {
        size_t pos = 56u + ((size_t)t * 67u) % (wr - 56u);
        echo_buf[pos] ^= 0x01u;
        if (monad_reconstruct_lattice(echo_buf, wr, seed, w_rec, 4096u, &hdr) != 0) tamp++;
        echo_buf[pos] ^= 0x01u;
    }

    uint64_t eh = 0x4d4e44314543484fULL;
    for (size_t i = 0u; i < wr; ++i) eh = m_mix64(eh ^ ((uint64_t)echo_buf[i] | ((uint64_t)i << 32)));

    g_report.rings_run       = 16u;
    g_report.elems_processed = 4096u;
    g_report.encoded_bytes   = (uint32_t)wr;
    g_report.tamper_refused  = tamp;
    g_report.cos_q16         = (uint32_t)((double)cos_v * 65536.0 + 0.5);
    g_report.compression_q8  = (uint32_t)(((double)(4096u * 4u) / (double)wr) * 256.0 + 0.5);
    g_report.echo_digest     = eh;

    g_report.ok = (
        rc1 == 0 && rc2 == 0 &&
        g_report.ring_rewind_errors == 0u &&
        g_report.gt_parseval_ok == 1u &&
        g_report.parseval_ok == 1u &&
        g_report.tamper_refused == 16u &&
        g_report.resident_bytes == MONAD_RESIDENT_BYTES &&
        g_report.cos_q16 >= 60000u
    ) ? 1u : 0u;

    if (rep_out) *rep_out = g_report;
    return g_report.ok ? eh : 0ULL;
}

MONAD_EXPORT monad_selftest_report_t *monad_report_ptr(void) { return &g_report; }
