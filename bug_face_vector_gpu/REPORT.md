# Report — face_vector_gpu (issue #5)

**Status:** reproduced (GPU), fix not started
**Last updated:** 2026-12-14

## Reproduction results (2026-12-14, branch `bugfix/5-face_vector_gpu`)

All runs from `bug_face_vector_gpu/` with the local `Makefile`
(`include $(BASILISK)/Makefile.defs`), `BASILISK=<repo>/src` (dev tree).

| test | CPU reference | GPU (OpenGL, `.gpu.tst`) | GPU (CUDA, `.cuda.tst`) |
|---|---|---|---|
| `bug_face_vector_gpu.c` | PASS tree + multigrid (all ghost errors 0) | — | **FAIL**: every ghost reads 0, max err ~23–25 |
| `gpu_periodic_face_bc.c` | PASS multigrid: `left=1, right=1, diff=0` | **FAIL**: `left=1, right=2, diff=1` | — |
| `gpu_vertex_scalar_bc_zero.c` | PASS multigrid: `min(phi)=1` | **FAIL**: `min(phi)=0` | — |
| `gpu_vector_component_bc.c` | PASS per upstream (`-DCPU`: `top_ghost=1`) | **FAIL**: `top_ghost=-1` | — |

Commands: CPU `make <name>.tst` (for the three sandbox files a CPU variant
with `#include "grid/multigrid.h"` was used, since the verbatim
`grid/gpu/multigrid.h` include selects the gpu backend and conflicts with
`-grid=multigrid` in this tree); GPU `make __NV_PRIME_RENDER_OFFLOAD=1
__GLX_VENDOR_LIBRARY_NAME=nvidia <name>.gpu.tst`, CUDA umbrella
`make __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia
bug_face_vector_gpu.cuda.tst`. `libgpu.a` had to be built once in
`src/grid/gpu` (`make libgpu.a`) for the OpenGL backend to link.

Conclusion: all four bugs reproduce exactly as described upstream; CPU
backends are correct, the GPU `apply_bc`/`gpu_boundary_level` path is broken
in all four facets.

## Fix ① — vertex-scalar ghosts zeroed by `apply_bc` (2026-12-14)

**Change** (`src/grid/gpu/grid.h` only): guard every boundary-condition call in
`apply_bc()` and the `boundary_top/bottom/front/back` helpers on the
relevant BC slot being non-NULL — mirroring the CPU guard
`sb.boundary[d] && sb.boundary[d] != periodic_bc` in
`grid/multigrid.h:box_boundary_level` (vertex scalars get NULL slots from
`cartesian_init_vertex_scalar`, and NULL used to compile to `(0)` in the
shader, zeroing right/top/front boundary vertices).

**Results after the fix** (OpenGL `.gpu.tst` / CUDA `.cuda.tst`):

| test | before | after |
|---|---|---|
| `gpu_vertex_scalar_bc_zero.gpu` | FAIL `min(phi)=0` | **PASS `min(phi)=1`** (exit 0, pass marker) |
| `src/test/boundary_face.gpu` (regression) | PASS | PASS (pass marker) |
| `gpu_periodic_face_bc.gpu` | FAIL `diff=1` | FAIL `diff=1` (bug ② untouched) |
| `gpu_vector_component_bc.gpu` | FAIL `top_ghost=-1` | `top_ghost=2.6e31` (bug ③ still open: sibling BC not bound, now skipped instead of misdispatched) |
| `bug_face_vector_gpu` (`.gpu` and `.cuda`) | FAIL ghosts=0 | FAIL (bug ④, explicit `boundary()` fill, untouched) |
| `bug_face_vector_gpu` CPU tree/multigrid | PASS | PASS (gpu/grid.h not used on CPU) |

---

# Report 4 — The GPU ghost-cell problem: diagnosis and fix plan

AI report (GLM5.3), vibe session b080d918

