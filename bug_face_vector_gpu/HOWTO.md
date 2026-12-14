# Report 5 — Using `bug_face_vector_gpu.c` to drive the GPU boundary fix

AI report (GLM5.3), vibe session b080d918

This report explains how to use the minimal test
[`bug_face_vector_gpu.c`](bug_face_vector_gpu.c) (this directory) as the
development instrument for the GPU `boundary()`/`boundary_level()`
implementation. It complements report4.md (diagnosis and time plan):
report4 says *what* is broken; the test says *whether it is fixed*, in
seconds, without the wave solver.

---

## 1. What the test is

A solver-free, ~130-line program:

1. Fills a centered scalar `s` and a face vector `f` with the polynomial
   $(x+3.1)(y+7.3)$ on the periodic box $[-0.5,0.5]^2$, `init_grid(2)`.
2. Calls `boundary ({s, f})` explicitly.
3. From every edge cell, reads **each periodic ghost value** — cell
   ghosts `s[0,±1]`, `s[0,±2]`, `s[±1,0]`, `s[±2,0]` and the ghost faces
   `f.y[0,-1]`, `f.y[0,2]`, `f.x[-1,0]`, `f.x[2,0]` — prints it next to
   its expected analytic periodic image, and accumulates the max error
   per seam plus a NaN count.
4. Prints a summary and exits 1 on failure (tolerance $10^{-10}$).

Unlike `src/test/boundary_face.c`, which only reads *real* seam faces
(and therefore passes on GPU today), every read here targets memory that
only a working BC machinery can have filled.

## 2. Current results (the reference table)

| backend | ghost cells | ghost faces (all 4 seams) | verdict |
|---|---|---|---|
| CPU tree (default) | exact 0 | exact 0 | PASS |
| CPU `-grid=multigrid` | exact 0 | exact 0 | PASS |
| GPU `-grid=cuda/multigrid`, regular branch | **0** (err 25.3) | **0** (err ~23–25) | FAIL |
| GPU, dev branch | **0** (err 25.3) | **0** (err ~23–25) | FAIL |

Two facts to keep in mind while developing:

- The GPU ghost values are **zeros**, i.e. allocated-but-never-written
  memory. Nothing (per-launch `apply_bc`, explicit `boundary()`, the dev
  patch) fills *any* ghost in this scenario. The failure is total, which
  makes the test a clean instrument: any improvement is measurable.
