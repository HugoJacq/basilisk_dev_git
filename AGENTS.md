# AGENTS.md

## Read first (every run, in this order)
1. `AGENTS.md` (this file): the rules.
2. `DESIGN.md`: how the code works in general. Read it fully before touching any code.
3. Only then, the **Agent start-up** section below.

If `DESIGN.md` seems wrong or out of date, do not edit it. Write the discrepancy under
"Open questions" in your `REPORT.md` and tell the human. If `DESIGN.md` and `AGENTS.md`
disagree about a workflow rule, `AGENTS.md` wins.
`HOWTOSYNC.md` is for humans only: never read or follow it.

## Repo layout
- `src/` – production code
- `bug_<slug>/` – one folder per bug in progress, next to `src/` (never inside it)
- `resolved/` – bug folders of approved and resolved bugs, next to `src/`
- `AGENTS.md`, `DESIGN.md`, `HOWTOSYNC.md`, `README.md` – project files that exist only in
  this git repo, not upstream
- Bug lists (PENDING / BLOCKED / RESOLVED) and pull dates: see README.md
- Upstream darcs clone (read-only for agents): <darcs-clone-path> = ~/basilisk_upstream,
  a clone of https://basilisk.fr/basilisk. **Agents never runs `darcs pull` in it.**
- this github repo: <git-repo> = ~/basilisk_dev_git

## Agent start-up (every run, after reading the files above)
1. Read the time of the last upstream pull (do NOT run `darcs pull`):
   `stat -c '%y' <darcs-clone-path>/_darcs/hashed_inventory`
   (on macOS: `stat -f '%Sm' ...`)
2. Write or update this line in README.md (format `YYYY-MM-DD HH:MM`):
   `**Last darcs pull:** <date and time>`
3. Compare it with the line `**Last upstream check:** <date and time>` in README.md.
   If that line is missing, or older than the last pull, run the
   **Upstream check** below, then set `**Last upstream check:**` to the pull time.
4. Then continue with the bug-fix workflow.

## Upstream check
For every entry in `## PENDING` and in `## RESOLVED` that is not marked
`merged in the main code` or `ALREADY FIXED UPSTREAM`:
1. Make a throwaway copy of upstream: `darcs clone <darcs-clone-path> /tmp/check_<slug>`
2. Run the bug's test against that copy. Its HOWTO.md is in `bug_<slug>/` for a
   PENDING bug and in `resolved/bug_<slug>/` for a RESOLVED bug. If the test needs files
   from the bug folder, copy them into the throwaway copy first (never your fix itself).
   The test passes only if: the run finishes with no error, the exit code is 0,
   AND the last line of stderr is `PASS`.
3. Delete the copy: `rm -rf /tmp/check_<slug>`
4. Update the bug's line in README.md:
   - **RESOLVED, test passes** → start the line with `merged in the main code`
   - **RESOLVED, test fails** → start the line with `fixed-locally, not upstream`
   - **PENDING, test passes** → append ` – ALREADY FIXED UPSTREAM, patch may be unnecessary – human to decide`
   - **PENDING, test fails** → change nothing
5. For PENDING entries, never move the entry, close the PR or the issue, or delete the
   patch: only a human does that.
6. Never modify `<darcs-clone-path>` itself.

## Bug-fix workflow (follow in order)
1. **Check for duplicates.** Run `gh issue list`, `git branch -a` and read the three
   README.md lists. Never work on a bug that already has an issue, a branch or a list entry.
2. **Issue first.** Create one issue per bug:
   `gh issue create --title "<short bug title>" --body "<symptoms, repro steps, expected vs actual>"`
   Note the issue number `N`.
3. **Pick a slug**: 2–4 lowercase words, underscores, informative
   (e.g. `null_user_login`, `csv_encoding`).
4. **Branch** from the up-to-date `main`:
   `git switch main && git pull && git switch -c bugfix/N-<slug>`
   One branch = one bug. Never mix bugs.
5. **Create `bug_<slug>/`** with `REPORT.md` and `HOWTO.md` (templates below),
   then **immediately add the folder to the remote repo**: commit the
   `bug_<slug>/` folder — including the `.c` test file, `REPORT.md` and
   `HOWTO.md` — and push it to the remote, so the bug folder is tracked
   from the very start of the work (not only once the fix is ready).
6. **Reproduce** the bug first and record how in `HOWTO.md`.
7. **Fix** in `src/` with minimal changes. Add/adjust tests.
8. **Verify** with `<test command>` and the steps in `HOWTO.md`; record results in `REPORT.md`.
   The test passes only if: (1) the run finishes with no error and the exit code is 0, and
   (2) the last line of stderr is `PASS`.
9. **Commit** small and often: `fix(<slug>): <message> (#N)`
10. **Open a PR** linking the issue: `gh pr create --body "Closes #N"`.
11. **Make a throwaway darcs clone** from the upstream clone (never work in the upstream
    clone itself, never run `darcs pull`):
    `darcs clone <darcs-clone-path> /tmp/darcs_<slug>`
