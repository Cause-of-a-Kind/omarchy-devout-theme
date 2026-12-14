#!/bin/bash
# Build only an allowlisted native closure; never install or activate anything.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
: "${TMPDIR:?Set TMPDIR to an owned scratch directory}"
out=${1:-"$TMPDIR/devout-native-package"}
mkdir -p -- "$out"
out=$(cd -- "$out" && pwd -P)
case "$out/" in "$root/"*) printf '%s\n' 'Output must be outside the source tree' >&2; exit 1;; esac
work=$(mktemp -d "$TMPDIR/devout-package-XXXXXX")
trap 'rm -rf -- "$work"' EXIT
stage="$work/devout-0.2.2"
# No recursive repository copy: no theme photos, private words, cache or state.
files=(LICENSE
 native/integration.h native/integration.cpp native/integration.pri native/integration.qrc
 native/renderer.h native/renderer.cpp native/renderer.pri native/renderer.qrc
 native/store.h native/store.cpp native/controller.h native/controller.cpp
 native/main.cpp native/Main.qml native/devout.pro native/app.qrc
 native/update.h native/update.cpp native/tests/test_update.cpp native/tests/update-tests.pro
 native/tests/test_renderer.cpp native/tests/renderer-tests.pro
 native/tests/test_store.cpp native/tests/store-tests.pro
 native/tests/test_controller.cpp native/tests/controller-tests.pro
 native/tests/test_integration.cpp native/tests/integration-tests.pro
 native/packaging/BarWidget.qml native/packaging/plugin.json
 native/packaging/devout-open native/packaging/devout-background
 native/packaging/org.coak.Devout.desktop native/packaging/org.coak.Devout.svg
 native/packaging/LICENSE native/packaging/OFL.txt
 native/assets/fonts/CinzelDecorative-Regular.ttf native/assets/fonts/OFL.txt native/assets/fonts/provenance.json
 native/scripts/build-package.sh native/packaging/PKGBUILD
 native/tests/test_native_package.py native/tests/qualify_cli.py)
for rel in "${files[@]}"; do
  test -f "$root/$rel" && test ! -L "$root/$rel" || { printf 'Missing/linked native source: %s\n' "$rel" >&2; exit 1; }
  mkdir -p -- "$stage/$(dirname -- "$rel")"
  cp -- "$root/$rel" "$stage/$rel"
  # All closure entries are source/resources, not directly executed build tools.
  chmod 0644 -- "$stage/$rel"
done
# Content manifest documents the exact native-only source closure.
(cd "$stage"; sha256sum "${files[@]}" > SOURCE-MANIFEST.sha256)
# Stable source identity: lexical entries, fixed ownership/times, no gzip header time/name.
# Ignore ambient tar/gzip options so callers cannot silently alter the closure.
env -u TAR_OPTIONS LC_ALL=C tar --sort=name --format=gnu --mtime=@0 \
  --owner=0 --group=0 --numeric-owner --mode='u=rwX,go=rX' \
  -C "$work" -cf - devout-0.2.2 | env -u GZIP gzip -n > "$work/devout-0.2.2.tar.gz"
export DEVOUT_SOURCE_SHA256
DEVOUT_SOURCE_SHA256=$(sha256sum "$work/devout-0.2.2.tar.gz")
DEVOUT_SOURCE_SHA256=${DEVOUT_SOURCE_SHA256%% *}
# Materialize the local release recipe's checksum, so the adjacent bundle can
# be rebuilt with plain makepkg without retaining a caller environment variable.
while IFS= read -r line || [[ -n "$line" ]]; do
  case "$line" in
    sha256sums=*) printf 'sha256sums=("%s")\n' "$DEVOUT_SOURCE_SHA256" ;;
    *) printf '%s\n' "$line" ;;
  esac
done < "$root/native/packaging/PKGBUILD" > "$work/PKGBUILD"
(cd "$work"; makepkg --cleanbuild --noconfirm)
cp -- "$work/devout-0.2.2.tar.gz" "$out/"
cp -- "$work/PKGBUILD" "$out/PKGBUILD"
printf '%s  %s\n' "$DEVOUT_SOURCE_SHA256" devout-0.2.2.tar.gz > "$out/SOURCE.sha256"
cp -- "$work/"*.pkg.tar.zst "$out/"
(cd "$out"; sha256sum ./*.pkg.tar.zst > PACKAGES.sha256)
printf 'Built package(s) in %s\n' "$out"
