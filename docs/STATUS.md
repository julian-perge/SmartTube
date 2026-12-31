# Blood port status

The [plan](plan.md) starts with SmartTube 33.07 at `a4e27f4b`. M0 and M1 are open. The original app is still the only verified launch path.

| Check | Observation |
| --- | --- |
| Original F-Droid debug build | JDK 17 produced ARM64, ARMv7, x86 and universal APKs. All four contain 20 DEX files. The manifest sets a minimum of API 21. |
| Original `PlayerUIControllerTest.numberKeySeekConsumesEvent` | One test passed on JDK 11. On JDK 17, Robolectric 4.6.1 failed during teardown with unsupported class file major version 61. |
| ARM64 Android TV API 34 | The debug APK launched into Browse. Android recorded a dependency death for the font provider on the first run. On relaunch D-pad Right moved focus one card. |
| Package inspection | The reader accepted three splits. The universal APK exceeded its decompression limit. SDK inspection found all three ABIs, and the ZIP listing confirmed the DEX count. |
| Other variants and devices | Open. No playback, upgrade, performance or replacement parity verdict yet. |

Next, exercise a known clip through the installed player, compare native and portable targets, and inventory dependencies. Keep the [decisions](decisions.tsv) and [comparison differences](differences.tsv) separate from raw device captures.
