# Browse on Fire TV

This isolated diagnostic displays the first two cards of a synthetic row on AFTSSS, Fire OS PS7718.5828N, API 28, armeabi-v7a. Blood handles navigation and binding. Android measures and draws the text. Image blocks stand in for artwork. The probe has no network access, installed account dependency or playback path.

## Build from the repository root

Use Blood 0.0.29, JDK 21, Android platform 34, build tools 34.0.0 and NDK 29.0.14206865. Set ANDROID_HOME, JAVA_HOME and NDK to those installations. Set HOST to the host directory name in the NDK toolchain. The following commands use Bash, zip, unzip, cmp and WABT 1.0.37. Use the matching wasm2c runtime sources for W and the directory containing wasm-rt.h for INC.

```bash
set -euo pipefail
ROOT=$(mktemp -d "${TMPDIR:-/tmp}/browse.XXXXXXXX")
D="$ROOT/stage"
mkdir -p "$D/common" "$D/out/lib/armeabi-v7a"
cp -R common/blood "$D/common/"
cp -R tools/browse/app tools/browse/res "$D/"
cp tools/browse/{activity.c,AndroidManifest.xml,stable.txt} tools/player/workspace.blood "$D/"
cd "$D"
export BLOOD_DB="$ROOT/db" BLOOD_JOBS=2 BLOOD_NO_VERDICT_CACHE=1
T=$NDK/toolchains/llvm/prebuilt/$HOST/bin
A=$ANDROID_HOME/build-tools/34.0.0
blood --frozen check
blood --frozen lint
blood --frozen test
blood --frozen test --release
blood --frozen test --engine vm
(cd app && PATH="$T:$PATH" BLOOD_CC="$T/clang" BLOOD_WASM_LD="$T/wasm-ld" BLOOD_CPU=-mno-simd128 blood --frozen build --release --emit cdylib --target wasm32-unknown-unknown -o ../out/grid.wasm)
wasm-validate --disable-simd out/grid.wasm
wasm2c -n grid out/grid.wasm -o out/grid.c
"$T/clang" --target=armv7a-linux-androideabi28 -mfpu=vfpv3-d16 -O2 -ffp-contract=off -DWASM_RT_USE_MMAP=0 -I"$W" -I"$INC" -Iout -fPIC -shared -Wl,-z,defs,-soname,libbrowse.so activity.c out/grid.c "$W/wasm-rt-impl.c" "$W/wasm-rt-mem-impl.c" -landroid -llog -lm -o out/lib/armeabi-v7a/libbrowse.so
"$A/aapt2" compile --dir res -o out/resources.zip
"$A/aapt2" link -I "$ANDROID_HOME/platforms/android-34/android.jar" --manifest AndroidManifest.xml --stable-ids stable.txt -o out/base.apk out/resources.zip
cd out
zip -0 -X base.apk lib/armeabi-v7a/libbrowse.so
"$A/zipalign" -p 4 base.apk aligned.apk
"$JAVA_HOME/bin/keytool" -genkeypair -alias probe -keystore diagnostic.p12 -storepass disposable -keyalg RSA -keysize 2048 -validity 2 -dname CN=Disposable
"$A/apksigner" sign --ks diagnostic.p12 --ks-pass pass:disposable --min-sdk-version 28 --v1-signing-enabled true --out browse.apk aligned.apk
"$A/apksigner" verify --verbose --min-sdk-version 28 --max-sdk-version 28 browse.apk
"$A/zipalign" -c -p 4 browse.apk
"$A/aapt2" dump permissions browse.apk
"$A/aapt2" dump resources browse.apk
"$A/aapt2" dump xmltree browse.apk --file res/layout/card.xml
unzip -Z1 browse.apk | LC_ALL=C sort > actual
printf '%s\n' AndroidManifest.xml META-INF/MANIFEST.MF META-INF/PROBE.RSA META-INF/PROBE.SF lib/armeabi-v7a/libbrowse.so res/layout/card.xml res/layout/screen.xml resources.arsc | cmp - actual
unzip -p browse.apk lib/armeabi-v7a/libbrowse.so | cmp - lib/armeabi-v7a/libbrowse.so
```

Check that the compiled IDs agree with stable.txt. Look up the IDs for main_image, clip_info and progress in the resource table and locate those elements in the compiled layout. Require heights of 221, 41 and 6 px respectively. Changing clip_info to 42 px must fail this check even when the IDs still match. The APK must contain only the listed entries and request no permissions. Keep the test signing key disposable.

## Verify on the Stick

Confirm the device build, ABI, 1920 by 1080 display and 320 dpi before installation. Use the selected device serial for every command. Check `pm list packages -u` and stop if `local.blood.browse28` already exists. Install without replacement and compare the installed APK digest with the local build. Start `local.blood.browse28/android.app.NativeActivity`.

Use a separate AFTSSS reference set on PS7718.5828N. In the isolated SmartTube 33.07 F-Droid debug build at `a4e27f4b`, start on the first card in the first Browse row. Capture the settled hierarchy there and after Right, Left, Down and Up. Require one focused card in each capture. Its zero-based row and column must be (0,0), (0,1), (0,0), (1,0) and (0,0), in that order. Keep the older AFTKA captures separate.

Capture a screenshot and hierarchy for each of the six probe states before Back. Match the two leftmost cards in the corresponding focused reference row by column. Compare the outer bounds and the rectangles for `main_image`, `clip_info`, `info_field`, `title_text` and `content_text` exactly. Require 60 matches for launch and the four moves. For the 12 additional matches after Home and reopen, reuse the original Down hierarchy and require the probe picture to match its own Down picture. This checks probe restoration only. The original app's Home behavior needs a separate comparison. Record key edges and focus tokens from the Browse28 log.

| Input | Token | Expected change |
| --- | ---: | --- |
| Launch | 2660 | First card enlarged, 33 percent progress on the left and New on the right |
| Right | 2661 | Second card enlarged |
| Left | 2660 | Initial picture restored |
| Down | 5222 | Japanese text, Live on the left and 80 percent progress on the right |
| Home and reopen | 5222 | Same second row and picture |
| Up | 2660 | Initial picture restored |
| Back | 2660 | Both edges handled and the activity exits |

Reject a missing state, a changed row on return or a mismatched rectangle. Substituting the initial hierarchy for Right must fail. Verify the installed digest again before removing only the test package. Keep the original application and its data intact.

The fixture omits animation, marquee scrolling, live artwork, click handling, pagination and service calls. Removing this directory leaves the existing TV and player builds unchanged.
