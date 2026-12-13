#!/usr/bin/env bash
set -euo pipefail

shell_name="$1"
root="$PWD"
logs="$root/build/release-task-review"
mkdir -p "$logs"
invoke() {
  "$shell_name" -c 'mise run "$@"' release-test "$@"
}
expect_failure() {
  local label="$1"
  shift
  if invoke "$@" > "$logs/$label.log" 2>&1; then
    echo "Unexpected success: $label" >&2
    exit 1
  fi
  cat "$logs/$label.log"
  echo "Rejected: $label"
}

# This is the only section that uses the real gh API: read-only verification.
invoke release:verify -- 0.6.0 2>&1 | tee "$logs/published-verify.log"
grep -F 'Published archive consumer passed:' "$logs/published-verify.log"
expect_failure verify-invalid release:verify -- v0.6.0
expect_failure prepare-invalid release:prepare -- invalid 70
expect_failure publish-invalid release:publish -- 0.6.0 --force
expect_failure existing-release release:prepare -- 0.6.0 70
grep -E 'already (has a release|exists)' "$logs/existing-release.log"

# All remaining publication operations are confined to disposable local Git
# repositories and a gh mock. The Git wrapper refuses any other push target.
sandbox=$(mktemp -d)
trap 'rm -rf -- "$sandbox"' EXIT
real_git=$(command -v git)
export REAL_GIT="$real_git" MOCK_REMOTE="$sandbox/remote.git" MOCK_STATE="$sandbox/state"
mkdir -p "$MOCK_STATE" "$sandbox/bin"
"$real_git" init --bare "$MOCK_REMOTE"
"$real_git" clone --no-hardlinks "$root" "$sandbox/checkout"
cd "$sandbox/checkout"
"$real_git" checkout -B main HEAD
"$real_git" config user.email release-test@example.invalid
"$real_git" config user.name "Release task test"
sed -i 's/project(bite VERSION 0.6.0 /project(bite VERSION 9.8.7 /' CMakeLists.txt
sed -i 's/<version>0.6.0<\/version>/<version>9.8.7<\/version>/' package.xml
"$real_git" add CMakeLists.txt package.xml
"$real_git" commit -m 'fixture: synthetic version'
"$real_git" rev-parse HEAD > "$MOCK_STATE/commit"
"$real_git" remote set-url origin "$MOCK_REMOTE"
"$real_git" push -u origin main
cat > "$MOCK_STATE/notes" <<'EOF'
before
<!-- release-notes:start -->
# Fixture release
```cmake
FetchContent_Declare(
    bite
    URL https://github.com/teruyamato0731/bite-cpp/releases/download/v9.8.7/bite-cpp-9.8.7.tar.gz
    URL_HASH SHA256=<sha256>
)
```
<!-- release-notes:end -->
after
EOF
cat > "$sandbox/bin/git" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
if [[ "$1" == remote && "$2" == get-url ]]; then
  actual=$("$REAL_GIT" "$@")
  [[ "$actual" == "$MOCK_REMOTE" ]] || exit 91
  echo https://github.com/teruyamato0731/bite-cpp.git
elif [[ "$1" == push ]]; then
  [[ "$("$REAL_GIT" remote get-url origin)" == "$MOCK_REMOTE" &&
     "$("$REAL_GIT" remote get-url --push --all origin)" == "$MOCK_REMOTE" ]] || exit 92
  [[ ! -f "$MOCK_STATE/fail-push" ]] || exit 43
  exec "$REAL_GIT" "$@"
else
  exec "$REAL_GIT" "$@"
fi
EOF
cat > "$sandbox/bin/gh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
case "$1:$2" in
  pr:view)
    [[ "$3" == 100 && "$4" == --repo && "$5" == teruyamato0731/bite-cpp ]] || exit 93
    case "${*: -1}" in
      .state) cat "$MOCK_STATE/pr-state" 2>/dev/null || echo MERGED ;;
      .baseRefName) echo main ;;
      .mergeCommit.oid) cat "$MOCK_STATE/commit" ;;
      .body) cat "$MOCK_STATE/notes" ;;
      *) exit 94 ;;
    esac ;;
  api:--paginate)
    [[ "$3" == 'repos/teruyamato0731/bite-cpp/releases?per_page=100' ]] || exit 95
    [[ ! -f "$MOCK_STATE/api-fail" ]] || exit 44
    if [[ -f "$MOCK_STATE/published" ]]; then echo v9.8.7; fi ;;
  release:create)
    [[ "$3" == v9.8.7 && "$*" == *'--repo teruyamato0731/bite-cpp'* &&
       "$*" == *'--verify-tag'* ]] || exit 96
    [[ ! -f "$MOCK_STATE/published" ]] || exit 97
    "$REAL_GIT" --git-dir="$MOCK_REMOTE" show-ref --verify refs/tags/v9.8.7
    [[ ! -f "$MOCK_STATE/fail-release" ]] || exit 45
    (cd "$(dirname "$4")" && sha256sum -c SHA256SUMS)
    cp "$4" "$5" "$MOCK_STATE/"
    cp "${*: -1}" "$MOCK_STATE/published-notes"
    touch "$MOCK_STATE/published"
    echo "MOCK release published" ;;
  *) echo "Unexpected gh call: $*" >&2; exit 98 ;;
esac
EOF
chmod +x "$sandbox/bin/"*
export PATH="$sandbox/bin:$PATH"
mise trust

