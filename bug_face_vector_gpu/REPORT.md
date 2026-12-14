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
