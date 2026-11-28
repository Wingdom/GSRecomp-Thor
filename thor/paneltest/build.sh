#!/usr/bin/env bash
# Build and install the bottom-panel test app. No Gradle: aapt2 -> javac ->
# d8 -> zipalign -> apksigner, straight against the SDK.
#
# Proves a Presentation can own the AYN Thor's 1240x1080 bottom panel while
# another app runs on the 1920x1080 top screen. Verified on LineageOS 24
# (Android 17) with GSRecomp running on display 0.
set -euo pipefail
: "${ANDROID_HOME:=$HOME/android}"
BT="$ANDROID_HOME/build-tools/$(ls "$ANDROID_HOME/build-tools" | sort -V | tail -1)"
JAR="$ANDROID_HOME/platforms/$(ls "$ANDROID_HOME/platforms" | sort -V | tail -1)/android.jar"
cd "$(dirname "$0")"
rm -rf out; mkdir -p out/compiled out/classes
"$BT/aapt2" compile --dir res -o out/compiled/res.zip
"$BT/aapt2" link -o out/base.apk -I "$JAR" --manifest AndroidManifest.xml \
    out/compiled/res.zip --java out --min-sdk-version 29 --target-sdk-version 37
javac --release 17 -nowarn -classpath "$JAR" -d out/classes $(find java out -name '*.java')
"$BT/d8" --min-api 29 --lib "$JAR" --output out $(find out/classes -name '*.class')
(cd out && zip -q base.apk classes.dex)
"$BT/zipalign" -p -f 4 out/base.apk out/aligned.apk
"$BT/apksigner" sign --ks ~/.android/debug.keystore --ks-pass pass:android \
    --key-pass pass:android --ks-key-alias androiddebugkey \
    --out out/paneltest.apk out/aligned.apk
echo "built out/paneltest.apk"
[ "${1:-}" = --install ] && adb install -r out/paneltest.apk
