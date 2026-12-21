# Theme store preview

Root `preview.png` is a direct capture of the actual Devout-themed Omarchy desktop with **two real application windows open**: the native Devout picker and Foot. The maintainer explicitly authorized temporary public demo windows on an empty spare workspace, followed by restoration of the original workspace. No wallpaper, monitor, live theme or user configuration was changed.

## Final image

- PNG, **2560 × 1440**, 16:9; captured directly from output `DP-4` at scale 1.25.
- SHA-256: `54a397ecbe34c99b2d95c4434d51af029a94342626656ddb6327feffca25a43e`.
- Raw capture: `$TMPDIR/devout-live-preview-zze1mlcr/desktop-raw.png`.
- Root preview is a byte-for-byte copy of the raw capture: **no crop, resizing, retouching, montage, replacement UI or compositing**.
- Visually inspected: both complete application windows, the real Omarchy bar/cross widget, and existing golden Clouds wallpaper are visible. Displayed content is public; no user paths, account names, unrelated application windows or private documents appear.
- The earlier maintainer-supplied image is preserved byte-for-byte at `docs/screenshots/desktop-wallpaper.png`, SHA-256 `4777bf9dc86247096071de89f672e72b94b4101d94d4645e24c6a1b50c1c6b01` (also 2560 × 1440). It is not the new root preview.
- The parent visually inspected the replacement and reran the official local registry validator: **passed with zero errors**. Nonblocking warnings concern one large wallpaper and native payload excluded from theme-only installation. This is validation of the new app-window image, not reused evidence for the earlier wallpaper-only image. Store-maintainer approval remains separate.

## Capture environment and content

Installed dependencies: Hyprland `0.56.2-4` (commit `efb50993780079460b0cbed1363e2166a2de1d9f`), Aquamarine `0.15.1-1`, Foot `1.28.0-2`, Grim `1.5.0-2`, Qt base `6.12.0-3`, Qt declarative `6.12.0-2`; JetBrainsMono Nerd Font.

The native executable was the previously tested extracted candidate:

```text
$TMPDIR/devout-store-prep-A31yYJ/candidate-successor/extracted/usr/bin/devout
SHA-256 7df24017cb35a1630515011c63e782c822e7aa14ed4fb8a04ebc55a70552f4a8
```

It reports **Devout 0.2.2**; this screenshot is not represented as proof of a released 0.2.3 binary. The executable itself was neither rebuilt nor modified for this capture. It read the real repository's scene assets and public preset manifests. The picker displays Majesty in the Storm, John 8:12 / KJV and the public footer “The way. The truth. The life.” Its generated fixture contains no custom quotes, preset overrides, removed quotes or custom footers.

Foot uses a generated explicit config derived from the real root `colors.toml`, with navy `101B2B`, foreground `F4EEDD` and the theme's regular/bright palette. Foot 1.28 requires `[colors-dark]`, not the old `[colors]` section. `foot --check-config` succeeded before the final launch. A Python program prints selected actual palette source values, public descriptive text and ANSI swatches, then waits; no shell, user history, simulated command prompt or invented test output is used.

Source SHA-256 values:

```text
colors.toml 0809af92278e739cc5086ee4fa296e132ac8955c7f53df9653e1593a7210e762
scenes.json 207919c4a0575e1cbebbd1f77074b4712d31c194ac71eb45022658e91428f3be
verses.json 7bf091805ea16697ba0bc6236b646538886b59a9bf007c6cf78f088aa992b604
```

## Isolation, commands and reproduction

This is an **authorized live spare-workspace capture**, not a headless-isolation success. Both new apps received separate scratch HOME, XDG configuration/data/cache/state and TMPDIR values, but used the existing Wayland socket/runtime to display real windows. The environment omitted D-Bus, DISPLAY and the live Hyprland instance signature. A first-in-PATH inert `omarchy` spy exited 97 on invocation; **zero invocations** were observed. No Apply, Save or integration actions were performed.

The scratch-only reproduction harness is `$TMPDIR/devout-live-preview-capture.py`; exact argv, generated environment, fixture, PIDs, new window addresses/geometry and before/after checks are retained in `$TMPDIR/devout-live-preview-zze1mlcr/report.json`. Generated `foot.ini` and `public-palette.py` are retained beside that report. The harness is deliberately guarded against rerunning after the original root image has been replaced; a subsequent capture requires reviewing and updating its original-preview hash guard and fresh session metadata, not blindly rerunning it.

Core launch/capture commands, with `DEMO` set to that scratch directory and `THEME` to the repository root:

```bash
"$TMPDIR/devout-store-prep-A31yYJ/candidate-successor/extracted/usr/bin/devout" \
  --theme "$THEME" --state "$DEMO/fixture"
foot --config "$DEMO/foot.ini" --app-id devout-preview-foot \
  --title 'Devout · terminal palette' --working-directory "$DEMO/home" \
  /usr/bin/python "$DEMO/public-palette.py"
grim -o DP-4 "$DEMO/desktop-raw.png"
```

