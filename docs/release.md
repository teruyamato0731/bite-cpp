# Release guide

[Documentation](README.md)

## Contents

- [Preparation](#preparation)
- [Release archives](#release-archives)
- [Release notes and publication](#release-notes-and-publication)
- [Verify published assets](#verify-published-assets)

Prepare version updates and draft notes in a dedicated PR. Create the tag
and GitHub Release only after review, CI success and merge.

## Preparation

- Synchronize versions in `CMakeLists.txt` and `package.xml`.
- Update the published tag in README and the installation guide, including
  its find_package version example and ROS workspace clone command.
- Review API and wire compatibility against the previous release, supported
  types, concepts, errors and documentation. Confirm ordinary CI and
  [consumer checks](development.md#package-and-consumer-checks) with the
  intended version; run [additional validation](development.md#github-actions)
  and [benchmarks](benchmarks.md) as appropriate. Record results and
  limitations in the PR; skipped or inconclusive runs are not passes.
- Put the draft release notes in the PR body between
  `<!-- release-notes:start -->` and `<!-- release-notes:end -->`, including
  a full changelog link and the FetchContent example below with the actual
  release version and exactly one `SHA256=<sha256>` placeholder.

## Release archives

Use Bash or Zsh on Linux, with Git, authenticated GitHub CLI (`gh`)
and sha256sum, from the repository root. For the published-asset consumer
check, also have CMake 3.20 or newer, Make and a C++23 compiler supported
by bite. Enter the intended version (major.minor.patch, without v) and
merged preparation PR number. Do not reuse a published tag.
Run the commands throughout this guide in the same shell session, one
at a time, except where a block is explicitly run as a unit. If any
command fails, stop and resolve the failure before continuing. Enable
`pipefail` so a failed pipeline stage is not masked.

```sh
set -o pipefail
printf 'Release version: '
read -r version

printf 'Merged preparation PR number: '
read -r pr
tag="v$version"
archive="bite-cpp-$version.tar.gz"
out=build/release

git fetch origin --tags
gh pr view "$pr" --json state --jq .state
release_commit=$(gh pr view "$pr" --json mergeCommit --jq '.mergeCommit.oid')
git show --no-patch "$release_commit"
```

Confirm that the PR state is `MERGED` and the displayed commit is the
merge commit of the reviewed release preparation PR. If either check
fails, do not proceed. Only after confirming the commit, create the
annotated tag and archive:

```sh
git tag -a "$tag" "$release_commit" -m "$tag"

mkdir -p "$out"
git archive --format=tar.gz --prefix="bite-cpp-$version/" \
  --output="$out/$archive" "$tag"
(cd "$out" && sha256sum "$archive" > SHA256SUMS && sha256sum -c SHA256SUMS)
```

Use the exact uploaded archive's checksum: it is distinct
from GitHub's automatically generated source archives. Do not move
published tags or replace published assets.

## Release notes and publication

Use this template in the draft release notes; replace both `<version>`
occurrences with the intended version before merging the preparation PR.

```cmake
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(
    bite
    URL https://github.com/teruyamato0731/bite-cpp/releases/download/v<version>/bite-cpp-<version>.tar.gz
    URL_HASH SHA256=<sha256>
)
FetchContent_MakeAvailable(bite)
target_link_libraries(your_target PRIVATE bite::bite)
```

The conditional policy avoids extraction-timestamp warnings on CMake
3.24+ while retaining 3.20 compatibility. Extract the marked notes and
substitute the actual 64-digit hash:

```sh
sha256=$(awk 'NR == 1 {print $1}' "$out/SHA256SUMS")
gh pr view "$pr" --json body --jq .body |
  awk '
    /^<!-- release-notes:start -->$/ { emit=1; next }
    /^<!-- release-notes:end -->$/   { emit=0; next }
    emit
  ' | sed "s/SHA256=<sha256>/SHA256=$sha256/" > "$out/release-notes.md"
cat "$out/release-notes.md"
```

Check that the notes are nonempty, complete, the URL matches the tag and
archive, and no placeholder remains. Publish both files:

```sh
git push origin "refs/tags/$tag"
gh release create "$tag" "$out/$archive" "$out/SHA256SUMS" \
  --verify-tag --title "$tag" --notes-file "$out/release-notes.md"
```

Alternatively attach both files to an unpublished release draft, include
the prepared notes and publish via the GitHub web interface.

## Verify published assets

Before announcing, run the following block as a unit in the same shell
session. It downloads both published files into a fresh temporary
directory, checks SHA256SUMS, and compares the archive's actual hash and
URL with the published release notes. It then copies the tagged consumer
source (not the working-tree version) into that directory and fetches
the published archive again through CMake with the verified URL_HASH.

```sh
(
  set -e
  set -o pipefail

  verify_dir=$(mktemp -d)
  printf 'Verification directory: %s\n' "$verify_dir"
  gh release download "$tag" --pattern "$archive" --pattern SHA256SUMS --dir "$verify_dir"
  (cd "$verify_dir" && sha256sum -c SHA256SUMS)

  gh release view "$tag" --json body --jq .body > "$verify_dir/release-notes.md"
  url="https://github.com/teruyamato0731/bite-cpp/releases/download/$tag/$archive"
  notes_url=$(awk '$1 == "URL" {print $2}' "$verify_dir/release-notes.md")
  notes_sha=$(awk '$1 == "URL_HASH" && $2 ~ /^SHA256=/ {print substr($2, 8)}' "$verify_dir/release-notes.md")
  downloaded_sha=$(sha256sum "$verify_dir/$archive" | awk '{print $1}')

  if [ "$notes_url" != "$url" ] || [ "$notes_sha" != "$downloaded_sha" ]; then
    printf 'Published release notes do not match the archive URL or SHA256.\n' >&2
    exit 1
  fi

  git show "${tag}:tests/consumer/main.cpp" > "$verify_dir/main.cpp"
  cat > "$verify_dir/CMakeLists.txt" <<EOF
cmake_minimum_required(VERSION 3.20)
project(bite_release_consumer LANGUAGES CXX)

include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(
    bite
    URL $url
    URL_HASH SHA256=$notes_sha
)
FetchContent_MakeAvailable(bite)

add_executable(release_consumer main.cpp)
target_link_libraries(release_consumer PRIVATE bite::bite)
EOF

  cmake -S "$verify_dir" -B "$verify_dir/build" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$verify_dir/build" --parallel
  "$verify_dir/build/release_consumer"
  printf 'Published archive consumer passed: %s\n' "$verify_dir"
)
```

Use a normal compiler environment without FetchContent source overrides.
The tagged [consumer source](../tests/consumer/main.cpp) checks independent
wire bytes and round trips for a scalar, external field registration and
a custom codec. A successful run exits with status zero; the final success
message is printed only after all commands pass. The subshell keeps the
working directory and shell options unchanged, and retains the temporary
directory for inspection on success or failure. Remove it when no longer
needed.

Regular [consumer checks](development.md#package-and-consumer-checks)
use local sources; this is separate manual release verification. No
post-release README update is needed.
