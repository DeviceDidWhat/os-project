#!/usr/bin/env bash
#
# Build the course submission archive from the first "Initialized the repo"
# commit through the current worktree. Evidence is kept separate by default;
# set INCLUDE_EVIDENCE=1 only if course staff asks for it in the zip.

set -eu

out=${1:-Team_Name_problem_no.zip}
root=$(git rev-parse --show-toplevel)
cd "$root"

baseline=$(git rev-list --max-parents=0 --reverse HEAD | head -n 1)
if [ -z "$baseline" ]; then
  echo "package.sh: could not find the baseline commit" >&2
  exit 1
fi

stage=$(mktemp -d "${TMPDIR:-/tmp}/effect-package.XXXXXX")
cleanup() {
  rm -rf "$stage"
}
trap cleanup EXIT

include_path() {
  path=$1
  case "$path" in
    crashlogs/*|testlogs/*|racelogs/*|measurements/*|gdb_session.log)
      [ "${INCLUDE_EVIDENCE:-0}" = 1 ] || return 0
      ;;
  esac
  [ -f "$path" ] || return 0
  mkdir -p "$stage/$(dirname "$path")"
  cp "$path" "$stage/$path"
}

git diff --name-only "$baseline" HEAD
git diff --name-only "$baseline" HEAD | while IFS= read -r path; do
  include_path "$path"
done

# Include deliverables that exist in the current worktree but are not committed
# yet, while still applying the evidence policy above.
git ls-files --others --exclude-standard | while IFS= read -r path; do
  include_path "$path"
done

include_path CONTRIBUTIONS.md

if [ ! -d "$stage" ] || [ -z "$(find "$stage" -type f -print -quit)" ]; then
  echo "package.sh: no files selected" >&2
  exit 1
fi

rm -f "$out"
(cd "$stage" && zip -q -r "$root/$out" .)
echo "Created $out from baseline $baseline"
if [ "${INCLUDE_EVIDENCE:-0}" = 1 ]; then
  echo "Evidence logs included."
else
  echo "Evidence logs excluded; submit them separately unless staff says otherwise."
fi
