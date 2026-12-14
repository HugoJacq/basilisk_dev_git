/**
# Periodic ghost cells: shared memory (tree) vs separate copies (multigrid)

Self-contained check of how the two CPU grid backends store the *periodic
ghost cells* on a tiny $2\times2$ periodic domain:

* **tree** (default quadtree): the ghost cell *is* the wrapped cell (same
  memory), so a write into a cell is instantly visible through the ghost.
* **multigrid** (`-grid=multigrid`): the ghost is a separate, stale copy.

The program fills a field with 1, writes 42 into the top-row cell and
reads the ghost below the bottom row (its periodic image). It prints the
ghost value and the wrapped value; the **last line of stderr** is `PASS`
if they match, `FAIL` otherwise.

~~~
qcc -autolink -O2 -disable-dimensions bug_ghost_refresh_cpu.c -o bgr_tree -lm
qcc -autolink -O2 -disable-dimensions -grid=multigrid bug_ghost_refresh_cpu.c -o bgr_mg -lm
./bgr_tree 2>&1   # last line: PASS  (ghost is the wrapped cell)
./bgr_mg   2>&1   # last line: FAIL  (ghost is a stale copy)
~~~ */
#include "grid/multigrid.h"
#include "utils.h"

scalar a[];

int main ()
{
  origin (-0.5, -0.5);
  init_grid (2);
  foreach_dimension()
    periodic (left);

  foreach()
    a[] = 1.;
  boundary ({a});

  Point point = locate (0.25, 0.25);   // top row cell
  a[] = 42.;                           // write into the wrapped cell
  point = locate (0.25, -0.25);        // bottom row cell
  double ghost = a[0,-1];               // its ghost = periodic image of top row
  point = locate (0.25, 0.25);
  double wrapped = a[];                 // the wrapped cell itself

  fprintf (stderr, "backend: %s, N = %d, GHOSTS = %d\n", GRIDNAME, N, GHOSTS);
  fprintf (stderr, "ghost cell value: %g, wrapped cell value: %g\n", ghost, wrapped);
  fprintf (stderr, "%s\n", (ghost == wrapped) ? "PASS" : "FAIL");
  return 0;
}
