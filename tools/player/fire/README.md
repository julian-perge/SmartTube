# Check timed video on the Fire TV Stick

This diagnostic runs on the AFTSSS with Fire OS build PS7718.5828N, API 28 and armeabi-v7a. It plays one generated silent video. Blood handles the keys and chooses when to release decoded pictures. The native host calls Android through the platform interfaces. The [ARM64 Blood diagnostic](../) remains available.

## Build a disposable APK

Use a clean checkout with Blood 0.0.28, JDK 21, Android platform 34, build tools 34.0.0 and NDK 29.0.14206865. Set ANDROID_HOME, JAVA_HOME and NDK to those directories. Use the host directory name under the NDK prebuilt directory for HOST. In a POSIX shell with CMake, Ninja, Clang, OpenSSL development files, curl, shasum, tar, zip, unzip and FFmpeg with libx264, start at the repository root.

```sh
set -eu
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/fire.XXXXXXXX")
D=$BUILD/src
mkdir -p "$D/common" "$D/assets" "$D/lib/armeabi-v7a"
cp -R common/blood "$D/common/"
cp -R tools/player/fire/app "$D/"
cp tools/player/workspace.blood tools/player/fire/*.c tools/player/fire/AndroidManifest.xml "$D/"
cd "$D"
export BLOOD_DB="$BUILD/db" BLOOD_JOBS=2 BLOOD_NO_VERDICT_CACHE=1 TZ=UTC
T=$NDK/toolchains/llvm/prebuilt/$HOST/bin
G=$NDK/sources/android/native_app_glue
A=$ANDROID_HOME/build-tools/34.0.0
curl -fsSL https://codeload.github.com/WebAssembly/wabt/tar.gz/refs/tags/1.0.37 -o wabt.tar.gz
echo '36aa73bacb91a33bdcebab0473ca1779ce608205a8ba20774ac67b5e753a575e  wabt.tar.gz' | shasum -a 256 -c -
tar -xzf wabt.tar.gz
cmake -G Ninja -S wabt-1.0.37 -B "$BUILD/wabt" -DBUILD_TESTS=OFF
cmake --build "$BUILD/wabt" -j2 --target wasm2c
W=wabt-1.0.37/wasm2c
blood --frozen check
blood --frozen lint
blood --frozen test --engine vm
(cd app && PATH="$T:$PATH" BLOOD_CC="$T/clang" BLOOD_WASM_LD="$T/wasm-ld" BLOOD_CPU=-mno-simd128 blood --frozen build --release --emit cdylib --target wasm32-unknown-unknown -o ../media.wasm)
"$BUILD/wabt/wasm2c" -n media media.wasm -o module.c
"$T/clang" --target=armv7a-linux-androideabi28 -mfpu=vfpv3-d16 '-DABI="armeabi-v7a"' -O2 -fPIC -shared -Wl,-z,defs,-soname,libseek.so -ffp-contract=off -DWASM_RT_USE_MMAP=0 -I"$W" -I"$G" activity.c module.c glue.c "$W/wasm-rt-impl.c" "$W/wasm-rt-mem-impl.c" -landroid -llog -lm -o lib/armeabi-v7a/libseek.so
```

The app links a Wasm module, so run its tests in the VM. Package only the translated ARM library. Keep the same clip for both players. Record its digest because encoder versions can change the bytes.

