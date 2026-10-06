#!/bin/bash
set -euo pipefail
# Always deploy the freshly built executable before signing or zipping.
build_app="${1:?Path to built RetroDAC.app}"
archive="${2:?Absolute path to output ZIP}"
staging=$(mktemp -d /private/tmp/retrodac-package.XXXXXX)
trap 'rm -rf "$staging"' EXIT
ditto --noextattr --norsrc "$build_app" "$staging/RetroDAC.app"
/opt/homebrew/opt/qtbase/bin/macdeployqt "$staging/RetroDAC.app" -libpath=/opt/homebrew/opt/qtsvg/lib -libpath=/opt/homebrew/opt/qtdeclarative/lib -libpath=/opt/homebrew/opt/taglib/lib
codesign --force --deep --sign - "$staging/RetroDAC.app"
codesign --verify --deep --strict "$staging/RetroDAC.app"
ditto -c -k --sequesterRsrc --keepParent "$staging/RetroDAC.app" "$archive"
