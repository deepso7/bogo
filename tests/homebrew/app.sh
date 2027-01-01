# Shared by run.sh and doom.sh, which source this after tests/common.sh: the app under a name of its own,
# so that a program of somebody else in the ordinary one is left alone.

# build_app PACKAGE LABEL: sets $app and $app_files, and builds $WORK/homebrew.apk.
build_app() {
    app=$1 app_files=/sdcard/Android/data/$1/files
    android_flags="--sysroot='$llvm/sysroot' -resource-dir='$(newest "$llvm/lib/clang")' --rtlib=compiler-rt --unwindlib=none"
    write_compiler cc-app "$android_flags -shared -Wl,--undefined=ANativeActivity_onCreate -landroid -laaudio -lmediandk"
    BLOOD_CC=$WORK/cc-app build android.main --target android-arm64 -o "$WORK/libbogo.so"
    sed "s/android:label=\"bogo\"/android:label=\"$2\"/" "$root/apps/android/AndroidManifest.xml" >"$WORK/AndroidManifest.xml"
    put_notices
    "$BUILD_TOOLS/aapt2" compile -o "$WORK/resources.zip" --dir "$root/apps/android/res"
    "$BUILD_TOOLS/aapt2" link "$WORK/resources.zip" --manifest "$WORK/AndroidManifest.xml" --rename-manifest-package "$app" -A "$WORK/assets" -I "$PLATFORM_JAR" -o "$WORK/base.apk"
    python3 -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1], "a").write(sys.argv[2], "lib/arm64-v8a/libbogo.so")' "$WORK/base.apk" "$WORK/libbogo.so"
    "$BUILD_TOOLS/zipalign" -f -P 16 4 "$WORK/base.apk" "$WORK/homebrew.apk"
    mkdir -p "$(dirname "$KEY")"
    [ -f "$KEY" ] || keytool -genkeypair -keystore "$KEY" -storepass android -alias bogo -dname CN=bogo -keyalg RSA -validity 10000 2>/dev/null
    "$BUILD_TOOLS/apksigner" sign --ks "$KEY" --ks-pass pass:android "$WORK/homebrew.apk"
    check_notices "$WORK/homebrew.apk"
}

# put_program NAME: gives the installed app a program from $folder, and leaves its saves alone.
put_program() {
    on_device=/data/local/tmp/$app
    "$ADB" shell "rm -rf $on_device && mkdir -p $on_device/rom"
    "$ADB" push "$WORK/homebrew-android/$1" "$on_device/pack" >/dev/null
    [ ! -e "$folder/nro/$1.romfs" ] || "$ADB" push "$folder/nro/$1.romfs" "$on_device/rom/romfs.bin" >/dev/null
    # The app makes its own folder when it starts. It may still have the last program in it.
    # The report goes, because the next start would warn that this one was cut off.
    "$ADB" shell "am start -W -n $app/android.app.NativeActivity >/dev/null; sleep 1; am force-stop $app
        cd $app_files && rm -rf pack rom report.txt && cp -r $on_device/* . && rm -rf $on_device && mkdir -p save"
}
