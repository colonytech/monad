import glean.speak
open glean

/-! closed-world reversible lattice step law for monad over Z / 1474560000 Z.
    written once and forward: lattice_step matches monad_lattice_step, and
    compiler-generated lattice_step_back matches monad_lattice_rewind bit-for-bit. -/

world monad_lattice closed where
  registers
    u[k < 4] : i64
    c[k]     : u64 lent
  fns
    monad_delta(omega, steps) = (steps * omega) % 1474560000

/-- exact reversible modular advance on u[idx] in [0, 1474560000) -/
law lattice_step(idx, omega, steps) of monad_lattice {
  let d = monad_delta(omega, steps)
  borrow c[1] {
    c[0] ^= (u[idx] + d >= 1474560000) ? 1 : 0
    u[idx] += d
    when c[0] == 1 { u[idx] -= 1474560000 }
    c[0] ^= (u[idx] < d) ? 1 : 0
  }
}

def main : IO Unit := speak "" monad_lattice [lattice_step.c]
