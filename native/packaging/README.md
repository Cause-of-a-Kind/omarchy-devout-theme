# Native packaging

Run `bash native/scripts/build-package.sh /absolute/owned/output` from the
source checkout with an owned `TMPDIR`. It stages an explicit native source
allowlist, embeds the ornamental font, computes the real source SHA-256,
then invokes `makepkg` with all five standalone Qt test suites enabled.
Source archives use lexical tar ordering, uid/gid 0, timestamp 0, canonical
source modes (files 0644, directories 0755), and a nameless/timeless gzip
header. Identical allowlisted source bytes produce the same source-bundle
hash, independent of checkout mtimes, executable bits, staging time or umask.
This is source-bundle reproducibility, not a claim of byte-identical ELF or
binary-package builds.
Build and fixture outputs stay in scratch; no `sudo`, package installation,
desktop reload, theme activation or wallpaper application occurs.

The emitted PKGBUILD contains the real source-bundle checksum. To rebuild a
retained source bundle, verify `SOURCE.sha256`, then run makepkg beside the
bundle and emitted PKGBUILD. The in-repository template instead expects
`DEVOUT_SOURCE_SHA256` from the release builder.
Do not use `--skipchecksums` or `--nocheck` for acceptance.

The package contains the dynamically linked `/usr/bin/devout`, desktop entry
`org.coak.Devout`, a geometric SVG icon, MIT code notice and the bundled
Cinzel Decorative OFL notice. Liberation fonts are a system dependency.
Photos and theme data are not in this package; install the matching Devout
Omarchy theme separately. The maintainer's separate artwork-distribution
decision is recorded in `docs/ASSET_RIGHTS.md`; the package does not contain
or relicense those photos.

Desktop integration is a separate explicit operator action. Prefer the
Git-managed standalone plugin and native `devout --install-shortcuts`,
optionally `--allow-config-symlinks` after reviewing the bindings leaf link.
Legacy `--install-integration` remains supported for existing native-owned
setups but must not be layered over a Git-managed plugin. No hook runs either
installer during package installation.
`devout --uninstall-integration` removes only hash-matching created files and
unchanged managed config contributions. It preserves user edits by refusing
ambiguous removal. Backups and manifest live outside package ownership in
`~/.local/state/devout-integration` with private file/directory permissions.
Only current Devout routes background shortcuts to the picker; other themes
use stock `omarchy menu toggle background`, not background cycling. There is
no universal wallpaper watcher. Reload/validation remains an operator step.

### Store-compatible integration (v0.2.3+)

The source adds `devout --install-shortcuts` for a separately Git-managed
marketplace plugin. This mode owns only the background helper and bindings
block (plus its private receipt/backups); it does not inspect the plugin path,
`devout-open`, shell JSON or bar placement. Its receipt has `mode: shortcuts`.
`devout --uninstall-integration` recognizes that receipt and likewise leaves
the plugin and shell alone, even if their configuration is missing or invalid.

Legacy receipts without a mode still manage the old full integration. A switch
between modes requires explicit uninstall before install. Uninstall the legacy
integration while its files are intact **before** adding the marketplace
checkout; matching bytes do not authorize adopting a Git-managed plugin. The
candidate refuses `.git` takeovers and ambiguous/modified plugin ownership
before configuration changes. Do not bypass that refusal by deleting state.
Native locks do not serialize external plugin-manager or editor operations;
do not run migration concurrently with either.

`--allow-config-symlinks` in shortcut-only mode authorizes the bindings leaf
only. Targets that alias plugin/shell, helpers or integration state are refused.
The same durable pending intent and manual-recovery protocol below apply to
both modes. These changes start with native v0.2.3; earlier packages do not
have shortcut-only mode. See `docs/INSTALLATION.md` for the explicit one-time
migration and independent native/plugin/theme updates on desktop and laptop.

## Interrupted integration: stop and recover, do not retry blindly

Install and uninstall hold the same nonblocking, process-lifetime `flock` on
`~/.local/state/devout-integration/lock`. A busy refusal means another
integration command is active. Do not unlink that lock file to bypass it;
process exit releases the kernel lease automatically. This lock serializes
these native commands, not external editors or the old Python installer.

Before the first config, helper or ownership-manifest mutation, the native
command flushes/fsyncs private backups and atomically writes/fsyncs
`pending.json` in that state directory. It records each changed logical
path, resolved target (including authorized config links), whether the target
previously existed, its original mode/hash and backup-relative path, plus the
intended replacement hash/mode or removal. The previous v1 manifest is backed
up when present; a missing previous manifest is recorded as absent. Ordinary
v1/Python receipt upgrades still use the existing manifest format.

A process exit or a failed write can leave any subset applied. A caught error
attempts in-memory rollback, **but is not proof of a committed rollback**;
the pending fence and backups remain even if the observed bytes look restored.
Both install and uninstall refuse while that fence exists, including when
there is no ownership manifest. They never infer fresh ownership from a
partially installed block, or proceed to remove helpers under uncertainty.
The fence is removed only after all changed targets and the new ownership
state have been durably written/removed on the normal success path. A crash
after completion but before fence removal can therefore conservatively require
recovery too. Pre-commit intent-write failure changes no integration targets;
if the intent rename occurred but its directory fsync failed, the fence remains.

There is deliberately no automatic recovery or force/clear-fence command.
Recovery requires a reviewed restoration of the **whole pre-transaction state**:

1. Stop integration commands, the old installer and config editors. Retain an
   additional private copy of the state directory and current affected files.
   Hold an exclusive lock on the existing `lock` file throughout recovery.
2. Inspect `pending.json` and its named private `backups/change-*` directory.
   Validate that recorded targets remain beneath the same HOME and that any
   authorized leaf symlink still has its recorded link text/resolved target.
   Do not replace symlinks or follow retargeted links. Verify backup hashes
   against `old_sha256`; backups use private modes, so use `old_mode` when
   restoring the target. Treat this metadata as recovery evidence, not as a
   script to execute or authority to write arbitrary paths.
3. Reconcile every `changes` entry with the current target. Preserve/merge any
   post-interruption edits instead of overwriting them. Restore prior config
   contributions first, so no surviving binding/widget points at a helper
   about to be removed. Restore each previously existing target from its
   verified backup; for `had: false`, remove the transaction-created target
   only after checking its intended hash and dependent config. Restore the
   previous ownership manifest last (or its recorded absence). Leave unchanged
   targets and all user state/generated files alone. If any entry is ambiguous,
   retain the fence/backups and obtain assistance rather than guessing.
4. Verify all recorded prior bytes/modes/absence and config-link identities,
   flush/fsync restored files and affected directories (including parent links
   for newly created directories), then and only then remove `pending.json`
   and fsync the state directory. Keep backups. Release the lock before a new
   install/uninstall. Merely deleting the fence without this reconciliation
   recreates the ownership bug and is not supported recovery.

No command automatically reloads the desktop during recovery or normal
integration. Durability depends on the filesystem honoring flush/fsync;
subprocess fault tests establish syscall behavior, not power-loss simulation.
