# Blood port status

The [plan](plan.md) starts with SmartTube 33.07 at `a4e27f4b`. M0 and M1 are open. All production builds still use the original app.

| Check | Observation |
| --- | --- |
| [Original package matrix](plan.md#check-all-24-apks) | JDK 17 produced 24 APKs. Each of the six x86 splits contains four native libraries. Beta and stable universals contain both ARM ABIs. F-Droid universals also contain x86. The local release builds were unsigned. |
| Original bytecode | Beta and stable contain four DEX files per APK. F-Droid contains 20 in debug and three in release. All four APKs in each build share the same DEX hashes. |
| Original `PlayerUIControllerTest.numberKeySeekConsumesEvent` | One test passed on JDK 11. On JDK 17, Robolectric 4.6.1 failed during teardown with unsupported class file major version 61. |
| ARM64 Android TV API 34 | The debug APK launched into Browse. Android recorded a dependency death for the font provider on the first run. On relaunch D-pad Right moved focus one card. |
| Package inspection | The Blood reader accepted 22 APKs. Both F-Droid universals exceeded its decompression limit. Android SDK inspection and manifest hash comparisons covered those two packages. |
| Rebuild | A fresh checkout reproduced the four APK entry lists, API levels and ABI declarations. File hashes differed. Keep the original files for comparisons. |
| Original launch sample | Five cold launches reached Browse and moved focus right. Median activity display time was 1,369 ms (1,168 to 2,617). These were debug runs with existing app data and software graphics. |
| Signed Blood diagnostic APK | ARM64 TV API 34 rendered the UI and delivered key 3. With a fixed duration the app requested 30,000 ms. Disabled seeking and unknown duration issued no request. Process recreation restored focus. The APK contained no DEX. |
| Portable Blood command | Blood Wasm compiled through wasm2c matched all 11 desktop outputs on each of three Android guests. ARMv7 and x86 ran on API 17, ARM64 on API 34. These runs used the shell. |
| API 17 activity | A separate signed, DEX-free diagnostic launched on ARMv7 and x86. All nine input records and nine screenshot hashes matched across the two emulators. Key 3 requested 30,000 ms with a fixed duration. Disabled seeking and unknown duration issued no request. The probe used a virtual clock and did not play video. |
| TV driver | Five further ARM64 debug trials passed the [launch and focus check](../.agents/skills/verify-smarttube/SKILL.md). Activity display time ranged from 1,457 to 7,888 ms with a median of 1,952 ms. The trials recorded 108 janky frames out of 211. |
| Live playback | Neither file intent opened the clip in the original APK. A separate instrumented build played the same silent H.264 asset as the DEX-free Blood probe. On ARM64 TV API 34 both measured 100,000 ms, consumed key 3, requested 30,000 ms and continued rendering. |
| [Blood number-key handler](../common/blood/) | The Wasm build matched all 24 recorded Java cases. An ARM64 TV diagnostic used the same handler with a real player. Key 3 displayed 0:30, a held key requested one seek and disabled seeking passed the key through. |
| [Standalone player](../tools/player/) | Two clean builds produced identical ARM64 libraries. The installed DEX-free APK displayed 0:30 at frame 306 and advanced past 33 seconds. On the same API 34 guest, Home restored playback from 34,471 ms while playing and 30,000 ms while paused. |
| Player error after Home | A separate API 34 trial recorded an Android media error and a zero duration. The first diagnostic still reported a ready player. The diagnostic now rejects invalid samples and ends that trial. A successful seek submission alone cannot establish continued playback. |
| [Playback driver](../.agents/skills/verify-smarttube/SKILL.md#drive-diagnostic-playback) | One ARM64 trial exceeded the one-second limit between a frame and its position sample by 36 ms. The driver now reads the log before transferring the image. Three subsequent captures reached 30,099, 30,098 and 30,000 ms after key 3 and advanced past 33 seconds. Replay rejected the delayed pair, swapped frames, stale timestamps and a changed seek request. Inspect the toast separately. |
| Player lifecycle | The first Blood prototype lost its position on Home. A second restored the measured position and play intent on return in the same process. After process death the probe still autoplays its only clip while the instrumented original opens Browse. |
| TV search | On API 34 the original provider started without the launcher. Two DEX-free controls failed. One lacked the declared class and the stock suggestions provider lacked its required configuration. |

The [inventory](plan.md#what-the-original-packages) covers six runtime graphs and 24 merged manifests. The [stock host](https://github.com/anomalyco/blood/blob/v0.0.28/pkg/ui/android/host/native_activity.c) consumes character keys even when the app declines them. An experimental host change matched the instrumented original for key 3. Enabled seeking consumed only key-down. Disabled seeking consumed neither event.

The media probe used a virtual decoder. It reported 50 dropped frames during a seek. Physical hardware, streaming, upgrades, provider results, boot receivers and background services remain open. Preserve the original app while testing these paths. The [decisions](decisions.tsv) and [comparison differences](differences.tsv) exclude private captures.
