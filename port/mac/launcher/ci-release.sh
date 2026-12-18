#!/bin/bash
# Keeps the Apple Silicon launcher's releases in step with the official ones (.github/workflows/mac-launcher.yml on
# this fork's main branch runs it on a macOS runner, on mac-launcher-port). It merges the newest official release
# tag into this branch (the Mac revision starts again at 0), and when no mac-launcher-v<version> release exists for
# the result, builds it with package-launcher.sh, pushes the branch and publishes the release with its zip. The
# launcher's updater (port/runtime/host/updater_mac.inl) installs it from there. A merge conflict opens an issue
# and stops. DRY_RUN=1 builds without pushing or publishing. Needs GH_TOKEN and a full clone.
set -euo pipefail
cd "$(dirname "$0")/../../.."
# "Melee Unlocked Launcher 1.0.89 for Apple Silicon", or for a Mac-only fix build
# "Melee Unlocked Launcher 1.0.89.3 for Apple Silicon (Mac build 3 of Melee Unlocked 1.0.89)".
release_title() {
  if [ "$1" = "$2" ]; then echo "Melee Unlocked Launcher $1 for Apple Silicon"
  else echo "Melee Unlocked Launcher $1 for Apple Silicon (Mac build ${1##*.} of Melee Unlocked $2)"; fi
}
FORK="${FORK:-towenaarspace/melee-unlocked-macos-native}"
UPSTREAM="${UPSTREAM:-hero88go/melee-unlocked}"
BRANCH="${BRANCH:-mac-launcher-port}"
DRY_RUN="${DRY_RUN:-0}"
git config user.name "github-actions[bot]"
git config user.email "41898283+github-actions[bot]@users.noreply.github.com"

latest="$(gh api "repos/$UPSTREAM/releases/latest" --jq .tag_name)"
echo "Official release: $latest"
git fetch --no-tags "https://github.com/$UPSTREAM.git" "refs/tags/$latest"
merged=0
if ! git merge-base --is-ancestor FETCH_HEAD HEAD; then
  if ! git merge --no-edit -m "Merge official release $latest into $BRANCH" FETCH_HEAD; then
    git merge --abort || true
    title="Mac launcher: merging $latest conflicts"
    if [ "$DRY_RUN" != 1 ] && [ -z "$(gh issue list -R "$FORK" --state open --search "\"$title\" in:title" --json number --jq '.[0].number')" ]; then
      gh issue create -R "$FORK" --title "$title" --body "The scheduled Mac launcher build could not merge the official release \`$latest\` into \`$BRANCH\` without conflicts. Merge it by hand and push \`$BRANCH\`; the next run builds and publishes the release. Run: ${GITHUB_SERVER_URL:-https://github.com}/${GITHUB_REPOSITORY:-$FORK}/actions/runs/${GITHUB_RUN_ID:-}"
    fi
    echo "::error::Merging $latest into $BRANCH conflicts"
    exit 1
  fi
  echo 0 > port/mac/launcher/MAC_REVISION
  git add port/mac/launcher/MAC_REVISION
  git diff --cached --quiet || git commit -m "Mac launcher: revision 0 for $latest"
  merged=1
fi

version="$(head -1 VERSION)"
revision="$(head -1 port/mac/launcher/MAC_REVISION 2>/dev/null || echo 0)"
[ "${revision:-0}" != 0 ] && version="$version.$revision"
tag="mac-launcher-v$version"
if gh release view "$tag" -R "$FORK" >/dev/null 2>&1 && [ "$DRY_RUN" != 1 ]; then
  echo "$tag is already released; nothing to do"
  exit 0
fi

echo "Building $tag"
brew install qt sdl2 sdl3 curl openssl@3 libusb ninja xdelta xz
bash port/mac/launcher/package-launcher.sh
zip="build-mac-launcher/Melee-Unlocked-Launcher-macos-arm64-$version.zip"
[ "$(plutil -extract CFBundleVersion raw -o - "build-mac-launcher/Melee Unlocked Launcher.app/Contents/Info.plist")" = "$version" ]
sha="$(shasum -a 256 "$zip" | cut -d' ' -f1)"
commit="$(git rev-parse HEAD)"
notes="$(mktemp)"
base="$(head -1 VERSION)"
sed -e '1d' -e "s/{VERSION}/$version/g" -e "s/{BASE}/$base/g" -e "s/{COMMIT}/${commit:0:8}/g" -e "s/{SHA256}/$sha/g" port/mac/launcher/RELEASE_NOTES.md > "$notes"
if [ "$DRY_RUN" = 1 ]; then
  echo "Dry run: built $zip ($sha); not pushed or published"
  exit 0
fi
[ "$merged" = 1 ] && git push origin "HEAD:refs/heads/$BRANCH"
gh release create "$tag" "$zip" -R "$FORK" --target "$commit" --prerelease \
  --title "$(release_title "$version" "$base")" --notes-file "$notes"
echo "Published $tag"
