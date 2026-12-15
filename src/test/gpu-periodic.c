/**
# Checks that the periodic ghost values of GPU fields are filled

Fields written by GPU loops must have their periodic ghost values
filled, either in-shader (at the end of the loops) or by the host-side
boundary conditions: ghost cells (all ghost layers), ghost faces one
layer beyond the domain-edge faces, and corner ghosts. */

#include "utils.h"

scalar s[];
face vector f[];

static double gf (double x, double y) {
  return (x + 3.1)*(y + 7.3);
}

int main()
{
  origin (-0.5, -0.5);
  init_grid (16);
  foreach_dimension()
    periodic (left);

  foreach()
    s[] = gf (x, y);
  foreach_face (x)
    f.x[] = gf (x, y);
  foreach_face (y)
    f.y[] = gf (x, y);
  boundary ({s, f});

  /**
  Every periodic ghost value reachable from the edge cells is compared
  with the polynomial evaluated at the periodic image of the ghost
  coordinate. With `GHOSTS = 2` there are two ghost cell layers;
  faces normal to a direction carry one ghost layer (the domain-edge
  face itself is a real face which the fill loop computes directly). */

  double ec = 0., efx = 0., efy = 0., ecc = 0.;
  foreach (serial) {
    if (point.i == GHOSTS) { // left edge column
      ec  = max (ec,  fabs (s[-1,0] - gf (x - Delta + L0, y)));
      ec  = max (ec,  fabs (s[-2,0] - gf (x - 2.*Delta + L0, y)));
      efx = max (efx, fabs (f.x[-1,0] - gf (x - 1.5*Delta + L0, y)));
      if (point.j == GHOSTS) { // bottom-left corner cell
	ecc = max (ecc, fabs (s[-1,-1] - gf (x - Delta + L0, y - Delta + L0)));
	ecc = max (ecc, fabs (s[-1,-2] - gf (x - Delta + L0, y - 2.*Delta + L0)));
	ecc = max (ecc, fabs (s[-2,-1] - gf (x - 2.*Delta + L0, y - Delta + L0)));
	ecc = max (ecc, fabs (s[-2,-2] -
		       gf (x - 2.*Delta + L0, y - 2.*Delta + L0)));
      }
    }
    if (point.i == GHOSTS + N - 1) { // right edge column
      ec  = max (ec,  fabs (s[1,0] - gf (x + Delta - L0, y)));
      ec  = max (ec,  fabs (s[2,0] - gf (x + 2.*Delta - L0, y)));
      efx = max (efx, fabs (f.x[1,0] - gf (x + 0.5*Delta - L0, y)));
      efx = max (efx, fabs (f.x[2,0] - gf (x + 1.5*Delta - L0, y)));
      if (point.j == GHOSTS + N - 1) { // top-right corner cell
	ecc = max (ecc, fabs (s[1,1] - gf (x + Delta - L0, y + Delta - L0)));
	ecc = max (ecc, fabs (s[1,2] - gf (x + Delta - L0, y + 2.*Delta - L0)));
	ecc = max (ecc, fabs (s[2,1] - gf (x + 2.*Delta - L0, y + Delta - L0)));
	ecc = max (ecc, fabs (s[2,2] -
		       gf (x + 2.*Delta - L0, y + 2.*Delta - L0)));
      }
    }
    if (point.j == GHOSTS) { // bottom edge row
      ec  = max (ec,  fabs (s[0,-1] - gf (x, y - Delta + L0)));
      ec  = max (ec,  fabs (s[0,-2] - gf (x, y - 2.*Delta + L0)));
      efy = max (efy, fabs (f.y[0,-1] - gf (x, y - 1.5*Delta + L0)));
    }
    if (point.j == GHOSTS + N - 1) { // top edge row
      ec  = max (ec,  fabs (s[0,1] - gf (x, y + Delta - L0)));
      ec  = max (ec,  fabs (s[0,2] - gf (x, y + 2.*Delta - L0)));
      efy = max (efy, fabs (f.y[0,1] - gf (x, y + 0.5*Delta - L0)));
      efy = max (efy, fabs (f.y[0,2] - gf (x, y + 1.5*Delta - L0)));
    }
  }

  fprintf (stderr, "ghost cells: %g, ghost faces x: %g, ghost faces y: %g,"
	   " corner ghosts: %g\n", ec, efx, efy, ecc);

  double tol = 1e-10;
#if SINGLE_PRECISION
  // GPU backends store fields as single-precision floats: the ghost
  // values are exact periodic images up to round-off.
  tol = 1e-4;
#endif
  if (ec > tol || efx > tol || efy > tol || ecc > tol) {
    fprintf (stderr, "FAIL: periodic ghost values are wrong\n");
    return 1;
  }
  fprintf (stderr, "PASS\n");
  return 0;
}