Every compositor query/dispatch used `hyprctl -i "$HYPRLAND_INSTANCE_SIGNATURE"` explicitly. The installed Lua dispatcher API was used: `hl.dsp.focus({workspace="16"})`, address-scoped `hl.dsp.window.float`, `hl.dsp.window.resize`, and relative `hl.dsp.window.move`. Only newly launched, registered PIDs/window addresses were arranged. Workspace 16 was verified nonexistent/empty before use; pinned windows and special workspaces were absent, and immediately before capture its two windows were verified to be exactly those owned PIDs.

On monitor DP-4 (global origin 1920,0), native logical geometry was 1960,100 / 1230×920; Foot was 3230,600 / 690×480. The existing bar and background were not changed. Workspace **13** was restored in `finally`, both process groups were terminated/reaped, no owned window remained, and recorded launcher PIDs were subsequently verified absent. Workspace 16 disappeared after cleanup.

Before/after checks matched exactly for the background bytes and symlink target, the full Devout library tree, Omarchy configuration tree, Hyprland configuration tree and current theme colors. No private file contents were printed or placed in the screenshot. Detailed private-state digests remain in local verification evidence rather than the public repository.

Qualification history: an old-style dispatcher invocation was rejected by Lua parsing; a subsequent attempt aborted before capture because the requested output was no longer displaying the spare workspace. A first real capture was rejected on review because Foot had ignored obsolete `[colors]` configuration. All attempts restored the workspace and preserved the protected hashes; only the later validated `[colors-dark]` capture is used. The final native log was empty; Foot logged only an unsupported optional toplevel-icon protocol warning and the expected child Hangup on cleanup, neither visible in the image.

`docs/screenshots/theme-overview.png` remains an editorial collage and is not used as the store preview.

## Historical isolated capture attempt

Before the maintainer supplied this screenshot, the following disconnected capture attempts failed. They are retained as diagnostic history, not a current preview blocker. `docs/screenshots/theme-overview.png` remains an editorial collage and is not used as the store preview.

### Isolation qualification

A local capture probe used installed Hyprland 0.56.2-4 (commit `efb50993780079460b0cbed1363e2166a2de1d9f`) and Aquamarine 0.15.1-1. Available capture clients include Foot 1.28.0-2 and Grim 1.5.0-2; Bubblewrap 0.13.1-1 provided process, mount, network and device isolation.

The probe created mode-0700 HOME, XDG configuration/data/cache/state and runtime directories beneath `$TMPDIR`. The compositor received an explicitly constructed environment, without the live desktop's Wayland display, Hyprland instance signature or D-Bus session address. Inside Bubblewrap, `/run` was private, `/dev` was synthetic (no host DRM/input devices), `/usr` and `/etc` were read-only, and only the probe's scratch directory was writable. The theme repository was not mounted inside the sandbox. No live compositor IPC commands, desktop captures, window actions, theme application or user configuration writes were performed.

The scratch Lua config used the installed `hl.monitor` / `hl.config` syntax, a 1920×1080 output request and border colors from `colors.toml` (`E9C878`, `30455C`). No Foot windows or wallpaper were launched because compositor qualification failed first.

Two bounded launches were attempted:

1. `--socket` alone was rejected: this Hyprland version requires `--wayland-fd` together with that flag for socket handover. A private runtime directory, rather than that flag, is the appropriate isolation boundary.
2. Without that flag, initialization reached Aquamarine and aborted with `std::runtime_error: CBackend::create() failed!` (exit 134). It also reported an overlong IPC socket path caused by the scratch-directory prefix. Any future attempt should bind the private scratch runtime to a short path **inside the sandbox**, not use the host runtime.

The version-matched upstream `src/Compositor.cpp` requests mandatory headless, optional DRM and fallback Wayland backends; it contains a `TODO: headless only` at this initialization stage. Neither installed binary inspection nor this source established support for an `AQ_BACKEND=headless` environment override. Such an override was not assumed to exist. These observations establish that this attempted fully disconnected configuration did not initialize; they do not prove every possible isolated Hyprland setup is impossible.

Primary references consulted: installed `/usr/share/hypr/hyprland.lua`, installed `/usr/share/omarchy/default/hypr/looknfeel.lua`, `Hyprland --help`, `hyprctl --help`, and upstream Hyprland tag `v0.56.2`, `src/Compositor.cpp`.

### Local evidence and reproduction

Temporary harness: `$TMPDIR/devout-preview-probe.py`.

The harness runs the compositor synchronously under Bubblewrap and reaps the process on exit, with bounded termination if necessary. The scratch directories retained for review are:

- `$TMPDIR/devout-preview-1u7s83zo/`: first launch log and `probe.json` with exact command and environment.
- `$TMPDIR/devout-preview-rc5dbdrj/`: second launch log and `probe.json` with exact command and environment.

The harness reflects the second command (without `--socket`). Its comment about a short runtime path is a follow-up note only: the recorded attempts still used their scratch runtime paths. Re-run only in a suitably qualified isolated environment; this harness is diagnostic, not a completed capture recipe.

Both subprocesses exited and were reaped. No screenshot was synthesized, composited or substituted. No packages were installed, and nothing was committed, pushed or submitted.

## Publication decision

The screenshot requirement is no longer blocked on local compositor startup. The maintainer's decision to proceed with the retained artwork's redistribution risk is recorded in [ASSET_RIGHTS.md](ASSET_RIGHTS.md); the screenshot itself is not claimed to establish permission clearance.
