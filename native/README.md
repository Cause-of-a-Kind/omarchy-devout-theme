# Native Devout application

C++17 / Qt Quick. QML and the ornamental font are embedded in the executable. There is no Python/Tk/Pillow runtime or subprocess-based rendering. Theme images are separate read-only inputs; users' quote data is stored outside the theme and package.

## Build

On Arch/Omarchy:

```sh
sudo pacman -S --needed qt6-base qt6-declarative qt6-wayland ttf-liberation gcc make
```

From the repository root, build outside the checkout:

```sh
source_root="$(pwd -P)"
export TMPDIR="${TMPDIR:-$HOME/.cache/devout/tmp}"
mkdir -p "$TMPDIR"
chmod 700 "$TMPDIR"
mkdir -p "$TMPDIR/devout-build"
cd "$TMPDIR/devout-build"
qmake6 "$source_root/native/devout.pro" CONFIG+=release
make -j"$(nproc)"
./devout --theme "$source_root"
```

The source/release target is Qt 6.12+. Desktop identity is `org.coak.Devout`; the window title is `Devout · Wallpaper & words`. Normal installed defaults are `~/.config/omarchy/themes/devout` and `~/.local/share/devout`.

## CLI

```sh
devout update
devout update --check
devout update --check --prerelease
devout --list
devout --status
devout --render --scene clouds --quote none
devout --render --scene redeemer --quote 'John 8:12'
devout --render --scene clouds --quote 'John 8:12' --target-size 1920x1200
```

### Store-compatible integration (v0.2.3+)

This source adds `devout --install-shortcuts` for use alongside the separately managed `coak.devout` marketplace plugin. It installs only `~/.local/bin/devout-background` and the managed background-keybinding block, plus private backup/ownership state. It neither reads nor edits the plugin checkout or shell/bar configuration. Use `devout --uninstall-integration` to remove the shortcut-only receipt; that removal likewise leaves the plugin and bar alone. Config-leaf symlink opt-in is supported for bindings only.

Changing between legacy full integration and shortcut-only mode requires explicit uninstall first, while the old owned files are intact. Legacy install/removal refuses Git-managed takeovers or ambiguous ownership instead of adopting/removing marketplace files. Native locking does not serialize external plugin-manager/config-editor activity. These features start with v0.2.3 and are not in earlier packages. See [desktop/laptop migration](../docs/INSTALLATION.md).

The source also supports the theme registry's reduced installed-file set. If **both** `scenes.json` and `verses.json` are absent, compiled public metadata maps the retained scene IDs to their corresponding `backgrounds/` files and supplies the four existing presets. Explicit full/custom manifests remain authoritative: partial, malformed or dangling manifests fail instead of falling back. No assets are downloaded or materialized in the theme. Registry-layout compatibility is tested separately from the current Quattro URL installer's full-clone behavior.

Use `--theme /path/to/theme` and `--state /private/test-state` for isolated development. Modes are exclusive. List/status emit JSON; render emits the output path. Errors go to stderr with nonzero status. CLI modes select Qt's offscreen platform and do not require DISPLAY/Wayland. Rendering writes only generated image output, not quote preferences. Image-only output is an exact source-file copy; styled output is PNG.

Quote compositions in the GUI use the current window's monitor geometry multiplied by its device-pixel ratio, not the editor size or the work area excluding bars. The photograph is centered/cropped to fill that physical-pixel canvas **before** shading and typography. The preview and Apply use the same full-resolution dimensions and versioned cache fingerprint. Moving to another monitor, changing its resolution/scale, or losing the target immediately fences Apply and replaces pending renders; resizing the editor alone does not. The preview shows the quote target dimensions and fits the complete image without clipping.

CLI rendering is deterministic: without `--target-size` it retains source dimensions; `--target-size WIDTHxHEIGHT` is render-only and accepts 1–16384 pixels per side. Unchanged 3840×2160 quote compositions retain their existing pixels. No-quote mode always preserves the exact clean source bytes, ignoring target size for composition and cache identity. Saved quote/selection JSON remains compatible; no desktop fit-mode setting is changed.

Omarchy's background command is still global: the window monitor is the composition target, not a promise of separate per-monitor wallpapers. Different-aspect secondary monitors can still crop a shared image. Target checks run before dispatch and after the backend returns; a change during the backend's already-dispatched operation can leave that wallpaper selected, but is reported as unverified and does not commit selection preferences. Unsupported/too-small targets or text that cannot fit fail closed rather than applying stale output.

`devout --install-integration` and `devout --uninstall-integration` explicitly manage the optional desktop integration; add `--allow-config-symlinks` to install only after reviewing dotfile-managed links. These actions never run automatically at startup or package installation. See [packaging and recovery](packaging/README.md).

## Tests

All tests use generated private fixtures and an inert generated wallpaper backend; they must not act on a real personal quote library or live wallpaper. Build and run all five suites:

```sh
# source_root and TMPDIR are set as in the build instructions above.
export QT_QPA_PLATFORM=offscreen
export QT_QPA_PLATFORMTHEME=
export QT_QUICK_BACKEND=software
export QT_FATAL_WARNINGS=1
export DEVOUT_TEST_THEME="$source_root"
export DEVOUT_RENDERER_ARTIFACTS="$TMPDIR/devout-renderer-artifacts"

export DEVOUT_UPDATE_BINARY="$TMPDIR/devout-build/devout"
for suite in renderer store controller integration update; do
  mkdir -p "$TMPDIR/devout-test-$suite"
  cd "$TMPDIR/devout-test-$suite"
  qmake6 "$source_root/native/tests/$suite-tests.pro"
  make -j"$(nproc)"
  "./$suite-tests"
done
```

