#!/bin/bash
# Baut CaravanCockpit.apk ohne Gradle: nur JDK und Android-SDK noetig.
set -euo pipefail
cd "$(dirname "$0")"

SDK="${ANDROID_HOME:-/opt/homebrew/share/android-commandlinetools}"
export JAVA_HOME="${JAVA_HOME:-/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home}"
export PATH="$JAVA_HOME/bin:$PATH"
TOOLS="$SDK/build-tools/35.0.0"
JAR="$SDK/platforms/android-35/android.jar"
[ -f "$JAR" ] && [ -x "$TOOLS/aapt2" ] || { echo "Android-SDK fehlt, siehe ../README.md" >&2; exit 1; }

VERSION="1.7.1"
rm -rf build && mkdir -p build/classes build/dex

"$TOOLS/aapt2" compile --dir res -o build/res.zip
# Die Werte der Demo teilen sich beide Apps.
mkdir -p build/assets
cp ../ios/CaravanCockpit/demo.json build/assets/
"$TOOLS/aapt2" link -A build/assets -I "$JAR" --manifest AndroidManifest.xml \
  --min-sdk-version 29 --target-sdk-version 35 \
  --version-code 11 --version-name "$VERSION" \
  --java build/gen -o build/unsigned.apk build/res.zip

javac --release 11 -classpath "$JAR" -d build/classes $(find src build/gen -name '*.java')
"$TOOLS/d8" --min-api 29 --lib "$JAR" --output build/dex $(find build/classes -name '*.class')
(cd build/dex && zip -q ../unsigned.apk classes.dex)
# Uebersetzungen, ebenfalls fuer beide Apps dieselbe Datei.
cp ../ios/CaravanCockpit/lang.json build/
(cd build && zip -q unsigned.apk lang.json)
"$TOOLS/zipalign" -f 4 build/unsigned.apk build/aligned.apk

# Ein gleichbleibender Schluessel, sonst laesst sich die App nicht aktualisieren.
if [ ! -f debug.keystore ]; then
  keytool -genkeypair -keystore debug.keystore -storepass android -keypass android \
    -alias cockpit -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Caravan Cockpit"
fi
"$TOOLS/apksigner" sign --ks debug.keystore --ks-pass pass:android \
  --out build/CaravanCockpit.apk build/aligned.apk

# Unter diesem Namen erkennt die App neue Fassungen in den Releases.
cp build/CaravanCockpit.apk "build/CaravanCockpit-$VERSION.apk"

echo "Fertig: $PWD/build/CaravanCockpit-$VERSION.apk"
