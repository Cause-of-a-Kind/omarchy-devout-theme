# Devout

A hopeful, dark Christian theme for **Omarchy**—midnight navy, warm gold, soft ivory, and three devotional backgrounds. The optional **native Qt companion** adds a live wallpaper editor, Scripture presets, and your own saved words.

![Devout theme: Above the Clouds, Majesty in the Storm, and Crown of Thorns](docs/screenshots/theme-overview.png)

## Two ways to use Devout

| Theme only | Theme + native companion |
| --- | --- |
| Colors, application styling, unlock artwork, and three clean backgrounds. | Everything in the theme, plus live quote previews, a local quote library, optional drop caps/version labels/footers, and desktop integration. |
| Installed through Omarchy's normal theme installer. | A compiled C++/Qt Quick application; **no Python, Tkinter, Pillow, pip, server, AI account, or API key** at runtime. |

The companion is optional. Installing the theme does **not** execute an application installer, install dependencies, or change your bar/keybindings.

## 1. Install the theme

```sh
omarchy theme install https://github.com/Cause-of-a-Kind/omarchy-devout-theme
```

Omarchy installs and applies the theme. Its normal appearance controls switch between three image-only backgrounds:

- **Above the Clouds** — warm golden clouds and Christ the Redeemer; a disclosed composite/relighting treatment.
- **Majesty in the Storm** — monochrome Christ the Redeemer under dramatic clouds.
- **Crown of Thorns** — a close, dark crown composition.

Background inputs and attribution are documented in [SOURCES.md](SOURCES.md). Third-party images retain their own terms; they are not relicensed under the software's MIT license.

## 2. Optional: install the native companion

![The native Devout wallpaper and words editor](docs/screenshots/companion.png)

### Prebuilt Arch/Omarchy package

The release provides an **x86_64** Arch package, built against **Qt 6.12**. Use an up-to-date Omarchy/Arch system. Qt/Wayland and Liberation-font dependencies are declared in the package; this is one executable using shared system libraries, not a fully static Linux binary. Bar integration targets **Lua Hyprland + Omarchy's Quickshell**, not older Waybar configurations.

