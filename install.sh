#!/bin/bash
set -euo pipefail

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}

[[ $# -le 2 ]] || fail "Usage: bash install.sh [GOG-installer.exe] [NoX-Core-release.zip]"
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] ||
    fail "Run this in a native Apple Silicon terminal on macOS."
macos_version="$(sw_vers -productVersion)"
[[ "${macos_version%%.*}" -ge 26 ]] || fail "NoX Core requires macOS 26 or newer."

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
installer="${1:-$script_dir/setup_nox_1.2_gog_v2_(93536).exe}"
version=0.1.8
archive_sha256=668cf0259ae1b62c727d06a53424773855d4007a9490c99cac17f5a76539b8ed
applications="$HOME/Applications"
support="$HOME/Library/Application Support/NoXCore"
app="$applications/NoX Core.app"
data="$support/GameData"
app_stage=
data_stage=

cleanup() {
    if [[ -n "$app_stage" ]]; then rm -rf -- "$app_stage"; fi
    if [[ -n "$data_stage" ]]; then rm -rf -- "$data_stage"; fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

check_data() {
    [[ -s "$1/thing.bin" && -s "$1/nox.csf" && -s "$1/video.bag" &&
        -s "$1/Audio.bag" && -s "$1/maps/War01a/War01a.map" ]]
}

if [[ -e "$app" || -L "$app" ]]; then
    codesign --verify --deep --strict "$app" ||
        fail "The existing app failed signature verification. Move it aside before running the installer."
    printf 'Using existing app at %s\n' "$app"
else
    mkdir -p "$applications"
    app_stage="$(mktemp -d "$applications/.noxcore-install.XXXXXXXX")"
    archive="${2:-$app_stage/NoXCore.zip}"
    if [[ $# -lt 2 ]]; then
        printf 'Downloading NoX Core %s\n' "$version"
        curl --fail --location --silent --show-error --retry 2 --output "$archive" \
            "https://github.com/Avrutskiy/NoXCore-Mac/releases/download/v$version/NoXCore-macOS-arm64-$version.zip"
    fi
    # Read through stdin so the checksum works with spaces in the archive path.
    checksum="$(shasum -a 256 < "$archive")"
    [[ "${checksum%% *}" == "$archive_sha256" ]] || fail "NoX Core ZIP checksum mismatch."
    ditto -x -k "$archive" "$app_stage"
    codesign --verify --deep --strict "$app_stage/NoX Core.app"
fi

if [[ -e "$data" || -L "$data" ]]; then
    check_data "$data" ||
        fail "The existing GameData is incomplete. Move it aside before running the installer."
    printf 'Using existing game data at %s\n' "$data"
else
    [[ -f "$installer" ]] || fail "GOG installer not found at $installer"
    export PATH="/opt/homebrew/bin:$PATH"
    if ! command -v innoextract >/dev/null; then
        command -v brew >/dev/null || fail "Install Homebrew from https://brew.sh/ and run this script again."
        brew install innoextract
    fi
    printf 'Extracting your GOG game files\n'
    mkdir -p "$support"
    data_stage="$(mktemp -d "$support/.noxcore-install.XXXXXXXX")"
    innoextract --silent --gog --exclude-temp --output-dir "$data_stage/GameData" "$installer"
    check_data "$data_stage/GameData" || fail "Extraction did not produce the expected Nox game files."
fi

if [[ -n "$data_stage" ]]; then
    mv -n "$data_stage/GameData" "$support/"
    [[ ! -e "$data_stage/GameData" ]] || fail "GameData appeared during installation. The existing folder was preserved."
fi
if [[ -n "$app_stage" ]]; then
    mv -n "$app_stage/NoX Core.app" "$applications/"
    [[ ! -e "$app_stage/NoX Core.app" ]] || fail "NoX Core.app appeared during installation. The existing app was preserved."
fi
printf 'Open NoX Core from Finder or run:\n  open "%s"\n' "$app"
