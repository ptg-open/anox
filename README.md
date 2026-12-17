# Install Nox on an Apple Silicon Mac

NoX Core 0.1.8 runs Nox on macOS 26 or later using the game files from your
GOG copy. This guide uses the English GOG offline installer
`setup_nox_1.2_gog_v2_(93536).exe`.

## Install with the script

Put the GOG installer next to `install.sh`. From this folder, run:

```sh
bash install.sh
```

If the installer is elsewhere, pass its path. You can also pass an already
downloaded release ZIP as the second argument.

```sh
bash install.sh "$HOME/Downloads/setup_nox_1.2_gog_v2_(93536).exe"
```

The script uses [Homebrew](https://brew.sh/) to install `innoextract` if needed.
It verifies the NoX Core download, installs the app in `~/Applications`, and
puts the GOG files in `~/Library/Application Support/NoXCore/GameData`. You can
rerun the script to fill in a missing app or data folder. It reuses existing
installations that pass its checks.

## Install manually

1. Install [Homebrew](https://brew.sh/) if needed, then run
   `brew install innoextract`.
2. From the folder containing the GOG installer, run the following. The
   `--gog` option tells `innoextract` to handle GOG's installer packaging.

   ```sh
   support="$HOME/Library/Application Support/NoXCore"
   mkdir -p "$support"
   mkdir "$support/GameData" &&
     innoextract --silent --gog --exclude-temp --output-dir "$support/GameData" \
       'setup_nox_1.2_gog_v2_(93536).exe'
   ```

   If `GameData` already exists, use the existing installation or move that
   folder aside before extracting again. Files such as `thing.bin` and
   `video.bag` should be directly inside `GameData`.
3. Download `NoXCore-macOS-arm64-0.1.8.zip` from the
   [NoX Core 0.1.8 release](https://github.com/Avrutskiy/NoXCore-Mac/releases/tag/v0.1.8).
   Run `shasum -a 256` on the ZIP and compare the result with this SHA-256:

   ```text
   668cf0259ae1b62c727d06a53424773855d4007a9490c99cac17f5a76539b8ed
   ```

4. Unzip the verified download and move `NoX Core.app` into your user
   Applications folder (`~/Applications`). Create that folder if needed.

## Play

Double-click **NoX Core** in Finder and choose **Solo** to start or load a
campaign. The community build is ad-hoc signed, so macOS may prompt when you
first open it. NoX Core stores campaign saves in
`~/Library/Application Support/NoXCore/UserData/Save`.
