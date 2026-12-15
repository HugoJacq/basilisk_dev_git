# Report: face_vector_gpu (issue #6)

**Status:** fix in progress
**Last updated:** 2026-12-14 (end of session; resume from "Verification status" below)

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
