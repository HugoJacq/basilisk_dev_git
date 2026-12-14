# HOWTO: ghost_refresh_cpu
## What the code does (3–5 lines)
`bug_ghost_refresh_cpu.c` shows that on the tree backend the periodic
ghost cell *is* the wrapped cell (shared memory), while on
`-grid=multigrid` it is a separate, stale copy. `linear.c` is a small
self-contained layered-solver run (linear wave, periodic in x and y) that
compares the top ghost row of `u.y` against the bottom row at each of 10
iterations. Both print `PASS`/`FAIL` as the last line of stderr.
The fix is `fix_relax_ghosts.patch` (inter-pass `boundary_level` in
`relax_nh`/`relax_hydro` + `GAUSS_SEIDEL` gate in `implicit.h`).
## How to run (exact commands, runnable from any source root)
Remember to `source ~/.bas_dev_git` first (see DESIGN.md); if `qcc` still
resolves to the non-dev tree, stop.

Any `.c` file in this folder can be compiled and run with the Basilisk
Makefile:
```
make bug_ghost_refresh_cpu.tst                 # tree backend
CFLAGS='-DGAUSS_SEIDEL=1' make linear.tst       # add a flag via CFLAGS
```
- stderr of the run is in `<name>/log` (e.g. `linear/log`), last line is
  `PASS`/`FAIL`; a `pass` marker file appears on success.
- to limit the run by iteration count, use a condition on the event,
  e.g. `event ghost_check (i++; i <= 10)` (see `linear.c`).
- direct qcc build also works:
```
qcc -autolink -O2 -disable-dimensions bug_ghost_refresh_cpu.c -o bgr_tree -lm
qcc -autolink -O2 -disable-dimensions -grid=multigrid bug_ghost_refresh_cpu.c -o bgr_mg -lm
./bgr_tree 2>&1; ./bgr_mg 2>&1
```
## Where to find output
All diagnostics go to **stderr**; the last stderr line is `PASS` or `FAIL`.
## How to tell if the bug is resolved
- Bug present: `bug_ghost_refresh_cpu` on multigrid prints `FAIL` (ghost 1
  vs wrapped 42); `linear` on multigrid without the fix shows mismatch
  ~2e-4 (FAIL).
- Bug fixed: tree prints `PASS` (shared memory); multigrid with
  `-DGAUSS_SEIDEL=1` + patch shows mismatch ~5e-8 (PASS).
