// From sandbox/bug

#include "grid/gpu/multigrid.h"

int main()
{
  periodic (right);
  init_grid (16);
  face vector uf[];
  foreach_face (x)
    uf.x[] = 1. + x/L0;

  double right_val = 0., left_val = 0.;
  foreach (reduction(+:left_val) reduction(+:right_val)) {
    if (x < Delta)
      left_val += uf.x[];
    if (x > L0 - Delta)
      right_val += uf.x[1];
  }
  left_val /= N;
  right_val /= N;
  double err = fabs (right_val - left_val);
  fprintf (stderr, "left = %.6g, right = %.6g, diff = %.6g (expected 0)\n",
           left_val, right_val, err);
  assert (err < 1e-6);
}
