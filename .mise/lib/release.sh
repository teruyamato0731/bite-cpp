#!/usr/bin/env bash
# Shared release checks; sourced by the three release tasks.

repo=teruyamato0731/bite-cpp

die() {
  printf 'Release error: %s\n' "$*" >&2
  exit 1
}

release_version() {
  version="$1"
  [[ "$version" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ ]] ||
    die "Expected major.minor.patch without v"
  tag="v$version"
  archive="bite-cpp-$version.tar.gz"
  url="https://github.com/$repo/releases/download/$tag/$archive"
  out="$PWD/build/release/$tag"
}

check_origin() {
  local remote
  for remote in "$(git remote get-url origin)" "$(git remote get-url --push --all origin)"; do
    case "$remote" in
      "https://github.com/$repo"|"https://github.com/$repo.git"|"git@github.com:$repo"|"git@github.com:$repo.git"|"ssh://git@github.com/$repo"|"ssh://git@github.com/$repo.git") ;;
      *) die "origin must point to $repo (found $remote)" ;;
    esac
  done
}

check_pr() {
  [[ "$pr" =~ ^[1-9][0-9]*$ ]] || die "Expected a positive preparation PR number"
  local state base
  state=$(gh pr view "$pr" --repo "$repo" --json state --jq .state)
  base=$(gh pr view "$pr" --repo "$repo" --json baseRefName --jq .baseRefName)
  [[ "$state" == MERGED && "$base" == main ]] || die "Preparation PR must be merged into main"
  release_commit=$(gh pr view "$pr" --repo "$repo" --json mergeCommit --jq '.mergeCommit.oid')
  [[ "$release_commit" =~ ^[0-9a-f]{40}$ ]] || die "Invalid merge commit"
  git cat-file -e "$release_commit^{commit}"
  git merge-base --is-ancestor "$release_commit" refs/remotes/origin/main ||
    die "Preparation commit is not on origin/main"
  local cmake_version package_version
  cmake_version=$(git show "$release_commit:CMakeLists.txt" | sed -n 's/^project(bite VERSION \([^ ]*\) LANGUAGES CXX).*$/\1/p')
  package_version=$(git show "$release_commit:package.xml" | sed -n 's/^[[:space:]]*<version>\(.*\)<\/version>[[:space:]]*$/\1/p')
  [[ "$cmake_version" == "$version" && "$package_version" == "$version" ]] ||
    die "Version mismatch at $release_commit: CMake=$cmake_version, package.xml=$package_version"
}

check_no_release() {
  # A successful paginated API query distinguishes absence from auth/network failure.
  local existing
  existing=$(gh api --paginate "repos/$repo/releases?per_page=100" --jq ".[] | select(.tag_name == \"$tag\") | .tag_name")
  [[ -z "$existing" ]] || die "$tag already has a release (including drafts); inspect it manually, never overwrite assets"
}

remote_tag() {
  git ls-remote --refs origin "refs/tags/$tag"
}

check_notes() {
  local notes="$1" hash="$2" notes_url notes_hash
  notes_url=$(awk '$1 == "URL" {print $2}' "$notes")
  notes_hash=$(awk '$1 == "URL_HASH" && $2 ~ /^SHA256=/ {print substr($2, 8)}' "$notes")
  [[ "$notes_url" == "$url" && "$notes_hash" == "$hash" ]] ||
    die "Release notes do not match the archive URL or SHA256"
  if grep -q '<sha256>' "$notes"; then
    die "Unsubstituted SHA256 placeholder"
  fi
}

make_notes() {
  local notes="$1" hash="$2"
  gh pr view "$pr" --repo "$repo" --json body --jq .body |
    awk '
      /^<!-- release-notes:start -->$/ { if (start || end) exit 1; start=1; next }
      /^<!-- release-notes:end -->$/   { if (!start || end) exit 1; end=1; next }
      start && !end { count += gsub(/SHA256=<sha256>/, "SHA256=" hash); print }
      END { if (!start || !end || count != 1) exit 1 }
    ' hash="$hash" > "$notes"
  check_notes "$notes" "$hash"
}

check_archive() {
  local dir="$1" expected actual
  expected=$(cat "$dir/SHA256SUMS")
  actual=$(cd "$dir" && sha256sum "$archive")
  [[ "$expected" == "$actual" ]] || die "SHA256SUMS does not match the archive"
  (cd "$dir" && sha256sum -c SHA256SUMS)
  archive_sha="${actual%% *}"
}
