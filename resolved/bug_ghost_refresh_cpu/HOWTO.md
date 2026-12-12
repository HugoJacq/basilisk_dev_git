# HOWTO: ghost_refresh_cpu
## What the code does (3–5 lines)
`bug_ghost_refresh_cpu.c` is a self-contained demo (no solver needed) of why
periodic ghost cells must be refreshed between red-black colour passes on
backends where they are separate memory (CPU multigrid), while the tree
backend needs nothing (ghosts are memory-aliased). It runs an aliasing
check plus 3 red-black Gauss–Seidel iterations of a periodic Poisson
problem, once with and once without an inter-pass `boundary_level()`.
The fix itself is `fix_relax_ghosts.patch`, which adds that inter-pass
`boundary_level (phil, lev)` to `relax_nh` (`src/layered/nh.h`) and
`relax_hydro` (`src/layered/implicit.h`).
## How to run (exact commands, runnable from any source root)
From any Basilisk source root containing this bug folder's `.c` file:
```
qcc -autolink -O2 -disable-dimensions bug_ghost_refresh_cpu.c -o bgr_tree
./bgr_tree 2>&1
qcc -autolink -O2 -disable-dimensions -grid=multigrid bug_ghost_refresh_cpu.c -o bgr_mg
./bgr_mg 2>&1
```
To verify the patch on the real solver (from the Basilisk root):
```
patch -p1 < bug_ghost_refresh_cpu/fix_relax_ghosts.patch   # edits src/layered/{nh,implicit}.h
qcc -autolink -O2 -DGAUSS_SEIDEL=1 -grid=multigrid examples/breaking.c -o breaking_mg
./breaking_mg 2>&1 | tail   # check max|u.y| (exact solution: 0)
```
## Where to find output
All diagnostics go to **stderr**; stdout stays empty. Demo: section "1)
aliasing check" then "2) three red-black iterations" with a per-cell table
and a final `max difference after 3 iterations` line. Solver: the
`max|u.y|` value in the run log.
## How to tell if the bug is resolved
- Bug present (multigrid, no inter-pass refresh): demo `bgr_mg` shows
  `max difference after 3 iterations` ≈ 0.041 between the refreshed and
  unrefreshed copies; `breaking_mg` shows max|u.y| ≈ 10⁻⁴.
- Bug fixed: demo `bgr_tree` shows max difference 0 (refresh is a no-op on
  shared memory); `breaking_mg` with `-DGAUSS_SEIDEL=1` + patch shows
  max|u.y| ≈ 10⁻¹⁰ (round-off).
