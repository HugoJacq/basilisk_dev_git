/**
# Self-contained layered-solver ghost-cell test (2D, periodic in x and y)

A small y-invariant linear wave run with the layered solver.

~~~
make linear.tst
~~~ 

*/
// #ifndef GAUSS_SEIDEL
// #define GAUSS_SEIDEL 1
// #endif
#include "grid/multigrid.h"

#include "layered/hydro.h"
#include "layered/nh.h"
#include "layered/remap.h"
#include "bderembl/libs/netcdf_bas.h"

double k_ = 4.*pi, h_ = 1., g_ = 9.81, ak = 0.05;
double RE = 20000.;
double NT0 = 5.;
double cp = 0.[1, -2];
double lam = 0. [1];
double omega = 0. [0,-1];
#define T0  (2.*pi/sqrt(g_*k_))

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
  lam = 2*pi/k_;
  omega = sqrt(g_*k_);
  cp = omega/k_;
  nu = cp*lam/RE;
  TOLERANCE=1e-7;
  dtmax = DT;
  run();
}

event init (i = 0)
{
  foreach() {
    zb[] = - h_;
    eta[] = ak/k_*cos(k_*x);
    double H = eta[] - zb[];   // linear wave, y-invariant
    double z = zb[];
    foreach_layer() {
      h[] = H*beta[point.l];
      z += h[]/2.;
      u.x[] = ak/k_*omega*exp(k_*z)*cos(k_*x);
      w[] = ak/k_*omega*exp(k_*z)*sin(k_*x);
      z += h[]/2.;
    }
  }
  create_nc({zb, eta, h, u, w}, "out.nc");
}

event viscous_term (i++) {
  horizontal_diffusion ({u, w}, nu, dt);
}

event writenc (i++; t <= NT0*T0) 
{
  if (i%10==0)
    write_nc();
}

