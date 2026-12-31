# Check number seeking on Android 4.2

This standalone NativeActivity uses MediaExtractor and MediaCodec on ARMv7 and x86. Blood calls the [shared number-key handler](../../../common/blood/), decides which outputs to show and compares requests at launch. The C host forwards input, owns the decoder and surface references and records events under Media17. This APK leaves all SmartTube variants unchanged.

## Build in a disposable directory

Use Blood 0.0.28, JDK 17, Android SDK platform 34, build tools 34.0.0, NDK 29.0.14206865 and [NDK r23c](https://github.com/android/ndk/wiki/Unsupported-Downloads#r23c). The newer NDK provides the Wasm tools and native app glue. The older compiler and sysroot support API 17. Set JAVA_HOME, ANDROID_HOME, NDK and LEGACY to their absolute roots, respectively. Set HOST to the NDK host directory name, such as darwin-x86_64 on macOS. Put the JDK on PATH.

Use a POSIX shell from the repository root with CMake, Ninja, Clang, OpenSSL development files (libssl-dev on Ubuntu), curl, tar, zip, unzip, shasum and FFmpeg 9.1 with libx264. Keep the shell open. The WABT 1.0.37 source tag reports 1.0.36 in CMake. Verify the archive digest.

```sh
set -e
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/pts.XXXXXXXX")
D=$BUILD/src
mkdir -p "$D/common" "$D/assets" "$D/lib/armeabi-v7a" "$D/lib/x86"
cp -R common/blood "$D/common/"
cp -R tools/player/portable/app "$D/"
cp tools/player/workspace.blood tools/player/portable/*.c tools/player/portable/AndroidManifest.xml "$D/"
cd "$D"
export BLOOD_DB="$BUILD/db" BLOOD_JOBS=2 BLOOD_NO_VERDICT_CACHE=1
T=$NDK/toolchains/llvm/prebuilt/$HOST/bin
C=$LEGACY/toolchains/llvm/prebuilt/$HOST/bin/clang
G=$NDK/sources/android/native_app_glue
A=$ANDROID_HOME/build-tools/34.0.0
curl -fsSL https://codeload.github.com/WebAssembly/wabt/tar.gz/refs/tags/1.0.37 -o wabt.tar.gz
echo '36aa73bacb91a33bdcebab0473ca1779ce608205a8ba20774ac67b5e753a575e  wabt.tar.gz' | shasum -a 256 -c -
tar -xzf wabt.tar.gz
WABT=wabt-1.0.37
WABT_BIN=$BUILD/wabt-build
cmake -G Ninja -S "$WABT" -B "$WABT_BIN" -DBUILD_TESTS=OFF
cmake --build "$WABT_BIN" -j2 --target wasm2c
W=$WABT/wasm2c
```

Run the workspace tests in the VM because the app passes a Wasm linker option. Build the app from its member directory. Only the translated native libraries go into the APK.

```sh
blood check
blood test --engine vm
blood lint
(cd app && PATH="$T:$PATH" BLOOD_CC="$T/clang" BLOOD_WASM_LD="$T/wasm-ld" BLOOD_CPU=-mno-simd128 blood build --release --emit cdylib --target wasm32-unknown-unknown -o ../media.wasm)
"$WABT_BIN/wasm2c" -n media media.wasm -o module.c
set -- -O2 -fPIC -shared -Wl,-z,defs,-soname,libseek.so -ffp-contract=off -DWASM_RT_USE_MMAP=0 -I"$W" -I"$G" activity.c module.c glue.c "$W/wasm-rt-impl.c" "$W/wasm-rt-mem-impl.c" -landroid -llog -lm
"$C" --target=armv7a-linux-androideabi17 -mfpu=vfpv3-d16 '-DABI="armeabi-v7a"' "$@" -o lib/armeabi-v7a/libseek.so
"$C" --target=i686-linux-android17 '-DABI="x86"' "$@" -o lib/x86/libseek.so
```

Generate the same silent clip as the [ARM64 diagnostic](../). Set UTC before linking because aapt2 uses the local time zone for ZIP timestamps. Use a fresh signing key for this build only.

```sh
ffmpeg -hide_banner -loglevel error -f lavfi -i testsrc2=size=320x180:rate=10 -t 100 -an -c:v libx264 -threads 2 -preset ultrafast -crf 30 -movflags +faststart assets/silent100seconds.mp4
ffprobe -v error -show_entries stream=codec_name,duration,nb_frames assets/silent100seconds.mp4
export TZ=UTC
"$A/aapt2" link -I "$ANDROID_HOME/platforms/android-34/android.jar" --manifest AndroidManifest.xml -o base.apk
unzip -p base.apk AndroidManifest.xml > linked.xml
unzip -p base.apk resources.arsc > linked.arsc
touch -t 200001010000 assets/silent100seconds.mp4 lib/*/libseek.so
zip -X base.apk lib/*/libseek.so
zip -0 -X base.apk assets/silent100seconds.mp4
"$A/zipalign" 4 base.apk aligned.apk
"$JAVA_HOME/bin/keytool" -genkeypair -alias probe -keystore diagnostic.p12 -storepass disposable -keyalg RSA -keysize 2048 -validity 2 -dname CN=Disposable
"$A/apksigner" sign --ks diagnostic.p12 --ks-pass pass:disposable --min-sdk-version 17 --v1-signing-enabled true --out seek.apk aligned.apk
rm diagnostic.p12
"$A/apksigner" verify --verbose --min-sdk-version 17 --max-sdk-version 17 seek.apk
"$A/apksigner" verify --verbose seek.apk
"$A/aapt2" dump badging seek.apk
unzip -lv seek.apk
unzip -Z1 seek.apk > entries
LC_ALL=C sort entries > actual
printf '%s\n' AndroidManifest.xml META-INF/MANIFEST.MF META-INF/PROBE.RSA META-INF/PROBE.SF \
  assets/silent100seconds.mp4 lib/armeabi-v7a/libseek.so lib/x86/libseek.so resources.arsc | cmp - actual
unzip -p seek.apk AndroidManifest.xml | cmp - linked.xml
unzip -p seek.apk resources.arsc | cmp - linked.arsc
unzip -p seek.apk assets/silent100seconds.mp4 | cmp - assets/silent100seconds.mp4
unzip -p seek.apk lib/armeabi-v7a/libseek.so | cmp - lib/armeabi-v7a/libseek.so
unzip -p seek.apk lib/x86/libseek.so | cmp - lib/x86/libseek.so
shasum -a 256 media.wasm assets/silent100seconds.mp4 lib/*/libseek.so aligned.apk seek.apk
```

Expect one 100-second H.264 stream with 1000 frames. Require API 17 signature verification, min SDK 17, target 34, the platform NativeActivity, one stored MP4 and exactly the two native libraries above. Reject DEX, JAR, Wasm or unexpected files. Keep the WABT source path relative because its runtime embeds the filename. Compare aligned.apk across builds with identical tools and inputs. Fresh keys change seek.apk.

## Read the trace

Use a fresh process on each isolated API 17 guest. Launch `local.blood.pts17/android.app.NativeActivity`. Read Media17 in logcat or the app's private trace file, which starts fresh at activity creation. Save it before starting another activity. Reject exceptions, `trial_failed`, unexpected failures, missing events and black or stalled playback. A successful buffer release alone does not prove visible output.

1. Require ptr=4, all 24 case lines with pass=1, planted30001=0 and replay verdict=1. This covers only synthetic requests. Playback starts with trial=pending. The order digits record duration reads (1), set (2), notification (3) and feedback (4). A signed request of -1 can still be handled.
2. Watch the counter advance. Press Center to pause, then 3. Require code 10, two reads of 100000 ms, a 30000 ms request, one notification with restore_live_edge=false and logged feedback 0:30. Only down is consumed.
3. Require applied=true, sync_us=25000000, 50 suppressed frames and first_us=30000000 with exact=true, planted_plus_frame=false and trial=exact_output. The handler can consume a key even if the platform seek fails. After input submission the diagnostic releases and recreates the decoder for each seek. Check that frame 300 stays visible until Center resumes playback. Repeat 3 while playing and require the same first output followed by advancing frames.
4. Press Right then 3. Require both edges unconsumed and no availability check, read or request. Press Left to re-enable. While playing, press Home and return to the same activity. Require one continuous trace with no second open or replay. Match the released and restored milliseconds and require the first rendered timestamp to equal that position in microseconds, followed by advancing frames.
5. Repeat Home while paused. Require `restored paused` and the same frame. If the window disappears during a seek, require the pending target on return.
6. Resume with Center and wait for `eos rendered=0` or `eos rendered=1`. An empty buffer can mark the end after the last picture. Press Center again. Require `toggle eos ok=0` and no further playback. This deliberate rejection is the only expected failed toggle.

The test covers one local video track and a 100 ms polling delay. It logs feedback without showing a toast. It does not measure display timing, hardware acceleration or performance, or cover audio, process death, end-of-stream recovery or production playback.
