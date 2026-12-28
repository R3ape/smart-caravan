#!/bin/bash
# Baut die App und legt sie als eigenes Release an: app-vX.Y.Z.
# Das Tag beginnt bewusst nicht mit "v", sonst liefe der Firmware-Workflow an.
# Aufruf in der eigenen Arbeitskopie, nachdem der Stand im oeffentlichen main liegt.
set -euo pipefail
cd "$(dirname "$0")"

# Ein neu erzeugter Schluessel ergaebe eine APK, die niemand aktualisieren kann.
[ -f debug.keystore ] || { echo "debug.keystore fehlt, kein Release." >&2; exit 1; }
./build.sh
VERSION=$(sed -n 's/^VERSION="\(.*\)"$/\1/p' build.sh)
gh release create "app-v$VERSION" "build/CaravanCockpit-$VERSION.apk" \
  --repo R3ape/smart-caravan --target main --latest=false \
  --title "Handy-App $VERSION (Android)" --notes-file ../RELEASE_NOTES.md
