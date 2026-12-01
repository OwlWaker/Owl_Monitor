#!/bin/sh
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/build/macos-release/target/owl_monitor"
APP_NAME="OwlMonitor"
APP="$ROOT/dist/$APP_NAME.app"
DMG="$ROOT/dist/$APP_NAME.dmg"
ZIP="$ROOT/dist/$APP_NAME.zip"
APP_STAGE="$ROOT/dist/.$APP_NAME.app.new"
APP_BACKUP="$ROOT/dist/.$APP_NAME.app.old"
DMG_STAGE="$ROOT/dist/.$APP_NAME.new.dmg"
ZIP_STAGE="$ROOT/dist/.$APP_NAME.new.zip"
ICON_PNG="$ROOT/dist/.$APP_NAME.icon.png"
STAGING="$ROOT/dist/staging"

MIN_MACOS="26.2"

APP_ONLY=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        --app) APP_ONLY=1 ;;
        --binary)
            if [ "$#" -lt 2 ] || [ -z "$2" ]; then
                echo "用法：--binary <可执行文件路径>" >&2
                exit 2
            fi
            BIN="$2"
            shift
            ;;
        *) echo "未知参数：$1（可用：--app、--binary <可执行文件路径>）" >&2; exit 2 ;;
    esac
    shift
done
[ -n "$OWL_APP_ONLY" ] && APP_ONLY=1

APP_VERSION=$(git -C "$ROOT" describe --tags --abbrev=0 2>/dev/null | sed 's/^v//')
[ -z "$APP_VERSION" ] && APP_VERSION="1.0"

ICON_SRC=""
for f in "$ROOT"/icon/*.png "$ROOT"/icon/*.PNG; do
    [ -f "$f" ] && { ICON_SRC="$f"; break; }
done

if [ -z "$ICON_SRC" ]; then
    echo "未找到应用图标：$ROOT/icon/*.png" >&2
    exit 1
fi

if [ ! -f "$BIN" ] || [ ! -x "$BIN" ]; then
    echo "找不到可执行文件 $BIN，请先构建：cmake --preset macos-release && cmake --build --preset macos-release" >&2
    exit 1
fi

cleanup() {
    rm -rf "$APP_STAGE"
    if [ ! -e "$APP" ] && [ -e "$APP_BACKUP" ]; then
        mv "$APP_BACKUP" "$APP"
    fi
    rm -rf "$APP_BACKUP" "$STAGING"
    rm -f "$DMG_STAGE" "$ZIP_STAGE" "$ICON_PNG"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

echo "==> 制作 .app bundle"
rm -rf "$APP_STAGE"
mkdir -p "$APP_STAGE/Contents/MacOS" "$APP_STAGE/Contents/Resources"
cp "$BIN" "$APP_STAGE/Contents/MacOS/owl_monitor"

MVK_SRC=$(otool -L "$BIN" | awk '/MoltenVK/ {print $1; exit}')
if [ -n "$MVK_SRC" ]; then
    echo "==> 打包 MoltenVK 动态库：$MVK_SRC"
    mkdir -p "$APP_STAGE/Contents/Frameworks"
    MVK_NAME=$(basename "$MVK_SRC")
    cp "$MVK_SRC" "$APP_STAGE/Contents/Frameworks/$MVK_NAME"
    install_name_tool -change "$MVK_SRC" "@executable_path/../Frameworks/$MVK_NAME" \
        "$APP_STAGE/Contents/MacOS/owl_monitor"
else
    echo "警告：未在二进制里找到 MoltenVK 依赖，包内不附带动态库" >&2
fi

cat > "$APP_STAGE/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
    <key>CFBundleExecutable</key><string>owl_monitor</string>
    <key>CFBundleIdentifier</key><string>com.owl.monitor</string>
    <key>CFBundleName</key><string>OwlMonitor</string>
    <key>CFBundleDisplayName</key><string>OwlMonitor</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleIconFile</key><string>AppIcon</string>
    <key>CFBundleShortVersionString</key><string>$APP_VERSION</string>
    <key>CFBundleVersion</key><string>$APP_VERSION</string>
    <key>LSMinimumSystemVersion</key><string>$MIN_MACOS</string>
    <key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST

echo "==> 生成应用图标 AppIcon.icns"
sips -z 512 512 "$ICON_SRC" --out "$ICON_PNG" >/dev/null
sips -s format icns "$ICON_PNG" --out "$APP_STAGE/Contents/Resources/AppIcon.icns" >/dev/null
if [ ! -s "$APP_STAGE/Contents/Resources/AppIcon.icns" ]; then
    echo "生成 AppIcon.icns 失败" >&2
    exit 1
fi

xattr -cr "$APP_STAGE" 2>/dev/null || true
if [ -n "$CODESIGN_IDENTITY" ]; then
    echo "==> codesign 签名：$CODESIGN_IDENTITY"
    codesign --force --options runtime --sign "$CODESIGN_IDENTITY" "$APP_STAGE"
else
    echo "==> codesign ad-hoc 签名"
    codesign --force --sign - "$APP_STAGE"
fi

xattr -d com.apple.FinderInfo "$APP_STAGE" 2>/dev/null || true
xattr -d "com.apple.fileprovider.fpfs#P" "$APP_STAGE" 2>/dev/null || true

echo "==> 清除 quarantine 属性"
xattr -d com.apple.quarantine "$APP_STAGE" 2>/dev/null || true

if [ -d "$APP_BACKUP" ]; then
    rm -rf "$APP_BACKUP"
fi
if [ -e "$APP" ]; then
    mv "$APP" "$APP_BACKUP"
fi
if ! mv "$APP_STAGE" "$APP"; then
    if [ -d "$APP_BACKUP" ]; then
        mv "$APP_BACKUP" "$APP"
    fi
    echo "无法安装新应用包；已尝试恢复原应用包" >&2
    exit 1
fi
rm -rf "$APP_BACKUP"

if [ -f "$ZIP" ]; then
    echo "==> 更新 $ZIP"
    rm -f "$ZIP_STAGE"
    (cd "$ROOT/dist" && ditto -c -k --sequesterRsrc --keepParent "$APP_NAME.app" ".${APP_NAME}.new.zip")
    mv "$ZIP_STAGE" "$ZIP"
fi

if [ -n "$APP_ONLY" ]; then
    echo "完成（已跳过 DMG）：$APP"
    exit 0
fi

echo "==> 生成 $DMG"
rm -f "$DMG_STAGE"
if [ -n "$OWL_USE_HDIUTIL" ] || ! command -v create-dmg >/dev/null 2>&1; then
    rm -rf "$STAGING"
    mkdir -p "$STAGING"
    cp -R "$APP" "$STAGING/"
    ln -s /Applications "$STAGING/Applications"
    hdiutil create -volname "$APP_NAME" -srcfolder "$STAGING" -ov -format UDZO "$DMG_STAGE" >/dev/null
    rm -rf "$STAGING"
else
    create-dmg \
        --volname "$APP_NAME" \
        --window-pos 200 120 --window-size 600 400 \
        --icon-size 100 \
        --app-drop-link 450 120 \
        --icon "$APP_NAME.app" 150 120 \
        "$DMG_STAGE" \
        "$APP" >/dev/null
fi

if ! hdiutil verify "$DMG_STAGE" >/dev/null; then
    echo "DMG 校验失败：$DMG_STAGE" >&2
    exit 1
fi
mv "$DMG_STAGE" "$DMG"

echo "完成：$DMG"
