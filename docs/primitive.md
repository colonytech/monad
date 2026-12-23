# monad mark primitive

the monad mark is a whole core inside two consecutive fourier rings, cut by the four coprime good-thomas axes. every edge is a circle or a straight cut.

## construction

coordinates in this section run with y upward from the centre.

- the ink is three bands `b_k = [k p, k p + w]` for `k = 0, 1, 2`, with band width `w = 41.5`, gap `g = 32` and pitch `p = w + g = 73.5`
- `b_0` is the core, a disc of radius `41.5`; `b_1` is the ring from `73.5` to `115` and `b_2` the ring from `147` to `188.5`, so `2 p + w = 188.5` sets the ink width `377`
- each band sits one pitch past the one inside it, as `ring_jump m u w k = (u + k * w) % m` in `proofs/lean/monad_spec.lean` advances one step per ring, with `monad_consecutive_rings_compose` and `monad_consecutive_rings_rewind` carrying every step forward and back
- four axes cross the rings at `22.5°`, `67.5°`, `112.5°` and `157.5°`, one axis for each factor of the good-thomas ring `840 = 3 * 5 * 7 * 8`, whose factors are pairwise coprime by `monad_good_thomas_coprime_axes`
- every axis is a straight cut `32` wide, sixteen on each side of its line, so each ring falls into eight segments and the core stays whole
- on radius `r` a cut removes `asin(16 / r)` on each side of its line: the inner ring segments span `19.854°` at radius `73.5` and `29.005°` at radius `115`, the outer ring segments `32.503°` at radius `147` and `35.262°` at radius `188.5`
- the axes sit `22.5°` off the horizontal, so the outer ring keeps its four extreme points and the ink box measures `377 x 377`

## readings

- the core is the monad, the constant resident cavity of `303,136` bytes that `monad_constant_resident_slab` fixes
- the two rings are the consecutive radix and good-thomas fourier rings each tensor block passes through, on the phase lattice of modulus `22500 * 2^16 = 2^18 * 3^2 * 5^4`
- the equal pitch sets the mark beside the zone plate of `denserender`, whose boundaries grow as `sqrt n`

## frame

- viewbox `0 0 512 512`, one `<path id="mark">` with `fill-rule="evenodd"`, fill `#000000` in `assets/mark.svg` and `#ffffff` in `assets/mark-dark.svg`
- ink box `377 x 377`, centred on `(256, 256)`
- seventeen closed subpaths in lowercase relative commands: the core and sixteen ring segments, each segment two arcs and two straight cuts

## checks

- resvg renders the mark at 512, 64 and 32 px on `#ffffff` and `#000000`
- evenodd and nonzero renders match pixel for pixel
- every cut and gap holds open at 32 px along its midline: the darkest midline pixel reads `239` on white and the lightest `16` on black
- the dark file differs from the light file in its fill value alone
