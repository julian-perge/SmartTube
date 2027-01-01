---
name: verify-smarttube
description: Verify SmartTube F-Droid debug launch and D-pad Right or standalone diagnostic number seeking on a dedicated Android TV emulator. Replay private captures offline.
---

# Verify SmartTube on Android TV

## Build the driver

Use Blood 0.0.29 and a POSIX shell. Set RUN to an absolute path for a new private evidence directory outside Git. From the repository root run the following commands.

```sh
mkdir -m 700 "$RUN"
cd tools/tv
blood pkg fetch
blood check && blood lint && BLOOD_NO_VERDICT_CACHE=1 blood test && blood build -o "$RUN/tv"
```

## Launch

Use a disposable, signed-out Android TV AVD with API 34, arm64-v8a and leanback_only. Choose one check per guest.

- For Browse, use 1920x1080 at 320 dpi with the original ARM64 stfdroidDebug APK installed and Browse ready without onboarding.
- For playback, use a fresh 1280x720 guest at 213 dpi. Build the [standalone player](../../../tools/player/README.md#build-a-disposable-apk) with its 100-second testsrc2 clip and set APK to the resulting seek.apk.

Keep the APK and AVD outside Git. Set ANDROID_HOME and ANDROID_AVD_HOME to their SDK and AVD directories, APK to the trusted file, AVD to the reserved name and PORT to a free even emulator console port. Do not reuse a running emulator. Reserve the AVD and both ports exclusively through cleanup. Stop if either port has a listener.

```sh
ADB="$ANDROID_HOME/platform-tools/adb"
SERIAL="emulator-$PORT"
SHA=$(shasum -a 256 "$APK" | cut -d' ' -f1)
if lsof -nP -iTCP:"$PORT" -iTCP:"$((PORT+1))" -sTCP:LISTEN; then
    echo "Emulator port occupied" >&2
    exit 1
fi
```

Start only the reserved AVD.

```sh
"$ANDROID_HOME/emulator/emulator" -avd "$AVD" -no-window -no-snapshot -no-audio -no-boot-anim -gpu swiftshader_indirect -port "$PORT" -memory 2048 -cores 2 -no-metrics >"$RUN/avd.log" 2>&1 &
OWNER=$!
```

## Doctor

Check both loopback listeners belong to OWNER and inspect its command before any device commands. Require the reserved serial and AVD, then wait for boot to return 1. Stop on any mismatch. Never use implicit ADB selection.

```sh
lsof -nP -iTCP:"$PORT" -iTCP:"$((PORT+1))" -sTCP:LISTEN
ps -p "$OWNER" -o command
"$ADB" -s "$SERIAL" wait-for-device
"$ADB" -s "$SERIAL" get-serialno
"$ADB" -s "$SERIAL" emu avd name
"$ADB" -s "$SERIAL" shell getprop sys.boot_completed
```

## Drive Browse

The driver checks the profile, Leanback launcher and installed APK hash before force-stopping SmartTube and starting SplashActivity. It waits three seconds, checks Browse and samples memory and frame stats. It verifies focus on the first card before sending one DPAD_RIGHT. The second card must gain focus while Browse stays in the foreground.

```sh
"$RUN/tv" capture "$RUN/trial" "$SERIAL" "$AVD" "$SHA" "$ADB"
"$RUN/tv" replay "$RUN/trial" "$SERIAL" "$AVD" "$SHA"
```

Replay works offline with the same expected identity and hash. Require exit 0 and identical output. A capture needs a fresh directory. A wrong hash or profile must fail before launch. Prove stale focus fails with exit 1 on a copy.

```sh
cp -R "$RUN/trial" "$RUN/stale"
cp "$RUN/stale/before.xml" "$RUN/stale/after.xml"
"$RUN/tv" replay "$RUN/stale" "$SERIAL" "$AVD" "$SHA"
```

## Browse evidence and limits

Keep the whole trial private, including failed attempts. Inspect launch, window, ready, final, input, before.xml and after.xml. Require COLD Browse and exactly one focused app FrameLayout moving from index 0 at [92,281][533,742] to index 1 at [523,281][964,742]. A different layout fails this reference check. Raw UI data can contain private text.

Report TotalTime and WaitTime in ms, PSS and RSS in KiB, and process gfxinfo janky/rendered counts and p50/p95 in ms. Each run starts a new process and retains app data and caches. For a comparison, alternate at least five runs per build with fresh trial directories. Use identical inputs and report failures, distributions and every difference.

This check covers launch and focus. Verify pixels, playback, hardware behavior and performance separately. For number seeking, use the same 100-second clip with seeking enabled in both players. Observe consumption of key 3, the 30,000 ms request, actual position and advancing frames.

## Drive diagnostic playback

Repeat Doctor immediately before installation. Require the exact AVD name, API 34, arm64-v8a, leanback_only, physical size 1280x720 and density 213 with no overrides. Stop on a mismatch.

```sh
"$ADB" -s "$SERIAL" shell getprop ro.boot.qemu.avd_name
"$ADB" -s "$SERIAL" shell getprop ro.build.version.sdk
"$ADB" -s "$SERIAL" shell getprop ro.product.cpu.abi
"$ADB" -s "$SERIAL" shell pm list features | grep -x feature:android.software.leanback_only
"$ADB" -s "$SERIAL" shell wm size
"$ADB" -s "$SERIAL" shell wm density
```

Install only on the verified guest. Capture once, then proceed to Cleanup.

```sh
"$ADB" -s "$SERIAL" install "$APK" &&
"$RUN/tv" capture-player "$RUN/player" "$SERIAL" "$AVD" "$SHA" "$ADB" >"$RUN/live"
```

The driver verifies the target, launcher and installed hash before cold launch. It reads only MediaProbe logs from the new PID. It requires a playing position from 1000 through 9999 ms before KEYCODE_3. Check ready, sought and progress for two reads of 100000, one successful 30000 ms seek, notification, feedback submission, handled request and key down/up results 1/0. The first position after input must be 30000 through 30999 ms. Require at least 1000 ms more progress between the two post-seek samples.

Keep before.b64, after.b64 and later.b64 private. Each holds one base64 PNG. One Android shell command captures the frame and reads the player log before sending the image to the host. A failed screenshot or log command fails the capture.

The driver reads the testsrc2 counter at 10 frames per second. The first frame must be 10 through 99. The next must be at least 300 and the last must advance by at least ten frames. Allow up to one second between the visible counter and the following position sample. Save any failed pair and its log. Each pair must also differ in the counter and moving pattern above the toast. Verify the toast visually.

The moving stripe can cover a sample. Each color bar must match at least five of eight points. The counter reader uses the first eight rows of each digit in the 320x180 source, scaled four times on this TV profile. It averages the four center pixels of each source cell and requires an exact digit. The raw key times must fall between launch and dispatch.

Inspect the toast in `after.png`. To check the ten digit masks in `tools/tv/playback.blood`, read the rightmost digit on frames 300 through 309 of the same silent clip. Each output line represents one digit, starting at zero.

```sh
openssl base64 -d -A -in "$RUN/player/after.b64" -out "$RUN/after.png"
unzip -p "$APK" assets/silent100seconds.mp4 >"$RUN/clip.mp4"
ffmpeg -loglevel error -ss 30 -i "$RUN/clip.mp4" -frames:v 10 -vf 'crop=8:8:92:22,format=gray,lut=y=if(gte(val\,100)\,255\,0),format=monob' -f rawvideo - | xxd -p -c8
```

A `trial_failed` event ends the trial. Save the failure before a new cold launch. Production playback, hardware decoding, audio, streams and other targets need separate checks.

## Cleanup

After success or failure, repeat the ownership and name checks. Stop only your own instance. Confirm the process exited and replay again from the retained directory after a successful capture.

```sh
"$ADB" -s "$SERIAL" emu kill
wait "$OWNER"
```

After shutdown, replay the chosen check. For Browse run

```sh
"$RUN/tv" replay "$RUN/trial" "$SERIAL" "$AVD" "$SHA"
```

For playback require identical output and exit 0. The final command plants a stale frame on a private copy and must exit 1.

```sh
"$RUN/tv" replay-player "$RUN/player" "$SERIAL" "$AVD" "$SHA" >"$RUN/offline"
cmp "$RUN/live" "$RUN/offline"
cp -R "$RUN/player" "$RUN/stale-player"
cp "$RUN/stale-player/after.b64" "$RUN/stale-player/later.b64"
"$RUN/tv" replay-player "$RUN/stale-player" "$SERIAL" "$AVD" "$SHA"
```
