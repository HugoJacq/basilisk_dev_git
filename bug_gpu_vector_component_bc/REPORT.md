# Report: gpu_vector_component_bc (issue #8)

**Status:** reproduced
**Last updated:** 2026-12-14

## Root cause

In `src/grid/gpu/grid.h`, `boundary_top()`/`boundary_bottom()` look up the
tangential BC on the sibling vector component (`b = s.v.y` etc.). When a loop
writes only `u.x`, `u.y` is not in the loop's output set, so
`setup_shader()`/`hash_external()`/`write_external()`/`merge_external()` never
bind `u.y.boundary_top/bottom`; `_attr_boundary_top` then dispatches `u.x`'s
own (antisymmetry) BC. After the #5 NULL-guard fix the call is skipped
instead when the slot reads NULL, leaving uninitialized garbage.

## Verification results (2026-12-14)

| backend | result |
|---|---|
| CPU (`-DCPU`, default tree) | PASS `top_ghost = 1` |
| OpenGL `.gpu.tst` | FAIL `top_ghost = -1` (before #5 fix), `2.6e31` garbage (after #5 fix) |

## Open questions / next steps
Bind the sibling component's tangential BC functions in the shader when only
one vector component is written.
