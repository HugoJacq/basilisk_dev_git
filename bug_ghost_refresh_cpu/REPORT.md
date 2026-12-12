# Report: ghost_refresh_cpu (issue #1)
**Status:** fixed – awaiting approval
**Last updated:** 2026-12-12
## Root cause
On non-tree backends (CPU `-grid=multigrid`, GPU) the periodic ghost cells
are **separate memory**, not aliases of the wrapped cells (unlike the tree,
where they are memory-mapped and always fresh). `mg_cycle`/`mg_solve`
refresh the solved fields' ghosts only **once, before** `relax()`, never
**between the two red-black colour passes**. The second pass therefore
reads pre-first-pass ghost values across the periodic seam, which pins a
smooth boundary-local error mode in `phi`/`eta` (d(phi) ≈ 2×10⁻⁴ from
bitwise y-invariant inputs) → spurious `ha.y` → `u.y` noise
(max|u.y| ≈ 1.9×10⁻⁴ on CPU multigrid). Additionally, `relax_hydro`
(`src/layered/implicit.h`) had its red-black branch gated on `_GPU` only,
so CPU builds stayed sequential Gauss–Seidel (itself not
translation-invariant on a periodic cycle).
## Changes made (files + why)
- `fix_relax_ghosts.patch` (this folder), applied to `$BASILISK/src/layered/`:
  - `nh.h` (`relax_nh`) and `implicit.h` (`relax_hydro`): call
    `boundary_level (phil, lev)` at the end of each red-black colour pass,
    so pass 2 sees pass 1's seam updates on backends with separate ghost
    memory. No-op on the tree (shared memory).
  - `implicit.h` (`relax_hydro`): red-black gate changed from `_GPU` to
    `GAUSS_SEIDEL || _GPU`, so CPU builds get order-invariant relaxation
    with `-DGAUSS_SEIDEL=1`.
- `bug_ghost_refresh_cpu.c` (this folder): self-contained demo of the
  mechanism (ghost aliasing check + red-black Poisson sweeps with and
  without inter-pass refresh) on both CPU backends.
## Verification results
Human tested the patch and confirmed it works as intended. Re-verified
2026-12-12 on branch `bugfix/1-ghost_refresh_cpu` (patch applied to
`src/layered/{nh.h,implicit.h}`), test = sandbox `bug_BC_periodic/breaking.c`
(10 steps, N=16, nl=8) with a max|u.y| probe:
- CPU `-grid=multigrid`, `-DGAUSS_SEIDEL=1`, **unpatched**: max|u.y| up to
  1.3×10⁻⁴ (bug present).
- CPU `-grid=multigrid`, `-DGAUSS_SEIDEL=1`, **patched**: max|u.y| ≤ 1.4×10⁻¹⁰
  at every step (round-off) — **bug fixed**.
- CPU tree (quadtree), `-DGAUSS_SEIDEL=1`, patched: max|u.y| ≤ 1.4×10⁻¹⁰ —
  no regression.
- Demo test: `bgr_tree` → max difference after 3 iterations = 0 (shared
  memory, refresh is a no-op); `bgr_mg` → max difference ≈ 0.041 (stale
  ghosts corrupt the unrefreshed copy) — demonstrates the mechanism.
Note: the `qcc` in PATH is compiled against `/home/jacqhugo/basilisk/src`
(BASILISK macro is hardcoded at build time, src/Makefile:35), so the patched
headers were shadowed next to the test file (quoted-include precedence).
## Open questions / next steps
- GPU is **not** fixed by this patch: host-side `boundary_level()` writes
  host mirrors only and never reaches GPU ghost buffers. Tracked in
  `bug_face_vector_gpu/`.
- The generic `relax()` in `src/poisson.h` (~line 300) has the same
  refresh-before-not-between pattern; candidate for the same one-hunk fix.
- GitHub issue #1 created (https://github.com/HugoJacq/basilisk_dev_git/issues/1).
