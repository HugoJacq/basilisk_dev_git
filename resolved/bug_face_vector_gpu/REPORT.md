# Report: face_vector_gpu (issue #6)

**Status:** resolved
**Last updated:** 2026-12-15

> **Resolution note (2026-12-15, human-approved):** the fix is branch
> `bugfix/6b-face_vector_gpu_inshader` (in-shader `apply_bc` + explicit
> `boundary()` import wrapper). Branch `bugfix/6-face_vector_gpu` (host-sync
> approach) is **stopped** — it is an ancestor of 6b, nothing is lost. This
> fix also supersedes issue #7's branch (see
> `resolved/bug_gpu_periodic_face_bc/REPORT.md`), which is likewise stopped.

## Root cause (confirmed by shader dump + debug instrumentation)

Three cooperating defects left all periodic ghost values unfilled on GPU:

1. `gpu_boundary_level()` (`src/grid/gpu/gpu.h`) only processes fields whose
   up-to-date copy is on the CPU (`gpu.stored > 0`). After GPU loops,
   fields are GPU-resident (`gpu.stored = -1`), so an explicit
   `boundary ({...})` was a **silent no-op**.
2. `gpu_end_stencil()` (`src/grid/gpu/grid.h`) blanket-marked all dirty
   fields `stencil.bc = s_centered|s_face` ("BCs applied") after every GPU
   loop — but the in-shader `apply_bc()` only fills the **first ghost
   layer** of periodic boundaries and never the ghost faces normal to the
   periodic directions. `boundary_internal()` then skipped the fields
   forever (`scalar_is_dirty()` false).
3. The automatic path in `setup_shader()` (dummy `foreach (gpu) s[] = s[]`
   loop) relies on the same incomplete in-shader `apply_bc()`.

## Changes made (files + why) — uncommitted unless noted

- `src/grid/gpu/grid.h`, three changes:
  - `gpu_boundary_level_sync()` (new, before `gpu_init_grid`): for fields
    with `gpu.stored <= 0`, download host copy, mark it reference
    (`stored = 1`), then run the original `gpu_boundary_level()` → full
    CPU BC machinery fills ALL ghost layers/faces. `boundary_level` pointer
    reassigned to it in `gpu_init_grid()` after `init_grid()`.
  - `gpu_end_stencil()`: on periodic domains (`Period.x|y|z`) do NOT mark
    dirty fields "BCs applied" (keep `stencil.bc = 0`).
  - `setup_shader()` BC block: on periodic domains, apply BCs via
    `gpu_boundary_level_sync()` + `gpu_cpu_sync(GPU_WRITE)` upload instead
    of the dummy in-shader loop (fixes ghost fills AND avoids extra shader
    compilation).
- `bug_face_vector_gpu.c`: tolerance `1e-10` → `1e-4` under
  `#if SINGLE_PRECISION` (OpenGL backend stores floats; residuals are
  round-off ~7e-07).

## Verification status (2026-12-14)

| test | result |
|---|---|
| `bug_face_vector_gpu.gpu.tst` (OpenGL) | **PASS** (was: every ghost 0, err 25.3) |
| `bug_face_vector_gpu.cuda.tst` | **PASS** (exact) |
| CPU tree `.tst`, CPU multigrid `.ctst` | PASS |
| src/test: `boundary_face.gpu`, `gpu-boundary.gpu`, `gpu`, `gpu-cpu`, `gpu-reduce` (shader count restored to 22), `restriction1`, `layers`, `nonlinear`, `advection`, `bump2D-gpu`, `reversed`, `lid` | PASS |
| src/test `axi.gpu` | FAIL on **shader count only** (37 vs 38 in ref; numerics identical — one dummy-BC shader replaced by host work). Ref update pending human decision. |

## Slow regressions (full run, OpenGL, 2026-12-15)

| test | result |
|---|---|
| `stommel-ml.gpu` | numerics **identical** to ref; 6 extra `# N shaders` log lines (first: 79). Ref-data mismatch only. |
| `bleck.gpu` | numerics **identical** to ref; 1 extra `# 94 shaders` log line. Ref-data mismatch only. |
| `rising-clsvof.gpu` | 10 last-digit diffs (6th significant digit, e.g. `0.914355`→`0.914354`) + 1 extra `# 130 shaders` line. `rising.c` has **no periodic and no explicit boundary()**: the change comes from fix part 1 (`gpu_boundary_level_sync` installed unconditionally as `boundary_level`) — internal `boundary()` calls previously silent no-ops now genuinely refresh outer ghost layers (which kernel bodies fill with garbage). Correctness improvement; single-precision round-off level. |

