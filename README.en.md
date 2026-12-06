[简体中文](README.md) | **English**

# sm64-iquedx

An iQue Chinese localization module for Super Mario 64 Co-op Deluxe.

The project follows the module layout used by `djui_modern`: all new code lives
at the repository root, is mounted at `src/pc/sm64iquedx/` in the target source
tree, and touches upstream files only through small hook patches.

## Features

- Opens a settings panel from Settings -> Misc -> "sm64iquedx Settings", with
  the setting list on the left and its description on the right.
- Five switches -- Chinese font (iQue), Chinese font (DJUI), Chinese text,
  Chinese textures, and colourful titles. The iQue entries read the iQue ROM;
  the DJUI font draws from the Unifont atlas of the Chinese sm64coopdx
  localisation (6791 glyphs); it needs no ROM.
- The two Chinese fonts are exclusive: enabling one clears the other. Chinese
  text works with either of them.
- The switches live in `sm64iquedx.cfg` next to the executable (on Android,
  beside `dynos/` and `mods/`), and hand edits to that file work as well. At
  startup the iQue entries are turned off when the ROM is missing, and turned
  all-on when text is enabled while both fonts are off.
- Supports desktop and Android builds and can be installed alongside
  `djui_modern`.
- The upstream tree still builds on its own without the module: every call
  site in the original files carries a `weak` empty definition.
- UI text is compiled into the module, one ini per language under `lang/`,
  covering the same 12 languages as `djui_modern`; a missing key falls back to
  English at runtime.

## ROM

The supported ROM is:

```text
Super Mario 64 (Ch) (iQue) [!]
MD5  29047fba820695bd14c5bd7aa1aa4400
```

Place it in the game directory, one of its immediate subdirectories, or the user
directory under any name; once recognised, the module copies it to
`baserom.cn.z64` in the user directory. The repository contains no ROM or iQue
assets.

## Install

```sh
sh install.sh --root /path/to/sm64coopdx
sh install.sh --android --root /path/to/sm64coopdx
sh install.sh --root /path/to/sm64coopdx --no-submodule --dry-run
sh install.sh --root /path/to/sm64coopdx --revert
```

When the target tree already has djui_modern installed, add `--djui_modern`.
Both modules change the `SRC_DIRS` line of `Makefile` / `Android.mk`, so the
generic patches no longer match once djui_modern has been applied; the
dedicated djui_modern patches are used instead.

```sh
sh install.sh --root /path/to/sm64coopdx --djui_modern
```

The target must be an sm64coopdx source tree containing at least `Makefile`,
`src/pc/djui/`, `src/pc/djui/djui.c` and `src/pc/pc_main.c`.

By default the module is mounted as a git submodule at `src/pc/sm64iquedx/`, and
the patches are read from the module directory. Existing module directories are
reused.

`--no-submodule` does not touch git, so the module directory has to exist
already: copy this whole repository to `src/pc/sm64iquedx/` in the target tree
and run the installer from there:

```sh
sh src/pc/sm64iquedx/install.sh --no-submodule
```

The script can also be piped to bash, with the module branch as positional
argument:

```sh
curl -LSs https://raw.githubusercontent.com/Shangshanruo666/sm64iquedx/main/install.sh   | bash -s main --root /path/to/sm64coopdx
```

## Packaging

Once the game is built (`build/us_pc/` holds the artefacts), `tools/package.sh`
collects them into `dist/` using the upstream release file list and then calls
`platform/<platform>/mk*.sh`:

```sh
# everything this host can produce (Linux: deb/rpm/arch/zip,
# Windows: setup.exe/zip, macOS: dmg/zip); missing tools only warn
sh tools/package.sh -f all

# a single format
sh tools/package.sh -f deb
sh tools/package.sh -f zip

# Android: collect the Gradle output into dist/
sh tools/package.sh -f no --apk
```

Options: `--root` (source tree), `--build` (defaults to `build/us_pc`, falls back
to `build-*/us_pc`), `--dist`, `--version` (defaults to `version` in
`upstream.txt`). Packages land in the **source tree root** next to `dist/`,
never inside the module directory.

## Layout

Module source files are at the repository root. `data/` holds glyph encoding,
texture constraints and fixed labels, `lang/` holds one ini per language.
Upstream hooks are stored as `patches/NN-file.patch`; idempotence is tracked in
`patches/markers.txt`. `platform/` holds the packaging scripts and
`tools/package.sh` is their entry point; `tools/preflight.sh` checks the patch
set against the upstreams pinned in `upstream.txt`; the rest of `tools/` builds
the patches and the compiled language table.

See [patches/README.md](patches/README.md) and
[docs/LAYOUT.en.md](docs/LAYOUT.en.md) for details.

## Patch preflight

Patches break when upstream drifts: the moment a hunk's context no longer
matches, installation fails — while the machine that generated the patches may
notice nothing at all (some patches only apply to the Android target, so the
desktop target never exercises them).

```sh
sh tools/preflight.sh                        # vanilla / Chinese / Android / Android-Chinese
sh tools/preflight.sh --targets cn           # one target only
sh tools/preflight.sh --tree ~/sm64coopdx    # check an existing tree instead
```

It shallow-fetches each upstream at the exact commit pinned in `upstream.txt`
(deepening until that commit is reachable), copies this module in, runs
`install.sh --dry-run --strict` (a `git apply --check` per patch), then asserts
that the number of patches actually checked equals the number `markers.txt`
declares for that platform — otherwise a wrong path or a silently skipped patch
would also look green. No compilation, results in minutes.

Why `--strict`: during a real install `install.sh` falls back to
`patch --fuzz=2` (being installable beats being strict). But fuzz means the
context no longer matches the original file and the patch is placed by guesswork
against neighbouring lines. Before a release those "not broken yet" patches have
to surface, so preflight forbids fuzz.

`.github/workflows/preflight.yml` runs it weekly and whenever the patch set
changes: a sentinel independent of the five-platform build, so upstream drift
shows up as a red check long before release.

## License

The repository is licensed under MIT. Game and iQue assets remain the property
of their respective rights holders.