This report covers the remaining, unfixed part of the `u.y` noise bug: the
GPU backend. Reports 1–3 cover the CPU side (relaxation order + inter-pass
ghost staleness), which is fixed by `fix_relax_ghosts.patch` +
`-DGAUSS_SEIDEL=1`. The same patch does **not** fix the GPU, and this
document explains why and what a real GPU fix requires.

Everything below refers to the dev branch `~/basilisk_dev`
(`src/grid/gpu/grid.h`), which contains the dedicated periodic-face patch.
The regular branch has the same defects minus that patch.

---

## 1. The problem in one paragraph

The red-black relaxation runs as **two shader launches** (one per colour
pass, host-side `for (parity)` loop). The second pass must see the first
pass's updates through the periodic seam, i.e. the periodic ghost cells of
the solved fields must be **refreshed between the two launches**. On GPU,
nothing does this: the CPU-side `boundary_level()` call of
`fix_relax_ghosts.patch` only writes host memory (the kernels read GPU
buffers), and the automatic GPU boundary machinery never refreshes the
relevant ghosts at the relevant time. The result: the pressure solve
produces a smooth, seam-pinned error mode (`d(phi) ≈ 2–4×10⁻⁴` from
bitwise y-invariant inputs) → spurious `ha.y` → `u.y` noise
(~10⁻⁵ at 10 steps, ~10⁻² over long runs).

## 2. How the GPU boundary machinery works today

- **Per-kernel automatic BC.** Every translated loop is compiled into a
  shader. If the loop is marked *dirty* (writes fields), the shader body
  is followed by `apply_bc (point)`: each thread, when sitting at a seam
  point, applies the boundary conditions of the fields in
  `apply_bc_list`. For **centered** fields with periodic BCs this does a
  wrap copy (`s[±N] = s[]`).
- **Face-vector BCs are dead by construction.** `cartesian_init_face_vector`
  nulls the face BC slots (`v.x.boundary[*] = NULL`), and every face branch
  of `apply_bc` is gated on those NULL slots — so face ghost faces are
  *never* filled by the automatic machinery.
- **The dev patch** adds `apply_periodic_face_bc (point)` (grid.h:1021):
  at a seam point, copies the seam face into the far ghost face
  (`s[0,+N] = s[]` at `point.j == GHOSTS` for y-faces). It runs as a
  **second shader pass** (`periodic_face_pass`) after face-loop kernels
  only (`loop->face && loop->dirty`, grid.h:2264–2287).

## 3. The five gaps (why the machinery, patch included, fails here)

1. **Wrong trigger.** `apply_periodic_face_bc` only fires as the tail of
   *face-loop* kernels. The relaxation (`relax_nh`, `relax_hydro`) is a
   `foreach_level_or_leaf` **cell** loop — the patch never runs during
   the solve.
2. **One-sided fill.** The patch writes only the ghost at `+N` (top/right
   ghost). There is no branch writing the bottom/left ghost at `-N`.
   Measured on dev GPU: `ha.y` top ghost = 1.3×10⁻³ (stale), bottom ghost
   = **3.9×10³⁶** (raw uninitialised GPU memory — never written by
   anyone).
3. **One ghost layer.** Each fill writes a single cell/face at offset ±N.
   Multilayer stencils use `BGHOSTS = 2`; the second ghost layer stays
   whatever it was.
