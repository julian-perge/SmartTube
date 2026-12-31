# Check number seeking on Android TV

This standalone NativeActivity plays one silent 100-second test pattern with Android MediaPlayer. Blood handles input, calls the [shared number-key handler](../../common/blood/) and formats the toast. The host patch returns the digit result to Android. The JNI bridge owns the surface and platform calls.

The [Blood Android target](https://github.com/anomalyco/blood/blob/v0.0.28/docs/targets.md) requires ARM64 and API 28 or later. This diagnostic has a separate package ID and no network permissions. It leaves every SmartTube variant unchanged.

## Build a disposable APK

Use Blood 0.0.28, JDK 21, Android SDK platform 34, build tools 34.0.0, NDK 29.0.14206865, Git, tar, zip, unzip, shasum and FFmpeg with libx264. Set JAVA_HOME, ANDROID_HOME and ANDROID_NDK_HOME. Run in a POSIX shell from the repository root. Keep the shell open for the device checks.

```sh
set -e
ROOT=$PWD
D=$(mktemp -d)
export BLOOD_JOBS=2 BLOOD_NO_VERDICT_CACHE=1
mkdir -p "$D/common" "$D/assets" "$D/lib/arm64-v8a"
cp -R common/blood "$D/common/"
cp -R tools/player/app tools/player/AndroidManifest.xml tools/player/package.lock tools/player/workspace.blood "$D/"
cd "$D"
git clone --depth 1 --branch v0.0.28 --no-checkout https://github.com/anomalyco/blood.git blood-src
test "$(git -C blood-src rev-parse HEAD)" = c3b7430d145ebedb7248e0b92a86780d14c8c211
git -C blood-src archive HEAD pkg/ui/android/host pkg/ui/android/AndroidApp.h pkg/ui/ui_host_abi.h pkg/ui/ui_host_abi_gen.h pkg/ui/ui_clips.h pkg/ui/ui_icons.h pkg/ui/ui_ime.h pkg/ui/mac/ui_types.h | tar -xf - --strip-components 2 -C app
git -C app apply native_activity.c.diff
blood pkg fetch
cmp package.lock "$ROOT/tools/player/package.lock"
blood --frozen check
blood --frozen lint
blood --frozen test --engine vm
blood --frozen build tvprobe.main --emit cdylib --target android-arm64 -o lib/arm64-v8a/libapp.so
ffmpeg -hide_banner -loglevel error -f lavfi -i testsrc2=size=320x180:rate=10 -t 100 -an -c:v libx264 -threads 2 -preset ultrafast -crf 30 -movflags +faststart assets/silent100seconds.mp4
ffprobe -v error -show_entries stream=codec_name,duration,nb_frames assets/silent100seconds.mp4
T=$ANDROID_HOME/build-tools/34.0.0
"$T/aapt2" link -I "$ANDROID_HOME/platforms/android-34/android.jar" --manifest AndroidManifest.xml -o base.apk
zip -0 base.apk assets/silent100seconds.mp4
zip base.apk lib/arm64-v8a/libapp.so
"$T/zipalign" -f 4 base.apk aligned.apk
"$JAVA_HOME/bin/keytool" -genkeypair -alias probe -keystore diagnostic.p12 -storepass disposable -keyalg RSA -keysize 2048 -validity 2 -dname CN=Disposable
"$T/apksigner" sign --ks diagnostic.p12 --ks-pass pass:disposable --out seek.apk aligned.apk
rm diagnostic.p12
"$T/apksigner" verify --verbose seek.apk
"$T/aapt2" dump badging seek.apk
unzip -lv seek.apk
unzip -p seek.apk assets/silent100seconds.mp4 | cmp - assets/silent100seconds.mp4
unzip -p seek.apk lib/arm64-v8a/libapp.so | cmp - lib/arm64-v8a/libapp.so
shasum -a 256 seek.apk
```

Expect one H.264 stream, 1000 frames and 100 seconds. Check for a stored MP4, only arm64-v8a/libapp.so under lib, no DEX or JAR and the platform NativeActivity. Use the disposable key only for this diagnostic.

## Exercise the installed player

For a repeatable seek check, use the [TV driver](../../.agents/skills/verify-smarttube/SKILL.md#drive-diagnostic-playback) with this APK. It records player events and three frames for offline replay. Use the manual steps below to inspect the toast, held keys and Home behavior.

Use a fresh, isolated Android TV API 34 ARM64 emulator. Follow the [ownership checks](../../.agents/skills/verify-smarttube/SKILL.md#doctor) before installing. Set AVD to the reserved name and SERIAL to its emulator serial. Keep captures private. Run the launch command again after Home.

```sh
case "$SERIAL" in emulator-[0-9]*) ;; *) exit 1 ;; esac
test -n "$AVD"
test "$(adb -s "$SERIAL" get-serialno)" = "$SERIAL"
adb -s "$SERIAL" emu avd name | tr -d '\r' | grep -Fx -- "$AVD"
test "$(adb -s "$SERIAL" shell getprop ro.build.version.sdk)" = 34
test "$(adb -s "$SERIAL" shell getprop ro.product.cpu.abi)" = arm64-v8a
adb -s "$SERIAL" shell pm list features | grep -Fx 'feature:android.software.leanback_only'
adb -s "$SERIAL" install seek.apk
base=$(adb -s "$SERIAL" shell pm path dev.local.seekprobe | cut -d: -f2)
test -n "$base"
test "$(adb -s "$SERIAL" shell sha256sum "$base" | cut -d' ' -f1)" = "$(shasum -a 256 seek.apk | cut -d' ' -f1)"
adb -s "$SERIAL" shell am start -W -a android.intent.action.MAIN -c android.intent.category.LEANBACK_LAUNCHER -n dev.local.seekprobe/android.app.NativeActivity
sleep 4
adb -s "$SERIAL" shell input keyevent KEYCODE_3
sleep 0.5
adb -s "$SERIAL" exec-out screencap -p >feedback.png
sleep 0.5
adb -s "$SERIAL" exec-out screencap -p >feedback2.png
sleep 2
adb -s "$SERIAL" exec-out screencap -p >advance.png
pid=$(adb -s "$SERIAL" shell pidof dev.local.seekprobe)
adb -s "$SERIAL" logcat -d --pid="$pid" MediaProbe:I MediaPlayer:E MediaPlayerNative:E '*:S'
```

Require `Status: ok` from each launch. A timeout can exit zero. Save every failed attempt. Reject a trial on a platform error, `trial_failed`, a missing toast, a black frame or a stalled counter during playback. A successful JNI call only records submission. Check later positions and frames.

1. Watch the frame count advance. Check for a 0:30 toast, two reads of 100000, one successful seekTo, one notification and one handled request for 30000 ms. Android should finish code 10 with result 1 on down and 0 on up.
2. Press Home and relaunch. Require the same PID. Match release_ms to restore_ms and the seekTo argument. Require duration 100000, playing=true and advancing positions and video frames.
3. Press Right then 3. Focus 1 disables seeking. Expect no availability check or request during dispatch.
4. Press Left then Center to pause at focus 0. Run `adb -s "$SERIAL" shell input keyevent --longpress KEYCODE_3`. Only the first down should seek. Repeat and up should finish with 0. After Home and relaunch require the same PID, duration 100000, playing=false and the same visible paused frame at 30000. Check a fresh digit press after return.
5. Press Right twice then 3. Focus 2 releases the player. Expect available=false without a duration read or request. Repeat the logcat command to inspect each case.

Focus is visible in logs only. Restoration covers the same process and activity. This probe does not test process death, live streams, audio, hardware decoding, other targets or the production player.

The player releases the fixture and stops accepting commands after an invalid sample. Save the trace before starting a new process. Use `adb -s "$SERIAL" shell am force-stop dev.local.seekprobe` on the verified guest to end a failed trial.

## Optional speed check

On the same verified guest, save the seek trace first. Start a new process with the boolean extra below. The activity reads it once. Omitting it or passing false on a fresh start keeps ordinary number seeking. The probe saves no preference.

```sh
adb -s "$SERIAL" shell am start -S -W -a android.intent.action.MAIN -c android.intent.category.LEANBACK_LAUNCHER -n dev.local.seekprobe/android.app.NativeActivity --ez speed_mapping true
sleep 4
pid=$(adb -s "$SERIAL" shell pidof dev.local.seekprobe)
adb -s "$SERIAL" shell input keyevent KEYCODE_3
sleep 3
adb -s "$SERIAL" shell input keyevent KEYCODE_1
sleep 3
adb -s "$SERIAL" shell input keyevent --longpress KEYCODE_3
sleep 4
adb -s "$SERIAL" logcat -d --pid="$pid" MediaProbe:I MediaPlayer:E MediaPlayerNative:E '*:S'
```

Apply the same launch, error, toast and frame checks above. Require `speed_mapping=true` and an initial `sample_rate=1`. Watch for 1.25x then 1.0x. With one repeat, held 3 requests 1.25x then 1.5x. Check each `reported` value against its target and later playing samples against the last change. Toast delivery can lag behind repeats. Require result 1 for mapped downs, repeats and matching ups. Ups must never write. Check that neither mapped digit seeks. Other digits keep the ordinary seek rules.

Press Center to pause, then 1 and 3. Require a stationary frame, playing=false and no speed change or toast. Resume with Center and check for advancing frames. Press Right twice to release the player, then 3 and 1. Require view=false and handled events without speed reads, writes, toasts or seeks. Repeat the logcat command after each case.

Only the short list is enabled. Player availability stands in for an active view. Paused and nonplaying players skip changes to avoid starting playback. A bad sample, invalid short-list rate, failed write or mismatched readback ends the trial. This check does not establish speed restoration or support for every rate on every device.

## Cleanup

After each run, [confirm ownership and shut down the disposable guest](../../.agents/skills/verify-smarttube/SKILL.md#cleanup). Compare the input clip hashes before comparing the two players. Encoder versions can change the output bytes.
