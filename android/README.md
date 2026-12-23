# Build and install Nox on Android

The development APK targets ARM64 devices running Android 11
or later. Use the same APK for the Pixel 8 and the 12th-generation Fire HD 8
(2022 and 2024, Fire OS 8). The game tries Vulkan first and falls back to
SDL's default renderer if Vulkan GPU initialization fails. The fallback
uses simpler lighting and spell effects and omits shader-only effects such
as bloom. SDL's Android joystick backend requires Android 12 for gamepad
rumble, RGB lights and motion sensors. The [specification](../docs/android/spec.md)
and [milestones](../docs/android/implementation-plan.md) describe the intended
release and its acceptance tests.

## Build on a Mac

Install Android Studio, Android SDK Platform 36.1, Android Build Tools 36.0.0,
Platform Tools and NDK 29.0.14206865. Make CMake 3.29 or later, Ninja, Python 3
and glslang available on `PATH`.

```sh
brew install cmake ninja glslang
cd android
export JAVA_HOME="/Applications/Android Studio.app/Contents/jbr/Contents/Home"
export ANDROID_HOME="$HOME/Library/Android/sdk"
./build.sh
```

Set `ANDROID_NDK_HOME` if the NDK is installed outside the SDK. The native
build uses the Git subtrees listed in [Native sources](../vendor/SOURCES.md).
A first build may download Gradle and Android build dependencies. Once those
are cached, use `./build.sh --offline` to build without downloads. The script
places generated code in `.work/` and writes the APK to
`app/build/outputs/apk/debug/app-debug.apk`. If the checkout moves, the script
creates a fresh native build cache for the new path.

The APK uses the build machine's Android debug signing key for personal testing.
Keep that key to update the existing installation. After authorizing USB
debugging on the device, run the following from the `android` directory.

```sh
"$ANDROID_HOME/platform-tools/adb" install -r app/build/outputs/apk/debug/app-debug.apk
```

## Import game files

If you already installed NoX Core on Mac with your GOG data, use its
`~/Library/Application Support/NoXCore/GameData` folder. Otherwise, run
`brew install innoextract` and unpack the GOG installer locally.

```sh
innoextract --gog --exclude-temp --output-dir "$HOME/Downloads/GameData" \
    'setup_nox_1.2_gog_v2_(93536).exe'
```

Transfer the extracted folder or a ZIP of it to the phone. To create a ZIP
from the Mac installation, run the following.

```sh
ditto -c -k --keepParent "$HOME/Library/Application Support/NoXCore/GameData" "$HOME/Downloads/NoxGameData.zip"
```

Open **Nox**, choose **Import ZIP** or **Select folder**, and tap **Play** once
the import completes. The phone keeps a private copy. Import checks all 107
stock campaign maps and the three class endings. The build uses only engine
and application resources. Your GOG installer and game data stay separate.

Use the Android launcher to verify or reimport game files and change touch
settings. The in-game **Menu** button opens the native save and pause menu.
From in-game **Options**, tap **Back** to return to the paused menu and
**Resume** to continue playing.

## Camera and controls

Pinch with two fingers on the playfield to zoom from 0.8× to 2.0×. Drag both
fingers together to pan. **Center** returns the view to your character and keeps
the zoom. A new movement command also recenters the view. Zoom persists between
sessions. Use **Touch settings → Reset zoom** to return to 1.0×.

The circular thumbstick and bronze-framed controls stay the same size as the
world zooms. Native panels, the minimap, and text such as signs scale with zoom.
They keep their screen anchors when you pan. Large panels stop growing when
they reach the available screen space. The five combat slots use the current spell or ability set. Use
the separate **Attack** button, potion shortcuts, and **Set** control as before.
Tap **Map** to show or hide the minimap in the upper-left corner. The Map
button stays lit while the map is open, and you can keep moving.

For a ground-targeted spell such as Meteor, tap its combat button or its slot
on the in-game spell bar. Touch the playfield to move the targeting cursor,
then lift your finger to cast at that spot. You can also drag directly from
the combat button to the target. Tap the selected combat button again or
tap **Menu** to cancel.

Open **Menu → Edit touch layout** to move the stick, combat buttons, or
utility buttons as a group. Drag a group anywhere in the safe screen area,
including across the edge of the game view. Tap **Save** to keep your positions,
or **Reset** and then **Save** to restore the original layout.

