#!/bin/bash
set -euo pipefail
# Empaqueta RetroDAC NeoDAC: despliega Qt, renombra el bundle, firma ad hoc y genera el ZIP.
# Uso: package-release.sh <version> <ruta/al/build/RetroDAC.app> <ruta/absoluta/salida.zip>
version="${1:?Versión, p ej 0.14}"
build_app="${2:?Ruta a RetroDAC.app compilada}"
archive="${3:?Ruta absoluta del ZIP de salida}"
qt_prefix="$(brew --prefix)"
staging=$(mktemp -d /private/tmp/retrodac-release.XXXXXX)
trap 'rm -rf "$staging"' EXIT
app_name="RetroDAC NeoDAC ${version}.app"
ditto --noextattr --norsrc "$build_app" "$staging/$app_name"
"$qt_prefix/opt/qtbase/bin/macdeployqt" "$staging/$app_name" \
  -libpath="$qt_prefix/opt/qtsvg/lib" \
  -libpath="$qt_prefix/opt/qtdeclarative/lib" \
  -libpath="$qt_prefix/opt/qtmultimedia/lib" \
  -libpath="$qt_prefix/opt/taglib/lib"
codesign --force --deep --sign - "$staging/$app_name"
codesign --verify --deep --strict "$staging/$app_name"
rm -f "$archive"
ditto -c -k --sequesterRsrc --keepParent "$staging/$app_name" "$archive"
echo "ZIP listo: $archive"
