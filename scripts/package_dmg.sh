#!/bin/sh
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/target/owl_monitor"
APP_NAME="OwlMonitor"
APP="$ROOT/dist/$APP_NAME.app"
DMG="$ROOT/dist/$APP_NAME.dmg"
ZIP="$ROOT/dist/$APP_NAME.zip"

MIN_MACOS="26.2"

APP_ONLY=""
for arg in "$@"; do
    case "$arg" in
        --app) APP_ONLY=1 ;;
        *) echo "未知参数：$arg（可用：--app）" >&2; exit 2 ;;
    esac
done
[ -n "$OWL_APP_ONLY" ] && APP_ONLY=1

APP_VERSION=$(git -C "$ROOT" describe --tags --abbrev=0 2>/dev/null | sed 's/^v//')
[ -z "$APP_VERSION" ] && APP_VERSION="1.0"

ICON_SRC=""
for f in "$ROOT"/icon/*.png "$ROOT"/icon/*.PNG; do
    [ -f "$f" ] && { ICON_SRC="$f"; break; }
done

if [ ! -f "$BIN" ]; then
    echo "未找到 $BIN，请先构建：cmake --preset macos && cmake --build --preset macos" >&2
    exit 1
fi

echo "==> 制作 .app bundle"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BIN" "$APP/Contents/MacOS/owl_monitor"

MVK_SRC=$(otool -L "$BIN" | awk '/MoltenVK/ {print $1; exit}')
if [ -n "$MVK_SRC" ]; then
    echo "==> 打包 MoltenVK 动态库：$MVK_SRC"
    mkdir -p "$APP/Contents/Frameworks"
    MVK_NAME=$(basename "$MVK_SRC")
    cp "$MVK_SRC" "$APP/Contents/Frameworks/$MVK_NAME"
    install_name_tool -change "$MVK_SRC" "@executable_path/../Frameworks/$MVK_NAME" \
        "$APP/Contents/MacOS/owl_monitor"
else
    echo "警告：未在二进制里找到 MoltenVK 依赖，包内不附带动态库" >&2
fi

cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
    <key>CFBundleExecutable</key><string>owl_monitor</string>
    <key>CFBundleIdentifier</key><string>com.owl.monitor</string>
    <key>CFBundleName</key><string>OwlMonitor</string>
    <key>CFBundleDisplayName</key><string>OwlMonitor</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>$APP_VERSION</string>
    <key>CFBundleVersion</key><string>$APP_VERSION</string>
    <key>LSMinimumSystemVersion</key><string>$MIN_MACOS</string>
    <key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST

if [ -n "$ICON_SRC" ]; then
    echo "==> 生成应用图标 AppIcon.icns"
    ICONSET="$ROOT/dist/AppIcon.iconset"
    rm -rf "$ICONSET"
    mkdir -p "$ICONSET"
    make_icon() { sips -z "$2" "$2" "$ICON_SRC" --out "$ICONSET/$1" >/dev/null; }
    make_icon icon_16x16.png 16
    make_icon icon_16x16@2x.png 32
    make_icon icon_32x32.png 32
    make_icon icon_32x32@2x.png 64
    make_icon icon_128x128.png 128
    make_icon icon_128x128@2x.png 256
    make_icon icon_256x256.png 256
    make_icon icon_256x256@2x.png 512
    make_icon icon_512x512.png 512
    make_icon icon_512x512@2x.png 1024
    iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/AppIcon.icns"
    rm -rf "$ICONSET"
    /usr/libexec/PlistBuddy -c "Add :CFBundleIconFile string AppIcon" "$APP/Contents/Info.plist" 2>/dev/null || \
    /usr/libexec/PlistBuddy -c "Set :CFBundleIconFile AppIcon" "$APP/Contents/Info.plist" >/dev/null
fi

xattr -cr "$APP" 2>/dev/null || true
if [ -n "$CODESIGN_IDENTITY" ]; then
    echo "==> codesign 签名：$CODESIGN_IDENTITY"
    codesign --force --options runtime --sign "$CODESIGN_IDENTITY" "$APP"
else
    echo "==> codesign ad-hoc 签名"
    codesign --force --sign - "$APP"
fi

xattr -d com.apple.FinderInfo "$APP" 2>/dev/null || true
xattr -d "com.apple.fileprovider.fpfs#P" "$APP" 2>/dev/null || true

echo "==> 清除 quarantine 属性"
xattr -d com.apple.quarantine "$APP" 2>/dev/null || true

if [ -f "$ZIP" ]; then
    echo "==> 更新 $ZIP"
    ZIP_TEMP="$ZIP.tmp"
    rm -f "$ZIP_TEMP"
    (cd "$ROOT/dist" && ditto -c -k --sequesterRsrc --keepParent "$APP_NAME.app" "$APP_NAME.zip.tmp")
    mv "$ZIP_TEMP" "$ZIP"
fi

if [ -n "$APP_ONLY" ]; then
    echo "完成（已跳过 DMG）：$APP"
    exit 0
fi

echo "==> 生成 $DMG"
rm -f "$DMG"
if [ -n "$OWL_USE_HDIUTIL" ] || ! command -v create-dmg >/dev/null 2>&1; then
    STAGING="$ROOT/dist/staging"
    rm -rf "$STAGING"
    mkdir -p "$STAGING"
    cp -R "$APP" "$STAGING/"
    ln -s /Applications "$STAGING/Applications"
    hdiutil create -volname "$APP_NAME" -srcfolder "$STAGING" -ov -format UDZO "$DMG" >/dev/null
    rm -rf "$STAGING"
else
    create-dmg \
        --volname "$APP_NAME" \
        --window-pos 200 120 --window-size 600 400 \
        --icon-size 100 \
        --app-drop-link 450 120 \
        --icon "$APP_NAME.app" 150 120 \
        "$DMG" \
        "$APP" >/dev/null
fi

echo "完成：$DMG"