12. **Create the darcs patch** that applies the fix (one patch per bug), in `/tmp/darcs_<slug>`:
    - copy only the fixed source files from the git branch into the clone
      (never the `bug_*` folders, `resolved/`, `AGENTS.md`, `DESIGN.md`,
      `HOWTOSYNC.md` or `README.md`)
    - check with `darcs whatsnew`: only the intended files must appear
    - `darcs record -a -m "fix(<slug>): <message>" <changed files>`
    - check with `darcs send --dry-run -a --patch "fix(<slug>)" <darcs-clone-path>`:
      exactly one patch must be listed
    - write the bundle to a file; this does NOT send anything:
      `darcs send -a --patch "fix(<slug>)" --output=<git-repo>/bug_<slug>/N-<slug>.dpatch <darcs-clone-path>`
    - delete the throwaway clone: `rm -rf /tmp/darcs_<slug>`
    The agent only creates the patch. **Never send it to the maintainer**: the human handles that.
13. **Comment on issue #N** with the status, the patch file path and a link to `REPORT.md`.
14. **Add the bug to `## PENDING`** in README.md (see below), then **stop**.
    Never merge the PR or apply the patch upstream yourself.

## README.md bug lists
Keep these sections up to date:
```
# BUG-FIX
**Last darcs pull:** <YYYY-MM-DD HH:MM>
**Last upstream check:** <YYYY-MM-DD HH:MM>
## PENDING
- #N `bug_<slug>` – fix proposed (PR: <url>, patch: `bug_<slug>/N-<slug>.dpatch`) – awaiting human approval
- #M `bug_<slug2>` – fix proposed (PR: <url>, patch: `bug_<slug2>/M-<slug2>.dpatch`) – awaiting human approval – ALREADY FIXED UPSTREAM, patch may be unnecessary – human to decide
## BLOCKED
- #N `bug_<slug>` – <one-line reason> – needs human input
## RESOLVED
- merged in the main code – #N `bug_<slug>` – resolved on <date> (PR: <url>)
- fixed-locally, not upstream – #N `bug_<slug>` – resolved on <date> (PR: <url>)
```
A newly resolved bug starts as `fixed-locally, not upstream`, until an upstream check shows otherwise.

## After human approval
Once a human has merged the PR and confirmed the bug is resolved
(and only when asked to do so):
1. `git mv bug_<slug> resolved/bug_<slug>`
2. Set `REPORT.md` status to `resolved`.
3. Remove the bug's line from `## PENDING` in README.md.
4. Add the bug to the `## RESOLVED` section in README.md, starting the line with
   `fixed-locally, not upstream`.

## Unblocking
When a human unblocks a bug (and only then):
1. Remove its line from `## BLOCKED` in README.md.
2. Set the `REPORT.md` status back to the step reached before blocking
   (`investigating`, `reproduced` or `fix in progress`) and add a dated note on
   what the human decided.
3. Resume the workflow at the step where it was interrupted.

## Bug folder files

### bug_<slug>/REPORT.md  (update after every significant step)
```
# Report: <slug> (issue #N)
**Status:** investigating | reproduced | fix in progress | fixed – awaiting approval | blocked | resolved
**Last updated:** <date>
## Root cause
## Changes made (files + why)
## Verification results
## Open questions / next steps
```

### bug_<slug>/HOWTO.md  (concise, max ~30 lines)
```
# HOWTO: <slug>
## What the code does (3–5 lines)
## How to run (exact commands, runnable from any source root, so the upstream check can reuse them)
## Where to find output
## How to tell if the bug is resolved
- Bug present: <what you see>
- Bug fixed: <what you see>
```

## Definition of done
- Test passes: run finishes with no error, exit code is 0, AND last line of stderr is `PASS`
- `REPORT.md` status is `fixed – awaiting approval` with verification results filled in
- PR opened, patch file exists in `bug_<slug>/`, throwaway darcs clone deleted
- Issue commented, README.md `## PENDING` updated

## Boundaries
- **Never merge** (PR, branch or patch). Wait for human approval.
- **Never run `darcs pull`** and never modify `<darcs-clone-path>`: only a human updates it.
- **Never send the darcs patch** to the maintainer; only create it.
- Never edit `AGENTS.md`, `DESIGN.md` or `HOWTOSYNC.md`; only a human does.
- Never read or follow `HOWTOSYNC.md`.
- Never commit to `main` directly or force-push.
- Don't modify code unrelated to the bug; log it as a new issue instead.
- Don't edit another bug's `bug_*` folder.
- Don't move a folder to `resolved/` without human confirmation.
- Ask a human if the bug can't be reproduced after 2 attempts. Then set the
  `REPORT.md` status to `blocked` **and add the bug to the `## BLOCKED` section**
  in README.md (with a one-line reason), then stop.

## Learning rules
Iterate: when an agent makes the same mistake twice, add a one-line rule for it here.
