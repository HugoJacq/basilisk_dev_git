// From sandbox/bug

#include "grid/gpu/multigrid.h"

int main()
{
#if CPU
  on_cpu = true;
#endif
  init_grid (16);
  vector u[];
  foreach()
    u.x[] = 1.;

  double top_ghost = 0.;
  foreach (reduction(+:top_ghost))
    if (y > L0 - Delta)
      top_ghost += u.x[0,1];
  top_ghost /= N;

  fprintf (stderr, "top_ghost = %g (expected 1)\n", top_ghost);
  assert (fabs (top_ghost - 1.) < 1e-6);
}
