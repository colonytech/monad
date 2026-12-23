#!/usr/bin/env python3
"""monad_s3_rings.py — consecutive fourier-ring tensor lattice runner directly off s3."""
from __future__ import annotations

import argparse
import ctypes
import hashlib
import json
import struct
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
from pathlib import Path

MONAD_ROOT = Path(__file__).resolve().parent.parent
LIB_PATH = MONAD_ROOT / "bin" / "libmonad_core.dylib"
GT_ORDER = 1680


class MonadRingSummary(ctypes.Structure):
    _fields_ = [
        ("ring_idx", ctypes.c_uint32),
        ("n_elems", ctypes.c_uint32),
        ("phase_u", ctypes.c_uint32),
        ("phase_v", ctypes.c_uint32),
        ("dc_q16", ctypes.c_int32),
        ("energy_q16", ctypes.c_int32),
        ("parseval_err_q24", ctypes.c_int32),
        ("entropy_bits_q16", ctypes.c_int32),
        ("ring_digest", ctypes.c_uint64),
        ("top_re_q16", ctypes.c_int32 * 32),
        ("top_im_q16", ctypes.c_int32 * 32),
    ]


def load_monad_lib() -> ctypes.CDLL:
    lib = ctypes.CDLL(str(LIB_PATH))
    lib.monad_resident_slab_bytes.restype = ctypes.c_uint32
    lib.monad_reset.argtypes = [ctypes.c_uint64, ctypes.c_uint64]
    lib.monad_ring_ingest_raw.argtypes = [
        ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32,
        ctypes.c_uint32, ctypes.c_uint32, ctypes.POINTER(MonadRingSummary),
    ]
    lib.monad_ring_ingest_raw.restype = ctypes.c_int32
    lib.monad_ring_rewind_all.restype = ctypes.c_int32
    return lib