## Performance concern (user, 2026-12-15)

The periodic host round-trip (fix part 3 + part 2) adds a full-field D2H+H2D per
written field per GPU loop on periodic domains → "kills the point of using GPU".
Decision: keep branch 6 as the correctness-first host-sync version; prototype the
**in-shader complete `apply_bc()`** (all ghost layers + periodic ghost faces, absorbing
#7's alias-face wrap) on a new branch `bugfix/6b-face_vector_gpu_inshader` off this
branch. Design notes in scratchpad (issue6b-inshader-design.md). Key insight: the wrap
offset `bc_period = ±N` is uniform across ghost layers, so filling all G layers only
requires relaxing the `point.i == GHOSTS` / `point.i == N+GHOSTS-1` equality conditions
to G-wide ranges, **gated on periodic** (`bc_period_x > 0`) — with `-1` the relaxed
ranges would clobber interior cells, so the gate is mandatory. Keep fix part 1
(`gpu_boundary_level_sync`) in 6b: explicit boundary() on GPU-resident fields is
unrelated to the in-shader path.

## Branch 6b: in-shader version (2026-12-15)

Branch `bugfix/6b-face_vector_gpu_inshader` (off branch 6). Changes vs branch 6:

1. **Reverted branch-6 parts 2 and 3**: `gpu_end_stencil()` marks dirty fields
   `s_centered|s_face` again (upstream), and `setup_shader()` uses the original
   dummy `foreach (gpu) s[] = s[]` BC path (upstream). No host round-trips at
   GPU loop ends.
2. **`apply_bc()` extended (in-shader)**: in periodic directions (gated on
   `bc_period_* > 0`, i.e. only where the shader constant is `N`, not `-1`):
   - centered/tangential ghosts: boundary conditions applied on ALL `GHOSTS`
     layers (conditions widened from equality to ranges via
     `gx/gy/gz = periodic ? GHOSTS : 1`);
   - face fields normal to a periodic direction: the edge (alias) face and all
     ghost faces wrapped directly (`s[±bc_period,0,0] = s[]`), absorbing #7's fix;
   - corners: the existing chained helper calls cover the full G×G corner blocks
     (each thread only reads cells it wrote itself earlier in the same
     invocation → race-free, like the original layer-1 code).
   Non-periodic behavior is bit-identical to upstream (widths = 1).
3. **`boundary()` redefined (GPU backend)**: `boundary_gpu()` first imports the
   device copy of device-resident fields of the explicit list (host becomes
   reference, ghosts included — they were filled in-shader), then calls the
   standard `boundary_internal()`. This fixes the umbrella symptom: explicit
   `boundary({s,f})` after GPU loops previously left the host ghosts stale
   (fields "clean" → skipped; the host never sees the in-shader fills).
   Import only on *explicit* boundary() calls → no per-timestep transfers.

Kept from branch 6: `gpu_boundary_level_sync()` as `boundary_level` (defence in
depth for direct `boundary_level` callers).

### Verification (branch 6b, OpenGL)

- `bug_face_vector_gpu.gpu.tst`: **PASS** (ghost cells 6.87e-07, ghost faces
  3.05e-07 — single-precision round-off; was err 25.3). Confirmed with
  `-DPRINTCOPYGPU`: **zero** `gpu_cpu_sync` transfers in the whole run — the
  only transfers are the direct imports at the explicit `boundary({s,f})`.
- New `src/test/gpu-periodic.c` (added to `gpu-tests`): periodic ghost cells
  (all layers) + ghost faces + **corner ghosts** at N=16, self-checking
  (no .ref, exit-code based): PASS on GPU (8.4e-07), tree and CPU multigrid
  (exact 0).
- #7's test (`gpu_periodic_face_bc.gpu.tst`, extracted from branch 7):
  **PASS on 6b without branch 7's code** — 6b's face wrap supersedes #7.
- src/test regressions (OpenGL): `gpu`, `gpu-cpu` (with `-cpu`),
  `gpu-reduce`, `gpu-boundary`, `boundary_face`, `restriction1`, `layers`,
  `nonlinear`, `advection`, `bump2D-gpu`, `reversed`, `lid`, **`axi`** —
  ALL PASS. **`axi.gpu` now matches its ref exactly** (branch 6 had 37 vs
  38 shaders — the dummy-BC shader is back in 6b, so upstream shader
  counts are preserved).
- Slow trio (`stommel-ml`, `bleck`, `rising-clsvof`): **identical results to
  branch 6** — numerics match refs (stommel/bleck bit-exact), mismatches are
  only: extra `# N shaders` log lines (stommel ×6, bleck ×1, rising ×1) and
  rising's 10 last-digit round-off diffs (from the defect-1 fix — internal
  `boundary()` calls no longer silently skip GPU-resident fields; these
  tests are NOT periodic). Ref-data updates remain a human decision.
