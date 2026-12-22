#!/bin/bash
# Builds the Android app without Gradle -> out/RR64-Editor.apk
# Needs a JDK, and an Android SDK with build-tools 35, platform 34 and NDK r27.
#   ANDROID_SDK_ROOT=/path/to/sdk ./build_android.sh ["arm64-v8a armeabi-v7a x86_64"]
set -euo pipefail
cd "$(dirname "$0")"; SDK="${ANDROID_SDK_ROOT:?Set ANDROID_SDK_ROOT to your Android SDK folder}"; ABIS="${1:-arm64-v8a armeabi-v7a x86_64}"
BT=$(ls -d "$SDK"/build-tools/* | tail -1); JAR="$SDK/platforms/android-34/android.jar"; NDK=$(ls -d "$SDK"/ndk/* | tail -1); LL="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
W=out/android; mkdir -p $W/{gen,classes,dex}; rm -rf $W/stage; IM=third_party/imgui
F="-O2 -fPIC -fvisibility=hidden -ffunction-sections -fdata-sections -I$IM -I$IM/backends -DIMGUI_IMPL_OPENGL_ES3 -DIMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS -Wno-misleading-indentation"
SRC="src/core.cpp src/app.cpp src/gfx_es.cpp src/main_android.cpp $IM/imgui.cpp $IM/imgui_draw.cpp $IM/imgui_tables.cpp $IM/imgui_widgets.cpp $IM/backends/imgui_impl_opengl3.cpp third_party/miniz.c"
for A in $ABIS; do
  case $A in arm64-v8a) T=aarch64-linux-android26;; armeabi-v7a) T=armv7a-linux-androideabi26;; x86_64) T=x86_64-linux-android26;; esac
  O=$W/obj-$A; mkdir -p $O $W/stage/lib/$A
  for f in $SRC; do o=$O/$(basename "${f%.*}").o; [ $o -nt $f ] && [ $o -nt src/app.h ] && [ $o -nt src/core.h ] && [ $o -nt src/gfx.h ] && continue; [ "${f##*.}" = c ] && echo "$LL/clang --target=$T $F -w -c $f -o $o" || echo "$LL/clang++ --target=$T -std=c++17 $F -c $f -o $o"; done | xargs -r -P"$(nproc)" -I{} sh -c '{}'
  "$LL/clang++" --target=$T -shared -static-libstdc++ -Wl,--gc-sections,--no-undefined,-z,max-page-size=16384 -o $W/stage/lib/$A/librr64editor.so $O/*.o -lGLESv3 -llog -landroid; "$LL/llvm-strip" $W/stage/lib/$A/librr64editor.so
done
"$BT/aapt2" compile --dir android/res -o $W/res.zip
"$BT/aapt2" link -I "$JAR" --manifest android/AndroidManifest.xml -o $W/app.apk --java $W/gen $W/res.zip --auto-add-overlay
find android/src $W/gen -name '*.java' > $W/src.txt; javac -nowarn --release 11 -cp "$JAR" -d $W/classes @$W/src.txt 2> $W/javac.log || { cat $W/javac.log; exit 1; }
"$BT/d8" --release --min-api 26 --lib "$JAR" --output $W/dex $(find $W/classes -name '*.class'); cp $W/dex/classes.dex $W/stage/
(cd $W/stage && zip -q ../app.apk classes.dex && zip -q -0 -r ../app.apk lib); "$BT/zipalign" -f -P 16 4 $W/app.apk $W/aligned.apk
# Your signing key, made on the first build. Keep it: updates only install over an app signed with the same key.
KS="${RR64_KEYSTORE:-release.keystore}"; PW="${RR64_KEYPASS:-rr64editor}"
[ -f "$KS" ] || keytool -genkeypair -keystore "$KS" -storepass "$PW" -keypass "$PW" -alias rr64 -dname "CN=Muyrec" -keyalg RSA -keysize 2048 -validity 10000 2>/dev/null
"$BT/apksigner" sign --ks "$KS" --ks-pass "pass:$PW" --out out/RR64-Editor.apk $W/aligned.apk && "$BT/apksigner" verify out/RR64-Editor.apk && ls -l out/RR64-Editor.apk