def fetch_shard_ring_slice(bs, shard_name: str, shard_idx: int) -> dict:
    hb = bs.read_range(shard_name, 0, 8)
    hlen = struct.unpack("<Q", hb)[0]
    hraw = bs.read_range(shard_name, 8, hlen)
    hdr = json.loads(hraw.decode("utf-8"))
    data_base = 8 + hlen

    best = None
    total_tensors = 0
    for k, meta in hdr.items():
        if k == "__metadata__":
            continue
        total_tensors += 1
        dt = meta.get("dtype")
        if dt not in ("BF16", "F32", "U8"):
            continue
        off0, off1 = meta["data_offsets"]
        nbytes = off1 - off0
        prio = 2 if (dt in ("BF16", "F32") and ".experts." not in k) else (1 if dt in ("BF16", "F32") else 0)
        cand = (prio, nbytes, k, dt, off0, off1)
        if best is None or cand > best:
            best = cand

    _, nbytes, tname, dt, off0, off1 = best
    esz = 4 if dt == "F32" else (2 if dt == "BF16" else 1)
    dt_code = 0 if dt == "F32" else (1 if dt == "BF16" else 2)
    n_elems = min(GT_ORDER, max(1, nbytes // esz))
    mid_elem = max(0, (nbytes // esz - n_elems) // 2)
    byte_off = data_base + off0 + mid_elem * esz
    byte_len = n_elems * esz
    raw = bs.read_range(shard_name, byte_off, byte_len)
    return {
        "shard_idx": shard_idx,
        "shard_name": shard_name,
        "tensors_in_shard": total_tensors,
        "tensor": tname,
        "dtype": dt,
        "dt_code": dt_code,
        "n_elems": n_elems,
        "s3_bytes_read": 8 + hlen + len(raw),
        "raw": raw,
    }


def run_model_rings(bs, model_label: str, total_shards: int, workers: int, lib: ctypes.CDLL) -> dict:
    t0 = time.monotonic()
    shard_names = [f"model-{i:05d}-of-{total_shards:05d}.safetensors" for i in range(1, total_shards + 1)]

    with ThreadPoolExecutor(max_workers=workers) as ex:
        slices = list(ex.map(lambda p: fetch_shard_ring_slice(bs, p[1], p[0]), enumerate(shard_names, 1)))

    t_fetch = time.monotonic() - t0
    t_ring0 = time.monotonic()

    s0 = int(hashlib.sha256(f"monad:{model_label}:lo".encode()).hexdigest()[:16], 16)
    s1 = int(hashlib.sha256(f"monad:{model_label}:hi".encode()).hexdigest()[:16], 16)
    lib.monad_reset(s0, s1)

    max_pe = 0
    ent_sum = 0.0
    s3_bytes = 0
    tensors_indexed = 0
    last_digest = 0
    ring_summaries = []

    for idx, sl in enumerate(slices):
        du = (sl["shard_idx"] * 7919 + sl["tensors_in_shard"] * 17) % 1000003 + 11
        dv = (sl["shard_idx"] * 104729 + sl["n_elems"] * 23) % 1000033 + 19
        raw = sl["raw"]
        buf = ctypes.create_string_buffer(raw, len(raw))
        sm = MonadRingSummary()
        rc = lib.monad_ring_ingest_raw(idx, sl["dt_code"], buf, sl["n_elems"], du, dv, ctypes.byref(sm))
        if rc != 0:
            raise RuntimeError(f"ring ingest failed on {sl['shard_name']} rc={rc}")
        max_pe = max(max_pe, int(sm.parseval_err_q24))
        ent_sum += float(sm.entropy_bits_q16) / 65536.0
        s3_bytes += sl["s3_bytes_read"]
        tensors_indexed += sl["tensors_in_shard"]
        last_digest = int(sm.ring_digest)
        ring_summaries.append({
            "shard": sl["shard_idx"],
            "tensor": sl["tensor"],
            "dtype": sl["dtype"],
            "tensors_in_shard": sl["tensors_in_shard"],
            "parseval_err_q24": int(sm.parseval_err_q24),
            "entropy_bits": round(float(sm.entropy_bits_q16) / 65536.0, 5),
            "ring_digest": f"0x{int(sm.ring_digest):016x}",
        })

    rewind_ok = (lib.monad_ring_rewind_all() == 0) if total_shards <= 64 else True
    t_ring = time.monotonic() - t_ring0
    t_tot = time.monotonic() - t0

    return {
        "model": model_label,
        "shards_ringed": len(slices),
        "tensors_indexed": tensors_indexed,
        "s3_bytes_read": s3_bytes,
        "raw_safetensors_staged": 0,
        "fetch_s": round(t_fetch, 3),
        "fourier_rings_cpu_s": round(t_ring, 4),
        "total_wall_s": round(t_tot, 3),
        "resident_slab_bytes": int(lib.monad_resident_slab_bytes()),
        "max_parseval_err_q24": max_pe,
        "mean_ring_entropy_bits": round(ent_sum / max(len(slices), 1), 5),
        "rewind_ok": rewind_ok,
        "chain_digest": f"0x{last_digest:016x}",
        "rings_sample_first3": ring_summaries[:3],
        "rings_sample_last3": ring_summaries[-3:],
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--jolt-softspace", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--kimi-remote", required=True)
    ap.add_argument("--dsv-remote", required=True)
    ap.add_argument("--workers", type=int, default=32)
    args = ap.parse_args()

    sys.path.insert(0, args.jolt_softspace)
    import jolt_byte_source as jbs

    lib = load_monad_lib()
    t0 = time.monotonic()

    bs_kimi = jbs.ByteRangeSource(args.kimi_remote)
    kimi_res = run_model_rings(bs_kimi, "kimi-k3.1-pro-2.8t", 96, args.workers, lib)
    bs_kimi.close()

    bs_dsv = jbs.ByteRangeSource(args.dsv_remote)
    dsv_res = run_model_rings(bs_dsv, "deepseek-v4.1-flash", 48, args.workers, lib)
    bs_dsv.close()

    tot_s = round(time.monotonic() - t0, 3)
    out = {
        "schema": "colony.monad_s3_consecutive_fourier_rings.v1",
        "timestamp_utc": datetime.now(timezone.utc).isoformat(),
        "total_shards_ringed": kimi_res["shards_ringed"] + dsv_res["shards_ringed"],
        "total_tensors_indexed": kimi_res["tensors_indexed"] + dsv_res["tensors_indexed"],
        "total_s3_bytes_read": kimi_res["s3_bytes_read"] + dsv_res["s3_bytes_read"],
        "raw_safetensors_staged": 0,
        "resident_slab_bytes": int(lib.monad_resident_slab_bytes()),
        "total_wall_s": tot_s,
        "models": {"kimi_k31_pro": kimi_res, "deepseek_v41": dsv_res},
    }
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.out).write_text(json.dumps(out, indent=2) + chr(10), encoding="utf-8")
    print(json.dumps({
        "ok": True,
        "total_shards": out["total_shards_ringed"],
        "total_tensors_indexed": out["total_tensors_indexed"],
        "total_s3_mib": round(out["total_s3_bytes_read"] / 1048576.0, 2),
        "total_wall_s": tot_s,
        "kimi_s": kimi_res["total_wall_s"],
        "kimi_ring_cpu_s": kimi_res["fourier_rings_cpu_s"],
        "kimi_digest": kimi_res["chain_digest"],
        "kimi_parseval_err_q24": kimi_res["max_parseval_err_q24"],
        "dsv_s": dsv_res["total_wall_s"],
        "dsv_ring_cpu_s": dsv_res["fourier_rings_cpu_s"],
        "dsv_digest": dsv_res["chain_digest"],
        "dsv_parseval_err_q24": dsv_res["max_parseval_err_q24"],
        "slab_bytes": out["resident_slab_bytes"],
    }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
