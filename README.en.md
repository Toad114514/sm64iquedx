**English** | [简体中文](README.md)

<div align="center">

# sm64-iQueDeluxe

**iQue Super Mario 64 localisation assets, brought into Super Mario 64 Co-op Deluxe**

<img src="./screenshot/title.png" width="800"/> <br>

<img alt="sm64coopdx" src="https://img.shields.io/badge/sm64coopdx-v1.5.1-1f6febe">
<img alt="ique" src="https://img.shields.io/badge/iQue_Rom-Support-yellow">
<img alt="Desktop" src="https://img.shields.io/badge/desktop-Windows%20%7C%20macOS%20%7C%20Linux-0078d4">
<img alt="Static Badge" src="https://img.shields.io/badge/Support-Android-blue">
<img alt="GitHub Repo stars" src="https://img.shields.io/github/stars/toad114514/sm64iquedx">
<img alt="GitHub forks" src="https://img.shields.io/github/forks/toad114514/sm64iquedx">

</div>

## About

A patch that lets Super Mario 64 Co-op Deluxe use the Chinese localisation assets
of the iQue version of Super Mario 64. The aim is to bring that localisation over
one-to-one, so the story finally reads in Chinese.

**Note: this is not a full reproduction of the iQue release.** Everything that is
not part of the localisation — behaviour, textures, models, level geometry — is
identical to the US version of SM64.

## Usage

You need a legitimate iQue Super Mario 64 ROM. This repository contains no ROM and
no assets.

```text
Super Mario 64 (Ch) (iQue) [!]
MD5  29047fba820695bd14c5bd7aa1aa4400
```

Place the ROM in the root directory of the sm64coopdx build that has this module
installed, in one of its immediate subdirectories, or in the user directory, under
any filename. When it is picked up, an "sm64iquedx Settings" entry appears under
Settings → Misc, with the iQue set already on (the two fonts are either/or; the
DJUI font starts off).

## Features

- Simple djui front-end switches: all five parts can be toggled in game (the two fonts are mutually exclusive, the rest are independent)
- A close one-to-one reproduction of the iQue release: dialogue, subtitles, menus, textures, title screen
- A self-contained font system, with Chinese support at the code level
- A second DJUI Chinese font that reuses the Unifont atlas shipped with the Chinese
  upstream (6791 glyphs, more than the iQue font), at the normal UI font size, with no ROM needed
- Title-screen localisation: coopdx skips the title screen by default, so [Vanilla SM64 Title Screen](https://mods.sm64coopdx.com/mods/vanilla-sm64-title-screen.1287/) is needed to see it; once that mod is on, a garbled Press Start screen is a CoopDX bug, not this module
- Coexists with [djui_modern](https://github.com/Shangshanruo666/djui_modern) (**Chinese upstream only**; djui_modern does not support vanilla coopdx yet)
- Hot switching: no restart when changing iQue assets
- Desktop and Android
- Generates installable packages for a few systems

**A font only decides how characters are drawn.** The Chinese text itself comes
from the dialogue tables in the iQue ROM, so reading the story in Chinese still
needs that ROM. Turning on the DJUI font alone gives you a font that can draw
Chinese characters, not localised content.

## Building

You need an upstream source tree, a C compiler, and `git` plus `patch`.

```bash
# Desktop (Chinese upstream; use coop-deluxe/sm64coopdx for the vanilla one)
git clone https://github.com/Shangshanruo666/sm64coopdx-Chinese --depth 1
cd sm64coopdx-Chinese
git clone https://github.com/toad114514/sm64iquedx --depth 1 src/pc/sm64iquedx

sh src/pc/sm64iquedx/install.sh --root . --no-submodule   # apply patches
make -j"$(nproc)"                                         # build
```

Android uses its own patch set:

```bash
sh src/pc/sm64iquedx/install.sh --root . --no-submodule --android
```

If the tree already has [djui_modern](https://github.com/Shangshanruo666/djui_modern),
add `--djui_modern` — and the Chinese upstream is then **required**. There are also
`--dry-run` (check only), `--revert` (roll back) and `--url` (different module
remote); see `sh src/pc/sm64iquedx/install.sh --help` for the full list.

To produce installers (`.deb` / `.rpm` / `PKGBUILD` / `.dmg` / `setup.exe` /
portable zip), run this after building:

```bash
sh src/pc/sm64iquedx/tools/package.sh -f all    # every format this machine can build
sh src/pc/sm64iquedx/tools/package.sh -f deb    # only .deb
```

Output lands in `dist/` at the root of the source tree. A missing packaging tool
only produces a warning, it does not abort.

You can also fork the repo and let GitHub Actions build everything
(`.github/workflows/build-total.yml` covers all five targets), or ask in the
Chinese localisation group https://qm.qq.com/q/twjhRVjgWs for a build.

## Issues

Use the GitHub issue form. Bug reports that do not will be ignored.

## License and credits

Released under the MIT License.
`platform/windows/ChineseSimplified.isl` comes from
[kira-96/Inno-Setup-Chinese-Simplified-Translation](https://github.com/kira-96/Inno-Setup-Chinese-Simplified-Translation),
also MIT.
All assets, textures and text from the iQue release remain copyright Nintendo and
iQue; they are not covered by this repository's licence and are included for
research and personal use only.

## Repository layout

This repo stores only the changes, never a full copy of upstream:

- `src/` — the module's own C/C++ sources; installed at `src/pc/sm64iquedx/src/` upstream
- `patches/` — patches and applied-state markers, in three sets: desktop, Android, djui_modern
- `install.sh` — mounts the module and applies patches (`--dry-run` checks only, `--revert` rolls back)
- `tools/` — patch generation, language table generation, preflight (`preflight.sh`) and the packaging entry point (`package.sh`)
- `platform/` — per-platform packaging scripts
- `upstream.txt` — the patch baseline and release version

To stack the patches by hand without building, put the module at
`src/pc/sm64iquedx` and run `sh install.sh --root <upstream> --no-submodule`;
it is safe to run repeatedly.

See [patches/README.en.md](patches/README.en.md) and
[docs/LAYOUT.en.md](docs/LAYOUT.en.md) for details. Every document exists in both
languages: this page ([简体中文](README.md)), [patches/README](patches/README.md),
[docs/LAYOUT](docs/LAYOUT.md). The two versions must be changed together.