- `boundary_gpu()` refinement: clean imported fields marked `stored = 0`
  (host/device in sync → no redundant re-export at the next GPU loop);
  dirty fields marked `stored = 1` (host recomputes ghosts → re-export).
- Debugging trail: the serial check loop is NOT stencil-instrumented (plain
  CPU loop reading host memory); instrumented CPU loops import via
  `gpu_end_stencil`'s else-branch. Verified the in-shader fills reach the
  device (a variant importing `s` read correct device ghosts).
- Per-timestep automatic BCs (the hot path, via `boundary_stencil` →
  `boundary_internal` directly, not the `boundary()` macro) do **not** go
  through the wrapper → zero transfers. Only explicit `boundary()` calls
  in user code import (one D2H per call, no H2D for clean fields).
| src/test `stommel-ml.gpu` | **incomplete**: test is slow (~90 s per block); killed at 300 s. First two blocks matched ref exactly incl. shader counts (52). Rerun with a long window needed. |
| src/test `bleck.gpu`, `rising-clsvof.gpu` | not finished (killed) — rerun needed. |

## The grid.h fix in detail (branch 6b, 2026-12-15)

### How the GPU backend applies BCs (frame of the fix)

`apply_bc()` (`grid.h` ~847) is not a host function that gets called: the
Basilisk→GLSL interpreter translates it into shader code and appends it to
every compute kernel that writes a field in `apply_bc_list` (= `loop->dirty`).
It runs once per GPU thread (per grid point) at the end of the kernel, on the
DEVICE copy only. The periodic flags are the key:

```c
static const int bc_period_x = -1, bc_period_y = -1;  // grid.h:787
```

On the host they are always `-1` (host-side `apply_bc` is inert); the
interpreter rewrites them to `N` INSIDE the shader when a direction is
periodic. The GPU grid index space is flat and oversized, so `i = N+GHOSTS+n`
is addressable and periodic wrapping is a plain `±N` offset. This is why the
whole fix could stay in-shader.

### The three defects

1. **Only the first ghost layer filled in periodic directions.** The GPU grid
   uses `GHOSTS = 2` (restriction/reconstruction), but upstream conditions
   were `point.i == GHOSTS` / `point.i == N + GHOSTS - 1` — layer 1 only;
   layer 2 stayed garbage → 2-wide stencils read wrong values.
2. **Face fields normal to a periodic direction never filled.** For an
   x-normal face component (`s.face && s.i == s.v.x.i`), the edge face at
   `i = N+GHOSTS` is the periodic alias of the face at `i = GHOSTS`, and faces
   beyond are periodic images; nothing upstream wrote them.
3. **Explicit `boundary({...})` was a silent no-op for device-resident
   fields.** GPU loops mark written fields `gpu.stored = -1`;
   `gpu_boundary_level()` only fills ghosts of fields whose host copy is the
   reference (`stored > 0`) → host ghosts never refreshed, and later
   host-side access (output, serial loops) read stale values.

### The fix, piece by piece

**(1) Widened layer conditions (grid.h:859–862).**

```c
int gx = bc_period_x > 0 ? GHOSTS : 1;  // same for gy, gz
```