Both `DEVOUT_TEST_THEME` and `DEVOUT_RENDERER_ARTIFACTS` are required for the real-image renderer matrix; without them that one case deliberately skips. It renders all three scenes, drop-cap modes, and footer choices, checks measured text bounds/protected photo pixels, and rehashes inputs.

Store tests cover stable IDs, unknown-key retention, strict malformed-state handling, symlink refusal, raw-byte outputs, compatible POSIX locks, atomic-write failures, and honest post-rename durability uncertainty. They also compare reduced-layout metadata/artwork with the full repository and reject partial/invalid manifests. Controller tests instantiate the embedded QML, click controls, test live-preview freshness, Save/reopen, discard/close guards, popup contrast, scrolling at 680px height, and unreadable-state recovery. Integration tests exercise legacy/shortcut-only ownership separation, explicit migration, marketplace takeover refusal, dotfile links, rollback/error paths, process interruption, and retained recovery fences.

`tests/qualify_cli.py` is an optional developer-only Python/Pillow test driver for the compiled binary. It is not installed by the Arch package and is not a runtime dependency. It checks all scenes, public generated quote variants, raw-byte image output, unchanged fixture state, refused IDs, zero backend calls, and link dependencies:

```sh
python3 native/tests/qualify_cli.py --binary /path/to/built/devout --theme "$source_root"
```

### Updater safety and release contract

`devout update [--check] [--prerelease]` dispatches with QCoreApplication before any GUI, theme or private state initialization. It uses anonymous QtNetwork HTTPS against the fixed public repository, without `gh`, tokens, endpoint flags or environment bypasses. Stable `/releases/latest` is the default; prerelease mode chooses the highest supported package version from the bounded public release list. A full 100-entry page fails closed rather than silently assuming completeness. Only numeric `vMAJOR.MINOR.PATCH` tags and positive numeric Arch pkgrel values are supported; unsupported version formats (including installed epochs/suffixes) require manual review rather than a guessed comparison. Unsupported/missing architecture packages and malformed release entries fail closed.

Transport allows five redirects, only to fixed GitHub HTTPS hosts, with one 60-second total deadline per fetch, a 4 MiB metadata/checksum ceiling, and a 128 MiB package ceiling. Normal system TLS validation remains enabled. The exact release URL and package basename are validated before downloading. SHA256SUMS must have exactly one exact basename entry, match downloaded bytes, and agree with GitHub asset SHA-256 digests when present. Those hashes share release trust; they are not an independent signature.

Checks and already-current/ahead results never prompt, create package scratch or invoke the installer. Missing pacman falls back to the compiled version with unknown pkgrel represented as zero for check-only comparison; installing requires pacman. Installation asks default-no on real stdin/stdout/stderr terminals before downloading and uses a private auto-cleaned temporary directory. `pacman -Qip` must match name/version/architecture, and the installed version is reread immediately before `sudo pacman -U` and after success. Pacman retains its own confirmation; no shell, `--noconfirm`, downgrade switch or dependency installation is added. The interactive package transaction intentionally has no updater kill timeout. It cannot provide a cross-process pacman version lock around human confirmation; pacman owns its database transaction lock. Package hooks/metadata are trusted as release code once accepted.

Updater tests inject only the internal fetch/process/terminal boundaries; production CLI origins are pinned. Generated QNetworkReply fixtures exercise the actual bounded transport (not a separate fake algorithm), and an inert argv recorder exercises install success/failure and post-install readback with private files. `DEVOUT_UPDATE_BINARY` is a test-driver-only variable for the real headless entrypoint, not an application override. Live TLS checks are separate from deterministic tests. The updater ships starting with v0.2.2; v0.2.1 or earlier packages need one manual bootstrap upgrade and does not update the theme checkout or desktop integration.

## Implementation boundaries

- `renderer.*`: pure QImage/QPainter composition. Initialize fonts on the GUI thread before worker rendering; see [renderer details](renderer-notes.md).
- `store.*`: compatible private JSON schema, stable IDs, preset overrides, removal visibility, cache/source validation, and explicit verified Apply.
- `controller.*` / `Main.qml`: main-thread UI, 180ms debounce, one running render plus one newest pending request, generation fencing, and memory-only draft images.
- `integration.*`: explicit, reversible user-scope bar/shortcut installation. No universal wallpaper watcher.
- `update.*`: explicit headless public-release checks and confirmed native package update, isolated from renderer/state/integration ownership.

The last bitmap stays visible while a new draft renders but immediately loses Apply eligibility. Invalid results clear it. QML property reads retain the last valid model and draft on state-read errors rather than throwing into Qt. Save and Apply remain fenced until reads recover.

State writes use the legacy `.lock` POSIX flock, owner-only JSON, flushed/fsynced QSaveFile replacement, and parent-directory fsync. A state-file leaf symlink is refused. Post-rename directory-open/fsync errors carry structured durability uncertainty and the committed quote identity: retry updates that ID instead of duplicating it, and Apply stays disabled until a successful synced write. No unsafe rollback or unchanged-bytes claim is made after a committed rename.

Apply checks the current theme, source and saved snapshot, invokes Omarchy via fixed argv, and verifies the actual background symlink and bytes before committing the selected preference. It can wait for bounded backend calls; preview rendering remains asynchronous. Package installation and opening never apply a wallpaper automatically.
