# Store distribution and publication

Native **v0.2.3** and standalone plugin **v0.3.0** are the approved release targets. Source publication, native release publication, store submission, maintainer approval and live listing are separate steps; this guide is not a claim that all store stages are complete. The shared [desktop/laptop guide](INSTALLATION.md) documents direct installation and independent updates without requiring store approval.

On 2026-12-21, the maintainer explicitly accepted the existing artwork's redistribution risk and supplied a real desktop screenshot. [ASSET_RIGHTS.md](ASSET_RIGHTS.md) records that decision without claiming permission clearance. The ignored private-preview hold is retained as superseded historical evidence, not linked as a public document. The theme issue form additionally requires a few application windows in the preview: the maintainer authorized clean demo windows for that capture, using generated state rather than the personal quote library.

## Distribution boundaries

| Component | Source / intended destination | Installer ownership |
| --- | --- | --- |
| Devout theme | Existing `Cause-of-a-Kind/omarchy-devout-theme` repository | Omarchy installs palette/backgrounds; no companion installer runs. |
| Native editor | `native/`, separate Arch package/releases | Package manager owns executable/desktop entry. Quotes and generated wallpapers stay private and outside package ownership. |
| Bar launcher | Prepared sibling repository `omarchy-devout-plugin`; intended GitHub destination `Cause-of-a-Kind/omarchy-devout-plugin` | Omarchy owns Git checkout `coak.devout` and requested bar placement. Native integration must not adopt it. |
| Optional background shortcuts | Native explicit `--install-shortcuts` candidate | Native ownership receipt tracks only the background helper and managed bindings block. No plugin or bar ownership. |

The plugin version is independent of the native package. Native v0.2.3 introduces shortcut-only installation and reduced-theme-layout support; v0.2.2 and earlier do not include them. Existing release/tag bytes remain immutable. Versioned release artifacts require their own complete qualification before publication.

## Why store compatibility needs a native change

The current theme registry documents a reduced/sparse marketplace installation. Its allowed file set includes the backgrounds but excludes `scenes/`, `scenes.json`, `verses.json` and native source. The inspected current Quattro URL installer, by contrast, still clones the entire repository and has no `omarchy-theme-files` helper. Registry documentation and that installer snapshot are not identical contracts; do not present a fixture of the registry's advertised file set as an executed upstream named-install acceptance test.

The native candidate must support those checked-out background files with built-in public scene/preset metadata, while preserving explicit existing manifests for full/custom layouts. It must not download missing metadata, execute theme code or rewrite the installed theme. The retained scene IDs and public presets must remain compatible with users' saved quote/selection data.

The registry documents generated application configuration and boot/login colors from `colors.toml`, with `unlock.png` and `icons.theme` omitted. Those files are retained for older/full installs, not advertised as store features. No artwork or background is replaced or re-encoded merely to clear a validator warning.

## Migration and ownership

For a new user:

1. Install a compatible native release and the theme separately.
2. Add the standalone plugin through Omarchy, explicitly enabling/placing it after `omarchy.menu` if desired.
3. Optionally run the new native `--install-shortcuts`, then `hyprctl reload` and `hyprctl configerrors`.

For an existing native-managed integration:

1. While the old files are still intact, run `devout --uninstall-integration`. It preserves quote state, generated wallpapers and the separately installed theme.
2. Stop on modified-file, ownership, symlink or pending-transaction refusal. Retain recovery evidence; follow `native/packaging/README.md`. Do not remove manifests/fences or plugin folders to bypass a conflict.
3. Install the standalone plugin through Omarchy, then optionally install shortcut-only integration using the new native release.

Do not layer the old full native installer and the marketplace plugin over the same `coak.devout` directory. A Git-managed replacement of formerly native-owned plugin files is ambiguous ownership and must be refused before native writes/removal, even if some file bytes still match. Shortcut-only operations must leave arbitrary separately managed plugin files and bar layout untouched.

The native integration lock serializes native operations only, not Omarchy's plugin updater or external config editors. Do not migrate/update both concurrently.

