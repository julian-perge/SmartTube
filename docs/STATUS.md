# Blood port status

The [plan](plan.md) starts with SmartTube 33.07 at `a4e27f4b`. M0 and M1 are open. All production builds still use the original app.

| Check | Observation |
| --- | --- |
| Original F-Droid debug build | JDK 17 produced ARM64, ARMv7, x86 and universal APKs. All four contain 20 DEX files. The manifest sets a minimum of API 21. |
| Original `PlayerUIControllerTest.numberKeySeekConsumesEvent` | One test passed on JDK 11. On JDK 17, Robolectric 4.6.1 failed during teardown with unsupported class file major version 61. |
| ARM64 Android TV API 34 | The debug APK launched into Browse. Android recorded a dependency death for the font provider on the first run. On relaunch D-pad Right moved focus one card. |
| Package inspection | The reader accepted three splits. The universal APK exceeded its decompression limit. SDK inspection found all three ABIs, and the ZIP listing confirmed the DEX count. |
| Rebuild | A fresh checkout reproduced the four APK entry lists, API levels and ABI declarations. File hashes differed. Keep the original files for comparisons. |
| Original launch sample | Five cold launches reached Browse and moved focus right. Median activity display time was 1,369 ms (1,168 to 2,617). These were debug runs with existing app data and software graphics. |
| Signed Blood diagnostic APK | ARM64 TV API 34 rendered the UI and delivered key 3. With a fixed duration the app requested 30,000 ms. Disabled seeking and unknown duration issued no request. Process recreation restored focus. The APK contained no DEX. |
| Portable Blood command | Blood Wasm compiled through wasm2c linked for ARMv7 and x86 at API 17 and ARM64 at API 21. All 11 ARM64 command results matched the desktop on API 34. The portable APK has no activity. Execution on 32-bit and older Android remains open. |
| Live playback | The original did not open the local MP4 through either intent route. Neither the host test nor the fixed-duration diagnostic shows the player actually seeking. |

The [inventory](plan.md#what-the-original-packages) covers six runtime graphs and 24 merged manifests. The native host consumes character keys at the Android boundary even if the Blood handler declines the seek. Check that behavior against the original before adopting the host. The [host source](https://github.com/anomalyco/blood/blob/v0.0.28/pkg/ui/android/host/native_activity.c) also requires a 64-bit frame token.

Next, test real playback, cold component starts and the older Android targets. No upgrade or comparative performance verdict yet. Keep the [decisions](decisions.tsv) and [comparison differences](differences.tsv) separate from raw device captures.
