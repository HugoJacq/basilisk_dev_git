# Report: gpu_periodic_face_bc (issue #7)

**Status:** resolved
**Last updated:** 2026-12-15

> **Resolution note (2026-12-15, human-approved):** the bug is fixed by the
> **6b** branch of issue #6 (`bugfix/6b-face_vector_gpu_inshader`), whose
> in-shader periodic face wrap supersedes this branch's fix. Branch
> `bugfix/7-gpu_periodic_face_bc` is **stopped** (its fix is not used; note it
> also contained an unconditional `neighborp` sign flip which 6b deliberately
> does not take — upstream signs are kept). This bug's test
> (`gpu_periodic_face_bc.gpu.tst`) passes on 6b without branch 7's code.

## Root cause

On CPU, `periodic (right)` wraps the normal component of a face vector
(`uf.x[N+GHOSTS] = uf.x[GHOSTS]`, the edge face being the periodic alias of
the opposite edge face) via the dedicated `periodic_boundary_level_x/y`
path. On GPU, the face branches of `apply_bc()` (`src/grid/gpu/grid.h`)
require `s.boundary_right != NULL`, but `periodic_boundary()`
(`cartesian-common.h`) leaves face-normal slots NULL — so the wrap never
fires and the alias face keeps its unwrapped value (`left=1, right=2,
diff=1`).

## Changes made (branch `bugfix/7-gpu_periodic_face_bc`)

`src/grid/gpu/grid.h` only, in the face branches of `apply_bc()`:

- **x/y/z right/top/front branches**: when the face-normal BC slot is NULL
  and the direction is periodic (`bc_period_x >= 0` — the shader constant
  is `-1` normally and `N*Dimensions.x` when `Period.x`, set by the
  existing emit machinery in `merge_externals`), wrap the alias edge face:
  `s[] = s[-bc_period_x,0,0]` (and the y/z equivalents). The left/bottom
  edge faces are *not* touched under periodic (they are real faces;
  mirrors CPU `periodic_boundary_level_*`, which only writes ghost faces).
- **sign fix in the dormant non-periodic calls**: `neighborp(bc_period_x,…)`
  → `neighborp(-bc_period_x,…)` in the right/top `boundary_right/top` face
  calls (per the upstream report; inert today since face-normal slots are
  always NULL at init).

## Verification results (2026-12-14)

| test | before | after |
|---|---|---|
| `gpu_periodic_face_bc.gpu.tst` (OpenGL) | FAIL `left=1, right=2, diff=1` | **PASS `left=1, right=1, diff=0`**, exit 0, `pass` marker |
| CPU multigrid reference | PASS `diff=0` | PASS (unchanged; fix is GPU-only) |
| `src/test/boundary_face.gpu.tst` (regression, clean rebuild) | PASS | PASS (`pass` marker) |
| umbrella `bug_face_vector_gpu.gpu` (issue #6) | FAIL ghosts 0 | FAIL unchanged (expected — #6 is the explicit-`boundary()` fill; only the alias edge face is filled by this fix) |

## Open questions / next steps
None for this bug. Deeper periodic ghost faces (2nd layer) are part of
issue #6's scope.

