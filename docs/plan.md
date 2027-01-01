# Port SmartTube to Blood

Deliver the full Blood app first on the Fire TV Stick AFTSSS (sheldonp), Fire OS 7 build PS7718.5828N, Android 9 API 28, with the 32-bit armeabi-v7a ABI. Check the model, build and ABI before comparing runs. Record any change separately.

Use the pinned [source revision](https://github.com/julian-perge/SmartTube/tree/a4e27f4b4b3883a6a0ecb91528cf3b899584708a) and its SharedModules and MediaServiceCore revisions as the behavioral reference. An older installed app does not change the feature set. Keep APKs, recordings and personal data outside Git. The checkout must have no sibling overrides from [settings.gradle](../settings.gradle).

## What has to pass

The Fire TV APK must contain no Java or Kotlin bytecode, including third-party code. Inspect its contents and install it under an isolated package during testing. Preserve the existing installation and its data. Test upgrades with synthetic saved settings. Compare the same inputs on the device for navigation, appearance, playback, TV integrations, startup, memory, frame pacing and reliability. A fresh checkout must reproduce the app and the comparisons.

Keep the original player and all reference builds and checks. Other devices, API levels, ABI splits, universal packages and additional flavors follow the Fire TV milestone. Their open findings remain recorded. A pass on one device covers only that configuration.

Use Blood 0.0.29 for the app, tools and checks. Look up each capability in the installed standard library, packages and available Blood projects. Try it on the real input. Record the result and any gap before writing a replacement or adding a native dependency.

## After the Fire TV milestone

For each additional target, preserve each flavor's package ID, API range and ABI outputs. Inspect every split and universal APK for the expected native libraries and the absence of Java and Kotlin bytecode, including dependencies. Verify installation, upgrades with saved settings, remote navigation and playback on each target. Keep each untested combination open until it passes independently.

## What the original packages

The [app build](../smarttubetv/build.gradle) defines three flavors. Each has a debug and a release build. Each build produces APKs for ARMv7, ARM64, x86 and universal. All 24 original packages target API 34. Keep the separate x86 APK for each build. Only the F-Droid universal includes x86.

| Flavor | Package | Minimum API | Runtime projects besides the app | External coordinates | Android components |
| --- | --- | ---: | ---: | ---: | ---: |
| stbeta | org.smarttube.beta | 17 | 25 | 134 | 50 |
| ststable | org.smarttube.stable | 17 | 25 | 134 | 50 |
| stfdroid | app.smarttube.fdroid | 21 | 24 | 120 | 45 |

The inventory describes the pinned revision above. Use the `area` column to look up [candidate replacements and their tests](inventory/replacements.tsv). Each candidate still needs a comparison against SmartTube.

- [Modules](inventory/modules.tsv) covers 35 included projects and eight other directories with Gradle builds. The scopes `test`, `unused` and `outside` distinguish test support, included projects absent from the runtime graphs and projects outside the build.
- [Dependencies](inventory/dependencies.tsv) lists the 135 distinct external coordinates selected across all six runtime graphs. The class count measures names shared by the archive and F-Droid debug DEX files. An empty match cannot establish that a dependency is safe to remove.
- [Components](inventory/components.tsv) lists the union of the merged manifests. The application class is separate. Test the search provider, receivers and services with the process stopped. A launcher test starts the application first and can hide a missing entry point.

For example, the F-Droid build gets J2V8 from Maven. Beta and stable use the SharedModules project. Both map to `javascript`. Compare the results of the bundled scripts on each target before switching either binding.

To refresh, initialize recursive submodules in a clean checkout. Use JDK 17 and run `./gradlew :smarttubetv:dependencies`. Compare each variant's resolved `RuntimeClasspath` entries with the matching scopes. Inspect the merged manifests, then compare the actual APK entries, manifest and DEX class names with the Android SDK tools.

### Check all 24 APKs

Follow the [pull request job](../.github/workflows/reference.yml) to build the verifier, run the original seek test on JDK 11 and assemble all six variants on JDK 17. Use separate Gradle invocations for F-Droid and the other flavors. The app selects plugins from the requested task names. Preserve the flavor and build type directories because debug and release use identical filenames.

From the repository root, with the verifier on `PATH`, run

```sh
reference --matrix common/build/test-results/testStfdroidDebugUnitTest/TEST-*.PlayerUIControllerTest.xml \
  smarttubetv/build/outputs/apk "$ANDROID_HOME/build-tools/34.0.0/aapt"
```

The verifier requires one passing seek test and four APKs in each folder. It checks the package, version, minimum, target and compile SDKs, debug flag and ABI list. To check F-Droid debug alone, omit `--matrix` and point it at `smarttubetv/build/outputs/apk/stfdroid/debug`.

Both commands read the ZIP central directory to check the original entry names. Each APK must contain the sequence starting at `classes.dex` and ending at `classes4.dex` for beta and stable, `classes20.dex` for F-Droid debug or `classes3.dex` for F-Droid release. Each expected ABI must have one copy of each of the four native libraries. A duplicate cannot take the place of a missing file.

The reader accepts classic single-disk archives without archive comments. It limits the APK to 256 MiB, its directory to 2 MiB and 16,384 entries, and each UTF-8 name to 1,024 bytes. It rejects duplicate names and control characters. Reading a name by length keeps a line break from turning one entry into two.

This check preserves the original comparison packages. Verify signatures, library contents, bytecode and device behavior separately. The final Blood packages must pass a separate audit for the absence of bytecode.

## Order of work

Each row describes a milestone. Split it into changes that one independent verification session can cover. Record the files, dependencies and rollback for each change before implementation. Review the order again after the prototypes.

| Milestone | Depends on | Scope | Evidence before switching over |
| --- | --- | --- | --- |
| M0. Original | Pinned source | Gradle variants, dependencies, manifests and TV driver | APK inspection, reproducible inputs, cold starts, navigation, playback, memory and frame captures |
| M1. Android | M0 reference cases | ARMv7 NativeActivity on the Fire TV Stick | DEX-free installation, TV input, rendering, lifecycle, search, remote control and hardware playback |
| M2. Core | M0 behavior records for each feature | Playback decisions, preferences, navigation and playlists in common | Same inputs, outputs, stored settings and restored state |
| M3. Services | M0 response records and M2 models | MediaServiceCore and SharedModules consumers | Recorded and live signed-out browse, search, stream selection and errors, plus separate evidence for account features |
| M4. Playback | M1 media proof and M3 streams | ExoPlayer consumers and player controls | Adaptive quality, audio sync, subtitles, live playback, seeking, pause and resume on the Fire TV Stick |
| M5. TV | M1 integration proof and M2 through M4 | Leanback, activities, providers, services and receivers | Remote journeys, text entry, TV search, background behavior, boot and deep links |
| M6. Cutover | M0 through M5 | Fire TV APK, public build instructions and CI | A fresh checkout reproduces the build and physical comparisons. Every packaged dependency passes the bytecode audit. |

Use the existing number-key seek case first. With number-key seeking enabled on a 100-second clip, the player consumes key 3 and requests 30,000 ms. Verify the request and the resulting playback on a TV. Include disabled seeking and unknown duration.

## Fire TV timed video

Build the [API 28 player](../tools/player/fire/) in a temporary workspace with the shared number-key code. The player submits each visible frame against a monotonic clock. Test 3 while playing and paused, disable it and repeat, then check Home and the end of the stream. Compare requested release times with display records separately. Keep the original app and the ARM64 diagnostic for comparison.

## First implementation changes

1. Use the [Blood verifier](../tools/reference/) to [check all 24 APKs](#check-all-24-apks). Removing the matrix step and switching back to the four-file command preserves the original F-Droid check. The [existing push build](../.github/workflows/CI.yml) stays separate.
2. Run the [Blood TV driver](../tools/tv/) with the [verification skill](../.agents/skills/verify-smarttube/SKILL.md). Require the installed digest and TV profile before sending keys. Compare launch, foreground, focus, frame and memory records. Replay the same focus dump twice to prove that stale focus fails. Keep raw captures outside Git. The driver can be removed without touching the app.
3. Build the [standalone ARM64 player](../tools/player/) and compare the installed players on the same silent H.264 clip. Keep an instrumented original separate from the unmodified package. Capture the measured duration, key consumption, requested seek, playback position and subsequent frames. Removing the diagnostic and its CI step leaves SmartTube's links and player untouched.
4. Run `blood test` in [common/blood](../common/blood/) to check the first playback decision. The package has no production callers. Removing it and its workflow step leaves the original handler intact.

## Home row selection

`common/blood/browse_rows.blood` builds presentation and focus rows from the same ordered Home groups. The caller supplies nonnegative group positions, visibility, eligibility, duplicate keys and display values. In Home group zero, `VideoGroup.isWatchedSuggestion` removes videos when the service reports exactly 10 percent or more than 95 percent watched. Later groups retain them. The first eligible copy keeps its original source position and artwork.

When service progress is -1, the caller can supply a separate display percentage from local playback state. A card with 96 percent restored locally stays visible in group zero. The caller owns the state lookup and duration calculation.

A null group title falls back to the section title. An empty result uses the localized Suggestions label. The projection defers rows whose first eight retained cards are all Shorts, or whose entire shorter list consists of Shorts. It rejects ambiguous handles. Service classification, group merging, measured binding and Android navigation remain separate.

## Video card overlays

[Video card overlays](../common/blood/card_overlay.blood) returns ordered progress, badge and preview commands for each bind. Positive progress below one percent appears as one percent. Hiding progress or a badge leaves its previous value in the recycled view.

New content takes precedence over live and Shorts labels. Upcoming videos also use the highlighted badge color. The host supplies localized strings, resolved colors and the video for preview.

## Browse card bounds

Compare the first two fully visible cards in the settled left-to-right Browse row on AFTSSS. The reference screen is 1920 by 1080 at 320 dpi. Measure the title, content and clip heights before zoom. The model uses fixed heights of 92, 72 and 41 pixels from the earlier AFTKA measurements. On AFTSSS, compare the resulting rectangles with the hierarchy for each focus state. The model rejects other measurements and columns.

`GridFragmentHelper` distributes the spare row width across the cards. `BaseCardView` pivots the focus zoom about the main image. Use the compiled Leanback small zoom fraction when rounding each edge. Substituting a literal 1.10 moves the title top by one pixel. Check the image, clip strip, information field and both text rectangles in the focused and unfocused states. Leave text measurement, artwork, transitions and other layouts with the original renderer.

## Fire TV intent delivery

The [probe](../tools/intent/AndroidManifest.xml) uses the same `singleInstance` launch mode as Splash. The Blood controller recognizes a fixed set of inputs. It dispatches a new action once at creation. Resume and restoration only report what Android supplied. The native host reads the intent on the main looper and records process and activity generations separately. It sends unhandled input back to Android.

Build `tools/intent` with the pinned compiler as a release cdylib for `wasm32-unknown-unknown` with SIMD disabled. Validate the module and run `wasm2c -n probe` to generate `probe.c` and `probe.h`. Link the generated C with `activity.c`, the two WABT runtime sources and Android, log and math libraries for ARMv7 API 28. Use hidden visibility and `WASM_RT_USE_MMAP=0`. Package `lib/armeabi-v7a/libintentprobe.so` with the manifest, align and sign the isolated test APK. Check that it contains no DEX or permissions.

On a clean test installation, start `local.blood.intent28/android.app.NativeActivity` explicitly with action `local.blood.intent28.A`. Send action B with the same prefix while the activity is open, then after Home. Compare the Intent28 log by process, activity and sequence. A and B have classes 2 and 3. Decision bit 8 means dispatch, 4 means observation, 16 means rejection and 32 requests finish. Check Back reaches phase 9.

For a fresh creation on each launch, set the boolean extra `local.blood.intent28.FINISH` to true. Compare A then B after destruction with A then B in immediate succession. Require one dispatch per request in order. On AFTSSS, separate creations succeeded. With rapid launches the same activity received a second request but its resume snapshot still showed A. The original Splash handles this case in `onNewIntent`. Keep that entry point.

## Fire TV Browse probe

Build the [standalone probe](../tools/browse/README.md) on a clean stage. The Blood controller binds two synthetic cards at a time. A NativeActivity uses Android views on the main thread to measure and display them. It forwards D-pad events to Blood and saves the selected row and card together.

Compare the two columns by horizontal position. Zoom can reverse their order in the hierarchy. Check the card and its five named regions against the focused row in each original capture. A matching rectangle alone cannot distinguish the two rows. Check the token, visible labels and progress after Down and again after Home. The original app still supplies artwork, scrolling and service data. Removing tools/browse leaves the app unchanged.

## Settled Browse pairs

Call [settled_browse_pair](../common/blood/browse_pair.blood) with ordered focus rows, matching card data, overlay resources and the current selection. Pass `.None` to bind the current pair. With a direction, the function checks the current pair before moving and validates both destination cards before returning their bounds and overlay commands.

Keep the previous selection if the call fails. A row change can keep the first card ID while replacing the second card. Use both row and card identities. This model covers only the first two cards at rest. The original UI still scrolls, measures text, draws cards and handles unsupported moves. Removing the pair model and its tests leaves that UI unchanged.

## Browse focus movement

Use [move_browse_focus](../common/blood/browse_focus.blood) for ordered, loaded rows of focusable cards in a left-to-right layout. Supply the current row and column with stable row and card IDs. If either ID has changed, refresh the selection before moving.

Left and Right move one card within a row. Up and Down from the first card require confirmation that the destination row takes focus at its first card. Let the original UI handle edges, unloaded rows, other vertical moves and header transitions.

## Fire TV metrics

Run `tv replay-fire-metrics DIR` with separate API 28 captures named `launch.log`, `mem.log` and `gfx.log`. Use the complete output from `am start -W` for the F-Droid Splash activity and `dumpsys meminfo` and `dumpsys gfxinfo` for the F-Droid package. The final activity must be Browse. Keep each run in its own directory.

Read the launch times separately. The API 28 launch record omits the process ID and launch state. Match the memory and graphics process IDs and check both memory totals against the summary. Compare runs only when the inputs and sampling schedule match.

## Fire TV card replay

Capture both sides on AFTSSS. Follow the [focus replay](#fire-tv-focus-replay) sequence and filenames with the original F-Droid debug app. Keep the older AFTKA captures separate. Put the five new references and six [probe hierarchies](../tools/browse/README.md) in one directory. Name the probe files initial.xml, right.xml, left.xml, down.xml, return.xml and up.xml. Use return.xml for the first capture after Home and reopen.

Run `tv replay-fire-cards DIR`. Expect `rectangles=72`. The checker compares six rectangles per card across two columns and six states. It uses the focused row in the original and the horizontal position in the probe. Down and Return must both show Live on the left and progress on the right. The other states require New on the right and progress on the left. A stale row can have identical bounds.

Keep captures private. This check does not compare text content, progress percentage, rendered pixels or key events. Removing the command, card checks and tests and restoring focus.blood leaves the device apps unchanged.

## Fire TV focus replay

Start on the first card of the first row in the original F-Droid debug app on AFTSSS, API 28, at 1920 by 1080 and 320 dpi. Save the initial UI hierarchy and one after each of Right, Left, Down and Up. Keep the captures private.

Name them `ref-before.xml`, `ref-after.xml`, `ref-left.xml`, `ref-down.xml` and `ref-up.xml`. Run `tv replay-fire-focus DIR` on their directory. Expect `(0,0) (0,1) (0,0) (1,0) (0,0)`. Check the row under the outer list because two rows can put their first card at the same bounds.

Verify device identity, installed bytes, foreground and input separately. The offline command checks the saved focus path only. Revert the driver and tests together to remove it.

## Preference write attempts

Pass the resolved profile key and one map per AppPrefs instance to [store_read and store_write](../common/blood/store_attempt.blood). Carry the returned map to the next operation. An existing file wins even when empty. If the file is missing, Java reads the legacy entry and requests a clear before trying to copy the value.

Java remembers the last attempted string hash for each key before the helper runs. Even after an open failure, an identical retry or a different string with the same hash can produce no request. A request with a null value still calls the helper. These decisions cannot establish that a value reached disk. Keep migration offline until recovery preserves the original value through a failed write.

## Player records

Pass the selected profile's `video_player_data` to [`read_player_data`](../common/blood/lib.blood). A missing record returns `None`. For a present record, keep the input alive while using the view. Its `raw` member retains the entire string, including terminal separators and unknown fields.

Use `len()` and `field(index)` for the zero-based positions that Java reads. Empty text and text made up entirely of characters through U+0020 have no fields. Otherwise the reader splits on the literal `%OB%`, keeps empty positions inside the record and drops trailing empty fields. An out-of-range lookup returns `None`. Keep the original text for migration because joining these fields cannot recover every delimiter.

## Saved format records

Pass one saved video, audio or subtitle specification from player field 9, 10 or 11 to [read_format_spec](../common/blood/format_record.blood). Keep the raw text alongside the result. The reader stops before track construction, so the stored type and renderer index remain separate.

The original discards trailing empty fields. It appends only one field to an older record and then requires twelve. Nine and ten fields therefore fail. Eleven fields default voice boost to false. A literal null in an ID, codec or language slot differs from an empty string.

Missing input, rejected field counts and unsupported conversions have separate outcomes. Non-ASCII numeric text and a frame rate that overflows to infinity require the original reader. Keep Android responsible for storage, track reconstruction and defaults. Removing both format_record files leaves that path unchanged.

## Subtitle group selection

[The subtitle matcher](../common/blood/subtitle_match.blood) takes ordered groups of supplied formats and their original coordinates. An equal-bitrate manual match can end the search. With unequal bitrates the manager can restore the previous winner after a group, so preserve the boundaries.

For two French tracks followed by another French track in a second group, the original chose the second track in the first group when all codecs matched wvtt and bitrates differed from the saved rate. Flattening the groups changed the winner. Keep the original for unsupported casing and codecs, format construction and playback. Remove both subtitle_match files to undo this selector.

## Subtitle track comparison

[Subtitle comparisons](../common/blood/subtitle_track.blood) use supplied format languages in their original order. The left label loses region and description suffixes and a trailing star before prefix matching. The original uses the same star for translated and automatically generated tracks. A parenthesized description alone does not mark a track.

For fr followed by fr*, the original returned 1 for both bounds and comparison. Reversing them returned 0 and -1. Supply the locale language for casing. Keep the original path for unsupported casing, format construction and group selection. Remove both subtitle_track files together to undo this step.

## Subtitle text

Use one [SubtitlePresentation](../common/blood/subtitles.blood) per subtitle manager. Call `on_cues` with the selected text cues in callback order. A cue ending in a space or line feed updates the previous text without emitting a cue. Other cues remove repeated text using that state. The view keeps the last emitted result.

`Some("")` means an empty cue reached the view. `None` means no cue reached it. The previous text survives an empty callback. Keep the original manager and view for rendering, styles and bitmap cues. Removing this offline comparison leaves both unchanged.

## Remote key translation

Keep one [translator](../common/blood/remote_keys.blood) per original KeyTranslator instance. Supply the callback and replacement bindings for the incoming key. An unmapped key leaves the shared flag unchanged. A mapped key release uses the last check, even when another key set it.

For a directional press, check that playback is active with no overlay or dialog. Check again for a replacement if the callback was blocked. In a test with Right mapped to Volume Down, closing a dialog between the two checks allowed the replacement. The following release was consumed without a callback.

An unchanged event keeps its identity and any character payload. A replacement copies the ten constructor fields with the new code and drops the character payload. Even a mapping to the same code creates a new event.

Keep preference loading, callbacks and Android dispatch in the original activities. Removing the two remote_keys files removes only the offline comparison.

## Fire TV seek replay

Run `tv replay-fire-seek DIR` from a native build of `tools/tv`. Keep the logs private. Use the same 100-second silent AVC asset in both apps. Verify the asset hashes separately. The command reads two files with one message per line, without log prefixes.

* Save the eight original debug fixture records in `original.raw`, from opening `silent100seconds.mp4` through the 3,000 ms sample. Press 3 before playback reaches 30 seconds.
* Save one uninterrupted Media28 sequence in `player.raw`, from the enabled key 10 down through `trial=exact_output`. Use the clip with the preceding sync sample at 25 seconds and 10 frames per second.

Both players must consume 3 and request 30,000 ms. Check the callback, original position and frame advance, all 50 suppressed outputs and the first submitted frame at 30 seconds. The two key-up records must stay together. They can occur before, during or after preroll, before the first visible submission. Reject a dispatch more than 20,000,000 ns early or 16,666,667 ns late. The logs cannot establish which frame the original displayed first or when the panel showed either picture.

## Playback end

[Playback end](../common/blood/play_end.blood) returns ordered commands for the caller to execute. Resolve the mode when playback ends. If a dialog defers the action, read the current mode, position and player state again when the dialog closes. A seek back before the end cancels the deferred action.

A queued item can override Close or Pause. On the Fire TV Stick, One seeks to zero. Stopping seeks to the duration, pauses playback and shows suggestions in that order.

## Repeat mode

[Repeat mode](../common/blood/repeat_mode.blood) advances from the button state. The caller saves the new mode before updating the button. Close and unrecognized button states cycle to All. A missing player suppresses the update.

Loading a video displays the saved mode unless the video must close on completion. When playback ends, that close request still takes priority. Otherwise the Shorts loop setting can select One even when the button displays another mode.

## Number keys

[PlayerData.restoreState](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/prefs/PlayerData.java#L782) reads `video_player_data` for the selected profile. Pass that record to [`enabled_from_player_data`](../common/blood/lib.blood) and use the result as the handler's `enabled` argument. Pass an empty string for a missing record. Field 43 is zero-based. Java splits on `%OB%` and drops trailing empty fields. A missing field enables seeking. An empty field followed by a nonempty one disables it. A present value must equal `true` ignoring case, with no whitespace trimming.

Use the [save queue](../common/blood/queue.blood) to compare decisions for this setting. [AppPrefs](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/prefs/AppPrefs.java#L160) replaces each space in the selected account name with an underscore. Pass a missing account name to `selected_name` to get `anonymous`. Pass an already stored name directly to `player_key`. An empty or missing stored name selects the global key, as does turning off multiple profiles.

Call `restored` on each profile notification, even when the key stays the same. Replacing the queue cancels the old request and reloads the flag. Give `edit`, `persist_now` and `dispatch` the same monotonic clock in milliseconds. Each edit restarts the ten-second delay, even if the value stays the same. An immediate request becomes due now and waits until the next dispatch.

Keep writes with the original app. [PlayerData](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/prefs/PlayerData.java#L868) saves the whole record. A dispatched request carries just the selected key and flag. The storage layer can skip an unchanged record.

Preserve the raw record during migration. The original writer emits 63 fields, resets eight reserved positions to `null` and drops extra fields. Even the default subtitle in field 11 changes on a second save. When both the ID and codec are empty, [ExoFormatItem](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/exoplayer/selector/ExoFormatItem.java#L191) leaves the format unset. The next save writes empty strings for the ID, codec and language. Compare the stored values and the selected track separately.

Run [digit translation](../common/blood/lib.blood) before the playback controls. Start a fresh `DigitMapping` with both flags false for each [player translator](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/misc/PlayerKeyTranslator.java#L91). Delete maps to 0. The optional speed mapping assigns 3 to speed up and 1 to speed down. Calling `apply_digits` with the option off leaves an existing mapping in place.

[KeyTranslator](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/misc/KeyTranslator.java#L45) shares the last check across mapped keys. An isolated Up passes through until a mapped event sets `checked`. Keep that flag in sync when processing other mapped keys. With a view, every mapped speed Down requests a change, including repeats. Without a view the translator consumes the event without changing speed. A retained player can still be available.

Only `Forward` continues dispatch. Keep the original event and replace its key code. For events that reach [VideoPlayerGlue](../smarttubetv/src/main/java/com/liskovsoft/smartyoutubetv2/tv/ui/playback/other/VideoPlayerGlue.java#L354), start with the previous action set to Up. Call `single_down` and remember the new action even when the filter rejects it. Only a Down following an Up reaches the controller.

For `SpeedUp` or `SpeedDown`, pass the current playback speed and both list settings to [step_speed](../common/blood/speed.blood). [PlayerKeyTranslator](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/misc/PlayerKeyTranslator.java#L165) prefers the long list if both options are on. It uses the short list if both are off. An exact match moves one step and stops at the ends. An unlisted value takes one step from 1.0, even when the current value is only one float away from a listed speed.

[PlayerUIController.handleNumKeys](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/app/models/playback/controllers/PlayerUIController.java#L767) reads duration twice. The first read must be positive. The second supplies the seek value. Key 3 on a 16,777,219 ms duration requests 5,033,166 ms after single-precision rounding. The controller sets the position, notifies the state controller and shows the time. The [Blood handler](../common/blood/lib.blood) returns whether it consumed the key separately from the signed position. Use `handle_with` for callbacks that need platform services.

## Saved playback mode

[Saved playback mode](../common/blood/playback_pref.blood) reads field 51 from the selected player record. Missing, empty, malformed and out-of-range values restore All. Keep unrecognized integers for the runtime controller. A button click can still advance from an unknown state to All.

Select the digit policy for the comparison. The JDK 11 regular expression accepts ASCII digits. The API 28 model also converts decimal digits in the basic multilingual plane. Supplementary digits fail the integer conversion. Verify the Android behavior separately before switching storage.

## Speed settings

Run `blood pkg fetch` in `common` and check that `package.lock` stays unchanged. Run the frozen checks there for player controls, speed settings and search together.

Create a [Reader](../common/rates/lib.blood) once. Use `Reader.new()` for the measured Android TV API 34 behavior or `Reader.api33()` for API 33. Neither constructor detects the platform. If setup returns `None`, the numeric matcher is unavailable. Pass the optional record from `read_player_data` to `Reader.decode`. Keep the record alongside the result. The result separates named channels from the unnamed entry, but only the record retains duplicate entries and their spelling.

An invalid number defaults to 1 for the current and last rates or -1 inside a channel pair. A token that passes the numeric check can still fail conversion. On Android TV API 34, the original helper accepted `２`, `٢` and `२.५` as numeric and then threw. JDK 11 rejected all three at the numeric check. The reader reports `std.Malformed` on these inputs, even if the global flag would discard the current rate.

The Unicode version matters. On Android TV API 34, the original helper rejected U+10D43 and U+116D3 at the numeric check. The first reader accepted both. Two x86 runs agreed on 1,161 inputs, including all 760 Unicode 16 decimal digits, their range neighbors and mixed tokens. The first 183 rows also matched the ARM64 capture.

On Android TV API 33, the same inputs gave 22 different results. Its numeric check rejected U+11F50 through U+11F59 and U+1E4F0 through U+1E4F9, including two mixed tokens. API 34 accepted those digits and failed conversion. Compare each platform separately before restoring a profile.

Pass the decoded settings to [`SpeedPreferences.restore`](../common/blood/speed_preferences.blood). [PlayerData](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/prefs/PlayerData.java#L782) restores the global, video and channel flags independently from fields 21, 29 and 56. Only the global flag keeps the current rate from field 15. Otherwise playback starts at 1.0. Keep the last rate from field 48 and the named rates from field 57. A mode edit selects one mode or turns all three off. It keeps the named rates.

A [channel lookup](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/prefs/PlayerData.java#L558) in channel mode changes the current rate. A missing channel selects 1.0. A later call without a channel returns the current rate. Neither lookup requests a save.

Retain the raw channel field alongside the named rates. [SpeedItem.fromString](../common/src/main/java/com/liskovsoft/smartyoutubetv2/common/prefs/PlayerData.java#L114) reads the four letters `null` as a missing ID. A live entry named `null` and a missing ID can serialize to the same text. Reloading can collapse them into one entry. The named map alone cannot reconstruct the record.

Only an unchanged speed edit without a channel returns `Silent`. A named edit returns `Notify` even when it repeats the same value. In channel mode, a rate within the original single-precision tolerance of 1.0 removes that channel's entry.

### Pending speed saves

Use [Reader.load_profile](../common/rates/profile.blood) with the stored profile name and the original record. Replace the profile after a reload, even for the same key, to cancel pending work. Each speed notification restarts the ten-second delay. Call `persist_now` to make the request due at the next dispatch.

Call `dispatch` with the current time in milliseconds. A due request captures the current values, including changes since the last notification. In the original app, setting a named rate of 2.5 twice postponed the save. A channel lookup then changed the current rate to 1.25. The callback saved 1.25.

The snapshot owns its key, the loaded record and the current speed settings. Its named entries have no serialization order. Keep the unnamed entry distinct from both an empty name and the literal name `null`. Java still serializes and saves the profile. To roll back the comparison, remove the profile and its tests and restore the previous queue.

## Search sections

[search_sections](../common/search/sections.blood) reads the supplied TV search response in source order. Missing or null contents yield no list. Empty contents yield an empty list. A missing shelf still occupies its position. The first available horizontal, expanded or grid list wins, even when empty. Only horizontal continuations supply the page marker.

The original public group kept source positions 0, 2 and 4 from a five-item shelf. The raw selector keeps all five positions, including the null slot and a fully watched item. Keep preferences, filtering, first-section access and live requests in the original app. Remove both sections files to undo the selector.

## Search titles

For inputs the original Gson converter accepts, read `simpleText`, `content`, run `text` and `emojiId` as strings. Keep the original spelling of numbers such as `-0` and `1e+02`. Render booleans as `true` or `false`. A present empty string still wins over the next source.

Run text takes precedence over emoji. When a run has no text, suppress the emoji if `isCustomEmoji` is true or a string equal to `true` ignoring case. Keep whitespace significant. For example, `"TrUe"` suppresses the ID and `" true "` keeps it.

The selectors receive parsed values. They cannot report a rejected response. Compare object and array values in string fields and numbers beyond the original converter's limits at the response boundary before replacing the converter.

Choose the [item type](../common/search/lib.blood) independently of the title. A channel takes precedence over a playlist or radio, followed by video, TV music and the tile's declared type. A channel renderer without text can supply the type while a video supplies the title. Keep an unsupported type as `Undefined`. Its original code is -1.

Pass a parsed shelf or item to [`shelf_title` or `item_title`](../common/search/lib.blood). Both functions borrow fields from `std.json.Value` and return an owned string when they find a title. A missing title permits another lookup. An empty title ends the search, including an empty array of text runs.

For a shelf, [WatchNextHelper](../MediaServiceCore/youtubeapi/src/main/java/com/liskovsoft/youtubeapi/next/v2/gen/WatchNextHelper.kt#L130) tries the shelf itself, its header and the header's avatar. For an item, [CommonHelper](../MediaServiceCore/youtubeapi/src/main/java/com/liskovsoft/youtubeapi/common/models/gen/CommonHelper.kt#L294) checks video, music, tile, playlist, channel, radio, Shorts and regular lockup titles in that order. Choose the item type separately. A channel can determine the type while a video supplies the title.

Within one family, use the first renderer present. If it has no title, move to the next family. For example, an empty grid playlist object prevents a plain playlist from supplying the title. A channel can still supply it.

Compare the two selectors against the original converter and adapters offline. A previous signed-out search captured two shelves and 111 items. The comparison input omitted title sources, so all 113 titles still need a complete live comparison. Keep the original search path in place.

## Plain WebVTT documents

Pass a complete UTF-8 document to [decode_webvtt](../exoplayer-amzn-2.10.6/blood/vtt_decode.blood). A successful call returns a timeline. An empty timeline is a valid result. On `UnsupportedWebvtt`, keep the entire document for the original decoder.

The reader accepts plain cues with optional identifiers, metadata and comments. It handles CR, LF and CRLF line endings. The original parser treats digits after the decimal point as a millisecond count, so `00:01.2` means 1,002 milliseconds. In the measured Android framework, two lines of plain text in one cue joined with a space. Two simultaneous normal cues joined with a line feed.

The original decoder leaves one trailing space when a cue ends with a whitespace-only line after text. Preserve that space because the subtitle manager uses it to defer a display update.

The offline reader limits each document to 1 MiB and 4,096 cues. Keep larger documents, cue settings, CSS, HTML, entities, unsupported malformed input and MP4 WebVTT on the original path. Removing the byte reader and its tests leaves the timeline available for already decoded cues.

## WebVTT timeline

Build a [WebvttTimeline](../exoplayer-amzn-2.10.6/blood/webvtt.blood) from decoded text cues in input order. Use signed microseconds and the original unset dimension value, `std.f32.from_bits(1)`, for an absent line or position. Keep the original cues available to resolve positioned outputs by index.

The timeline caps each cue at ten seconds. It keeps duplicate start and end times. `next_event_index` skips every event at the query time and returns -1 after the last event. A cue is active at its start and inactive at its end.

At each query, `cues_at` returns positioned cues in input order, then joins the active unpositioned text with line feeds. The app can still change that text before drawing it. Removing this offline timeline and its tests leaves decoding and display unchanged.

Duration subtraction must fit a signed 64-bit integer. The original calculation can wrap on extreme timestamps. Blood reports overflow for those inputs.

## Sound off

[Sound off](../common/blood/sound_off.blood) caches the current audio format on each mute. Unmuting uses the cached format, which can be absent. The controller updates the player first, then the saved setting and finally the button. The host supplies format identities and handles persistence.

On refresh, a missing player or initial format leaves the button alone. A default format or zero volume lights the button. If a required receiver disappears during a call, the model reports the failure and preserves earlier effects.

## Audio delay clock

[Select the renderer](../common/blood/audio_delay.blood) from the saved delay in milliseconds, its enable flag and the audio sync fix request. The original factory chooses the custom renderer for an enabled nonzero delay or a requested sync fix. A disabled delay contributes zero even when the fix selects that renderer.

The renderer converts milliseconds to microseconds with signed 32-bit wraparound. It adds that offset to the base position with signed 64-bit wraparound. Its delay getter divides the stored microseconds by 1,000 toward zero. Keep the sync fix request separate until the device confirms which clock the audio sink uses.

## Audio language filtering

Call [filter_audio_language](../common/blood/audio_language.blood) before selecting from ordered audio groups. Pass the default locale's lowercase language code separately from the saved audio preference. The original skips filtering for other renderers and for two or fewer groups. Null groups count toward that limit.

A saved choice uses the preference and maps the exact value `in` to `id`. An unsaved choice uses its own language. Match prefixes on individual tracks. If there are no matches, look for the label `original` anywhere in a normalized language string.

Original keeps the same input, including holes. Selected gives source coordinates in traversal order so the caller can retain the same track objects. Unsupported sends the whole decision to Java when the reader cannot reproduce the required Unicode casing, including contextual Greek capital sigma.

Remove the two audio_language files to undo this comparison. The original player still supplies preferences and applies the selection.

## Ordered audio groups

Pass [select_audio_match](../common/blood/audio_match.blood) the groups after language filtering. Keep each candidate's original renderer coordinates and mark device exclusions as holes. Missing origin format means automatic selection.

The original compares each candidate with the current winner. It can restore the previous winner at a group boundary. If no track passes the normal checks, the first eligible entry becomes the fallback. This can select a voice boost track that failed the initial check.

Keep unsupported codec comparisons on the original path. Android still filters languages, checks devices and applies overrides. Removing the two audio_match files leaves the pair comparison available.

## Audio track comparisons

Pass the saved choice first to [audio_bounds](../common/blood/audio_track.blood). A voice boost candidate needs a voice boost target even when the IDs match. The original checks both the explicit flags and the case-sensitive ID suffixes drc and vb.

For different IDs and a target of 100,000 bits per second, the original accepts 106,999 and rejects 107,000. It divides the target by 100 before multiplying by seven. With an unknown target bitrate the ceiling is 300,000 inclusive. Channel count does not decide this comparison.

If a ranking depends on comparing distinct codec names and either contains non-ASCII text, compare_audio reports UnsupportedAudioCodec. Pass that comparison to the original player. Its lowercase conversion depends on the locale and surrounding characters. Preserve the raw names for that call.

Use compare_audio separately to compare a candidate with the current winner. Keep the locale used for short codec names. The manager still handles language filtering and group fallback. In the original, fallback can select a voice boost track that failed the bounds check. Keep the original player in use. Removing both audio_track files undoes the offline comparison.

## Video track comparisons

Use [video_bounds](../common/blood/video_track.blood) to check one candidate against a saved format or a preset with no ID. The results Outside, Exact and Within correspond to -1, 0 and 1 in the original selector. Supply the alternate preset and AVC preference flags explicitly.

Use compare_video to rank two formats. Equal IDs return zero even when the resolutions differ. For distinct IDs, HDR, frame rate and resolution contribute three, two and one point respectively. A tie with the same short codec name uses the signed bitrate difference. A missing left codec at that step raises MissingLeftVideoCodec. Keep the failure separate from a tie or an empty selection.

Pass the Java default locale to the codec comparison. For ASCII names, Turkish and Azerbaijani lowercase capital I to a dotless i. This can change whether two short names match and whether bitrate breaks a tie. Codec weights stay the same.

The offline comparison covers ASCII IDs and codecs, ordinary video dimensions or -1 for unknown, and finite frame rates. Keep the original player for device filtering, group traversal, overrides and playback. Remove the two video_track Blood files together to undo the comparison.

## Ordered video groups

Pass the original eligible groups to [find_video_match](../common/blood/video_match.blood) in renderer order. Keep null groups and holes in place. A track with no format can be a fallback. A hole cannot. The result names the original group and track, both starting at zero.

The manager can restore the previous winner at a group boundary. Flattening groups can therefore change the selected codec. Supply the device exclusion explicitly. When enabled, it skips narrow and square AV1 tracks before considering a fallback or an exact match.

Keep a missing left codec error separate from an empty selection. Android still builds the groups, checks the device, applies overrides and starts playback. Removing both video_match files leaves the pair comparisons available.

## PCM playback position

Create a [PcmPosition](../exoplayer-amzn-2.10.6/blood/pcm_position.blood) for the first API 28 linear PCM track at normal speed. Supply the sample rate, buffer size in frames and whether the platform can report latency. Pass the sampling and position clocks separately. The head readings are already in microseconds. The fallback can use a different observation.

Set `latency_failed` only when the platform call throws. The tracker keeps its previous latency and disables further calls. When the same tracker attaches to a new track, use `replace_track`. This resets the measured latency and position history while preserving the polling schedule and whether the method remains available.

Pass an outer `.None` for a missing timestamp observation and `.Some(.None)` when the track returned no timestamp. The selector uses a ten-sample offset window when timestamps are unavailable. It reports rejected timestamps and excessive latency to the caller. A failed read leaves the state unchanged.

The player still handles head wrap, stalls, draining, written-frame limits and the final media clock. Removing the selector and its tests leaves the original player unchanged.

## Audio timestamp polling

Create one [TimestampPoller](../exoplayer-amzn-2.10.6/blood/timestamp_poll.blood) for each API 28 audio track. Call `poll_due` with monotonic microseconds and the Dolby passthrough flag before a hardware read. When due, pass the same time and flag to `poll` with the raw 32-bit frame position and timestamp in nanoseconds. Supply `.None` for an unsuccessful read. A reset during polling needs a fresh clock reading.

A stale sample can change the stored timestamp without making it available for playback. Check the poll result before accepting or rejecting a sample. Use `has_timestamp` and `is_advancing` to distinguish an available timestamp from a moving clock. Reset on pause and start. Only a new track clears the frame wrap count.

The original player still validates samples and selects the playback position. Removing the poller and its tests leaves those paths unchanged.

## AAC output after seeking

Use `AacOutput` for the original player path with a 48 kHz stereo AAC-LC track, 1,024 frames of delay, zero padding and one signed 16-bit PCM output per packet. Queue the input timestamps and mark decode-only inputs. A matching output is discarded before reaching the sink. Recreate the model on a fresh configuration. Use `flush_for_seek` to clear queued timestamps and reset the counters when seeking in the same stream.

The model holds at most 64 pending decode-only timestamps. Java can retain a 65th. Check every `queue_input` result. A false result leaves the input untracked. Never pass its output to `receive`. If the codec already has the packet, abort the run and discard both states. Otherwise, for a full queue, drain a matching output before retrying the same input. A timestamp outside the supported range fails the run even with an empty queue.

On AFTSSS the initial buffer at zero lost all 1,024 frames to priming. After a seek to 30 seconds the original player skipped the output at 29,994,666 microseconds. The first accepted output at 30,016,000 microseconds wrote all 1,024 frames without trimming. The Android extractor fixture below removes priming before this step and measures a different path.

The caller supplies timestamps, decoded frame counts and queue flags. The model assumes complete writes. The original player still performs decoding, buffer retries and hardware playback.

## Fire TV AAC timestamps

Use `aftka_aac_slice` for the measured 48 kHz stereo AAC-LC fixture on AFTKA and AFTSSS. Supply the zero-based decoded packet index from the start of the clip, the Android output timestamp in microseconds and the decoded frame count. Each packet contains 1,024 interleaved PCM frames. The AFTKA decoder removed one priming packet and reported a first output timestamp of 21,333 microseconds. The AFTSSS run accepted the same mapping within the one-microsecond tolerance. Do not subtract that delay again from a timeline that already starts at zero.

The helper rounds to the nearest sample within one microsecond and checks packet order before calling `pcm_window`. At 30 seconds the first slice starts 256 frames into the packet at index 1,406. This is the 1,407th decoded packet. The full clip ends 512 frames into the packet at index 4,687. Check the packet count and the final submitted length at the caller. Other timestamp conventions, partial packets and sink timing need separate checks.

## Decoded audio frames

Give [pcm_window](../exoplayer-amzn-2.10.6/blood/pcm_window.blood) the first decoded frame on the media timeline, the packet length, the seek position and the exclusive end. Use whole interleaved frames for all four values. Map timestamps and account for decoder trimming before calling it. A negative packet start can represent encoder delay. The result distinguishes an empty interval from arithmetic overflow.

In a 100-second silent stereo AAC fixture at 48 kHz, the 30-second seek fell 256 frames into a packet. The first slice kept 768 frames. A full final packet needed only 512 frames. A decoder that already removed the padding needs no further end trim. Verify device output before connecting the helper to the audio sink. Remove both pcm_window files together to undo this step.

## DASH format selection

For an ordinary on-demand stream, [select_dash_formats](../exoplayer-amzn-2.10.6/blood/formats.blood) returns the original input indices for one MP4 or WebM video or audio set. Pass the extracted codec string, numeric tag and nonnegative height and bitrate. Set `has_url` for any non-null URL, including an empty string. Formats without a URL or a tag above 50 are skipped.

Request audio separately for each language. A missing language shares the key `default`. An empty language is a different key. Language does not split a video set.

Higher resolution comes first, then higher bitrate. If both values match, the earlier input wins even if the codec or frame rate differs. A repeated tag with a different bitrate can survive twice.

Keep the original parser for raw fields, malformed values, negative metrics, global segment lists and manifest construction. The selector excludes formats marked with global segments. It does not order language groups or choose a playback quality. Removing the selector and its tests leaves the app unchanged.

## DASH seek ranges

Supply [PeriodSeekInfo.create](../exoplayer-amzn-2.10.6/blood/dash_range.blood) with the first representation index for each adaptation set in manifest order. Use signed microseconds. Pass explicitness separately because a fixed template and a segment list can cover the same time interval but disagree on this flag.

Intersect the ranges. Ignore text when audio or video is present. A missing index returns the whole period immediately. An empty index sets both bounds to zero. Preserve disjoint ranges as reported. The original can return a start at 51 seconds and an end at 50 seconds.

If converting a finite index would overflow, use the original player. Keep that failure distinct from a missing index. The player still reads the manifest and determines the live window. Removing the two dash_range files leaves the existing segment indexes intact.

## Finite DASH indexes

Use [DashIndex](../exoplayer-amzn-2.10.6/blood/dash.blood) for a fixed-duration template with a known period or for a timeline already expanded into individual segments. Pass the timescale in ticks per second, the presentation offset in ticks and the first segment number. Queries and returned times use microseconds.

For a fixed template, pass the duration in ticks and an optional inclusive last number. Lookup divides by the truncated duration. Start times scale the elapsed ticks instead. At three ticks per second, a duration of one tick gives the fourth segment a start of 1,000,000 microseconds. A request at 999,999 already selects it. The last duration uses the remaining period and can be zero.

For a timeline, pass ordered start and duration pairs in ticks. The index subtracts the offset before scaling each start and preserves the listed duration. A start can be negative.

An empty timeline or a zero-length fixed period without a last number has no segments. Lookup returns the first number, but requesting that segment returns `None`. If the fixed template explicitly ends at its first number, a zero-length period has one segment of duration zero.

Keep the original code for XML, live updates, unbounded indexes and unsupported arithmetic. The fixed constructor rejects a last start beyond the period. The timeline uses the offset supplied for the current snapshot. It does not track a separate representation offset across updates. Removing the DASH index leaves the MP4 reader available.

## DASH window timing

Supply [dash_raw_window](../exoplayer-amzn-2.10.6/blood/dash_timing.blood) with the first available start, the last available end, the last index flag and a clock reading. Include the durations of all periods before the last in playback order. Use None for absent optional manifest fields.

For a dynamic manifest with an implicit final index, the clock caps the available end. A time shift buffer can move the start across period boundaries. The manifest's suggested delay replaces the configured delay unless the caller overrides it.

Use the manifest's dynamic flag for projection. The window can report a different flag when the manifest has a duration or lacks an update interval. Keep the raw default separate from the snapped position. Arithmetic overflow requires the original path.

The original player still supplies the clock and refreshes the manifest. Remove both dash_timing files to undo the offline calculation.

## DASH default position

Pass the manifest's dynamic flag, window duration, raw default, first period offset and projection to [adjusted_window_default_start](../exoplayer-amzn-2.10.6/blood/dash_window.blood). All times are signed microseconds. Supply periods in order with the first video index for each period when available.

Static manifests keep their default. A positive projection beyond a dynamic window returns Unset. A projection exactly at the end still snaps to a video segment. In a four-second overlap the original returned a position three seconds before the start. Keep that negative position.

Unsupported means the input or arithmetic needs the original player. The offline function takes supplied window bounds and finite indexes. Android still loads the manifest, measures time and refreshes the live stream. Removing the two dash_window files leaves the segment indexes available.

## MP4 segment index

Run `blood test` in [exoplayer-amzn-2.10.6/blood](../exoplayer-amzn-2.10.6/blood/). The original player still handles playback. The reader and its CI step can be removed independently.

Pass one complete version 1 `sidx` box and its absolute byte position to [parse](../exoplayer-amzn-2.10.6/blood/lib.blood). The reader accepts a standard eight-byte header, zero flags and reserved bits, and direct references with positive sizes and increasing times. It rejects empty indexes, indirect references and values outside signed 64-bit offsets or times. The caller must check the referenced ranges against the media.

[FragmentedMp4Extractor](../exoplayer-amzn-2.10.6/library/core/src/main/java/com/google/android/exoplayer2/extractor/mp4/FragmentedMp4Extractor.java#L1118) scales each cumulative endpoint before subtracting the previous one. The first byte offset is relative to the end of the box. `Index.previous` takes microseconds and returns the last segment starting at or before the request, clamped to the first or last segment.

Keep the playback request when choosing the segment. For the 100-second fixture, the 30-second request selects the segment at 25 seconds. The decoder still needs the original request to decide which pictures to display.

### AVC initialization

Pass the file prefix starting at byte zero to [read_initialization](../exoplayer-amzn-2.10.6/blood/init.blood). The first MiB must contain `ftyp`, `moov` and the direct version 1 `sidx` in that order. The result includes the parsed index and the byte position immediately after it. Each parameter set is a range in the same input, with an exclusive end. Prefix each range with an Annex B start code when preparing decoder input.

The reader accepts one local, unencrypted `avc1` track with version 0 movie, track and media headers, empty sample tables and one matching track default. It requires four-byte NAL lengths, one sequence parameter set and one picture parameter set. It can skip optional `pasp`, `btrt` and movie `udta` boxes. It reads dimensions from the [visual sample entry](../exoplayer-amzn-2.10.6/library/core/src/main/java/com/google/android/exoplayer2/extractor/mp4/AtomParsers.java#L842). It leaves aspect ratio, rotation and decoding the parameter sets to later stages.

Use the media timescale for sample timestamps. The segment index has its own timescale. A test uses different values so that interchanging them changes the result.

### AVC samples

Pass the selected byte range, segment, track ID, track timescale and decode-only cutoff in microseconds to [read_fragment](../exoplayer-amzn-2.10.6/blood/fragment.blood). The caller supplies the track configuration and checks the file position. The reader uses the index for absolute byte positions and checks the track clock against both segment endpoints.

The reader accepts one `moof` and one `mdat`, up to 16 MiB and 65,535 samples. It requires one track, a version 1 `tfdt`, `tfhd` flags `0x20038` and `trun` flags `0x205`. The first picture must be a sync picture. Later pictures must have increasing timestamps and no reordering. The reader handles four-byte AVC lengths, IDR and non-IDR slices and optional SEI units. It checks framing without decoding the slices.

[ExoPlayer](../exoplayer-amzn-2.10.6/library/core/src/main/java/com/google/android/exoplayer2/extractor/mp4/FragmentedMp4Extractor.java#L1273) converts sample times to milliseconds before reporting them in microseconds. Keep every sample in decoder order and replace its NAL lengths with four-byte Annex B start codes. Mark samples strictly before the cutoff as decode-only.

### Reading across fragments

Call [Index.seek](../exoplayer-amzn-2.10.6/blood/cursor.blood) with the requested time in microseconds. For each call to `Cursor.next`, pass the file starting at byte zero, the same index, track ID and media timescale. Start a new cursor for another file, track or seek.

The [original queue](../exoplayer-amzn-2.10.6/library/core/src/main/java/com/google/android/exoplayer2/source/chunk/ChunkSampleStream.java#L582) clears the cutoff when the request equals the selected segment start. Otherwise it keeps the original request across all subsequent fragments. At 3 fps a segment starting at 1,333,333 us can have a keyframe timestamp of 1,333,000 us. An exact boundary seek keeps that picture. A seek one microsecond later skips it.

`Loaded` returns the segment number, segment, sample metadata and Annex B bytes. Only a successful read advances the cursor. Retry a `Truncated` result with more input. An `Invalid` result means the segment or its contents failed validation. `End` means the index is exhausted, even if the final request had no eligible picture.

### Submitting pictures

[Fragment.picture](../exoplayer-amzn-2.10.6/blood/fragment.blood) borrows the Annex B bytes for one sample. Each four-byte length became a four-byte start code. Subtracting the first sample's file position gives the offset in the fragment buffer. A missing sample or an inconsistent local byte range returns `None`.

For a decoder that can be busy, initialize [Feed](../exoplayer-amzn-2.10.6/blood/feed.blood) with the seek cursor. Call `load` with the original file and initialization. The feed holds one fragment at a time. Read the sample and bytes with `pending()`. If the decoder is busy, retry that picture. Call `submitted(sample.position)` once the decoder has accepted the bytes and the borrow has ended.

The final submission frees that fragment for the next load. Keep a separate record of outstanding decoder outputs, including the decode-only flag. `End` means the input is exhausted. The decoder can still have pictures to return. Replace the feed on a seek and discard acknowledgments from the old request.

### Matching decoder output

For an AVC stream that returns pictures in input order, [DecoderQueue](../exoplayer-amzn-2.10.6/blood/decoder.blood) wraps the feed. It keeps each accepted picture's timestamp and decode-only flag until the decoder returns that picture. Use `Cursor.cutoff_us()` if the caller needs the effective cutoff after a seek.

Call `load` even with eight pictures outstanding. The queue blocks the ninth picture, but a decoder that still holds the last eight can need the end signal to release them. When `load` returns `End`, send that signal. If the decoder is busy, retry it. Call `end_submitted()` once the decoder accepts it. Then stop sending input and drain output only. Further calls to `load` still return `End`.

Use `next_pts_us()` for the next expected picture time. Pass each returned buffer's timestamp, size and end flag to `receive`. Only `Display` permits rendering. Release `DecodeOnly` and `Empty` buffers without drawing. Empty buffers consume no picture. The final picture can carry the end flag, or a separate empty buffer can end the stream. Check `ended()` for completion.

On `Invalid`, release the buffer without drawing and stop the attempt. Stop on a failed release too. Start a new queue and isolate all old decoder callbacks on every seek, including empty end buffers. Empty buffers carry no picture timestamp to check. Even a stale picture can share a timestamp with the new seek. Reordered output, codecs requiring more than eight pending inputs, and presentation timing remain open.

### Computing release times

Use one [FrameClock](../exoplayer-amzn-2.10.6/blood/release.blood) per offline playback sequence. Pass the picture timestamp in microseconds and the requested release time in nanoseconds to `adjust`. The return value is in nanoseconds. Call `reset` when the original helper starts a new sequence.

After six timestamp changes the clock uses the mean interval since synchronization. Repeating a timestamp keeps the count unchanged. Drift greater than 20 ms starts a new sequence.

Pass `.None` when the display period or sample is unavailable, including the original unset sentinel. With a supplied sample and positive period, the clock selects the nearest display refresh, takes the earlier one on a tie and subtracts 80 percent of the period. A nonpositive period or arithmetic overflow rejects the call without advancing the clock.

This calculation does not read a display clock, submit a buffer or measure when a picture appeared. Removing the clock and its tests leaves the decoder queue and player unchanged.

## Video output decisions

For API 28, call [RenderDecision.decide](../exoplayer-amzn-2.10.6/blood/render_decision.blood) for each output attempt, including retries. Pass the raw buffer timestamp and the stream offset separately. The offset changes the timestamp sent to metadata listeners. The raw timestamp drives scheduling. Supply the current playback position, loop start, elapsed clock, last render time and display sample for that attempt.

When the Sony frame drop fix is enabled, use `decide_with_sony_fix(input, true)`. A picture is late below -1,000,000 us and very late below -1,500,000 us. Keep the release timestamp for metadata. Pass the Amazon frame drop setting to `OutputCommand.codec_action`. That setting changes only the timed release sent to the codec to zero.

The first eligible picture can render while paused. Timed attempts update the release clock even when the renderer waits. A keyframe request needs a result from the caller. Pass that result and the request's presentation timestamp to `finish_keyframe_drop`. A successful jump waits for new output. A failed jump drops the current picture. Reset the initial position on a seek and reset the clock when the original release helper restarts.

The caller still owns the codec, surface, callbacks, frame counters and playback state. Arithmetic outside the supported range fails without changing the decision state. Removing these two Blood files leaves the player unchanged.

## Comparisons

Record the base revision, APK digest, device API and ABI, inputs, expected count, observed count and command results. Compare the same scenario on both builds. A missing observation cannot pass. Plant one wrong result per check and require it to name the failure. Track [differences](differences.tsv) and fail on new discrepancies or stale exceptions. Never weaken a check.

Measure on matched devices and builds. Alternate at least five runs per side for performance comparisons. Report failures, the median and range, and any confounders. Keep software-rendered emulator results separate from hardware playback.

Before merging, an independent verifier repeats the checks at the PR head. Require green checks on that revision. Keep the old implementation on any target without proof. Revert the individual change if it breaks the reference case. Preserve user settings throughout rollback.