```sh
ffmpeg -hide_banner -loglevel error -f lavfi -i testsrc2=size=320x180:rate=10 -t 100 -an -c:v libx264 -threads 2 -preset ultrafast -crf 30 -movflags +faststart assets/silent100seconds.mp4
ffprobe -v error -show_entries stream=codec_name,duration,nb_frames assets/silent100seconds.mp4
"$A/aapt2" link -I "$ANDROID_HOME/platforms/android-34/android.jar" --manifest AndroidManifest.xml -o base.apk
touch -t 200001010000 assets/silent100seconds.mp4 lib/armeabi-v7a/libseek.so
zip -X base.apk lib/armeabi-v7a/libseek.so
zip -0 -X base.apk assets/silent100seconds.mp4
"$A/zipalign" 4 base.apk aligned.apk
"$JAVA_HOME/bin/keytool" -genkeypair -alias probe -keystore diagnostic.p12 -storepass disposable -keyalg RSA -keysize 2048 -validity 2 -dname CN=Disposable
"$A/apksigner" sign --ks diagnostic.p12 --ks-pass pass:disposable --min-sdk-version 28 --v1-signing-enabled true --out seek.apk aligned.apk
"$A/apksigner" verify --verbose --min-sdk-version 28 --max-sdk-version 28 seek.apk
"$A/zipalign" -c 4 seek.apk
"$A/aapt2" dump badging seek.apk
unzip -lv seek.apk
unzip -Z1 seek.apk | LC_ALL=C sort > actual
printf '%s\n' AndroidManifest.xml META-INF/MANIFEST.MF META-INF/PROBE.RSA META-INF/PROBE.SF assets/silent100seconds.mp4 lib/armeabi-v7a/libseek.so resources.arsc | cmp - actual
unzip -p seek.apk assets/silent100seconds.mp4 | cmp - assets/silent100seconds.mp4
unzip -p seek.apk lib/armeabi-v7a/libseek.so | cmp - lib/armeabi-v7a/libseek.so
shasum -a 256 media.wasm assets/silent100seconds.mp4 lib/armeabi-v7a/libseek.so aligned.apk seek.apk
```

Require one stored 100-second H.264 clip with 1,000 frames, a minimum SDK of 28 and the platform NativeActivity. Never reuse the disposable key for distribution.

## Check the installed player

Check the model, build, API and ABI before starting. Use a dedicated device session. If `pm list packages -u local.blood.pts28` finds an existing package, leave it alone. Otherwise install seek.apk, pull the path reported by `pm path local.blood.pts28` and compare its digest with the signed file. Capture Media28 logcat output from before launch through close. Start `local.blood.pts28/android.app.NativeActivity`. Keep captures private.

1. Require one process, ptr=4, all 24 replay cases passing, planted30001=0, planted16666668=0 and replay verdict=1. Reject trial_failed, exceptions, blank video and unexpected stalls.
2. While pictures advance, press Center and then 3. Require two duration reads of 100000 ms, a 30000 ms request and one notification with restore_live_edge=false. Only the down event for key code 10 is consumed. Check that the first visible output has PTS 30000000 us. Save the paused frame, press Home, return to the activity and compare the restored image.
3. Resume with Center. Press 3 again and require the same seek followed by advancing video. Press Right then 3. Neither edge should be consumed and no duration read or request should occur. Press Left to enable seeking again.
4. Press Home during playback and return. Match the saved and restored position and first visible PTS. Reject a new process or a second replay. Follow playback to EOS. Empty EOS buffers must stay hidden. Center after EOS must report `toggle eos ok=0`.
5. At EOS, press Home and return twice. On each return require saved and restored position 99900 ms, first visible PTS 99900000 us, and `restored paused`. Check the final image and press Center. Require `toggle eos ok=0` with no consumed Center event or playback restart. If Home arrives after EOS while the final timestamp is still in the future, require the same final PTS on return. Press 3 with number seeking enabled, require the exact 30000000 us picture to hold, then press Center and require playback to advance. Exit and require `closed broken=0`.
6. Check each visible dispatch against its requested timestamp. Fail above 16666667 ns late. To compare presentation separately, collect overlapping `dumpsys SurfaceFlinger --latency` samples for the restored SurfaceView throughout uninterrupted playback. Join by request timestamp, reject missing or conflicting receipts and report both early and late extremes. The dispatch time alone cannot prove presentation.

Remove only the diagnostic installed for this test. This check does not cover audio, adaptive streams, process death or the full app.
