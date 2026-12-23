# Nox for Android phones

The first release is a personal, directly installable APK for a Google Pixel 8.
A player supplies their own Nox files, plays offline with touch controls, and
can finish the Warrior, Wizard and Conjurer stories. They can move campaign
progress between Android and NoX Core on Mac.

This is a planning specification. The [implementation plan](implementation-plan.md)
lists the proposed design, build order and release checks. The
[shared brief](https://chatgpt.com/space/page_5c86b81914788191bea57016cb8f4c61)
includes the interactive control sketch.

## Installation and ownership of files

**The APK must contain zero original Nox game files.** The build must succeed
without access to a GOG installer, an extracted copy, or a player's saves.
The player supplies data after installation. The initial import screen must
work before any Nox images, fonts or sounds are available.

| Content | Source | Lifetime |
| --- | --- | --- |
| App, engine and startup resources | Signed APK | Installed and updated together |
| Original game data | Player-selected ZIP or extracted folder | Copied to private storage and replaced only after validation |
| Characters, campaign saves and recovery | Gameplay or a separate save import | Independent of game data replacement |
| Controls and preferences | Player settings | Persist through restarts, updates and data replacement |
| Exported save ZIP | Player-initiated export | Stored at a destination the player chooses outside private app storage |

Use a stable signing identity and application ID for in-place upgrades. Explain
how to export progress before uninstalling or clearing app storage. The first
release covers personal installation and single-player play. Public distribution,
multiplayer, cloud sync and on-phone EXE extraction are outside this release.

## First launch and game data

1. Offer **Import ZIP** and **Select Folder** through Android's file picker.
   A player with the [Mac installation](../../android/README.md#import-game-files) can select a transferred
   copy of `~/Library/Application Support/NoXCore/GameData` or a ZIP of it.
2. Accept the files at the archive root or inside one enclosing game folder.
   Show progress and allow cancellation. Explain missing files, an unreadable
   source or insufficient space and let the player retry.
3. Validate the staged files before activating them. On success, launch the
   game and show the original menu. On later launches use the private copy,
   even when the source has moved or the phone is offline.

### Settings → Game Data

| Action | Expected behavior |
| --- | --- |
| Storage information | Show space used by game data and saves separately. |
| Verify Game Files | Check required files and compare the installed copy with sizes and checksums recorded at import. List missing or changed files and offer reimport. |
| Reimport Game Data | Accept either source type. Validate a new copy before switching at the main menu. Preserve saves, preferences and the last working installation on failure. |

Verification detects changes since import. Initial validation must also check
that the files are usable by the engine. If the active copy cannot start, make
the import screen reachable without entering the game.

## Playing on a phone

Use the original artwork from the imported files and retain the main menu
animations. Enlarge character creation controls and dialogue text. Make each
response tappable. Provide larger shop icons, explicit **Buy** and **Sell**
buttons, touch-friendly settings, a larger inventory grid and swipeable
spellbook pages. Keep important controls clear of cutouts and system gestures.

### Movement and combat

The player can switch schemes in Settings. Remember the selection across launches.

| Action | Thumbstick with assisted aim (default) | Tap-to-move |
| --- | --- | --- |
| Move | Steer with the left thumb. | Tap walkable ground to set a destination. |
| Attack or cast | Tap the action for assisted targeting. Ground-targeted spells show a cursor for choosing a location. Drag from the action to aim and release to use it. Drag back to the button center to cancel. | Select the action, then tap a creature or ground location. The targeting tap keeps the previous movement destination. |
| Move while casting | Keep steering while the right thumb aims. | Continue toward the destination during targeting. |

Keep **five visible spell or ability buttons** within reach of the right thumb
during combat. Provide a separate set switch. Drag a spell from the book onto
a slot to assign it. Use the same layout for Warrior abilities.

Preserve the engine's distinction between self, creature and ground targets.
Self-casts need no target tap. A selected ground point must stay fixed in the
world if the camera moves or an enemy crosses it. Cancelling an aim must
consume neither mana nor a charge.

### Inventory and spellbook

The world stays live while either panel is open. Enemies can still attack.

| Close panels on movement | Moving the stick or tapping ground outside the panel |
| --- | --- |
| On (default) | Close the panel and move in one gesture. |
| Off | Move with the panel still open. Keep the stick or part of the playfield accessible. |

Only a new movement command triggers auto-close. A touch that starts in a
panel belongs to that panel until released or cancelled. A player can steer
with one finger while another selects an item or spell.

| Gesture | Result |
| --- | --- |
| Tap an inventory item | Inspect details and available actions. |
| Double-tap | Use, equip or unequip exactly once. |
| Drag and drop | Rearrange items or assign a shortcut. |
| Long-press | Show actions including **Drop**. Wait for the player's choice. |
| Tap a health or mana shortcut | Drink one potion immediately when available. |

## Local saves and transfers

Keep manual saves, the normal autosave and interruption recovery distinct.
Use the Mac NoX Core 0.1.8 save format as the compatibility target. Verify
compatibility by loading real campaigns in both directions.

**Save transfers are independent of game data import.** On Mac, the source is
`~/Library/Application Support/NoXCore/UserData/Save`. Each campaign slot must
travel as a unit, including the character and all nested saved maps. A slot
from the Mac installation illustrates the layout.

```text
Save/
  SAVE0001/
    Player.plr
    Con01A/
      Con01A.map
```

1. Export a ZIP containing complete campaign slots under `Save/`. Let the
   player choose its destination. Keep game assets, transient working files
   and device preferences out of the export.
2. On Android, let the player inspect a save ZIP, select individual saves
   and choose a destination for each. Show character, class and available
   progress information. Suggest free slots first.
3. If a destination is occupied, show both saves and ask before replacing it.
   If all slots are full, allow skipping or explicit replacement. Prevent two
   incoming saves from sharing a destination.
4. Validate the selected slots before committing. Preserve existing progress
   on cancellation or failure. Leave unrelated slots untouched.

For the return trip, document how to quit the Mac game, back up its Save
folder and place complete exported slot folders in it. Test with copies.

## Interruptions and recovery

| Event | Required behavior |
| --- | --- |
| Switch apps, lock the phone or lose control to a call | Pause gameplay and audio immediately. Clear held touches. Request a separate recovery save when the game can safely take one. |
| Return while the game is still in memory | Show **Resume**. Keep the current session and respect any pause already active before the interruption. |
| Android closes the process | On launch, offer the last valid recovery point with character and time. Keep normal load options available. |
| Saving is unsafe or interrupted | Preserve the previous complete recovery point. If none exists, offer ordinary saves or the main menu. |

Recovery is best effort. Android can suspend execution before the engine
finishes writing. Never present a partial or older save as the exact moment
of interruption.
