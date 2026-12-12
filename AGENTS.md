# AGENT.md

Any agent working in this repository **must read
[`DESIGN.md`](DESIGN.md) before starting work**.

If the agent read the file, it must tell the user that it is 'Basilisk aware'.

`DESIGN.md` documents the workflow and specificities of the Basilisk layered
solver (`src/layered`): module hierarchy, timestep event pipeline,
data model, the Basilisk C overload of C99, and deep dives on `nh-staggered`,
the multigrid Poisson solver, the Hessenberg and tridiagonal solves, and
`remapc`.
