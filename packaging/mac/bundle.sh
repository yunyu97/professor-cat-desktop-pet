#!/bin/bash
# Wraps the programs in dist/ into Mac apps:  python3 build.py && bash packaging/mac/bundle.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
VERSION=$(cat VERSION)
bundle() {  # program  shown-name  identifier  icon.png
  local app="dist/$1.app" set; set="$(mktemp -d)/icon.iconset"
  rm -rf "$app"; mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$set"
  cp "dist/$1/$1" "$app/Contents/MacOS/"
  for s in 16 32 128 256 512; do
    sips -z $s $s "$4" --out "$set/icon_${s}x$s.png" >/dev/null
    sips -z $((s * 2)) $((s * 2)) "$4" --out "$set/icon_${s}x$s@2x.png" >/dev/null
  done
  iconutil -c icns "$set" -o "$app/Contents/Resources/icon.icns"
  cat > "$app/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleExecutable</key><string>$1</string>
  <key>CFBundleName</key><string>$2</string>
  <key>CFBundleDisplayName</key><string>$2</string>
  <key>CFBundleIdentifier</key><string>$3</string>
  <key>CFBundleIconFile</key><string>icon</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$VERSION</string>
  <key>CFBundleVersion</key><string>$VERSION</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSAppTransportSecurity</key><dict><key>NSAllowsArbitraryLoadsInWebContent</key><true/></dict>
</dict></plist>
EOF
  codesign --force --sign - "$app"
}
bundle ProfessorCatLife "Professor Cat" io.github.yunyu97.professor-cat.life packaging/linux/professor-cat-life.png
bundle ProfessorCatStudy "Professor Cat Study" io.github.yunyu97.professor-cat.study packaging/linux/professor-cat-study.png
