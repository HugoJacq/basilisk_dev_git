# BUG-FIX
**Last darcs pull:** 2026-12-12 12:23
**Last upstream check:** 2026-12-12 12:23
## PENDING
## BLOCKED
## RESOLVED
- fixed-locally, not upstream – #1 `bug_ghost_refresh_cpu` – resolved on 2026-12-12 (PR: https://github.com/HugoJacq/basilisk_dev_git/pull/2)
- fixed-locally, not upstream – #6 `bug_face_vector_gpu` – resolved on 2026-12-15 (PR: https://github.com/HugoJacq/basilisk_dev_git/pull/9, patch: `resolved/bug_face_vector_gpu/6-face_vector_gpu.patch`) – in-shader periodic BCs; branches 6 (host-sync) and 6b (in-shader) superseded by the merged fix
- fixed-locally, not upstream – #7 `bug_gpu_periodic_face_bc` – resolved on 2026-12-15 (PR: https://github.com/HugoJacq/basilisk_dev_git/pull/9) – fix superseded by #6's in-shader periodic face wrap; branch 7 stopped, no separate patch
- fixed-locally, not upstream – #8 `bug_gpu_vector_component_bc` – resolved on 2026-12-15 (PR: https://github.com/HugoJacq/basilisk_dev_git/pull/10, patch: `resolved/bug_gpu_vector_component_bc/8-gpu_vector_component_bc.patch`) – sibling BC binding in setup_shader; independent of #6's patch