4. **The explicit `boundary_level()` call cannot reach the GPU.** On
   the GPU backend, `boundary_level` is redefined to `gpu_boundary_level`
   (grid/gpu/multigrid.h:8), but that function (grid/gpu/gpu.h:141) merely
   calls the **host** `cartesian_boundary_level` on GPU-stored fields:
   plain host loops writing the host *mirror* of the field. No shader
   launch, no device transfer — the GPU buffer the shaders read is never
   touched. The inter-pass refresh of the CPU fix is therefore a silent
   no-op on GPU. Note that this is a *design gap*, not a law of nature:
   the hardware-independent fix is to implement `gpu_boundary_level` with
   a device-side periodic-wrap shader; the solver code then stays
   identical on all backends.
   (Correction of an earlier claim: GPU multigrid levels are stored as
   separate shifted blocks, and level loops launch with their own
   per-level `N` (`foreach_level_stencil` sets `_region.level = _level+1`),
   so the per-launch `apply_bc` conditions are per-level correct — coarse
   levels are *not* excluded by construction. Why the per-launch
   `apply_bc` still fails to keep the solve symmetric — dirty tracking of
   the relax loops, or non-periodic BC functions on the dynamically
   created solver fields on the device — is precisely what step 1 of the
   fix plan must establish.)
5. **Timing.** Even where a fill fires, it is *post-launch*. The relax
   kernel reads `phi` ghosts *inside its own launch*. What the algorithm
   needs is a refresh **between the two colour-pass launches**; today
   nothing runs there. (The host `boundary_level()` inserted by the CPU
   patch does run between the launches, but writes host memory only.)

Gap 4 still has a system-wide consequence, but a different one: since
`gpu_boundary_level` degrades to a host no-op for GPU-stored fields, **any**
host-side `boundary()`/`boundary_level()` call on GPU-resident fields — in
any solver, any test — currently does nothing to the data the shaders read.
Whether that matters for a given solver depends on whether its per-launch
automatic `apply_bc` chain happens to cover the same refresh; for the
layered relaxation it demonstrably does not.

## 4. Measured evidence (dev branch, instrumented builds)

| quantity | value | expected |
|---|---|---|
| `d(phi)` after nh solve, bitwise y-invariant inputs | 4.0×10⁻⁴ | 0 |
| `ha.y` bottom ghost face (real faces ~10⁻⁴) | 3.9×10³⁶ | ≈10⁻⁴ |
| `ha.y` top ghost face | 1.3×10⁻³ | ≈10⁻⁴ |
| max&#124;u.y&#124; at t=10 (exact 0) | 9.2×10⁻⁶, growing | ~10⁻¹⁰ |

The noise is injected at the same place as on CPU: the centered
`u.y += dt*(ha.y[] + ha.y[0,1])/(…)` update in `hydro.h`'s pressure event,
concentrated on the two y-seam rows, antisymmetric, decaying into the
interior. The x-seam is clean (for `u.y`).

## 5. Fix plan

The fix is a **GPU-executed periodic ghost refresh**, called between the
two colour-pass launches (and, more generally, wherever the CPU code calls
`boundary_level()`/`boundary()` on fields living in GPU memory). It must:

- wrap **both** sides of the seam (`+N` *and* `-N` ghosts),
- fill **all `BGHOSTS` layers**,
- cover **every multigrid level**, using each level's own periodic shift
  (`N/2^l` in the shared index space),
- handle **centered and face** fields,
- be a **separate launch** (a fill running after a kernel can never fix a
  read inside that kernel — it must run *before the next* one).

### Step 1 — Find out why the per-launch `apply_bc` chain fails. (1–2 days)

The correction to gap 4 sharpened this step: level loops already launch
with per-level `N`, so the automatic `apply_bc` *should* be able to
refresh the solved fields' ghosts at the end of each colour pass. It
demonstrably does not (measured `d(phi) = 2–4×10⁻⁴`). Find which link
breaks, in order:

1. Is the relax loop marked `dirty` (does the shader get `apply_bc`
   appended at all)?
2. Do the dynamically created solver fields (`phi`, `eta`, and the face
   fields) have their periodic BC functions set on the device — or does
   `apply_bc` call the default `symmetry` BC instead of the periodic wrap
   for them?
3. Confirm `gpu_boundary_level`'s host fallback is a no-op for these
   fields (as read in the code: it writes host mirrors).

Deliverable: the broken link, and with it the branch of the plan:

