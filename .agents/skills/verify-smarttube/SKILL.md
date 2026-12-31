---
name: verify-smarttube
description: Verify SmartTube F-Droid debug cold launch and D-pad Right on a dedicated Android TV emulator, or replay a private Blood TV capture offline.
---

# Verify SmartTube on Android TV

## Build the driver

Use Blood 0.0.28 and a POSIX shell. Set RUN to an absolute path for a new private evidence directory outside Git. From the repository root run the following commands.

```sh
mkdir -m 700 "$RUN"
cd tools/tv
blood pkg fetch
blood check && blood lint && BLOOD_NO_VERDICT_CACHE=1 blood test && blood build -o "$RUN/tv"
```

## Launch

Live verification requires an existing disposable, signed-out Android TV AVD with the original ARM64 stfdroidDebug APK installed and Browse ready without onboarding. Use API 34, arm64-v8a, leanback_only, 1920x1080 and 320 dpi. Keep the reference APK and AVD outside Git. Set ANDROID_HOME and ANDROID_AVD_HOME to their SDK and AVD directories, APK to the trusted reference file, AVD to the reserved name and PORT to a free even emulator console port. Do not reuse a running emulator. Reserve the AVD and both ports exclusively through cleanup. Stop if either port has a listener.

```sh
ADB="$ANDROID_HOME/platform-tools/adb"
SERIAL="emulator-$PORT"
SHA=$(shasum -a 256 "$APK" | cut -d' ' -f1)
lsof -nP -iTCP:"$PORT" -iTCP:"$((PORT+1))" -sTCP:LISTEN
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
"$ADB" -s "$SERIAL" get-serialno
"$ADB" -s "$SERIAL" emu avd name
"$ADB" -s "$SERIAL" shell getprop sys.boot_completed
```

## Drive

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

## Evidence and limits

Keep the whole trial private, including failed attempts. Inspect launch, window, ready, final, input, before.xml and after.xml. Require COLD Browse and exactly one focused app FrameLayout moving from index 0 at [92,281][533,742] to index 1 at [523,281][964,742]. A different layout fails this reference check. Raw UI data can contain private text.

Report TotalTime and WaitTime in ms, PSS and RSS in KiB, and process gfxinfo janky/rendered counts and p50/p95 in ms. Each run starts a new process and retains app data and caches. For a comparison, alternate at least five runs per build with fresh trial directories. Use identical inputs and report failures, distributions and every difference.

This check covers launch and focus. Verify pixels, playback, hardware behavior and performance separately. For number seeking, use the same 100-second clip with seeking enabled in both players. Observe consumption of key 3, the 30,000 ms request, actual position and advancing frames.

## Cleanup

After success or failure, repeat the ownership and name checks. Stop only your own instance. Confirm the process exited and replay again from the retained directory after a successful capture.

```sh
"$ADB" -s "$SERIAL" emu kill
wait "$OWNER"
"$RUN/tv" replay "$RUN/trial" "$SERIAL" "$AVD" "$SHA"
```