## Required publication gates

- [x] Record the maintainer's explicit decision to proceed with the retained assets' redistribution risk. Source terms/attributions remain intact; no permission-clearance claim or artwork replacement is made.
- [x] Retain the maintainer-supplied real desktop screenshot: 2560×1440, 16:9, copied without modification. See `THEME_PREVIEW.md` for provenance; the failed automated capture is historical only.
- [x] Complete the separately authorized clean app-window preview required by the actual submission form: genuine 2560×1440 native picker and themed Foot capture, visually reviewed for privacy and passed by the official local validator. The original screenshot remains in the gallery.
- [x] Run the inspected official theme-registry validator against the local candidate with that preview: passed, zero errors; only nonblocking large-background/non-theme-payload warnings remain. Remote validation of the final published head is still separate.
- [x] Review the native source candidate and build/test the actual package with all five suites: 269 passed, zero failures/skips. Independently review the corrected shortcut route and qualify the extracted package, including clean/legacy/migration helper execution, without installation or live desktop changes.
- [x] Select native v0.2.3 and independent plugin v0.3.0, without replacing existing release tags/artifacts.
- [x] Rebuild/requalify final native v0.2.3 bytes: all five Qt suites (269 passed, zero failures/skips), both source/archive developer regressions, actual packaged CLI/helper-route checks and 99 unchanged renderer artifacts. Preserve prior candidate evidence separately.
- [ ] Publish the compatible native release only after approval; update release-specific installation links and remove candidate-only caveats only when those commands are actually released.
- [x] Review and publish the standalone plugin source with its photo-free cover, README, LICENSE, manifest, tests and migration notes. Initial source commit `2dd0ffa5986e6bd4e5e165eb5214f510c5c8bc15` was read back remotely, cloned anonymously, and passed its hosted launcher checks; six local plugin/widget tests and independent review are separate evidence.
- [ ] Check final GitHub description/topics/public visibility and re-run remote theme validation against the exact published head. Suggested theme topics: `omarchy-theme`, `christian`, `devotional`, `navy`, `gold`.
- [ ] Show the completed plugin submission title/body and obtain explicit approval of each checklist statement before creating the issue. Its intended category is `Appearance`, tags `bar, launcher, quickshell`; separate native dependency installation should be disclosed as manual setup.
- [ ] Submit the theme to `omacom/omarchy-theme-registry`; submit the plugin separately to `omacom/omarchy-plugin-marketplace`. Neither listing is automatic maintainer approval.
- [ ] Verify issue reports, exact-commit plugin approval/publication and live catalog entries after submission. A successful issue creation or approval label alone is not proof of listing.

## Current upstream references

Reviewed directly from fresh upstream clones on 2026-12-21:

- Theme registry: https://github.com/omacom/omarchy-theme-registry — commit `24dec130ee7e06a117e10d0fe9d674114ab2dea8`; `README.md`, validator and schema constants. Its local validator can inspect an uncommitted directory, but that does not establish public metadata or remote installation success.
- Plugin marketplace: https://github.com/omacom/omarchy-plugin-marketplace — initial preparation commit `1b766d84b65efd90cf76ed7a3ba9a53d15b7c376`, refreshed for publication to `e72ee4b8ff2f5a7fe7ae48738be0532db8ee6f9a`; submission rules are unchanged. Community manifest/preview validators and static baseline routines were checked locally. Local scanning is not hosted exact-commit verification, a security audit or maintainer approval.
- Omarchy: https://github.com/omacom/omarchy/tree/quattro — commit `88171d0507e8d63e6f3069ac84e434e41f6bf23d`; installer/manual source was inspected separately from the installed desktop. Its URL installer clones the full repository. Use the registry validator's own `installedFiles` projection for reduced-layout compatibility tests, and keep that evidence separate from a future real named-install test.

In that registry snapshot, `coak.devout` appears neither as a current nor retired ID. Omapreview has a current listing. `coak.omaloom` is in the retired-ID list; this preparation does not diagnose or change that separate listing state.
