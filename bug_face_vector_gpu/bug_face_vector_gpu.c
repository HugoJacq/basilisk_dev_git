/**
# Periodic ghost values of centered and face fields

A self-contained check of the **periodic ghost values** — the extra
cells and faces beyond a periodic boundary which must hold the values
of their periodic images on the other side of the domain.

The test fills a centered scalar `s` and a face vector `f` with the
polynomial $(x+3.1)(y+7.3)$ on the periodic box $[-0.5,0.5]^2$, calls
`boundary ({s, f})`, and then reads **every periodic ghost value**
reachable from the edge cells and compares it with the polynomial
evaluated at the periodic image of the ghost coordinate:

* **ghost cells**: two layers deep on each side of each periodic
  boundary (`s[0,±1]`, `s[0,±2]`, `s[±1,0]`, `s[±2,0]` read from the
  bottom/top/left/right edge cells);
* **ghost faces**: faces normal to a direction carry one ghost layer
  beyond the domain-edge face (`f.y[0,-1]` below the bottom edge
  face, `f.y[0,2]` above the top one, and the symmetric `f.x` reads),
  because the domain-edge face itself is a *real* face which the fill
  loop computes directly.

Every read is printed (value next to its expected periodic image),
followed by a per-seam error summary and a NaN count. Tolerance
$10^{-10}$; exit code 1 on failure.

Build on the different backends and compare:
~~
qcc -autolink -O2 -disable-dimensions bug_face_vector_gpu.c -o bfv_tree
qcc -autolink -O2 -disable-dimensions -grid=multigrid bug_face_vector_gpu.c -o bfv_mg
qcc -autolink -O2 -disable-dimensions -grid=cuda/multigrid bug_face_vector_gpu.c -o bfv_gpu
~~

## Measured output

**CPU tree** (default quadtree grid) and **CPU multigrid** — PASS,
all ghost values exact:
~~
cell (-0.25,-0.25) s[0,-1] =      21.5175   exp      21.5175
cell (-0.25,-0.25) f.y[0,-1] =     20.805    exp       20.805
...
ghost cells          : max error 0
ghost faces y bottom : max error 0
ghost faces y top    : max error 0
ghost faces x left   : max error 0
ghost faces x right  : max error 0
NaN ghost values     : 0
PASS
~~

On the tree the periodic ghosts *are* the wrapped cells and faces
(shared memory); on the multigrid `boundary()` fills the separate
ghost copies. Both give exact results.

**GPU** (`-grid=cuda/multigrid`) — FAIL, every ghost value reads **0**:
~~
cell (-0.25,-0.25) s[0,-1] =            0   exp      21.5175
cell (-0.25,-0.25) f.y[0,-1] =          0   exp       20.805
...
ghost cells          : max error 25.3
ghost faces y bottom : max error 24.5
...
FAIL: periodic ghost values are wrong
~~
On this backend the ghost buffers are allocated but never written:
neither the explicit `boundary ({s, f})` call nor the per-kernel
automatic boundary machinery fills the periodic ghosts of these
fields. Any stencil which reads a neighbour beyond a periodic
boundary (gradients at edge cells, centered differences of face
fields, relaxations) therefore reads zero instead of the periodic
image. */

#include "utils.h"

scalar s[];
face vector f[];

static double gf (double x, double y) {
  return (x + 3.1)*(y + 7.3);
}

