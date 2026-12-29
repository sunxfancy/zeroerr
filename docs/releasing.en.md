# CI and releases

Chinese version: [releasing.md](https://github.com/sunxfancy/zeroerr/blob/dev/docs/releasing.md). Documentation index: [README.md](https://github.com/sunxfancy/zeroerr/blob/dev/docs/README.md).

Ordinary changes enter `dev` through pull requests. `master` contains promoted,
tested release candidates. Do not send fixes directly to `master` or overwrite
`dev` with `master`: merge both histories if they have diverged.

## Repository setup (administrator)

Merge the workflows into `dev` and promote them to `master`. Manual dispatch requires
the workflow to be present on the default branch.

- Review `.github/rulesets/`, then run `bash scripts/apply-rulesets.sh sunxfancy/zeroerr`
  with GitHub CLI authenticated for repository Administration write access.
  This creates or replaces rulesets of the same name. Both branches require PRs,
  `PR target` and `CI result`, and prohibit deletion and force pushes.
  Only administrators can create `v*` tags. A separate rule prevents everyone from
  changing or deleting them.
- Create these environments in Settings → Environments. Allow deployments from the
  **master branch only**, excluding tags. Use separate fine-grained PATs scoped to
  this repository. Consider requiring approval for the tag environment.

| Environment | Secret | Access |
| --- | --- | --- |
| `release-pr` | `RELEASE_PR_TOKEN` | Contents and Pull requests read/write |
| `release-tag` | `RELEASE_TAG_TOKEN` | Administrator identity with Contents read/write |

These credentials allow PR and tag events to trigger subsequent workflows.
Keep tokens out of the repository. Manual releases remain available without them.

## Development CI

`ci.yml` runs for pushes to `dev`, PRs to `dev`/`master`, and manual runs. It is
also reusable by `release.yml` with an immutable commit SHA. It checks:

- C++17 builds, examples, and tests on Linux, Windows, and macOS;
- GCC/Clang C++11, C++14, C++20, and C++23 compatibility;
- standalone headers, Clang warning hygiene, generated-header consistency;
- domain/serialization/fuzzing regression ASan and UBSan checks with leak detection;
- real Clang per-test coverage integration;
- all 12 color/thread-safety/auto-init combinations on Linux;
- release validation and packaging regression tests.

Every configuration explicitly enables tests, and `CI result` fails if any
required job fails, is cancelled, or is skipped. Normal runs use Debug for the
platform matrix; release runs test both Debug and Release. The old serial
`build-all.sh` matrix is no longer used by CI.

## Prepare a version

1. Run Actions → Prepare release → Run workflow on `master`. The workflow branches
   from current `dev`. Leave version empty for patch, minor or major. For custom,
   enter an increasing version such as `0.6.0-alpha.1`, `0.6.0-beta.1`, `0.6.0-rc.1`
   or `0.6.0`. Use custom with the same base version to graduate an RC to stable.
2. Review the macros, generated header, `RELEASE_VERSION` and commit-based
   `CHANGELOG.md` in the PR targeting `dev`. Edit the notes before merging.
   If PR creation fails after the push, open a PR from the existing `release/v…` branch.
3. Merge the PR, then promote `dev` to `master` with a merge commit. Only changes to
   `RELEASE_VERSION` trigger automatic tagging. Finish one promotion before starting another.
4. The tag triggers Release. Prereleases leave Latest unchanged. If tagging fails,
   check for an existing tag before retrying. Rerun Release for an existing tag
   or create the missing tag manually.

## Manual release

Leave `RELEASE_VERSION` untouched for manual releases. Set `ZEROERR_VERSION_SUFFIX`
to e.g. `"-rc.1"` for prereleases or `""` for stable versions.
Regenerate the header with `cmake -P scripts/gen-single-file.cmake`.

1. Open a PR to `dev` updating `ZEROERR_VERSION_MAJOR/MINOR/PATCH` in
   `include/zeroerr/internal/config.h`, regenerate `zeroerr.hpp`, and merge after CI.
2. Open a `dev` → `master` promotion PR. Wait for `PR target` and `CI result`,
   then merge it using a merge commit.
3. Tag the promoted commit (replace `0.5.1` with the actual version):

   ```sh
   git fetch origin master
   git tag -a v0.5.1 origin/master -m 'zeroerr v0.5.1'
   git push origin v0.5.1
   ```

4. The Release workflow verifies the stable or prerelease tag, both version
   declarations, and membership in `master` history. It pins the resolved commit
   and runs the full reusable CI including Debug and Release on all three OSes.
5. Only after every test succeeds, it revalidates the tag and creates a GitHub
   Release with `zeroerr.hpp`, source `.tar.gz`/`.zip`, and `SHA256SUMS`. Only the
   publishing job has write permission. Existing releases are not overwritten.

For a transient failure, rerun the failed workflow, or manually dispatch Release
with the existing tag. Select `master` as the workflow branch. Manual dispatch
also requires an existing, matching tag on `master`; it never creates or moves
one. A failed release leaves the tag in place and publishes no new release.
If a GitHub upload fails partway through publication, inspect any draft before
retrying; the workflow deliberately does not overwrite an existing release.
