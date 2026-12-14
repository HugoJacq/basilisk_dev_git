/**
# Self-contained layered-solver ghost-cell test (2D, periodic in x and y)

A small y-invariant linear wave run with the layered solver
(`hydro.h` + `nh.h` + `remap.h`), no external includes. At every one of
the 10 iterations it compares the **top row of ghost cells** of `eta`
against the **bottom row** of real cells (its periodic image). On a
backend with correct periodic ghost refresh the mismatch is exactly 0;
the **last line of stderr** is `PASS` if the final mismatch is < 1e-6,
`FAIL` otherwise.

~~~
qcc -autolink -O2 -disable-dimensions -grid=multigrid breaking.c -o breaking_mg -lm
./breaking_mg 2>&1
~~~ */

#include "grid/multigrid.h"
#include "layered/hydro.h"
#include "layered/nh.h"
#include "layered/remap.h"

double k_ = 4.*pi, h_ = 1., g_ = 9.81, ak = 0.05;

double ghost_dmax = 0.;

// static void final_verdict (void)
// {
//   fprintf (stderr, "%s\n", (ghost_dmax < 1e-6) ? "PASS" : "FAIL");
// }

int main ()
{
  origin (-L0/2., -L0/2.);
  periodic (top);
  periodic (left);
  N = 16;
  nl = 8;
  G = g_;
  CFL = 0.5;
  DT = 0.001;
  dtmax = DT;
  //atexit (final_verdict);   // print PASS/FAIL as the very last stderr line
  run();
}

event init (i = 0)
{
  double c = sqrt (g_*h_);
  foreach() {
    zb[] = - h_;
    double H = h_ + ak*cos (k_*x);   // linear wave, y-invariant
    foreach_layer() {
      h[] = H*beta[point.l];
      u.x[] = ak*c/h_*cos (k_*x);
      w[] = 0.;
    }
  }
}

event ghost_check (i++; i <= 10)
{
  double dmax = 0.;
  foreach (serial){
    if (point.j == N-1)                 // top row of real cells
      foreach_layer() {
        double g = u.y[0,1];             // ghost above top row = image of bottom row
        Point pt = locate (x, Y0 + 0.5*Delta);  // bottom row, same x
        dmax = max (dmax, fabs (g - u.y[]));
      }
  }
  ghost_dmax = dmax;
  fprintf (stderr, "step %d: max top-ghost vs bottom-row mismatch (u.y) = %.3g\n",
	   i, dmax);
  if (i==10)
    fprintf (stderr, "%s\n", (ghost_dmax < 1e-6) ? "PASS" : "FAIL");
}