tag=v9.8.7
out=build/release/$tag
archive=bite-cpp-9.8.7.tar.gz
assert_no_tag() {
  if "$REAL_GIT" show-ref --verify --quiet "refs/tags/$tag" ||
     "$REAL_GIT" --git-dir="$MOCK_REMOTE" show-ref --verify --quiet "refs/tags/$tag"; then
    echo "Unexpected local or remote tag" >&2
    exit 1
  fi
  test ! -e "$MOCK_STATE/published"
}

echo OPEN > "$MOCK_STATE/pr-state"
expect_failure unmerged-pr release:prepare -- 9.8.7 100
rm "$MOCK_STATE/pr-state"
expect_failure version-mismatch release:prepare -- 9.8.8 100
touch "$MOCK_STATE/api-fail"
expect_failure api-failure release:prepare -- 9.8.7 100
rm "$MOCK_STATE/api-fail"
cp "$MOCK_STATE/notes" "$MOCK_STATE/notes-original"
sed -i 's/SHA256=<sha256>/SHA256=invalid/' "$MOCK_STATE/notes"
expect_failure bad-notes release:prepare -- 9.8.7 100
test ! -e "$out"
mv "$MOCK_STATE/notes-original" "$MOCK_STATE/notes"
assert_no_tag

invoke release:prepare -- 9.8.7 100 2>&1 | tee "$logs/prepare.log"
assert_no_tag
test "$(cat "$out/commit")" = "$(cat "$MOCK_STATE/commit")"
test "$(cat "$out/pr")" = 100
(cd "$out" && sha256sum -c SHA256SUMS)
tar -tzf "$out/$archive" > "$logs/archive-contents.txt"
grep -Fx 'bite-cpp-9.8.7/package.xml' "$logs/archive-contents.txt"
tar -xOf "$out/$archive" bite-cpp-9.8.7/package.xml | grep -F '<version>9.8.7</version>'
hash=$(awk '{print $1}' "$out/SHA256SUMS")
grep -F "SHA256=$hash" "$out/release-notes.md"
cp "$out/commit" "$out/pr" "$out/SHA256SUMS" "$out/release-notes.md" "$logs/"
expect_failure existing-output release:prepare -- 9.8.7 100

printf 'no\n' | invoke release:publish -- 9.8.7 > "$logs/cancel.log" 2>&1 && exit 1
grep -F 'Publication cancelled' "$logs/cancel.log"
assert_no_tag
cp "$out/$archive" "$sandbox/original.tar.gz"
printf 'corruption' >> "$out/$archive"
expect_failure checksum-mismatch release:publish -- 9.8.7
mv "$sandbox/original.tar.gz" "$out/$archive"
cp "$out/release-notes.md" "$sandbox/notes"
printf '\nmodified\n' >> "$out/release-notes.md"
expect_failure notes-mismatch release:publish -- 9.8.7
mv "$sandbox/notes" "$out/release-notes.md"
cp "$out/commit" "$sandbox/commit"
printf 'wrong\n' > "$out/commit"
expect_failure commit-mismatch release:publish -- 9.8.7
mv "$sandbox/commit" "$out/commit"
assert_no_tag

"$REAL_GIT" tag "$tag"
expect_failure existing-local-tag release:publish -- 9.8.7
expect_failure wrong-resume-tag release:publish -- 9.8.7 --resume
"$REAL_GIT" tag -d "$tag"
assert_no_tag

# Failure after local tag creation, then failure after remote push, then
# successful resume. Every push targets the disposable bare repository.
touch "$MOCK_STATE/fail-push"
printf '%s\n' "$tag" | invoke release:publish -- 9.8.7 > "$logs/push-failure.log" 2>&1 && exit 1
grep -F 'local annotated tag exists' "$logs/push-failure.log"
tag_object=$("$REAL_GIT" rev-parse "refs/tags/$tag")
test "$("$REAL_GIT" cat-file -t "$tag_object")" = tag
test "$("$REAL_GIT" rev-parse "$tag^{commit}")" = "$(cat "$out/commit")"
if "$REAL_GIT" --git-dir="$MOCK_REMOTE" show-ref --verify --quiet "refs/tags/$tag"; then exit 1; fi
rm "$MOCK_STATE/fail-push"
touch "$MOCK_STATE/fail-release"
printf '%s\n' "$tag" | invoke release:publish -- 9.8.7 --resume > "$logs/release-failure.log" 2>&1 && exit 1
grep -F 'remote annotated tag confirmed' "$logs/release-failure.log"
test "$("$REAL_GIT" --git-dir="$MOCK_REMOTE" rev-parse "refs/tags/$tag")" = "$tag_object"
test ! -e "$MOCK_STATE/published"
rm "$MOCK_STATE/fail-release"
printf '%s\n' "$tag" | invoke release:publish -- 9.8.7 --resume 2>&1 | tee "$logs/resume.log"
test -f "$MOCK_STATE/published"
cmp "$out/$archive" "$MOCK_STATE/$archive"
cmp "$out/release-notes.md" "$MOCK_STATE/published-notes"
test "$("$REAL_GIT" rev-parse "refs/tags/$tag")" = "$tag_object"
expect_failure already-published release:publish -- 9.8.7 --resume
expect_failure already-published-prepare release:prepare -- 9.8.7 100
echo "All isolated release task checks passed ($shell_name)"