- **Cheap branch** (if the cause is a BC-slot or dirty-flag issue in the
  existing machinery): fixing it may be worth **0.5–1 day** total, and
  steps 2–4 collapse into it — the existing `apply_bc` shader then does
  the inter-pass refresh for free on every solver, not just the layered
  one.
- **Full branch** (if the existing machinery cannot do it): steps 2–4 as
  below.

### Step 2 — Write the periodic-wrap shader (centered fields). (1–2 days, full branch only)

One shader, launched per level (or looping levels internally): for each
seam point of level `l`, copy the wrapped values into both ghost layers on
both sides. This is a GPU translation of the CPU `periodic_boundary_level_x/y`.
Test it standalone first on `breaking.cuda`: check the `phi` ghosts right
after each colour pass against the CPU run.

### Step 3 — Extend to face-vector fields. (1 day)

Same shader (or a sibling) filling face ghost faces for the layered face
fields (`ha`, `hf`, `hu`, `alpha_eta`). No BC slots needed — direct periodic
copy, like the CPU multigrid does.

### Step 4 — Wire it between the passes. (0.5–1 day)

Dispatch the refresh in the relax path (and ideally in the generic
`poisson.h` relax, which has the identical pattern) so that pass 1 reads
pass 0's seam updates. Verify: `d(phi)` from invariant inputs must drop to
round-off.

### Step 5 — Validation. (1–2 days)

- `breaking.cuda` 10-step run: max|u.y| ~10⁻¹⁰ expected (CPU multigrid
  reference: 1.4×10⁻¹⁵…10⁻¹⁰).
- Longer run (NT0=20) + `uy.png`/`ux.png` comparison against the fixed
  CPU tree run.
- Regression: the existing GPU test suite (non-periodic BCs must not
  change), plus a check that the extra launches don't hurt performance
  measurably.

### Total

Two branches, decided by step 1:

- **Cheap branch**: the per-launch `apply_bc` exists and is per-level
  correct — the fix may be a small BC-slot/dirty-flag repair.
  **~1.5–3 days** end-to-end including validation (steps 1 + 5), and the
  benefit covers every GPU solver, not just the layered one.
- **Full branch**: implement `gpu_boundary_level` with a device-side
  periodic-wrap shader (steps 2–4): **3–7 days** of focused work as
  before. Most of the time remains the multigrid index space and
  validation, not the shader itself.

### Risks / unknowns

- The `dirty`/`apply_bc_list` bookkeeping is subtle; a refresh launched at
  the wrong time is either useless or races with in-flight kernels.
- The GPU memory is not zero-initialised: until the fills are correct,
  garbage (10³⁶-scale) keeps appearing in any ghost position the shaders
  read — expect spectacular wrong numbers during development, not gentle
  errors.
- The one-sided/one-layer design of the existing dev patch suggests its
  author hit the same wall; coordinating with them may save step-1 time
  or change the chosen approach.

## 6. Related symptoms

Any "field appearing where it shouldn't" (e.g. a scalar leaking out of a
domain on another case) that occurs on GPU or multigrid but vanishes on
the CPU tree backend is plausibly the same machinery: unenforced BC slots,
never-refreshed coarse-level ghosts, or garbage in unwritten ghost memory.
A cheap test is to run the leaking case on CPU tree and see whether the
leak disappears.

## 7. What is already done and does not need GPU work

- CPU tree + `-DGAUSS_SEIDEL=1`: works (~10⁻¹⁰), no patch needed.
- CPU multigrid + `-DGAUSS_SEIDEL=1` + `fix_relax_ghosts.patch`: works
  (~10⁻¹⁰), verified with the clean shadow headers.
- The same inter-pass-refresh pattern exists in the generic Poisson
  `relax()` (`src/poisson.h` ~line 300) — worth fixing on CPU at the same
  time as applying the layered patch (one extra hunk, low risk).
