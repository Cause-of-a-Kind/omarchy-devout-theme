# Desktop and laptop installation

Use the same three independently managed components on each machine:

| Component | Location / owner | Update path |
| --- | --- | --- |
| Theme | `~/.config/omarchy/themes/devout`, Git or Omarchy's supported registry installer | Update the theme checkout; explicitly reapply colors only when wanted. |
| Native editor | `/usr/bin/devout`, Arch package manager | `devout update --check`, then `devout update`. |
| Cross button | `~/.config/omarchy/plugins/coak.devout`, Omarchy plugin manager | `omarchy plugin update coak.devout`. |
| Optional background shortcuts | Native receipt in `~/.local/state/devout-integration` | Explicit `devout --install-shortcuts`; never the legacy full installer over a Git-managed plugin. |

The store-compatible native release is **v0.2.3**; the standalone plugin starts at **v0.3.0**. Those versions are independent. Direct repository installation works before store approval. Named marketplace installation depends on listing approval and a supporting Omarchy version; do not assume that `omarchy theme install devout` or plugin-ID marketplace installation is already available.

## New installation

### 1. Theme

```sh
omarchy theme install https://github.com/Cause-of-a-Kind/omarchy-devout-theme
```

This clones and **applies** the theme on the inspected Quattro installer. Do not use it merely to migrate an existing machine while promising to preserve its current wallpaper; see the existing-installation section below.

### 2. Native editor

Use a fresh download directory so unrelated packages/checksums cannot be mistaken for this release:

```sh
mkdir -p "$HOME/Downloads/devout-0.2.3"
cd "$HOME/Downloads/devout-0.2.3"
release=https://github.com/Cause-of-a-Kind/omarchy-devout-theme/releases/download/v0.2.3
curl -fLO "$release/devout-0.2.3-1-x86_64.pkg.tar.zst"
curl -fLO "$release/SHA256SUMS"
sha256sum --ignore-missing -c SHA256SUMS && \
  sudo pacman -U ./devout-0.2.3-1-x86_64.pkg.tar.zst
```

The prebuilt package is for x86_64 and depends on Qt 6.12+/Wayland and Liberation fonts. The source recipe supports source builds on aarch64, but no aarch64 prebuilt download is implied. Checksum verification shares trust with the release; it is not an independent publisher signature. Stop if download, checksum or package installation fails. No `curl | sh`, Python runtime or AUR bootstrap is required.

### 3. Git-managed cross button

```sh
omarchy plugin add https://github.com/Cause-of-a-Kind/omarchy-devout-plugin --enable
omarchy bar move coak.devout --after omarchy.menu
```

`--after` is a **bar placement** option, not an option to `plugin add`. On noninteractive, explicitly trusted automation the plugin-add command also accepts `--yes`; an interactive user should normally keep the trust confirmation.

The plugin only launches/focuses the separately installed editor. It does not install native packages, change backgrounds or automatically install shortcuts.

### 4. Optional theme-aware keyboard shortcuts

```sh
devout --install-shortcuts
hyprctl reload
hyprctl configerrors
```

For a reviewed dotfile-managed `bindings.lua` symlink, use `devout --install-shortcuts --allow-config-symlinks`. This authorizes only the bindings leaf and validates its target; it does not grant arbitrary symlink traversal or plugin/bar ownership. Keep the symlink rather than replacing it with a regular file.

## Migrate an existing desktop or laptop

Run these steps on each machine separately. Stop on every refusal instead of continuing with a half-migrated setup. Close Devout normally first so a running older process or unsaved draft is not confused with the upgraded executable. Neither quote data nor generated wallpapers needs to be moved into a source repository.

1. **Retain a private backup.** Preserve `~/.local/share/devout`, `~/.local/state/devout-integration`, existing plugin files, shell configuration and both the bindings symlink and its reviewed target bytes. Keep backups outside Git and with owner-only permissions. The native integration command also retains its own private transaction backups, but they are not a replacement for preserving the quote library.
2. **Install v0.2.3 or newer.** Use the verified package above for v0.2.1 or older (which lacks the updater), or `devout update` for v0.2.2+. Confirm `pacman -Q devout` and `devout --version`. Installing the package alone does not change integration or wallpaper.
3. **Remove legacy native ownership before adding the plugin.** While the old plugin/helper files still match their native receipt:

   ```sh
   devout --uninstall-integration
   ```

   This handles previously authorized config links from the receipt; it does not need a new symlink-install flag. On modified owned files, pending transactions or ambiguous ownership, stop and follow the [recovery guide](../native/packaging/README.md#interrupted-integration-stop-and-recover-do-not-retry-blindly). Do not delete manifests/fences or use plugin removal to force this step.
4. **Add the Git-managed cross** using the plugin commands above. Omarchy now owns the checkout and bar placement. If it reports that `coak.devout` already exists, stop and identify that owner rather than overwriting it.
5. **Restore optional shortcuts under shortcut-only ownership** with `devout --install-shortcuts` (or the reviewed bindings-symlink variant), then `hyprctl reload` and `hyprctl configerrors`.
6. **Make the theme updateable without changing the wallpaper.** If the existing theme directory is already a clean Git checkout of the correct repository, retain it. If it is an old hand-copied directory, first preserve it privately and make the destination vacant, then clone the published repository into the same path:

   ```sh
   git clone https://github.com/Cause-of-a-Kind/omarchy-devout-theme \
     "$HOME/.config/omarchy/themes/devout"
   ```

   Do not run that command over an existing directory or delete the old copy. Do not run `omarchy theme install`/`theme set` during a preserve-wallpaper migration. Verify the current background link still resolves with unchanged bytes; preserve any nonstandard local theme assets rather than silently replacing them.
7. **Check the resulting owners.** The plugin directory has a `.git` checkout of the standalone plugin repository; the native integration receipt has `mode: shortcuts` and does not own plugin files or bar placement. Confirm `devout --list` can read the theme and click the cross to open the editor. Opening is read-only until an explicit Save or Apply.

This workflow intentionally preserves the current wallpaper. The library, generated images, theme colors and bar settings must not be reset just to change installer ownership. If a local file conflicts with the receipt, preserve it and resolve the conflict explicitly.

## Iterate on both machines

Once migrated, use the same update loop on desktop and laptop:

```sh
# Native executable: explicit release check/confirmed package upgrade.
devout update --check
devout update

# Cross button: review the Git diff when prompted, then update this plugin.
omarchy plugin update coak.devout

# URL-installed theme: fast-forward only this clean theme checkout.
git -C "$HOME/.config/omarchy/themes/devout" pull --ff-only
```

For a theme installed through a newer registry-aware installer, use its supported `omarchy theme update` path instead of manually pulling a reduced validated-commit checkout. On the inspected older Quattro version, the generic theme updater pulls all installed Git themes; the per-theme command above scopes the URL-install update to Devout.

Updating the theme checkout does not itself reapply colors or regenerate a quoted wallpaper. If you want new palette settings, explicitly apply the theme through Omarchy, then use Devout to apply your desired scene/quote again. Those are visible appearance changes and are not part of the ownership migration. Monitor-sized compositions should be generated by opening Devout on the target display and explicitly applying there.

Do not rerun `--install-integration` as part of this loop. Native updates do not silently rewrite your private shortcut helper; if a future release changes that helper, follow its release notes for an explicit shortcut-only uninstall/reinstall. Keep any edited plugin checkout clean or commit your changes before updating; do not force-reset it. No periodic update service is installed.

These instructions provide the laptop path; they do not claim that a remote laptop was accessed or migrated. Quote libraries and generated images remain local to each machine unless you separately arrange synchronization.
