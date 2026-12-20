# Android implementation plan

Build a personal Pixel 8 APK in six milestones. The [product specification](spec.md)
defines player-facing behavior. This document proposes the technical approach
and the checks required before calling each milestone complete.

The first playable build is **M2**. It tests the whole path from installing
an empty app to reloading a campaign. **M6** requires all three campaigns
and the full phone interface.

| Milestone | Depends on | What the player can test |
| --- | --- | --- |
| M1 · Android startup | — | Install the APK and reach the import screen. |
| M2 · First campaign session | M1 | Import a folder, start a Warrior, move, save and reload offline. |
| M3 · Game data management | M2 | Import a ZIP, verify files and safely replace a copy. |
| M4 · Touch controls and menus | M2 | Play all three classes using either touch scheme. |
| M5 · Saves and recovery | M2 | Transfer progress between Mac and phone and recover after interruptions. |
| M6 · Personal release | M3, M4 and M5 | Install an update, finish each story and keep progress. |

M3–M5 can proceed independently once M2 establishes storage paths, the game
loop and the save format. Test them together before the release build.

## Proposed architecture

- **Build.** Keep the Android Gradle project under `android/`. Start from [NoX Core revision 404361b](https://github.com/mordentral/NoXCore/tree/404361b02566731d4c62afd9ec4bb11a0e437c2b).
  Pin source and tool versions. Keep Android-specific changes reviewable
  separately from upstream updates.
- **Android layer.** Kotlin owns first launch, system file pickers, import
  progress, private directories, save transfers and lifecycle notifications.
  Use the [Android document picker](https://developer.android.com/training/data-storage/shared/documents-files)
  for user-selected sources and export destinations.
- **Native layer.** Build the C++ engine and SDL3 client with the NDK and
  CMake. Use the [SDL Android entry point](https://wiki.libsdl.org/SDL3/README-android)
  and Vulkan shaders. Keep campaign simulation, rendering, audio, targeting
  and save serialization in the engine. Adapt the in-game interface there.
- **Boundary.** Pass validated local game and user directories to the native
  client at startup. Return to the launcher on missing data. Exchange lifecycle
  and save-completion events across the boundary. Only swap active game files
  after the engine has released them.

Use one ARM64 APK with Android 11 as the minimum for the Pixel 8 and the
12th-generation Fire HD 8. Use an adaptive landscape layout and a target of
60 fps on the Pixel 8. The Mac's Pixel 6 emulator can test workflows at
2400 × 1080. On the Fire HD 8, record the renderer selected at startup and
check offline campaign play, audio, touch and zoom, game-data import, save
and load, screen-lock recovery, and frame pacing during combat. On the
Pixel 8, check that an in-place update still uses Vulkan and retains game
data, saves and touch settings.

## M1 · Android startup

1. Check the Android SDK, install the missing NDK and configure CMake. Pin the
   Gradle wrapper and native dependencies. Build the SDL application as an
   Android shared library. Compile shaders for Vulkan and make the engine's
   own fonts and translations available to its native file readers.
2. Build from a clean checkout with `NOX_GAME_DIR` unset. Limit packaged assets
   to declared engine and app resources. Keep the project-root EXE and local
   Mac installation outside all asset and packaging inputs.
3. Start in the Android import screen. Exercise native library loading, a
   simple GPU draw, audio startup and surface recreation in a diagnostic test
   using only app resources.

**Pass when** the APK installs and starts on the Pixel 8, the diagnostic resumes
after a screen lock, and inspection of the APK confirms the allowed file list.
Check [16 KB native library alignment](https://developer.android.com/guide/practices/page-sizes).
Resolve startup or shader failures before building the touch interface.

## M2 · First offline campaign session

1. Copy a player-selected game folder into a private staging directory.
   Validate it, activate it and pass local paths to the engine. Use separate
   locations for game data, saves and settings from the first build.
2. Start Solo through the game menu. Wire basic movement, interaction, attack,
   dialogue and save/load controls for one Warrior session. Test a Wizard
   spell early to expose aiming or shader issues.
3. Keep [Solo's local server](https://github.com/mordentral/NoXCore/blob/404361b02566731d4c62afd9ec4bb11a0e437c2b/noxsdl/src/main.cpp#L518)
   on loopback. Declare the [socket permission](https://developer.android.com/reference/android/Manifest.permission#INTERNET)
   and disable external discovery and update checks for this build.
4. Test the interruption path now. Trace the time between a save request,
   an eligible engine tick, a completed write and Android suspension. Exercise
   normal play, dialogue and map transitions. Record when a fresh save is
   possible without delaying pause.

**Pass when** the player can disconnect the source, enable airplane mode,
start Chapter 1, move, hear dialogue, save, quit and reload at the same
position. Verify that locking the phone stops combat and audio and that a
failed interruption save leaves the existing slot readable.

## M3 · Game data management

Use one validation and activation path for both folder and ZIP imports.

- Detect the game root, preserve subdirectories and resolve mixed-case names
  consistently. Reject ambiguous duplicates, unsafe paths and links that could
  escape staging. Check space during extraction. Skip unrelated executables,
  desktop settings and loose mods. Preserve stock maps and their embedded scripts.
- Extend the [engine's basic detection](https://github.com/mordentral/NoXCore/blob/404361b02566731d4c62afd9ec4bb11a0e437c2b/noxcore/src/io/game_dir.cpp#L199)
  with graphics indexes, text, audio, window definitions and campaign map
  checks. Test mixed case with `maps/wiz01a/Wiz01A.map`.
- Record checksums for accepted files. Activate a validated directory by
  atomically replacing a small active-directory record. Keep the previous
  copy until the replacement opens successfully. On restart, discard only
  abandoned staging data and return to a known usable copy.
- Expose verification, reimport and storage usage under **Settings → Game Data**.

**Pass when** both sources work offline, a missing map and a changed file
are detected, and cancelled, malformed, low-space or interrupted replacements
preserve the previous campaign. Verify that a successful reimport retains
settings and saves. Repeat the APK content check with the EXE present locally.

## M4 · Touch controls and phone interface

1. Route SDL finger events by pointer ID. Each gesture belongs to one control
   or the world until release or cancellation. Suppress duplicate emulated mouse
   events and clear inputs when the app loses focus.
2. Reuse [controller aiming](https://github.com/mordentral/NoXCore/blob/404361b02566731d4c62afd9ec4bb11a0e437c2b/noxsdl/src/pad/pad_aim.cpp#L282)
   and separate movement from aim. Add the two movement schemes, five visible
   slots, set switching and potion shortcuts. Preserve a selected world point
   through camera movement and use the engine's rules if a creature disappears.
3. Adapt menus, dialogue, character creation, shops, inventory and spellbook
   as described in the spec. Persist both control settings. Keep panels live
   and movement available when auto-close is disabled.

**Pass when** a Warrior, Wizard and Conjurer can each create a character,
fight, loot, trade and advance a quest using only touch. Check both schemes
with auto-close on and off. Test steering during casting, cancelled drags,
ground targeting beside an enemy and assigning a shortcut while moving.
Confirm one gesture triggers one intended action.

## M5 · Save transfers and recovery

1. Read and write complete campaign slots in the [Mac-compatible Save tree](https://github.com/Avrutskiy/NoXCore-Mac/blob/v0.1.8/macos/BUILDING.txt#L47).
   Validate ZIP paths and selected slots before writing. Stage imports and
   preserve old slots until all selected replacements commit. Recover from a
   partial import on the next launch.
2. Add the selection and conflict review from the spec. Export only completed
   campaign slots. Use test copies for Mac round trips.
3. Immediately freeze player input, simulation and audio on interruption.
   Request an independent recovery snapshot at a safe engine boundary. Keep
   the last complete recovery copy until its successor is validated. Avoid
   blocking [Android lifecycle callbacks](https://developer.android.com/guide/components/activities/activity-lifecycle#onpause).
   Reuse the current session on a warm return and offer a timestamped recovery
   on a cold start after interruption.

**Pass when** Mac → Android → Mac and Android → fresh Android transfers preserve
quest state, inventory, character and map location. Test empty, occupied and
full slot lists, declined overwrites, corrupt ZIPs and interrupted writes.
Lock during combat and force process termination during a test save. Confirm
that an older complete recovery remains playable and ordinary saves survive.

## M6 · Personal release

- Complete all three campaigns on the Android build. Record each class,
  chapter transitions, final encounter and ending. Include a save/reload,
  an interrupted session and a control-scheme switch in each playthrough.
- Measure frame times on the Pixel 8 during normal movement, a spell-heavy
  fight and extended play. Report sustained performance against the 60 fps
  target, any thermal slowdown, audio issues or control overlap.
- Install the signed APK over an earlier build using the same signing key and
  application ID. Keep signing material outside the repository. Check a clean
  install, offline startup, upgrade persistence and the final APK contents.

**Pass when** the physical Pixel 8 runs all three campaigns through their endings,
the data and save tests pass on the release build, and the update retains the
player's existing installation. Record measured frame rates alongside this result.

**Deliver** the Android source and pinned build instructions, signed personal
APK with checksum, Mac-to-phone install and update steps, game-data preparation
and save-transfer instructions, and the test results. Identify any unverified
device behavior or incomplete campaign path explicitly.


### Release results

The owner confirmed that the earlier APK works on a physical Pixel 8. The
0.1.1 emulator upgrade retained the selected game data, touch settings and
campaign saves. The signed APK passed the original-data exclusion and 16 KB
alignment checks. A fresh test installation copied the supplied game ZIP and
loaded an imported Android Conjurer save offline. The 0.1.1 launcher verified
the complete installation and rejected a ZIP missing the Conjurer finale.
The active copy, touch settings and save checksums were unchanged after the
rejected import.

| Campaign | Opening played on emulator | Chapter 11 map loaded directly | Ending movie played separately | Full playthrough |
| --- | --- | --- | --- | --- |
| Warrior | Yes | War11a | Yes | Pending |
| Wizard | Yes | Wiz11a | Yes | Pending |
| Conjurer | Save loaded | Con11a | Yes | Pending |

The emulator shop fixture verified swipe scrolling, a purchase confirmation
opened by a tap, cancellation and switching to Sell. Live buying and selling
during a campaign, the chapter-to-ending playthroughs and sustained Pixel 8
frame times remain release acceptance checks.
