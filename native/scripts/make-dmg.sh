#!/bin/bash
set -euo pipefail
# Crea el instalador DMG de Nostalgic: ventana "arrastrar a Aplicaciones", fondo propio e icono de volumen.
# Uso: make-dmg.sh /ruta/RetroDAC.app /ruta/absoluta/Nostalgic-0.11.dmg
app="${1:?Ruta a la .app compilada}"
dmg="${2:?Ruta absoluta del DMG de salida}"
here="$(cd "$(dirname "$0")/.." && pwd)"
product="Nostalgic"
volname="$product"
staging=$(mktemp -d /private/tmp/nostalgic-dmg.XXXXXX)
rw="$staging/rw.dmg"
trap 'hdiutil detach "/Volumes/$volname" -quiet 2>/dev/null || true; rm -rf "$staging"' EXIT

# La app se publica como Nostalgic.app; al cambiar Info.plist hay que volver a firmar.
mkdir -p "$staging/src/.background"
ditto --noextattr --norsrc "$app" "$staging/src/$product.app"
plist="$staging/src/$product.app/Contents/Info.plist"
/usr/libexec/PlistBuddy -c "Set :CFBundleName $product" "$plist"
/usr/libexec/PlistBuddy -c "Delete :CFBundleDisplayName" "$plist" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :CFBundleDisplayName string $product" "$plist"
codesign --force --deep --sign - "$staging/src/$product.app"
codesign --verify --deep --strict "$staging/src/$product.app"

ln -s /Applications "$staging/src/Aplicaciones"
cp "$here/assets/dmg/background.tiff" "$staging/src/.background/background.tiff"

hdiutil detach "/Volumes/$volname" -quiet 2>/dev/null || true
hdiutil create -quiet -srcfolder "$staging/src" -volname "$volname" -fs HFS+ -format UDRW -ov "$rw"
hdiutil attach -quiet -readwrite -noverify -noautoopen "$rw"

osascript <<APPLESCRIPT
tell application "Finder"
  tell disk "$volname"
    open
    set current view of container window to icon view
    set toolbar visible of container window to false
    set statusbar visible of container window to false
    set the bounds of container window to {200, 120, 860, 560}
    set opts to the icon view options of container window
    set arrangement of opts to not arranged
    set icon size of opts to 128
    set text size of opts to 13
    set background picture of opts to file ".background:background.tiff"
    set position of item "$product.app" of container window to {165, 215}
    set position of item "Aplicaciones" of container window to {495, 215}
    update without registering applications
    delay 1
    close
  end tell
end tell
APPLESCRIPT

# El icono de volumen se copia después de que Finder escribe la vista.
cp "$here/assets/RetroDAC.icns" "/Volumes/$volname/.VolumeIcon.icns"
SetFile -a V "/Volumes/$volname/.VolumeIcon.icns"
SetFile -a C "/Volumes/$volname"
sync
hdiutil detach "/Volumes/$volname" -quiet
rm -f "$dmg"
hdiutil convert -quiet "$rw" -format UDZO -imagekey zlib-level=9 -o "$dmg"
hdiutil verify -quiet "$dmg"
echo "DMG listo: $dmg"
