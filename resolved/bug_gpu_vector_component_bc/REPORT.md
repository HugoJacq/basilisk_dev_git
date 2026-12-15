# Report: gpu_vector_component_bc (issue #8)

**Status:** resolved
**Last updated:** 2026-12-15

> **Resolution note (2026-12-15, human-approved):** fix kept on this branch
> (`bugfix/8-gpu_vector_component_bc`, rebased onto 6b), separate PR per
> issue. Verified conflict-free with the 6b fix (see
> `resolved/bug_face_vector_gpu/REPORT.md`, "Interaction check" section):
> complementary bugs (#8 = shader-generation/sibling binding, #6 = ghost
> fill), disjoint hunks, all tests pass on the combination.

## Root cause

For a centered `vector u`, the BC applied to the tangential component at the
top/bottom (and front/back in 3D) edges is stored on the **sibling** component
(`boundary_top()`/`boundary_bottom()` in `src/grid/gpu/grid.h` call
`b.boundary_top(...)` with `b = s.v.y`, mirroring CPU `box_boundary_level()` in
`src/grid/cartesian.h`).

When a loop only touches `u.x`, `u.y` is not an input/output of the loop, so in
`setup_shader()`:

1. the sibling's shader slots (`u.y.boundary_top = u.y.boundary[top]`, ...) were
   never set (only *dirty* fields get their slots set), so the serialized
   `_attr[]` array carried a stale (NULL) function id for `u.y`;
2. the sibling was not marked `s_output`, so `hash_external()`,
   `merge_external()` and `external_write()` filtered out its BC function:
   the emitted `_attr_boundary_top` dispatch chain never contained `symmetry`,
   and the stale id 0 could spuriously match another emitted function
   (`antisymmetry`), giving `top_ghost = -1` instead of `1`.

(`u.y` *did* already get a `gpu.index` from the vector case of the binding loop,
so only the slot setting and the output marking were missing.)

## Changes made (files + why)

- `src/grid/gpu/grid.h`, `setup_shader()` (2 blocks):
  - for every dirty field that is a vector component, apply the sibling
    components' `boundary_stencil[]` and mark them `s_output`, so their BC
    functions are hashed/merged/emitted and they are bound in the shader;
  - set the sibling components' `boundary_left/right/top/bottom(/front/back)`
    shader slots from their `boundary[]` attributes, as already done for dirty
    fields, so `_attr[]` dispatches the correct BC function.

Note: this deliberately does **not** add NULL-slot guards in
`boundary_top()/boundary_bottom()/...`; that is issue #5's fix
(`bugfix/5-face_vector_gpu`). Without it, a face-vector sibling with NULL slots
writes 0 instead of skipping (CPU behavior); the two fixes combine cleanly.

## Verification results (2026-12-14)

| test | result |
|---|---|
| CPU reference (`grid/quadtree.h` copy) | PASS `top_ghost = 1`, exit 0, last stderr line `PASS` |
| `gpu_vector_component_bc.gpu.tst` (OpenGL/nvidia) | **PASS** `top_ghost = 1`, exit 0, pass marker (was `-1`, assert failed) |
| regression `src/test`: `make boundary_face.gpu.tst` (after `make -k clean`) | PASS |

## Open questions / next steps

- 3D (`boundary_front/back`) not tested (no 3D GPU environment here); the code
  path is the symmetric 3D branch of the same two edits.
- Face-vector sibling with NULL slot writes 0 instead of skipping until #5's
  NULL guards are merged.
- Awaiting human approval; then PR + darcs patch (per AGENTS.md workflow).
