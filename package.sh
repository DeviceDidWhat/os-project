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
  [ "$path" = "$out" ] && return 0
  case "$path" in
    crashlogs/*|testlogs/*|racelogs/*|measurements/*|gdb_session.log)
      [ "${INCLUDE_EVIDENCE:-0}" = 1 ] || return 0
      ;;
  esac
  [ -f "$path" ] || return 0
  mkdir -p "$stage/$(dirname "$path")"
  cp "$path" "$stage/$path"
}

git diff --name-only "$baseline"
git diff --name-only "$baseline" | while IFS= read -r path; do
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
py=$(command -v python3 || command -v python || true)
if command -v zip >/dev/null 2>&1; then
  (cd "$stage" && zip -q -r "$root/$out" .)
elif [ -n "$py" ]; then
  "$py" - "$stage" "$root/$out" <<'PY'
import os
import sys
import zipfile

source, target = sys.argv[1:3]
with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as archive:
    for directory, _, filenames in os.walk(source):
        for filename in filenames:
            path = os.path.join(directory, filename)
            archive.write(path, os.path.relpath(path, source))
PY
elif tar --version 2>&1 | grep -qi bsdtar; then
  # Only bsdtar can write zip; GNU tar would silently make a tar file.
  (cd "$stage" && tar -a -cf "$root/$out" .)
else
  echo "package.sh: need zip, python3 or bsdtar to write a zip file" >&2
  exit 1
fi
echo "Created $out from baseline $baseline"
if [ "${INCLUDE_EVIDENCE:-0}" = 1 ]; then
  echo "Evidence logs included."
else
  echo "Evidence logs excluded; submit them separately unless staff says otherwise."
fi
