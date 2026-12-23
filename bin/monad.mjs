#!/usr/bin/env node
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const wasmPath = path.resolve(here, "../wasm/monad.wasm");
const bytes = fs.readFileSync(wasmPath);
const mod = new WebAssembly.Module(bytes);
const imports = WebAssembly.Module.imports(mod);
if (imports.length !== 0) process.exit(2);
const inst = new WebAssembly.Instance(mod, {});
const ex = inst.exports;
const h = BigInt.asUintN(64, ex.monad_selftest(0));
const ptr = ex.monad_report_ptr();
const dv = new DataView(ex.memory.buffer, ptr, 80);
const u32 = (o) => dv.getUint32(o, true);
const hex64 = (v) => "0x" + BigInt.asUintN(64, v).toString(16).padStart(16, "0");

const rep = {
  status: h !== 0n && u32(0) === 1 ? "pass" : "fail",
  lattice_mod: u32(4), good_thomas_n: u32(8), rings: u32(12), elems: u32(16),
  encoded_bytes: u32(20), resident_bytes: u32(24), ring_rewind_errors: u32(28),
  gt_parseval_ok: u32(32), parseval_ok: u32(36), tamper_refused: u32(40),
  cos_q16: u32(44), compression_q8: u32(52),
  echo_digest: hex64(dv.getBigUint64(56, true)),
  gt_digest: hex64(dv.getBigUint64(64, true)),
  lattice_digest: hex64(dv.getBigUint64(72, true)),
};
console.log(JSON.stringify(rep));
if (process.argv.includes("--meta")) console.error(JSON.stringify({ wasm_bytes: bytes.length, wasm_imports: imports.length }));
process.exit(rep.status === "pass" ? 0 : 1);
