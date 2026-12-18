#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
tools=${PAD_TOOLS:-/tmp/pad-sdk/android-13}
jar=${PAD_ANDROID_JAR:-/tmp/pad-sdk/platform/android-13/android.jar}
work=$(mktemp -d)
mkdir "$work/classes"
javac --release 8 -encoding UTF-8 -cp "$jar" -d "$work/classes" android/Main.java
"$tools/d8" --min-api 26 --lib "$jar" --output "$work" "$work"/classes/vn/thanh/pad/*.class
"$tools/aapt" package -f -M android/AndroidManifest.xml -I "$jar" -A app -F "$work/base.apk"
(cd "$work" && "$tools/aapt" add base.apk classes.dex)
"$tools/zipalign" -f 4 "$work/base.apk" "$work/aligned.apk"
key=firmware/.keys/debug.jks
if [ ! -e "$key" ]; then
 keytool -genkeypair -alias androiddebugkey -keyalg RSA -keystore "$key" -storepass android -keypass android -validity 3650 -dname "CN=ThanhPad Debug"
fi
"$tools/apksigner" sign --ks "$key" --ks-pass pass:android --out release/ThanhPad.apk "$work/aligned.apk"
"$tools/apksigner" verify --verbose release/ThanhPad.apk
