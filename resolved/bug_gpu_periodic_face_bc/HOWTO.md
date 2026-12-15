# HOWTO: gpu_periodic_face_bc

## What the code does (3–5 lines)
`gpu_periodic_face_bc.c` sets `uf.x[] = 1 + x/L0` on a 16-cell periodic-in-x
grid and compares the mean of `uf.x` at the left edge with `uf.x[1]` at the
right edge; periodicity requires them equal (`diff = 0`).

## How to run (from this folder, dev tree: `BASILISK=<repo>/src`)

```
make __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia gpu_periodic_face_bc.gpu.tst   # OpenGL GPU
# CPU reference: sed 's|grid/gpu/multigrid.h|grid/multigrid.h|' gpu_periodic_face_bc.c > /tmp/x.c, then qcc -grid=multigrid
```
One-time for the OpenGL backend: `make libgpu.a` in `src/grid/gpu`.

## Where to find output
`gpu_periodic_face_bc.gpu/log`, first line `left = ..., right = ..., diff = ...`;
assert aborts (exit != 0) on failure.

## How to tell if the bug is resolved
- Bug present: `diff = 1 (expected 0)` + assertion failure.
- Bug fixed: `diff = 0`, exit 0.
