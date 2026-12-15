# HOWTO: face_vector_gpu

## What the code does (3–5 lines)
`bug_face_vector_gpu.c` fills a centered scalar `s` and a face vector `f`
with an analytic polynomial on a periodic box, calls `boundary ({s, f})`,
then reads every periodic ghost cell (2 layers, both seams) and ghost face
and compares with the analytic periodic image. Prints per-seam max errors
and a NaN count; exit 1 on failure (tol 1e-10).

## How to run (from this folder, dev tree: `BASILISK=<repo>/src`)

```
make bug_face_vector_gpu.tst     # CPU tree reference
make bug_face_vector_gpu.ctst    # CPU multigrid reference
make __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia bug_face_vector_gpu.gpu.tst    # OpenGL GPU
make __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia bug_face_vector_gpu.cuda.tst   # CUDA GPU
```
One-time for the OpenGL backend: `make libgpu.a` in `src/grid/gpu`.

## Where to find output
`<name>/log` (`.tst`), `<name>/clog` (`.ctst`), `<name>.gpu/log`, `<name>.cuda/log`;
last line `PASS`/`FAIL`; `pass` marker on success.

## How to tell if the bug is resolved
- Bug present: GPU runs print ghost errors ~23–25 (all ghost values 0), `FAIL`.
- Bug fixed: GPU runs print all errors 0, NaN count 0, `PASS`, exit 0.
