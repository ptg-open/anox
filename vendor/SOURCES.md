# Native sources

The Android build uses the squashed Git subtrees below. NoX Core sets the native dependency
versions. Android patches live in `android/native` and are applied to a generated copy in
`android/.work/engine`.

| Subtree | Upstream and revision | License |
| --- | --- | --- |
| `noxcore` | [mordentral/NoXCore](https://github.com/mordentral/NoXCore), `main` at `240d113ee96dff656581a62519f3d4ce0695faad` | GPL-3.0. See LICENSE, NOTICE and THIRD_PARTY_NOTICES. |
| `sdl` | [libsdl-org/SDL](https://github.com/libsdl-org/SDL), `release-3.4.16` at `fa2c02bb6e21974a89ea9824bc53c9932abe5f9c` | zlib |
| `zstd` | [facebook/zstd](https://github.com/facebook/zstd), `v1.5.7` at `f8745da6ff1ad1e7bab384bd1f9d742439278e99` | BSD-3-Clause or GPL-2.0 |
| `luau` | [luau-lang/luau](https://github.com/luau-lang/luau), `0.741` at `2d88f9b5facaa9e4ec91247b39ae8251bd49a244` | MIT |
| `miniupnpc` | [miniupnp/miniupnp](https://github.com/miniupnp/miniupnp), `miniupnpc_2_3_3` at `bf4215a7574f88aa55859db9db00e3ae58cf42d6` | BSD-3-Clause for miniupnpc. See component notices for the rest of the tree. |
| `imgui` | [ocornut/imgui](https://github.com/ocornut/imgui), `v1.92.9b-docking` at `b48d1afbe8ee8b238e2961dc363a949dd7304e23` | MIT |
| `miniz` | [richgel999/miniz](https://github.com/richgel999/miniz/releases/tag/3.0.2), generated sources from `miniz-3.0.2.zip`, SHA-256 `ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5` | MIT |
| `dr-libs` | [mackron/dr_libs](https://github.com/mackron/dr_libs), `dr_mp3.h` and LICENSE from `51e61d308dde6b437fce0c5fabb32cd86b40f4d7` | Public domain or MIT-0 |
| `bcdec` | [iOrange/bcdec](https://github.com/iOrange/bcdec), `bcdec.h` and LICENSE from `80859ed3b7afb1c527a2a99d70c61457bea72d0c` | MIT or Unlicense |
| `stb` | [nothings/stb](https://github.com/nothings/stb), `stb_image.h`, `stb_truetype.h` and LICENSE from `2c980bb59875b0d32144a71867fbdebb2f77cd20` | MIT or public domain |
| `noto-sans` | [notofonts/notofonts.github.io](https://github.com/notofonts/notofonts.github.io) at `3ec599d8ea849413786a184f20e473c3fcbc4082`. The OFL comes from [notofonts/latin-greek-cyrillic](https://github.com/notofonts/latin-greek-cyrillic) at `023d7b73d5c1a5ed6489bd04a120244c1f2bff3f`. | SIL OFL 1.1 |
| `caudex` | [google/fonts](https://github.com/google/fonts), `ofl/caudex/Caudex-Bold.ttf` and OFL from `90abd17b4f97671435798b6147b698aa9087612f` | SIL OFL 1.1 |

## Update the subtrees

Start from a clean working tree. Update NoX Core with a squashed pull from upstream main.

```sh
git subtree pull --squash --prefix=vendor/noxcore https://github.com/mordentral/NoXCore.git main
```

Compare the new `vendor/noxcore/cmake/NoxDependencies.cmake` and
`vendor/noxcore/noxsdl/CMakeLists.txt` with the previous revision. For a dependency
vendored from a full Git tree, use the same subtree command with that dependency's prefix,
URL and pinned tag or commit. Update `SDL_REVISION` in `android/build.sh` when changing SDL
to match the upstream release revision.

For miniz and the header and font snapshots, create a temporary Git repository with the same
file layout as the subtree being updated. Copy the required files from the pinned upstream
revision or release, include their licenses, and verify the downloaded files or archive
against NoX Core's SHA-256 pins. Commit the snapshot, then import it with
`git subtree pull --squash --prefix=vendor/<name> <temporary-repository> HEAD`.
Miniz uses the amalgamated C and header files from the release archive.

Update the revisions in this document. Run `android/prepare.sh` to check that the Android
patches still apply, then run `android/build.sh --offline` with the Android toolchain and
Gradle dependencies installed. Test an in-place APK update and load a campaign save.
