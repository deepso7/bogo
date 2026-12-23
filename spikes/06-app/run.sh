#!/bin/sh
# Packs the two libraries into a signed APK, installs it and prints what it logged.
# usage: run.sh WORKDIR, holding libbogo.so and libguest.so
set -eu
here=$(cd "$(dirname "$0")" && pwd)
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
bt=$sdk/build-tools/37.0.0
cd "$1"
"$bt/aapt2" link --manifest "$here/AndroidManifest.xml" -I "$sdk/platforms/android-37.0/android.jar" -o base.apk
python3 -c 'import zipfile
z = zipfile.ZipFile("base.apk", "a")
for n in ("libbogo.so", "libguest.so"): z.write(n, "lib/arm64-v8a/" + n)'
"$bt/zipalign" -f -P 16 4 base.apk spike.apk
[ -f k.jks ] || keytool -genkeypair -keystore k.jks -storepass android -alias a -dname CN=spike -keyalg RSA -validity 1000 2>/dev/null
"$bt/apksigner" sign --ks k.jks --ks-pass pass:android spike.apk
adb install -r spike.apk
adb logcat -c
adb shell am start -W -n dev.bogo.spike/android.app.NativeActivity
sleep 3
adb logcat -d -s bogo:V AndroidRuntime:E
