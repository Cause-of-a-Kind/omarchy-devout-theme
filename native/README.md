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
devout --list
devout --status
devout --render --scene clouds --quote none
devout --render --scene redeemer --quote 'John 8:12'
```

Use `--theme /path/to/theme` and `--state /private/test-state` for isolated development. Modes are exclusive. List/status emit JSON; render emits the output path. Errors go to stderr with nonzero status. CLI modes select Qt's offscreen platform and do not require DISPLAY/Wayland. Rendering writes only generated image output, not quote preferences. Image-only output is an exact source-file copy; styled output is PNG.

`devout --install-integration` and `devout --uninstall-integration` explicitly manage the optional desktop integration; add `--allow-config-symlinks` to install only after reviewing dotfile-managed links. These actions never run automatically at startup or package installation. See [packaging and recovery](packaging/README.md).

## Tests

All tests use generated private fixtures and an inert generated wallpaper backend; they must not act on a real personal quote library or live wallpaper. Build and run all four suites:

```sh
# source_root and TMPDIR are set as in the build instructions above.
export QT_QPA_PLATFORM=offscreen
export QT_QPA_PLATFORMTHEME=
export QT_QUICK_BACKEND=software
export QT_FATAL_WARNINGS=1
export DEVOUT_TEST_THEME="$source_root"
export DEVOUT_RENDERER_ARTIFACTS="$TMPDIR/devout-renderer-artifacts"

for suite in renderer store controller integration; do
  mkdir -p "$TMPDIR/devout-test-$suite"
  cd "$TMPDIR/devout-test-$suite"
  qmake6 "$source_root/native/tests/$suite-tests.pro"
  make -j"$(nproc)"
  "./$suite-tests"
done
```

Both `DEVOUT_TEST_THEME` and `DEVOUT_RENDERER_ARTIFACTS` are required for the real-image renderer matrix; without them that one case deliberately skips. It renders all three scenes, drop-cap modes, and footer choices, checks measured text bounds/protected photo pixels, and rehashes inputs.

Store tests cover stable IDs, unknown-key retention, strict malformed-state handling, symlink refusal, raw-byte outputs, compatible POSIX locks, atomic-write failures, and honest post-rename durability uncertainty. Controller tests instantiate the embedded QML, click controls, test live-preview freshness, Save/reopen, discard/close guards, popup contrast, scrolling at 680px height, and unreadable-state recovery. Integration tests exercise owned-file conflicts, dotfile links, rollback/error paths, process interruption, and retained recovery fences.

`tests/qualify_cli.py` is an optional developer-only Python/Pillow test driver for the compiled binary. It is not installed by the Arch package and is not a runtime dependency. It checks all scenes, public generated quote variants, raw-byte image output, unchanged fixture state, refused IDs, zero backend calls, and link dependencies:

```sh
python3 native/tests/qualify_cli.py --binary /path/to/built/devout --theme "$source_root"
```

## Implementation boundaries

- `renderer.*`: pure QImage/QPainter composition. Initialize fonts on the GUI thread before worker rendering; see [renderer details](renderer-notes.md).
- `store.*`: compatible private JSON schema, stable IDs, preset overrides, removal visibility, cache/source validation, and explicit verified Apply.
- `controller.*` / `Main.qml`: main-thread UI, 180ms debounce, one running render plus one newest pending request, generation fencing, and memory-only draft images.
- `integration.*`: explicit, reversible user-scope bar/shortcut installation. No universal wallpaper watcher.

The last bitmap stays visible while a new draft renders but immediately loses Apply eligibility. Invalid results clear it. QML property reads retain the last valid model and draft on state-read errors rather than throwing into Qt. Save and Apply remain fenced until reads recover.

State writes use the legacy `.lock` POSIX flock, owner-only JSON, flushed/fsynced QSaveFile replacement, and parent-directory fsync. A state-file leaf symlink is refused. Post-rename directory-open/fsync errors carry structured durability uncertainty and the committed quote identity: retry updates that ID instead of duplicating it, and Apply stays disabled until a successful synced write. No unsafe rollback or unchanged-bytes claim is made after a committed rename.

Apply checks the current theme, source and saved snapshot, invokes Omarchy via fixed argv, and verifies the actual background symlink and bytes before committing the selected preference. It can wait for bounded backend calls; preview rendering remains asynchronous. Package installation and opening never apply a wallpaper automatically.