every layer test changes from equality to a range, e.g. `point.i == GHOSTS`
→ `point.i >= GHOSTS && point.i < GHOSTS + gx`. Correct because the wrap
offset `±N` is uniform across layers: the ghost at `i = N+GHOSTS+n` is the
image of the interior cell at `i = GHOSTS+n`. Each of the first `GHOSTS`
interior threads writes exactly one wrapped ghost cell — one-to-one, no
overlap (same scheme as upstream, `GHOSTS` threads instead of 1):

```
ghosts      interior                              ghosts
[..  ..] [G | G+1 | ...              N+G-1] [N+G | N+G+1]
   left interior threads write s[+N] → far-side ghosts, in layer order
```

The `? GHOSTS : 1` gate keeps non-periodic code bit-identical to upstream
(`gx = 1` gives back the original equality).

**(2) Face-normal wrapping (grid.h:911–951).** For each periodic direction,
threads on the first/last `gx` faces write the direct equality copy
`s[+bc_period,0,0] = s[]` / `s[-bc_period,0,0] = s[]` (not a boundary
attribute call — periodicity IS value equality for the face flux). This fills
the alias edge face (making the two aliases mutually consistent — they are the
same physical face) and all ghost faces. Supersedes #7.

**(3) `boundary_gpu()` wrapper for explicit calls (grid.h ~1830).**

```c
static void boundary_gpu (scalar * list, const char * fname, int line)
{
  for (scalar s in list)
    if (!is_constant(s) && s.block > 0 && s.gpu.stored < 0) {
      gpu_cpu_sync_scalar (s.i, s.block, grid_data(), field_size(), GPU_READ);
      s.gpu.stored = scalar_is_dirty (s) ? 1 : 0;
    }
  boundary_internal (list, fname, line);
}
```

Device-resident fields of the explicit list are imported FIRST (one D2H per
field per explicit call — not per timestep), then the standard host machinery
fills all ghost layers on all boundaries. `stored = dirty ? 1 : 0`: if the
host copy will be modified it becomes the reference (re-exported at next
use); if host and device are already identical, no re-export is queued.
`gpu_boundary_level_sync()` does the same for the `boundary_level` function
pointer (defence in depth for direct callers). The AUTOMATIC per-kernel BCs
do not go through this wrapper (the GPU post-kernel path calls
`boundary_internal`/`boundary_stencil` directly; the actual in-loop ghost
filling is in-shader `apply_bc`) → zero transfers per timestep. Verified
with `-DPRINTCOPYGPU`.

Rule of thumb: inside GPU loops → everything on GPU; explicit
`boundary({...})` → import, host-side BC fill, re-export only if modified.

### Differences vs the CPU version

| Aspect | CPU (multigrid, `multigrid.h`) | GPU (this fix) |
|---|---|---|
| Where ghosts are filled | separate host pass after each loop: `boundary_internal` → `box_boundary_level`, looping `bghost = 1..BGHOSTS`, calling each scalar's `boundary[d]` attribute fn | inside the same compute shader, at kernel end: `apply_bc` per-thread on the device copy |
| Periodic mechanism | dedicated `Boundary` (`periodic_boundary_level_x`): bulk array copies of whole ghost layers, `sb[i] = sb[i + n.x]`, OMP-parallel | per-thread wrap writes `s[±N,0,0] = s[]` by interior threads; no separate pass |
| Periodic + attribute fns | never mixed: `box_boundary_level` NULLs `boundary[d]` for face-normal components and filters `periodic_bc` out | same logic reproduced: face-normal gets direct equality copies, the rest goes through `boundary_left/right/...` with `neighborp(±N,...)` |
| Ghost depth | `BGHOSTS = 1` | `GHOSTS = 2` — why upstream's layer-1-only conditions were correct on CPU and buggy on GPU |
| Face alias at periodic edge | covered by the bulk layer copy | needs the explicit alias-write block |
| Data location | fields live on host; `boundary()` just works | fields may be device-resident (`stored < 0`); wrapper imports them before the host machinery — only structural addition with no CPU counterpart |

Conceptually: CPU periodic BCs are a layer-exchange pass over memory; the GPU
version is each interior thread writing its own periodic image — transfer-free
and race-free (one writer per ghost cell). The fix keeps that model and
extends it to all `GHOSTS` layers and face-normal fields; explicit
`boundary()` calls fall back to the exact CPU machinery after a one-shot
import.

### Interaction with the relaxation step (issue #1: implicit.h, nh.h)

