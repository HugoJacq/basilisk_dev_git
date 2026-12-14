# Report: face_vector_gpu (issue #6)

**Status:** reproduced
**Last updated:** 2026-12-14

## Root cause (hypothesis, confirmed symptom)

After an explicit `boundary ({s, f})` on a periodic box, **all** periodic
ghost cells (2 layers, both seams) and ghost faces read **0** on GPU (CUDA
`-grid=cuda/multigrid` and OpenGL `-grid=gpu/multigrid`); CPU tree and CPU
multigrid are exact. `gpu_boundary_level` (`src/grid/gpu/gpu.h:141`) only
writes host mirrors — the device buffers the shaders read are never
refreshed; the per-launch `apply_bc` chain does not fill them either.

## Verification results (2026-12-14)

| backend | result |
|---|---|
| CPU tree `.tst`, CPU multigrid `.ctst` | PASS, all ghost errors 0 |
| OpenGL `.gpu.tst` | FAIL, ghost cells err 25.3, faces err ~23–25 |
| CUDA `.cuda.tst` | FAIL, same |

## Open questions / next steps
Device-side periodic wrap for explicit `boundary()`/`gpu_boundary_level`.
