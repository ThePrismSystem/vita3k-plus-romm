#!/usr/bin/env bash
# Opens a pull request that merges the newest release of Vita3K+ into all-enhancements, if it isn't
# there yet.
#
# Run by .github/workflows/vita3k-plus-releases.yml. With DRY_RUN=true it only reports what it would do.
set -euo pipefail

upstream=https://github.com/nckstwrt/Vita3K-Plus.git
base="${BASE:-all-enhancements}"
dry_run="${DRY_RUN:-false}"

git fetch --quiet origin "$base"
# Not every tag is on the branch the releases are built from, so this asks for the release itself.
tag="$(gh api repos/nckstwrt/Vita3K-Plus/releases/latest --jq .tag_name)"
git fetch --quiet --no-tags "$upstream" "+refs/tags/$tag:refs/upstream-tags/$tag"

if git merge-base --is-ancestor "refs/upstream-tags/$tag" "origin/$base"; then
  echo "$base has Vita3K+ $tag; no newer release"
  exit 0
fi

branch="upstream/$tag"
if git ls-remote --exit-code --heads origin "$branch" > /dev/null; then
  echo "$branch already exists, so its pull request is open or was closed"
  exit 0
fi

git config user.name "github-actions[bot]"
git config user.email "41898282+github-actions[bot]@users.noreply.github.com"
git checkout --quiet -B "$branch" "origin/$base"
conflicts=""
if ! git merge --quiet --no-edit -m "Merge Vita3K+ $tag" "refs/upstream-tags/$tag"; then
  conflicts="$(git diff --name-only --diff-filter=U)"
  git merge --abort
  # The branch is then Vita3K+'s release as is, and the pull request shows the conflicts.
  git checkout --quiet -B "$branch" "refs/upstream-tags/$tag^{commit}"
fi

if [[ "$dry_run" == true ]]; then
  echo "Would push $branch and open a pull request to merge Vita3K+ $tag into $base."
  if [[ -n "$conflicts" ]]; then
    printf 'The merge conflicts in:\n%s\n' "$conflicts"
  else
    git diff --stat "origin/$base" HEAD | tail -1
  fi
  exit 0
fi

git push --quiet origin "$branch"

body="Vita3K+ $tag is [out](https://github.com/nckstwrt/Vita3K-Plus/releases/tag/$tag). This merges it into $base."
if [[ -n "$conflicts" ]]; then
  body+="

The merge conflicts, so this branch is Vita3K+ $tag as released. To resolve it:

\`\`\`sh
git fetch origin
git checkout $branch
git merge origin/$base
# fix the conflicts, then
git commit
git push origin $branch
\`\`\`

Conflicting files:

$(sed 's/^/- `/; s/$/`/' <<< "$conflicts")"
else
  body+="

The Android build runs on this branch; its APK is attached to the run."
fi
body+="

After merging and testing it, tag the merge commit \`$tag-romm.1\` to publish a release."

gh pr create --repo "$GITHUB_REPOSITORY" --base "$base" --head "$branch" \
  --title "Merge Vita3K+ $tag" --body "$body"

if [[ -z "$conflicts" ]]; then
  gh workflow run android.yml --repo "$GITHUB_REPOSITORY" --ref "$branch"
fi
