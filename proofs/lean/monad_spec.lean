import cavity_core

namespace colony.monad

def lattice_modulus : Nat := 22500 * (2 ^ 16)
def good_thomas_ring : Nat := 3 * 5 * 7 * 8
def pbit_slab_bytes : Nat := 237600
def ring_arena_bytes : Nat := 65536
def monad_resident_bytes : Nat := pbit_slab_bytes + ring_arena_bytes

theorem monad_lattice_modulus_factorization :
    lattice_modulus = (2 ^ 18) * (3 ^ 2) * (5 ^ 4) := by
  decide

theorem monad_good_thomas_coprime_axes :
    Nat.gcd 3 5 = 1 ∧ Nat.gcd 5 7 = 1 ∧ Nat.gcd 7 8 = 1 ∧
    Nat.gcd 3 7 = 1 ∧ Nat.gcd 3 8 = 1 ∧ Nat.gcd 5 8 = 1 ∧
    good_thomas_ring = 840 := by
  decide

theorem monad_constant_resident_slab :
    monad_resident_bytes = 303136 := by
  decide

def ring_step (m u w : Nat) : Nat := (u + w) % m

def ring_rewind (m u w : Nat) : Nat := (u + (m - (w % m))) % m

theorem monad_ring_step_bijection (m u w : Nat) (hm : 0 < m) (hu : u < m) :
    ring_rewind m (ring_step m u w) w = u := by
  unfold ring_rewind ring_step
  have hwm : w % m < m := Nat.mod_lt w hm
  have h1 : ((u + w) % m + (m - w % m)) % m = (u + w + (m - w % m)) % m := by
    rw [Nat.add_mod, Nat.mod_mod, ← Nat.add_mod]
  rw [h1]
  have hdiv : w = m * (w / m) + w % m := (Nat.div_add_mod w m).symm
  have hmul : m * (w / m + 1) = m * (w / m) + m := Nat.mul_succ m (w / m)
  have h2 : u + w + (m - w % m) = u + m * (w / m + 1) := by
    omega
  rw [h2, Nat.add_mul_mod_self_left, Nat.mod_eq_of_lt hu]

def ring_jump (m u w k : Nat) : Nat := (u + k * w) % m

theorem monad_consecutive_rings_compose (m u w k : Nat) :
    ring_step m (ring_jump m u w k) w = ring_jump m u w (k + 1) := by
  unfold ring_step ring_jump
  rw [Nat.add_mod, Nat.mod_mod, ← Nat.add_mod]
  have h : u + k * w + w = u + (k + 1) * w := by
    rw [Nat.add_mul, Nat.one_mul, Nat.add_assoc]
  rw [h]

theorem monad_consecutive_rings_rewind (m u w k : Nat) (hm : 0 < m) (hu : u < m) :
    ring_rewind m (ring_jump m u w k) (k * w) = u := by
  unfold ring_jump
  exact monad_ring_step_bijection m u (k * w) hm hu

structure RingEnergy where
  carrier : Nat
  residual : Nat

def total_energy (e : RingEnergy) : Nat := e.carrier + e.residual

theorem monad_parseval_ring_energy_sum (e : RingEnergy) :
    e.carrier + e.residual = total_energy e := rfl

theorem monad_ring_echo_preserves_confinement
    (e : RingEnergy) (u w : Nat) (hm : 0 < lattice_modulus) (hu : u < lattice_modulus) :
    ring_rewind lattice_modulus (ring_step lattice_modulus u w) w = u ∧
    total_energy e = e.carrier + e.residual ∧
    monad_resident_bytes = 303136 := by
  exact ⟨monad_ring_step_bijection lattice_modulus u w hm hu, rfl, monad_constant_resident_slab⟩

end colony.monad

#print axioms colony.monad.monad_lattice_modulus_factorization
#print axioms colony.monad.monad_good_thomas_coprime_axes
#print axioms colony.monad.monad_constant_resident_slab
#print axioms colony.monad.monad_ring_step_bijection
#print axioms colony.monad.monad_consecutive_rings_compose
#print axioms colony.monad.monad_consecutive_rings_rewind
#print axioms colony.monad.monad_parseval_ring_energy_sum
#print axioms colony.monad.monad_ring_echo_preserves_confinement