Download the package and checksum from [the release](https://github.com/Cause-of-a-Kind/omarchy-devout-theme/releases/tag/v0.2.2), or use:

```sh
release=https://github.com/Cause-of-a-Kind/omarchy-devout-theme/releases/download/v0.2.2
curl -fLO "$release/devout-0.2.2-1-x86_64.pkg.tar.zst"
curl -fLO "$release/SHA256SUMS"
sha256sum --ignore-missing -c SHA256SUMS && \
  sudo pacman -U ./devout-0.2.2-1-x86_64.pkg.tar.zst
```

If required dependencies are missing, install them from Arch's repositories:

```sh
sudo pacman -S --needed qt6-base qt6-declarative qt6-wayland ttf-liberation
```

Then open **Devout** in your application launcher, or run:

```sh
devout
```

There is no `curl | sh` bootstrap and no AUR listing at present. Package installation does not apply a wallpaper, install hooks, or rewrite desktop configuration.

### Update the companion

The updater is included starting with **v0.2.2**. For v0.2.1 or earlier, close the editor and install the v0.2.2 package with the commands above once; future upgrades can use these commands. Your existing quotes, theme, and cross integration are preserved; integration does not need reinstalling.

```sh
devout update --check              # stable channel, read-only check
devout update                      # show target version; ask before installing
devout update --check --prerelease # explicitly include prereleases
devout update --prerelease         # opt in to installing a prerelease
```

Stable is the default; if GitHub confirms that no stable release exists, Devout says so rather than calling it up to date. v0.2.2 is a stable-channel release; the earlier v0.2.1 release remains a prerelease. No GitHub login or `gh` command is needed. Checks never download packages or ask for privilege. Installation requires a real terminal and an explicit yes (default **No**), then runs `sudo pacman -U` with pacman's own confirmation. Installed package versions include the Arch package release (`pkgrel`); older packages are not installed.

The updater checks the exact architecture/package name, release checksums, optional GitHub asset digests, package metadata, and installed version after success. HTTPS uses normal system certificate trust. SHA256SUMS from the same release detects corruption; it is **not an independent publisher signature**. Errors such as network failures and GitHub rate limits return failure, not “up to date.” Only the native companion package is updated: the theme's Git checkout, quotes, generated wallpapers, and optional integration configuration are not updated by this command. No automatic update checks run when opening the editor.

### Add the cross icon and background shortcuts

This is a separate, explicit opt-in:

```sh
devout --install-integration
hyprctl reload
hyprctl configerrors
omarchy restart shell
```

If `shell.json` or `bindings.lua` is a dotfile-managed symlink, review its destination and use `devout --install-integration --allow-config-symlinks` instead of the first command. Safe user-owned targets beneath your home are supported; ambiguous/changed targets are refused.

The integration:

- Adds a cross beside the top-left Omarchy menu.
- Opens or focuses the existing native picker without discarding its draft.
- Routes **Super+Ctrl+Space** and **Super+Ctrl+W** to Devout while this theme is active. Other themes retain Omarchy's normal background selector.
- Preserves unrelated bar settings/keybindings and keeps private backups of its changes.

Choose scenes **in Devout** to retain the selected quote and footer. Other manual routes to Omarchy's image-only selector still choose clean backgrounds; there is no global wallpaper-restoration watcher.

## Using the editor

1. Choose a scene and a preset, saved quote, or **No quote · image only**.
2. Edit words, optional reference/version, **Use drop cap**, and the closing footer. The preview updates live, without saving or applying.
3. Use **Add quote** for a new entry, **Save changes** for the current entry, and **Save footer** for a new custom closing line. Edits to bundled presets are private overrides; shipped verses remain unchanged.
4. Click **Apply wallpaper** when the saved preview is ready.

**Apply is disabled for unsaved edits or an invalid/updating preview.** Opening the editor, changing scenes, typing, saving, or removing a library entry never applies a wallpaper automatically.

Quote compositions match the monitor containing the editor, including display scaling. The photograph is reframed before text is placed, and preview and Apply use the same dimensions, avoiding text clipped by crop-to-fill on 16:10 laptops. After upgrading, reopen Devout and apply the quote wallpaper again to regenerate it. Omarchy still uses one global background: displays with different aspect ratios can crop that shared image differently.

The library has stacked **Add quote** and **Remove** controls. Presets and custom entries can be removed from the picker. Version is a free-form attribution label (for example KJV or WEB), not an automatic translation or verification service. Drop caps use a two-line treatment; ordinary text is available per entry. Image-only output is an exact byte copy of its clean scene.

## Your data stays local

- Quotes, private preset overrides, removals, footer choices, and last applied selection: `~/.local/share/devout/state.json`.
- Generated wallpapers: `~/.local/share/devout/generated/`.
- Integration ownership, backups, and recovery evidence: `~/.local/state/devout-integration/`.

None of this personal data belongs in the repository or a release. The app has no network service, telemetry, automatic rotation, or automatic quote application. Native state remains compatible with existing Devout quote libraries.

### Uninstall the companion

Remove desktop integration **before** removing its executable:

```sh
devout --uninstall-integration
hyprctl reload
hyprctl configerrors
omarchy restart shell
sudo pacman -R devout
```

Uninstall preserves quotes, generated wallpapers, and the separately installed theme. Modified integration files are protected rather than overwritten. If an interrupted transaction is reported, retain its evidence and follow [the recovery guide](native/packaging/README.md#interrupted-integration-stop-and-recover-do-not-retry-blindly); do not blindly delete the pending marker.

## Build and contribute

The companion is C++17 / Qt 6 / QML, built with qmake and make. See [native build and tests](native/README.md), [packaging](native/packaging/README.md), and [screenshot reproduction](docs/SCREENSHOTS.md). The repository contains source and approved theme assets, not virtual environments, private quote libraries, binary packages, or caches. A small Python CLI qualifier is a developer-only test tool, not a shipped application/runtime dependency.

Report bugs through [GitHub Issues](https://github.com/Cause-of-a-Kind/omarchy-devout-theme/issues). Include the app/Omarchy version and a minimal example; don't upload your private quote library or desktop configuration unnecessarily.

## License and credits

Original Devout code and configuration are **MIT licensed**; see [LICENSE](LICENSE). Cinzel Decorative keeps its [SIL Open Font License](native/assets/fonts/OFL.txt). System Liberation fonts and Qt retain their upstream licenses. Wallpaper source/provenance and separate third-party terms are listed in [SOURCES.md](SOURCES.md). Software licensing does not relicense those images or imply endorsement by their creators, platforms, or Omarchy.

Created by [Cause of a Kind](https://github.com/Cause-of-a-Kind).