- In the *layered solver* runs the centered ghosts *do* get filled (by
  the solver's own per-loop machinery), which is why the solver shows a
  $10^{-4}$-scale seam error instead of this total failure. The test
  deliberately isolates the raw backend behaviour without that crutch.

## 3. Mapping the test's output to the machinery being fixed

Each dump line corresponds to a specific piece of the backend:

| test quantity | filled by (in a working backend) | GPU location of the fix |
|---|---|---|
| `s[0,±1]`, `s[±1,0]` (cell ghost layer 1) | periodic wrap of centered fields | `gpu_boundary_level` (gpu/gpu.h:141) and/or the per-launch `apply_bc` centered branch (`gpu/grid.h`) |
| `s[0,±2]`, `s[±2,0]` (cell ghost layer 2) | idem, all `GHOSTS` layers | idem — the *loop depth* of the wrap |
| `f.y[0,-1]`, `f.y[0,2]`, `f.x[-1,0]`, `f.x[2,0]` | periodic wrap of **face** fields (direct copy; CPU multigrid does this in `periodic_boundary_level_x/y`, no BC slots needed) | new face branch of the GPU wrap, or un-nulling the face BC slots used by `apply_bc` |
| NaN count | uninitialised device memory detection | any stage — NaNs must be 0 in all configurations |

The dump also separates the **two sides** (`y bottom` vs `y top`,
`x left` vs `x right`): a one-sided implementation — like the dev
branch's `apply_periodic_face_bc`, which only writes the $+N$ ghost —
shows up immediately as one side at 0-error and the other still wrong.
The per-seam error summary at the end is precisely the checklist.

## 4. The development loop

One iteration is one compile + seconds of runtime. From this folder (local
`Makefile` includes `$(BASILISK)/Makefile.defs`; use the dev tree,
`BASILISK=<repo>/src`):

```
make bug_face_vector_gpu.tst                 # CPU tree reference (PASS)
make bug_face_vector_gpu.ctst                # CPU multigrid reference (PASS)
make __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia \
     bug_face_vector_gpu.cuda.tst              # CUDA GPU (FAIL today)
make __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia \
     gpu_periodic_face_bc.gpu.tst              # OpenGL GPU sandbox test (FAIL today)
# same .gpu.tst pattern for gpu_vertex_scalar_bc_zero and gpu_vector_component_bc
```

CPU references for the three sandbox files: compile a copy with the include
swapped to `grid/multigrid.h` (`sed 's|grid/gpu/multigrid.h|grid/multigrid.h|'`,
`gpu_vector_component_bc.c` also needs the default tree + `-DCPU`), because the
verbatim `grid/gpu/multigrid.h` include selects the gpu backend. First GPU
build of the OpenGL backend needs `make libgpu.a` once in `src/grid/gpu`.
Log of each run is in `<name>/log` (or `clog` for `.ctst`), last line
`PASS`/`FAIL`; a `pass` marker file appears on success.

Run the CPU multigrid build first as the behavioural reference (it is
bitwise-exact by construction of the analytic expectation), then diff
the GPU dump against it. Target state: **all 24 dump lines match the
`exp` column, summary errors 0, NaN count 0, PASS**.

### Suggested order (matching report4's steps)

1. **Step 1 of report4 (diagnosis), accelerated.** The test already
   answers part of it: the explicit `boundary({s,f})` call fills nothing
   on GPU. To decide between the two fix branches, instrument
   `gpu_boundary_level` (one `fprintf` per call listing the fields'
   `s.gpu.stored`) and run the test:
   - if the call reaches it with `stored > 0` fields, the cheap branch
     is real: make it dispatch a wrap shader instead of
     `cartesian_boundary_level`;
   - if not, fix the per-launch `apply_bc` path (dirty flag / BC slots).
2. **Centered ghosts first.** Make the four cell-ghost checks pass
   (`ec` → 0). This is the critical category (report5 §4 of the
   conversation: even seam *face values* are computed from ghost
   cells).
3. **Face ghosts second.** Make the four face-ghost checks pass
   (`eby`, `ety`, `elx`, `erx` → 0). Both sides: bottom-left failures
   with top-right successes mean a one-sided wrap.
4. **Layers and levels.** Bump the checks: raise `init_grid`, add a
   coarse level (multigrid) and re-check; optionally `#define BGHOSTS 2`
   for the layered configuration and add the second face ghost layer to
   the dump.

## 5. Acceptance criteria beyond this test

When the test passes on GPU, the backend fix is *necessary but not yet
sufficient* — validate against the real problem:

1. **`breaking.cuda` (the layered solver)**: rebuild with
   `-DGAUSS_SEIDEL=1` + `fix_relax_ghosts.patch` and the new backend;
   10-step run, target max|u.y| ≈ $10^{-10}$ (CPU multigrid reference:
   1.4×10⁻¹⁰; GPU today: ~10⁻⁵).
2. **Regression**: `src/test/boundary_face.c` and the existing GPU test
   suite must still pass; non-periodic BCs must be untouched.
3. **Performance**: the extra wrap launches must not show measurably in
   the solver timings (`perfs` output).

## 6. Extending the test for development

Two cheap extensions make it a better harness without changing its
spirit:

- **multi-level**: add a level-1 check (or run with `-grid=multigrid`
  CPU + `refine`d GPU layout) to verify the wrap uses each level's own
  periodic shift;
- **solver fields**: once the raw test passes, the layered case can be
  reduced to the same pattern (fill `phi`/`ha` analytically, read
  ghosts) — this is what the instrumented `layered_dbg/` probes already
  did inside the solver, and they remain available as the
  solver-level equivalent.

## 7. What "done" means

| stage | `bug_face_vector_gpu.c` | `breaking.cuda` (10 steps) |
|---|---|---|
| today (base & dev) | FAIL, all ghosts 0 | max&#124;u.y&#124; ~ 10⁻⁵ |
| centered ghosts fixed | cell checks pass, face checks fail | improved but still seam-contaminated |
| face ghosts fixed | **PASS (24/24 lines)** | depends on solver inter-pass refresh |
| + inter-pass refresh works on GPU | PASS | **max&#124;u.y&#124; ~ 10⁻¹⁰** — done |

The last row is the end of the GPU branch of this investigation; the
CPU side is already there.
