[简体中文](README.md) | **English**

# Upstream patches

This directory holds the hook patches that this module applies to vanilla
upstream files. The module implementation is not here — the sources live in the
repository's `src/` and the whole repository is mounted (or copied) into the
target source tree as `src/pc/sm64iquedx/`.

## Naming

```text
NN-file.patch                    both platforms
NN-file.android.patch            Android only
markers.txt                      patch idempotence table
```

`NN` is the application order (two digits, starting at 01). A patch is named
after the original file's path, so `02-pc_main.c.patch` targets upstream's
`src/pc/pc_main.c`.

## djui_modern variants

`djui_modern` and this module both modify the same `SRC_DIRS` line of
`Makefile` / `Android.mk`. Both modules' normal patches are based on the
pre-change file, so once djui_modern is installed the context has moved and the
patch no longer applies.

Every target djui_modern also touches therefore gets a `.djui_modern.patch`
variant:

```text
NN-file.djui_modern.patch            desktop baseline (djui_modern installed)
NN-file.android.djui_modern.patch    Android baseline (djui_modern installed)
```

A variant's baseline is "upstream + djui_modern's changes" and its content is
"that baseline plus this module". `tools/patch.sh --djui_modern` uses the variants
in place of the same-named normal patches; without the flag the normal patches
are used.

Field 5 of `markers.txt` is the mode: `normal` or `djui_modern`.

## Three platform states

Field 4 of `markers.txt` is the platform:

| Value | Meaning |
| --- | --- |
| `any` | the original file is identical on both branches, one patch serves both |
| `desktop` | desktop only; the same file also has an `.android.patch` variant |
| `android` | Android only; targets that exist only on Android (`Android.mk`) are also in this class |

Field 5 is the mode: `normal` for regular patches, `djui_modern` for those used
only on trees that already have djui_modern installed.

The generator decides what to emit: when both branches' original files are
identical it emits a single patch marked `any`; when they differ, the common
patch is marked `desktop` and an `.android.patch` marked `android` is emitted
alongside.

## What may go into a patch

Only four kinds of content:

| Kind | Example |
| --- | --- |
| build wiring | `SRC_DIRS` in `Makefile` / `Android.mk` |
| lifecycle calls | `sm64iquedx_init()`, `sm64iquedx_on_level_load()`, `sm64iquedx_on_rom_assets_loaded()` |
| text render entry | module call sites inside the renderer |
| UI entry | the DJUI settings button in the "Misc" panel |

The module's font handling, ROM parsing, encoding conversion and texture
overrides never appear in a patch.

## Weak-symbol fallbacks

Every call site added to an upstream file carries a `weak` empty implementation:

```c
#if defined(__GNUC__)
__attribute__((weak))
#endif
bool sm64iquedx_is_cn_string(const u8 *str) {
    (void)str;
    return false;
}
```

The module provides a strong definition with the same name under
`src/pc/sm64iquedx/`, which wins at link time. When the module is absent the
original files still compile and link, so an upstream tree stays independently
buildable.

`weak` goes on the definition only. Putting it on the declaration demotes the
module's strong definition too, and the linker may silently pick the empty one.

Since upstream cannot include any module header, the types the hooks need live
in upstream's `src/game/segment2.h` (`Sm64IqueDxChar`, `Sm64IqueDxLabelId`,
`SM64IQUEDX_GLYPH_*`), and the module's headers take them from there.

## markers.txt

One record per line, five fields:

```text
<patch file>|<target file>|<applied marker>|<platform>|<mode>
01-Makefile.patch|Makefile|# iQue (Chinese) text pack module|desktop|normal
```

| Field | Value |
| --- | --- |
| 1 patch file | file name in this directory |
| 2 target file | path relative to the source tree root, e.g. `src/pc/pc_main.c` |
| 3 applied marker | a line the patch introduces that does not exist in the original |
| 4 platform | `any` / `desktop` / `android` |
| 5 mode | `normal` / `djui_modern` |

The generator picks the marker automatically from the patch's added lines: one
that does not occur in the original, is at least 6 characters long and contains
no `|`. Because only this patch introduces it, it cannot collide with upstream
content.

The installer uses it to decide whether a patch is already applied, and verifies
it again afterwards — if verification fails the patch is immediately reverted,
so a half-broken source tree is never left behind.

## Generation

Patches are produced by diffing a clean upstream baseline against a tree that
already has the module installed. The result tree is the installed source tree
itself: edit the hooks there and pass it as `--current`.

Each branch uses its own baseline: the desktop patch comes from the desktop
baseline, while the Android variant **ports** the desktop patch onto the Android
baseline and diffs there, so both platforms necessarily carry the same change
and differ only in context.

Every patch is self-checked twice after generation: first re-applied by the
module's own hunk porter (which names the hunk that went missing), then applied
by real `git apply` in a scratch directory and compared byte for byte. The
second check cannot be skipped — the porter tolerates anchor-based placement and
dropped trailing context in order to move changes between branches, so when a
patch's context does not exist upstream it still reports success and the failure
only shows up during installation (this happened with `Android.mk`).

The full workflow is in [docs/LAYOUT.en.md](../docs/LAYOUT.en.md).

## Verification

After generating, run the static check first: it confirms that each hunk's
declared line counts and the `markers.txt` entries agree.

```sh
python3 tools/check_patch_integrity.py
```

It never reads upstream, so it cannot tell that a context block does not exist
there. That job belongs to the preflight — it fetches a clean upstream tree at
the commit pinned in `upstream.txt`, runs `git apply --check` per patch (no
fuzz), and asserts that the number of patches checked matches `markers.txt`:

```sh
sh tools/preflight.sh
```
