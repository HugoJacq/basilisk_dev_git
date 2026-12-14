// From sandbox/bug

#include "grid/gpu/multigrid.h"

int main()
{
  init_grid (16);
  vertex scalar phi[];
  foreach_vertex()
    phi[] = 1.;

  double pmin = HUGE;
  foreach_vertex (reduction(min:pmin))
    if (phi[] < pmin)
      pmin = phi[];

  fprintf (stderr, "min(phi) = %.6g (expected 1)\n", pmin);
  assert (fabs (pmin - 1.) < 1e-6);
}
