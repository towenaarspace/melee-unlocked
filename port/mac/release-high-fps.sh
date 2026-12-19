#!/bin/bash
# Builds the Melee Unlocked High FPS app for Apple Silicon in one step and can publish it.
#
#   bash port/mac/release-high-fps.sh                       # build only
#   bash port/mac/release-high-fps.sh --experimental 2      # build a prerelease (-experimental.2)
#   bash port/mac/release-high-fps.sh --publish notes.md    # build, then publish on the fork
#
# Steps: prepare the native Melee sources, cross-compile the game library in build-mac-input,
# build the Squad Strike host (build_full.py), package the launcher, wrap both in the High FPS
# app, check it, then zip it with SHA256SUMS.txt into dist/high-fps-<version>/. The version is
# VERSION plus port/mac/launcher/MAC_REVISION.
#
# Needs: build-mac-input already configured with the x86_64 Linux cross-gcc (see HIGH_REFRESH.md),
# the Homebrew packages that package-launcher.sh lists, and gh signed in when you publish.
# --publish only ever writes to the fork below: never to upstream. A stable build becomes the
# fork's Latest release; an experimental one is a prerelease. The in-app updater ignores both.
set -euo pipefail
cd "$(dirname "$0")/../.."
FORK=towenaarspace/melee-unlocked-macos-native
exp="" notes=""
while [ $# -gt 0 ]; do
  case "$1" in
    --experimental) exp="${2:?--experimental needs a number}"; shift 2 ;;
    --publish) notes="${2:?--publish needs a release notes file}"; shift 2 ;;
    -h|--help) sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "Unknown option: $1 (see --help)" >&2; exit 2 ;;
  esac
done
[ -z "$exp" ] || [[ "$exp" =~ ^[1-9][0-9]*$ ]] || { echo "--experimental needs a positive number" >&2; exit 2; }

base="$(head -1 VERSION)"
revision="$(head -1 port/mac/launcher/MAC_REVISION)"
version="$base.$revision"                      # package-high-refresh.sh always adds the revision
launcher_version="$base"; [ "$revision" != 0 ] && launcher_version="$version"
channel="$version${exp:+-experimental.$exp}"
tag="mac-high-refresh-v$channel"
out="dist/high-fps-$channel"
zip="Melee-Unlocked-High-FPS-macOS-arm64-$channel.zip"
step() { printf '\n==> %s\n' "$*"; }

if [ -n "$notes" ]; then
  step "Checking $tag can be published"
  [ -f "$notes" ] || { echo "No release notes at $notes" >&2; exit 1; }
  git fetch -q origin main
  [ -z "$(git status --porcelain --ignore-submodules)" ] || { echo "Commit or stash your changes first." >&2; exit 1; }
  [ "$(git rev-parse HEAD)" = "$(git rev-parse origin/main)" ] || { echo "Publish from main as pushed to origin." >&2; exit 1; }
  ! gh release view "$tag" -R "$FORK" >/dev/null 2>&1 || { echo "$tag is already released." >&2; exit 1; }
fi

step "Preparing the native Melee sources"
decomp=sourceport/extern/melee
if ! python3 tools/prepare_native_sources.py; then
  # Left half-prepared (for example after a stash): everything outside the pinned commit is patch output,
  # including src/Runtime/eabi_save_restore.s, which the sources' own *.s rule ignores (hence -x).
  echo "Resetting $decomp to its pinned commit and preparing again"
  git -C "$decomp" checkout -q -- . && git -C "$decomp" clean -fdqx
  python3 tools/prepare_native_sources.py
fi

step "Cross-compiling the game library"
[ -f build-mac-input/CMakeCache.txt ] || { echo "Configure build-mac-input first (see port/mac/HIGH_REFRESH.md)." >&2; exit 1; }
cmake build-mac-input >/dev/null
ninja -C build-mac-input -j8 melee_game.so

step "Building the game host"
python3 -B port/mac/build_full.py --squad-strike
game="$PWD/build-mac-full-squad/MeleeUnlocked.app"
[ "$(plutil -extract CFBundleShortVersionString raw "$game/Contents/Info.plist")" = "$base" ] || { echo "The host is not $base" >&2; exit 1; }

step "Packaging the launcher"
bash port/mac/launcher/package-launcher.sh
launcher="build-mac-launcher/Melee-Unlocked-Launcher-macos-arm64-$launcher_version.zip"

step "Packaging High FPS $channel"
rm -rf "$out" && mkdir -p "$out"
app="$PWD/$out/Melee Unlocked High FPS.app"
bash port/mac/package-high-refresh.sh "$game" "$app" "$launcher" "$(shasum -a 256 "$launcher" | cut -d' ' -f1)" $exp

step "Checking the app"
"$app/Contents/MacOS/HighRefresh" --check-routing
bash port/tests/agent_test_hook_absent.sh "$app/Contents/Resources/MeleeUnlocked.app/Contents/MacOS/MeleeUnlocked"
codesign --verify --deep --strict "$app"
[ "$(plutil -extract channel raw "$app/Contents/Resources/build-manifest.json")" = "mac-high-refresh-v$channel" ]

step "Zipping"
(cd "$out" && ditto -c -k --keepParent --norsrc "Melee Unlocked High FPS.app" "$zip" && shasum -a 256 "$zip" > SHA256SUMS.txt)
cat "$out/SHA256SUMS.txt"

if [ -n "$notes" ]; then
  step "Publishing $tag on $FORK"
  if [ -n "$exp" ]; then
    gh release create "$tag" "$out/$zip" "$out/SHA256SUMS.txt" -R "$FORK" --target "$(git rev-parse HEAD)" \
      --prerelease --title "Melee Unlocked High FPS $version Experimental $exp" --notes-file "$notes"
  else
    gh release create "$tag" "$out/$zip" "$out/SHA256SUMS.txt" -R "$FORK" --target "$(git rev-parse HEAD)" \
      --latest --title "Melee Unlocked High FPS $version for Apple Silicon" --notes-file "$notes"
  fi
else
  echo "Built $out/$zip (not published)"
fi