Tap **Inv** to reveal **Bag** and **Book**. Choosing one or touching elsewhere
hides the extra buttons. Drag an item from Bag onto **Item** to assign the
shortcut. Press and hold the assigned Item button, then tap **Clear shortcut**
to empty the slot.

Tap **Use** to pick up an item, talk to someone, or operate an object within
reach. If there are several choices, tap the one you want. The game keeps
running while the list is open. Touch outside the list to dismiss it.

## Transfer a campaign save

Quit gameplay before transferring saves. On the Mac, save slots live in
`~/Library/Application Support/NoXCore/UserData/Save`. Back up this folder
before replacing a slot.

- **Mac to Android**. Make a ZIP of the Mac `Save` folder. In the Android
  launcher choose **Import saves**, select the ZIP and choose which slots to
  restore. Confirm any occupied destination you want to replace.
- **Android to Mac**. Choose **Export saves** and copy the ZIP to the Mac.
  Open the ZIP and copy complete slot folders, including their nested maps,
  into the Mac `Save` folder while NoX Core is closed.

The launcher offers **Restore recovery save** when a completed interruption
snapshot exists. Choose a slot there and open it through **Solo**.

## Verification status

The API 30 APK installed over the previous build on an ARM64 Android 16
emulator. Hashes for the installed game-data manifest, a stock game file,
saves and touch settings matched after the update. The updated game loaded
a Conjurer save in airplane mode with Vulkan and wrote a recovery save on
screen lock. With Vulkan disabled, it loaded a Wizard autosave using
OpenGL ES. Physical Fire HD 8 and Pixel 8 checks are pending for this APK.

The debug-signed ARM64 APK passes signature and 16 KB alignment checks.
Inspection found only declared engine and app resources. The GOG installer
was present in the checkout during the build.

- Imported a separately supplied ZIP on a Pixel 6 emulator, reached the
  Warrior campaign in airplane mode, moved with the thumbstick and wrote a
  normal save. An in-place APK update preserved the game files and saves.
- Reimported an extracted folder, verified its checksums and loaded a save
  offline. A ZIP with missing game files left the active copy in place. Force
  stopping the first launch of a staged replacement restored the previous
  copy on restart and preserved the original save.
- Loaded a Conjurer slot from Mac NoX Core on Android, then exported an Android
  recovery checkpoint and loaded it in an isolated Mac NoX Core profile.
  Moving via tap-to-move kept the inventory open with auto-close disabled.
  Long-press showed a drop prompt, and dragging assigned an item shortcut.
- Started the Wizard campaign offline, entered a name with the phone keyboard,
  dismissed the enlarged opening dialogue by touch and checked that the
  thumbstick closes the inventory when auto-close is enabled.
- Pressing Home and locking the emulator each wrote a recovery checkpoint.
  Returning to the current activity showed **Tap to resume**. After a force
  stop, the launcher restored the newer checkpoint to an empty slot and the
  engine loaded it. The recovery copy and the original campaign slot were
  both preserved.

The owner confirmed that the earlier APK runs on a physical Pixel 8. Android
0.1.1 installed over that build on the emulator and preserved the active game
data, touch settings and saves. An Android export also loaded in a fresh
emulator installation. The [release results](../docs/android/implementation-plan.md#release-results)
track the campaign checks and the remaining Pixel 8 measurements.

For 0.1.2, emulator checks covered both pinch limits, both finger-lift orders,
pan and recenter, zoom reset and persistence, and screen-lock recovery. The
HUD was checked in both landscape orientations, in the Conjurer dungeon
and in the Wizard opening. Touch tests included steering while casting,
tap-to-move after panning, talking to an NPC, and dragging a spell or item
onto the new controls. Physical Pixel 8 touch reach and frame pacing still
need verification for this build.


For 0.1.3, the emulator reached 2× and retained it after restart. Reset zoom
cleared the saved magnification. Stock signs grew with zoom, stayed anchored
through a pan, and wrapped clear of the touch HUD at the largest Text Size.
The emulator checks also covered scaled inventory and spellbook drags, native
dialogue and pause windows, and opening a live shop and selecting its stock in the opposite
landscape orientation. An in-place update preserved saves, touch settings, and
imported game data. Physical Pixel 8 verification remains open for this build.
