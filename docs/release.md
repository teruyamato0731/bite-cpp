# Release guide

[Documentation](README.md)

## Contents

- [Preparation](#preparation)
- [Release archives](#release-archives)
- [Release notes and publication](#release-notes-and-publication)
- [Verify published assets](#verify-published-assets)

Release preparation and publication are separate steps. Keep version updates,
documentation changes and the draft release notes in a dedicated PR; create the
tag and GitHub Release only after review, CI success and merge.

## Preparation

- Synchronize the version in `CMakeLists.txt` and `package.xml`.
- Update the pinned Git tag in README and the installation guide, the versioned
  find_package example and the ROS workspace clone example. Keep the
  archive-based example in the release notes, not the installation guide.
- Review changes since the previous release, including API and wire compatibility,
  validation results and any available performance measurements and limitations.
  Confirm the documentation matches the supported types, public concepts,
  error codes and schema compatibility rules. Record manual Fuzzing,
  conditional C++26 Sanitizer and performance evidence separately from the
  permanent CI checks; do not treat skipped or inconclusive runs as passes.
- Include the proposed release notes in the PR body between
  `<!-- release-notes:start -->` and `<!-- release-notes:end -->`.
  Include a release-specific archive URL and exactly one `SHA256=<sha256>`
  placeholder in the FetchContent example, plus a full changelog link.
- Confirm the existing CI, including exact package-version discovery.

## Release archives

Release assets are source archives generated from a Git tag, not from
the working tree. Each
[GitHub Release](https://github.com/teruyamato0731/bite-cpp/releases)
must provide a ready-to-copy example with the actual asset URL and hash.
The explicitly uploaded archive is distinct from GitHub's automatically
generated source-code archives.

From the repository root, set the version and merged release-preparation
PR number. The example below uses v0.4.0 and PR #31; substitute the intended
release values for future releases. Do not rerun it for an already published tag.

```sh
version=0.4.0
pr=31
tag="v$version"
archive="bite-cpp-$version.tar.gz"
out=build/release

git fetch origin --tags
release_commit=$(gh pr view "$pr" --json mergeCommit --jq '.mergeCommit.oid')
git tag -a "$tag" "$release_commit" -m "$tag"

mkdir -p "$out"
git archive --format=tar.gz --prefix="bite-cpp-$version/" \
  --output="$out/$archive" "$tag"

(
  cd "$out"
  sha256sum "$archive" > SHA256SUMS
  sha256sum -c SHA256SUMS
)
```

Use the checksum of the exact uploaded archive, rather than assuming that
a regenerated archive or GitHub's automatic source archive has identical
compressed bytes. Do not replace published assets or move published tags:
consumers may pin the archive hash.

## Release notes and publication

Include the following FetchContent template in the draft release notes.
Replace `<version>` with the release version in both places. Keep
`SHA256=<sha256>` until the archive has been generated; substitute its
64-digit SHA-256 before publication.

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

The conditional policy avoids the extraction-timestamp warning on CMake
3.24 and newer while retaining CMake 3.20 compatibility.

Extract the notes from the merged PR and replace the hash:

```sh
sha256=$(awk 'NR == 1 {print $1}' "$out/SHA256SUMS")

gh pr view "$pr" --json body --jq .body |
  awk '
    /^<!-- release-notes:start -->$/ { emit=1; next }
    /^<!-- release-notes:end -->$/   { emit=0; next }
    emit
  ' |
  sed "s/SHA256=<sha256>/SHA256=$sha256/" \
  > "$out/release-notes.md"

cat "$out/release-notes.md"
```

Check that the notes are complete and nonempty, the URL matches the
archive and tag, and no placeholder remains. Then publish with an
authenticated GitHub CLI (`gh`):

```sh
git push origin "refs/tags/$tag"

gh release create "$tag" \
  "$out/$archive" "$out/SHA256SUMS" \
  --verify-tag --title "$tag" \
  --notes-file "$out/release-notes.md"
```

Alternatively, attach both files to a corresponding existing unpublished
GitHub Release (draft) via its web interface, or use:

```sh
gh release upload "$tag" "$out/$archive" "$out/SHA256SUMS"
```

## Verify published assets

Before announcing the release, download both assets from the release
page and verify the archive:

```sh
verify_dir=$(mktemp -d)
gh release download "$tag" \
  --pattern "$archive" --pattern SHA256SUMS \
  --dir "$verify_dir"
(
  cd "$verify_dir"
  sha256sum -c SHA256SUMS
)
```

Configure, build and run an independent CMake consumer using the exact
URL and URL_HASH in the release notes. The regular
[consumer checks](development.md#installation-and-consumer-checks) use local
sources; downloading release assets is a manual release verification, not
a permanent CI job. Do not publish the example with unresolved
placeholders. No post-release README update is needed.
