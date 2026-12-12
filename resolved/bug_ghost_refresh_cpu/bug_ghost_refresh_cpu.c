/**
# Periodic ghost cells: shared memory (tree) vs separate copies (multigrid)

A self-contained demonstration of how the two CPU grid backends of
Basilisk store the *periodic ghost cells* — the extra cells beyond a
periodic boundary which hold the values of the cells on the other side
of the domain:

* **tree** (the default quadtree/octree grid): a periodic ghost cell
  *is* the wrapped cell — one and the same memory. Writing into a cell
  is instantly visible through the ghost on the other side.
* **multigrid** (`-grid=multigrid`, the uniform Cartesian grid): the
  ghost cell is a *separate copy* which must be explicitly refreshed
  with `boundary()`; whatever is written into the wrapped cell stays
  invisible through the ghost until then.

The program does two things on a tiny $2\times2$ periodic domain:

1. **Aliasing check**: a value is written into a cell, and the ghost
   holding its periodic image is read back (with direct accesses, so
   no automatic boundary handling interferes).
2. **Three relaxation iterations**: a red-black Gauss-Seidel sweep for
   the periodic Poisson problem $\nabla^2 a = \mathrm{rhs}$, performed
   with direct cell accesses. Two copies of the solution are updated
   identically, except that one gets its ghosts refreshed after each
   half-sweep and the other does not.

Build on both backends and compare the output:
~~
qcc -autolink -O2 -disable-dimensions bug_ghost_refresh_cpu.c -o bgr_tree
qcc -autolink -O2 -disable-dimensions -grid=multigrid bug_ghost_refresh_cpu.c -o bgr_mg
~~

## Measured output

**tree** (`bgr_tree`):
~~
1) aliasing check
   ghost address:   0x...f50
   wrapped address: 0x...f50        <- same address
   ghost value: 1 before, 42 after writing 42 into the wrapped cell
   -> SAME memory: the ghost *is* the wrapped cell (tree)
2) three red-black iterations:
   max difference after 3 iterations: 0
~~

**multigrid** (`bgr_mg`):
~~
1) aliasing check
   ghost address:   0x...9f0
   wrapped address: 0x...a00        <- different addresses
   ghost value: 1 before, 1 after   <- the write is invisible
   -> DIFFERENT memory: the ghost is a stale copy (multigrid)
2) three red-black iterations:
   cell (-0.25,-0.25): unrefreshed -0.041016   refreshed 0.000000
   cell (-0.25, 0.25): unrefreshed  0.042969   refreshed 0.062500
   cell ( 0.25,-0.25): unrefreshed  0.042969   refreshed 0.062500
   cell ( 0.25, 0.25): unrefreshed -0.041016   refreshed 0.000000
   max difference after 3 iterations: 0.041
~~

On the tree the two runs are bitwise identical (refreshing memory that
is already shared is a no-op). On the multigrid the unrefreshed ghosts
keep their initial values, the sweeps across the periodic boundary use
stale data, and after three iterations the two solutions differ by
$\sim 4\%$ — this is the mechanism by which a relaxation without an
inter-pass ghost refresh introduces noise at a periodic boundary. */

#include "utils.h"

scalar a[], af[], rhs[];

/**
Red-black Gauss-Seidel update of one cell for the periodic Poisson
problem, at an explicit `Point`. This is a *direct* access (outside
any `foreach` loop): no automatic ghost refresh applies here. */

static void relax_cell (Point point, scalar f, scalar rhs, double dlt)
{
  f[] = (f[1,0] + f[-1,0] + f[0,1] + f[0,-1] - sq(dlt)*rhs[])/4.;
}

int main ()
{
  origin (-0.5, -0.5);
  init_grid (2);
  foreach_dimension()
    periodic (left);
  double dlt = L0/N;

  fprintf (stderr, "backend: %s, N = %d, GHOSTS = %d\n", GRIDNAME, N, GHOSTS);

  /**
  ## 1. Aliasing check

  The ghost cell below the bottom row is the periodic image of the top
  row cell. Fill the field with 1, write 42 into the top cell, read
  the ghost back. */

  foreach()
    a[] = 1.;
  boundary ({a});

  Point point = locate (0.25, -0.25); // bottom row cell
  double before = a[0,-1];            // its ghost (periodic image: top row)
  fprintf (stderr, "\n1) aliasing check\n");
  fprintf (stderr, "   ghost address:   %p\n", &a[0,-1]);
  point = locate (0.25, 0.25);        // top row cell
  fprintf (stderr, "   wrapped address: %p\n", &a[]);
  a[] = 42.;
  point = locate (0.25, -0.25);
  double after = a[0,-1];
  fprintf (stderr, "   ghost value: %g before, %g after writing 42"
	   " into the wrapped cell\n", before, after);
  fprintf (stderr, "   -> %s\n", (after == 42.) ?
	   "SAME memory: the ghost *is* the wrapped cell (tree)" :
	   "DIFFERENT memory: the ghost is a stale copy (multigrid)");

  /**
  ## 2. Three relaxation iterations

  Both copies start from $a = 0$ with the ghosts filled once (as a
  solver does before its relaxation). During the three iterations,
  `af` gets its ghosts refreshed after every half-sweep; `a` does
  not. */

  foreach() {
    rhs[] = 16.*x*y; // zero-mean right-hand side
    a[] = 0., af[] = 0.;
  }
  boundary ({a, af});

  for (int it = 0; it < 3; it++)
    for (int parity = 0; parity < 2; parity++) {
      for (int i = 0; i < 2; i++)
	for (int j = 0; j < 2; j++)
	  if (((i + parity) % 2) != (j % 2)) {
	    Point point = locate (X0 + (i + 0.5)*dlt,
				  Y0 + (j + 0.5)*dlt);
	    relax_cell (point, a,  rhs, dlt); // ghosts never refreshed
	    relax_cell (point, af, rhs, dlt); // identical arithmetic ...
	  }
      /**
      Refresh the ghosts of the second copy only. Note: we use
      `boundary_level()` and not `boundary()`: `boundary()` refreshes
      only fields which the stencil machinery of translated `foreach`
      loops has marked as modified — direct accesses as used here do
      not set that flag, and `boundary()` would silently do nothing.
      `boundary_level (list, -1)` applies the boundary conditions of
      the (deepest) level directly. */
      boundary_level ({af}, -1);
    }

  fprintf (stderr, "\n2) three red-black iterations"
	   " (ghosts refreshed only for the second copy)\n");
  double dmax = 0.;
  foreach (serial) {
    double d = fabs (a[] - af[]);
    dmax = max (dmax, d);
    fprintf (stderr, "   cell (%g,%g): unrefreshed %10.6f   "
	     "refreshed %10.6f   diff %8.2g\n", x, y, a[], af[], d);
  }
  fprintf (stderr, "   max difference after 3 iterations: %.3g\n", dmax);
  fprintf (stderr, "   -> %s\n", (dmax < 1e-12) ?
	   "identical: refreshing shared memory is a no-op (tree)" :
	   "different: unrefreshed ghosts kept their initial values "
	   "and corrupted the relaxation across the periodic boundary "
	   "(multigrid)");

  return 0;
}
