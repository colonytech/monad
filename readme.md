<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/mark-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="assets/mark.svg">
  <img alt="monad" src="assets/mark.svg" width="112">
</picture>

# monad

consecutive fourier-ring matrix tensor lattice echoing on `softerspace`, projecting neural weight lattices directly into reversible harmonic rings on $\mathbb{z}_m \times \mathbb{z}_m$ ($m = 22{,}500 \cdot 2^{16} = 1{,}474{,}560{,}000$) inside a constant `303,136`-byte resident cavity (`237,600`-byte `pbit` slab plus `65,536`-byte ring arena).

## architecture

`monad` applies the phase-lattice geometry of `denserender` directly to matrix tensor lattices. every tensor block passes through consecutive radix-256 and good-thomas coprime-axis ($3 \cdot 5 \cdot 7 \cdot 8 = 840$) fourier rings, separating dominant harmonic rings into sealed `mnd1` echo records with fail-closed integrity verification and bit-exact rewind across `-o0`, `-o3`, and zero-import `wasm32-simd128`.

| component | property | guarantee |
| --- | --- | --- |
| modular phase lattice | $m = 2^{18} \cdot 3^2 \cdot 5^4$ | exact two-sided ring bijection and $o(1)$ algebraic composition |
| coprime fourier ring | $3 \cdot 5 \cdot 7 \cdot 8 = 840$ | four consecutive prime-factor axes with exact parseval balance |
| tensor lattice echo | `mnd1` compact harmonic rings | `14.8x` to `15.0x` ring compaction with fail-closed tamper checks |
| resident cavity | `303,136` bytes total | constant residency with zero heap allocation and zero wasm imports |

## quickstart

```sh
git clone https://git.colony.technology/monad.git
cd monad
make lean
make test
make bench
node bin/monad.mjs
```

## connected stack

`monad` couples directly with [`pulsar`](https://git.colony.technology/pulsar), [`denserender`](https://git.colony.technology/denserender), [`pbit`](https://git.colony.technology/pbit), [`qbit`](https://git.colony.technology/qbit), [`hologlyph`](https://git.colony.technology/hologlyph), and [`leanonme`](https://git.colony.technology/leanonme).
