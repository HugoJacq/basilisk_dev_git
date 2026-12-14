# HOWTO: gpu_vector_component_bc

## What the code does (3–5 lines)
`gpu_vector_component_bc.c` sets `u.x[] = 1` everywhere, then averages the top
ghost row `u.x[0,1]`. `u.x` is tangential at the top boundary, so symmetry
requires `top_ghost = 1`.

## How to run (from this folder, dev tree: `BASILISK=<repo>/src`)

```
make __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia gpu_vector_component_bc.gpu.tst   # OpenGL GPU
# CPU reference: make a copy with include grid/quadtree.h, CFLAGS='-DCPU' make <copy>.tst
```
One-time for the OpenGL backend: `make libgpu.a` in `src/grid/gpu`.

## Where to find output
`gpu_vector_component_bc.gpu/log`, first line `top_ghost = ... (expected 1)`;
assert aborts (exit != 0) on failure.

## How to tell if the bug is resolved
- Bug present: `top_ghost = -1` (or garbage), assertion failure.
- Bug fixed: `top_ghost = 1`, exit 0.
