#!/bin/sh
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP_NAME="OwlMonitor"
APP="$ROOT/dist/$APP_NAME.app"
DMG="$ROOT/dist/$APP_NAME.dmg"
WORKFLOW=".github/workflows/release.yml"

fail() {
    echo "Release stopped: $1" >&2
    exit 1
}

if [ "$#" -gt 1 ]; then
    fail "usage: ./scripts/release.sh [version-tag]"
fi

TAG="${1:-$(git -C "$ROOT" describe --tags --exact-match HEAD 2>/dev/null || true)}"
case "$TAG" in
    v*) ;;
    *) fail "HEAD must have an exact version tag, for example v2.1.0" ;;
esac

if ! command -v gh >/dev/null 2>&1; then
    fail "GitHub CLI is required; install it with 'brew install gh' and run 'gh auth login'"
fi
if ! command -v cmake >/dev/null 2>&1; then
    fail "CMake is required"
fi
if ! command -v hdiutil >/dev/null 2>&1; then
    fail "hdiutil is required to verify the DMG"
fi
if ! gh auth status >/dev/null 2>&1; then
    fail "GitHub CLI is not authenticated; run 'gh auth login'"
fi

if [ -n "$(git -C "$ROOT" status --porcelain)" ]; then
    fail "working tree must be clean before release"
fi

TAG_COMMIT=$(git -C "$ROOT" rev-parse --verify "$TAG^{commit}") || fail "tag $TAG does not exist"
HEAD_COMMIT=$(git -C "$ROOT" rev-parse HEAD)
if [ "$TAG_COMMIT" != "$HEAD_COMMIT" ]; then
    fail "$TAG must point to the current HEAD commit"
fi

BRANCH=$(git -C "$ROOT" branch --show-current)
if [ -z "$BRANCH" ]; then
    fail "release must run from a branch"
fi

VERSION=${TAG#v}

echo "==> Configure and build $TAG"
cd "$ROOT"
cmake --preset macos-release
cmake --build --preset macos-release

echo "==> Package app, ZIP (if present), and DMG"
./scripts/package_dmg.sh --binary "$ROOT/build/macos-release/target/owl_monitor"

APP_VERSION=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist")
if [ "$APP_VERSION" != "$VERSION" ]; then
    fail "app version $APP_VERSION does not match tag $TAG"
fi
if [ ! -s "$APP/Contents/Resources/AppIcon.icns" ]; then
    fail "app icon is missing"
fi
if [ ! -s "$DMG" ]; then
    fail "DMG was not created"
fi

echo "==> Verify local DMG"
hdiutil verify "$DMG"
LOCAL_SHA=$(shasum -a 256 "$DMG" | awk '{print $1}')
COMMIT=$(git -C "$ROOT" rev-parse HEAD)

echo "==> Push branch $BRANCH and tag $TAG"
git -C "$ROOT" push origin "$BRANCH" "$TAG"

echo "==> Wait for GitHub Actions release verification"
RUN_ID=""
ATTEMPT=0
while [ -z "$RUN_ID" ] && [ "$ATTEMPT" -lt 60 ]; do
    RUN_ID=$(gh run list --workflow "$WORKFLOW" --commit "$COMMIT" --limit 1 --json databaseId \
        --jq '.[0].databaseId // empty' 2>/dev/null || true)
    if [ -z "$RUN_ID" ]; then
        sleep 5
    fi
    ATTEMPT=$((ATTEMPT + 1))
done
if [ -z "$RUN_ID" ]; then
    fail "no GitHub Actions run appeared for commit $COMMIT"
fi
gh run watch "$RUN_ID" --exit-status

echo "==> Upload verified local DMG to GitHub Release"
VERIFY_DIR=$(mktemp -d "${TMPDIR:-/tmp}/OwlMonitor-release.XXXXXX")
PREVIOUS_ASSET="$VERIFY_DIR/previous/$APP_NAME.dmg"
VERIFY_ASSET="$VERIFY_DIR/verify/$APP_NAME.dmg"
HAD_PREVIOUS_ASSET=0
RESTORE_PREVIOUS_ASSET=0
mkdir -p "$(dirname "$PREVIOUS_ASSET")" "$(dirname "$VERIFY_ASSET")"
cleanup() {
    if [ "$RESTORE_PREVIOUS_ASSET" -eq 1 ]; then
        if ! gh release upload "$TAG" "$PREVIOUS_ASSET" --clobber; then
            echo "Could not restore the previous GitHub Release DMG" >&2
        fi
    fi
    rm -rf "$VERIFY_DIR"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

if gh release view "$TAG" >/dev/null 2>&1; then
    HAS_ASSET=$(gh release view "$TAG" --json assets --jq \
        ".assets | map(.name) | index(\"$APP_NAME.dmg\") != null")
    if [ "$HAS_ASSET" = "true" ]; then
        gh release download "$TAG" --pattern "$APP_NAME.dmg" --dir "$(dirname "$PREVIOUS_ASSET")"
        HAD_PREVIOUS_ASSET=1
    fi
    if [ "$HAD_PREVIOUS_ASSET" -eq 1 ]; then
        RESTORE_PREVIOUS_ASSET=1
    fi
    gh release upload "$TAG" "$DMG" --clobber
else
    gh release create "$TAG" "$DMG" --verify-tag --title "$APP_NAME $VERSION" --generate-notes
fi

gh release download "$TAG" --pattern "$APP_NAME.dmg" --dir "$(dirname "$VERIFY_ASSET")" --clobber
REMOTE_SHA=$(shasum -a 256 "$VERIFY_ASSET" | awk '{print $1}')
if [ "$REMOTE_SHA" != "$LOCAL_SHA" ]; then
    fail "uploaded DMG SHA-256 does not match the verified local file"
fi
RESTORE_PREVIOUS_ASSET=0

printf 'Release %s published; DMG SHA-256 %s\n' "$TAG" "$LOCAL_SHA"