int main ()
{
  origin (-0.5, -0.5);
  init_grid (2);
  foreach_dimension()
    periodic (left);

  fprintf (stderr, "backend: %s, N = %d\n", GRIDNAME, N);

  foreach()
    s[] = gf (x, y);
  foreach_face (x)
    f.x[] = gf (x, y);
  foreach_face (y)
    f.y[] = gf (x, y);
  boundary ({s, f});

  /**
  Ghost reads from the edge cells. With `GHOSTS = 2` there are two
  ghost cell layers, but faces normal to a direction carry only one
  ghost layer beyond the domain-edge face. */

  double ec = 0., eby = 0., ety = 0., elx = 0., erx = 0.;
  int nanc = 0;
  foreach (serial) {
    if (point.j == GHOSTS) { // bottom edge row
      fprintf (stderr, "cell (%g,%g) s[0,-1] = %12.8g   exp %12.8g\n",
	       x, y, s[0,-1], gf (x, y - Delta + L0));
      fprintf (stderr, "cell (%g,%g) s[0,-2] = %12.8g   exp %12.8g\n",
	       x, y, s[0,-2], gf (x, y - 2.*Delta + L0));
      fprintf (stderr, "cell (%g,%g) f.y[0,-1] = %12.8g   exp %12.8g\n",
	       x, y, f.y[0,-1], gf (x, y - 1.5*Delta + L0));
      ec  = max (ec,  fabs (s[0,-1] - gf (x, y - Delta + L0)));
      ec  = max (ec,  fabs (s[0,-2] - gf (x, y - 2.*Delta + L0)));
      eby = max (eby, fabs (f.y[0,-1] - gf (x, y - 1.5*Delta + L0)));
      nanc += (s[0,-1] != s[0,-1]) + (s[0,-2] != s[0,-2]) +
	      (f.y[0,-1] != f.y[0,-1]);
    }
    if (point.j == GHOSTS + N - 1) { // top edge row
      fprintf (stderr, "cell (%g,%g) s[0,1]  = %12.8g   exp %12.8g\n",
	       x, y, s[0,1], gf (x, y + Delta - L0));
      fprintf (stderr, "cell (%g,%g) s[0,2]  = %12.8g   exp %12.8g\n",
	       x, y, s[0,2], gf (x, y + 2.*Delta - L0));
      fprintf (stderr, "cell (%g,%g) f.y[0,2] = %12.8g   exp %12.8g\n",
	       x, y, f.y[0,2], gf (x, y + 1.5*Delta - L0));
      ec  = max (ec,  fabs (s[0,1] - gf (x, y + Delta - L0)));
      ec  = max (ec,  fabs (s[0,2] - gf (x, y + 2.*Delta - L0)));
      ety = max (ety, fabs (f.y[0,2] - gf (x, y + 1.5*Delta - L0)));
      nanc += (s[0,1] != s[0,1]) + (s[0,2] != s[0,2]) +
	      (f.y[0,2] != f.y[0,2]);
    }
    if (point.i == GHOSTS) { // left edge column
      fprintf (stderr, "cell (%g,%g) s[-1,0] = %12.8g   exp %12.8g\n",
	       x, y, s[-1,0], gf (x - Delta + L0, y));
      fprintf (stderr, "cell (%g,%g) s[-2,0] = %12.8g   exp %12.8g\n",
	       x, y, s[-2,0], gf (x - 2.*Delta + L0, y));
      fprintf (stderr, "cell (%g,%g) f.x[-1,0] = %12.8g   exp %12.8g\n",
	       x, y, f.x[-1,0], gf (x - 1.5*Delta + L0, y));
      ec  = max (ec,  fabs (s[-1,0] - gf (x - Delta + L0, y)));
      ec  = max (ec,  fabs (s[-2,0] - gf (x - 2.*Delta + L0, y)));
      elx = max (elx, fabs (f.x[-1,0] - gf (x - 1.5*Delta + L0, y)));
      nanc += (s[-1,0] != s[-1,0]) + (s[-2,0] != s[-2,0]) +
	      (f.x[-1,0] != f.x[-1,0]);
    }
    if (point.i == GHOSTS + N - 1) { // right edge column
      fprintf (stderr, "cell (%g,%g) s[1,0]  = %12.8g   exp %12.8g\n",
	       x, y, s[1,0], gf (x + Delta - L0, y));
      fprintf (stderr, "cell (%g,%g) s[2,0]  = %12.8g   exp %12.8g\n",
	       x, y, s[2,0], gf (x + 2.*Delta - L0, y));
      fprintf (stderr, "cell (%g,%g) f.x[2,0] = %12.8g   exp %12.8g\n",
	       x, y, f.x[2,0], gf (x + 1.5*Delta - L0, y));
      ec  = max (ec,  fabs (s[1,0] - gf (x + Delta - L0, y)));
      ec  = max (ec,  fabs (s[2,0] - gf (x + 2.*Delta - L0, y)));
      erx = max (erx, fabs (f.x[2,0] - gf (x + 1.5*Delta - L0, y)));
      nanc += (s[1,0] != s[1,0]) + (s[2,0] != s[2,0]) +
	      (f.x[2,0] != f.x[2,0]);
    }
  }

  fprintf (stderr, "ghost cells          : max error %.3g\n", ec);
  fprintf (stderr, "ghost faces y bottom : max error %.3g\n", eby);
  fprintf (stderr, "ghost faces y top    : max error %.3g\n", ety);
  fprintf (stderr, "ghost faces x left   : max error %.3g\n", elx);
  fprintf (stderr, "ghost faces x right  : max error %.3g\n", erx);
  fprintf (stderr, "NaN ghost values     : %d\n", nanc);

  double tol = 1e-10;
#if SINGLE_PRECISION
  // GPU backends store fields as single-precision floats: the ghost
  // values are exact periodic images up to round-off.
  tol = 1e-4;
#endif
  if (ec > tol || eby > tol || ety > tol || elx > tol || erx > tol ||
      nanc > 0) {
    fprintf (stderr, "FAIL: periodic ghost values are wrong\n");
    return 1;
  }
  fprintf (stderr, "PASS\n");
  return 0;
}