Issue #1's fix (in `main`: `c4c0479`, `e7a424f`) made `relax_nh`/`relax_hydro`
red-black (gated `GAUSS_SEIDEL || _GPU`) and added an explicit
`boundary_level (phil, lev)` between the two colour passes, because the
second pass reads pre-first-pass ghosts across the periodic seam. On GPU:

- each colour pass is a compute shader; after 6b the in-shader `apply_bc`
  fills ALL device ghost layers at the end of pass 1 → pass 2 reads correct
  device ghosts. This is the actual GPU counterpart of issue #1's root cause
  (upstream `apply_bc` filled only layer 1; #1 noted "GPU is not fixed by
  this patch").
- the explicit inter-pass `boundary_level` now routes through
  `gpu_boundary_level_sync` (before 6b it was a no-op for the fields just
  written by the pass): import each device-resident field of `phil`, host BC
  fill, `stored = 1` → re-export before the next pass. So the inter-pass
  refresh now DOES reach GPU memory, at the cost of one round-trip per field
  per colour pass.
- NOTE (optimization candidate, not done): on GPU the inter-pass
  `boundary_level` is arguably redundant (the in-shader `apply_bc` already
  refreshed the device ghosts); `gpu_boundary_level_sync` also sets
  `stored = 1` unconditionally, forcing a re-export even when nothing
  changed (unlike `boundary_gpu`'s `dirty ? 1 : 0`). Both could be refined if
  the relaxation round-trips show up in profiling of breaking.c.

## Interaction check: 6b vs branches 6, 7 and 8 (2026-12-15)

- **Branch 6 problem resolved by 6b**: `bug_face_vector_gpu.gpu.tst` on 6b
  (re-run this session): PASS (ghost faces 6.87e-07, exit 0, last stderr PASS).
- **Branch 7 problem resolved by 6b**: `gpu_periodic_face_bc.gpu.tst`
  (extracted from branch 7) on 6b WITHOUT branch 7's code: PASS
  (`left = 1, right = 1, diff = 0`, exit 0). Branch 7's fix is superseded.
- **6b does NOT fix #8** (independent bug): #8's test on plain 6b fails
  (`top_ghost = -1 (expected 1)`, unbound sibling BC) — as expected, #8 is a
  shader-generation issue, #6 a ghost-fill issue.
- **No conflict 6b ↔ 8**: `git merge-tree` (git 2.53) reports a clean merge.
  Verified on a local throwaway branch `tmp/6b-plus-8` (6b + cherry-pick of
  13c022d; only cherry-pick artifact was a modify/delete on #8's REPORT.md,
  not a code conflict):
  - #8's test: PASS (`top_ghost = 1`).
  - 6b regressions on the combination: umbrella PASS, `gpu-periodic` PASS
    (8.4e-07), `boundary_face` PASS, `gpu-boundary` PASS, `gpu-cpu` PASS
    (with `-cpu`), `axi` PASS — exact match with `axi.gpu.ref` including
    shader counts (32/38/45/50), i.e. #8's sibling binding does not perturb
    6b's shaders or numerics.
  - Conclusion: complementary fixes, safe to combine (e.g. merge 8 into 6b
    when the human decides). `tmp/6b-plus-8` kept locally for inspection.

## Open questions / next steps (resume here)

1. Rerun `stommel-ml.gpu.tst`, `bleck.gpu.tst`, `rising-clsvof.gpu.tst`
   (background process, long window). `touch <test>.c` to force rebuild if
   `.tst` marker is stale.
2. Decide `axi.gpu.ref` shader count 38 → 37 (and possibly other refs:
   stommel-ml, bleck, rising-clsvof) — upstream test data, needs care.
3. Update HOWTO.md with the .gpu/.cuda/.ctst recipes.
4. Only after all green: set status "fixed – awaiting approval", commit
   (`fix(face_vector_gpu): ... (#6)`), comment on issue #6. No push.
5. Note: this fix supersedes part of #7's in-shader periodic face fix
   (branch `bugfix/7-gpu_periodic_face_bc`): the periodic host path now
   fills face ghosts too. Re-run #7's test (`bug_gpu_periodic_face_bc.gpu.tst`)
   on top of branch 6 to check for interaction; #7's branch may need rebasing
   or its fix may become redundant.
6. Consider 3D (`gpu3D-tests`) check.
