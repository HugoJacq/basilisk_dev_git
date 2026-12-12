# HOWTOSYNC.md – syncing upstream (darcs) into the git repo

**Humans only. Agents must never read or follow this file.**
Paths below: upstream clone = `~/basilisk_upstream`, git repo = `~/basilisk_dev_git`.
Adjust them to your setup.

## Checklist (do this for every sync)

### A. Before
- [ ] No agent is running; no uncommitted work in `~/basilisk_dev_git`
      (`git status` is clean).
- [ ] `~/basilisk_upstream` has no local changes: `cd ~/basilisk_upstream && darcs whatsnew`
      must say "No changes!".

### B. Pull upstream (human only)
- [ ] `cd ~/basilisk_upstream && darcs pull` (review the patches, then accept them, or `-a`).
- [ ] Note what arrived: `darcs changes --last=20`.
- [ ] If you use a `LAST_PULL` marker file: `touch ~/basilisk_upstream/_darcs/LAST_PULL`.
      Otherwise agents read the date of `_darcs/hashed_inventory`, which only moves when
      new patches arrive.

### C. Import into git (on a branch)
- [ ] `cd ~/basilisk_dev_git && git switch main && git pull`
- [ ] `git switch -c sync-upstream-$(date +%F)`
- [ ] Preview the copy (nothing is changed):
  ```bash
  rsync -a --dry-run --itemize-changes \
        --exclude=_darcs --exclude=/.git --exclude=/.gitignore \
        --exclude='/bug_*' --exclude=/resolved \
        --exclude=/README.md --exclude=/AGENTS.md \
        --exclude=/DESIGN.md --exclude=/HOWTOSYNC.md \
        ~/basilisk_upstream/ ~/basilisk_dev_git/
  ```
- [ ] Check that no protected file (`AGENTS.md`, `DESIGN.md`, `HOWTOSYNC.md`,
      `README.md`, `bug_*`, `resolved/`) appears in the list.
- [ ] Run the same command without `--dry-run --itemize-changes`.
- [ ] Find files deleted upstream (**dry-run only, never run `--delete` for real**):
  ```bash
  rsync -a --dry-run --delete --itemize-changes \
        --exclude=_darcs --exclude=/.git --exclude=/.gitignore \
        --exclude='/bug_*' --exclude=/resolved \
        --exclude=/README.md --exclude=/AGENTS.md \
        --exclude=/DESIGN.md --exclude=/HOWTOSYNC.md \
        ~/basilisk_upstream/ ~/basilisk_dev_git/ | grep '^\*deleting'
  ```
  Remove each listed file with `git rm` if it really was deleted upstream
  (ignore files that are yours, such as CI config).
- [ ] Compare upstream's root `README.md` with yours: `diff ~/basilisk_upstream/README.md ~/basilisk_dev_git/README.md`
      and copy over only what is relevant (the sync never touches it).
- [ ] `git status` and `git diff --stat`: the changes match the patches noted in step B.

### D. Verify and merge
- [ ] Build and run the project's tests on the sync branch.
- [ ] Update `DESIGN.md` by hand if upstream changed the general workflow of the code.
- [ ] `git add -A && git commit -m "Sync upstream (darcs pull of $(date +%F))"`
- [ ] Merge the sync branch into `main` and push.

### E. Open bugs
- [ ] For each open `bugfix/N-<slug>` branch: rebase or merge `main`, then re-run its test.
- [ ] For each patch in `## PENDING`, check that it still applies to the new upstream:
  ```bash
  darcs clone ~/basilisk_upstream /tmp/applycheck
  cd /tmp/applycheck && darcs apply --dry-run <path>/bug_<slug>/N-<slug>.dpatch
  rm -rf /tmp/applycheck
  ```
  If it fails, ask an agent to recreate the patch against the new upstream.

### F. Upstream check by agents
- [ ] Start an agent. It reads the pull date, updates `**Last darcs pull:**` in README.md
      and runs the upstream check over `## PENDING` and `## RESOLVED`.
- [ ] Review the README.md changes:
  - `merged in the main code` / `fixed-locally, not upstream` labels in `## RESOLVED`
  - `ALREADY FIXED UPSTREAM` flags in `## PENDING`: decide yourself whether to close
    the PR and the issue and drop the patch.
- [ ] Commit the README.md update.
