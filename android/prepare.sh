#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

revision=404361b02566731d4c62afd9ec4bb11a0e437c2b
mkdir -p .work

extract_pinned() {
    local name="$1" url="$2" hash="$3" archive stamp
    archive=".work/$name-$hash.tar.gz"
    stamp=".work/$name/.source-$hash"
    if [[ -f "$stamp" ]]; then return; fi
    if [[ ! -s "$archive" ]]; then
        curl -fLSs --retry 2 "$url" -o "$archive.part"
        mv "$archive.part" "$archive"
    fi
    printf '%s  %s\n' "$hash" "$archive" | shasum -a 256 --check
    rm -rf ".work/$name" ".work/$name.extract"
    mkdir ".work/$name.extract"
    tar -xzf "$archive" --strip-components 1 -C ".work/$name.extract"
    touch ".work/$name.extract/.source-$hash"
    mv ".work/$name.extract" ".work/$name"
}

extract_pinned upstream "https://codeload.github.com/mordentral/NoXCore/tar.gz/$revision" \
    c263dbeff9e8a488d7c523036da545caf05fd71952874c17f407e51b432cd581
extract_pinned sdl https://github.com/libsdl-org/SDL/releases/download/release-3.4.16/SDL3-3.4.16.tar.gz \
    7322236cd12090c3eb40b9728be4d49c76f66ad17d04369584d4ecad5cf77c68

python3 native/prepare.py .work/upstream .work/engine
