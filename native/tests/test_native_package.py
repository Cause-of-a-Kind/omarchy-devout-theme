"""Developer-only archive regression; the makepkg spy never builds or installs."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def archive_bytes(archive, name):
    stream = archive.extractfile(name)
    assert stream is not None, name
    return stream.read()


class NativePackageTests(unittest.TestCase):
    def test_native_only_normalized_source_closure(self):
        with tempfile.TemporaryDirectory(dir=os.environ['TMPDIR'], prefix='devout-source-test-') as tmp:
            base = Path(tmp)
            source = base / 'source'
            source.mkdir()
            shutil.copy2(ROOT / 'LICENSE', source / 'LICENSE')
            shutil.copytree(ROOT / 'native', source / 'native')
            # The old font location is supplied solely to expose the regression.
            if (ROOT / 'companion/assets/fonts').exists():
                shutil.copytree(ROOT / 'companion/assets/fonts', source / 'companion/assets/fonts')
            spies = base / 'spies'
            spies.mkdir()
            spy = spies / 'makepkg'
            spy.write_text('#!/bin/sh\n# Explicit non-building package boundary.\nprintf test-only > devout-test.pkg.tar.zst\n')
            spy.chmod(0o755)
            env = dict(os.environ, PATH=str(spies) + os.pathsep + os.environ['PATH'])
            archives = []
            for index in range(2):
                for path in source.rglob('*'):
                    if path.is_file():
                        path.chmod(0o600 if index else 0o755)
                        stamp = 123456 + index * 12345
                        os.utime(path, (stamp, stamp))
                out = base / f'out-{index}'
                result = subprocess.run(['bash', str(source / 'native/scripts/build-package.sh'), str(out)],
                                        env=env, capture_output=True, text=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stderr)
                bundles = list(out.glob('devout-*.tar.gz'))
                self.assertEqual(len(bundles), 1)
                archives.append(bundles[0].read_bytes())
                digest = hashlib.sha256(archives[-1]).hexdigest()
                self.assertIn('sha256sums=("' + digest + '")', (out / 'PKGBUILD').read_text())
                with tarfile.open(bundles[0]) as archive:
                    members = archive.getmembers()
                    names = [m.name for m in members]
                    self.assertFalse(any('/companion/' in n for n in names), names)
                    self.assertTrue(all(n.startswith('devout-0.2.2') for n in names))
                    for name in ('CinzelDecorative-Regular.ttf', 'OFL.txt', 'provenance.json'):
                        rel = 'native/assets/fonts/' + name
                        data = archive_bytes(archive, 'devout-0.2.2/' + rel)
                        self.assertEqual(data, (ROOT / rel).read_bytes())
                    for rel in ('native/update.h', 'native/update.cpp', 'native/tests/test_update.cpp', 'native/tests/update-tests.pro'):
                        self.assertEqual(archive_bytes(archive, 'devout-0.2.2/' + rel), (ROOT / rel).read_bytes())
                    recipe = archive_bytes(archive, 'devout-0.2.2/native/packaging/PKGBUILD')
                    self.assertIn(b'for suite in renderer store controller integration update;', recipe)
                    qrc = archive_bytes(archive, 'devout-0.2.2/native/renderer.qrc')
                    self.assertNotIn(b'companion', qrc)
                    for member in members:
                        self.assertEqual((member.uid, member.gid, member.mtime), (0, 0, 0))
                        self.assertEqual(member.mode, 0o755 if member.isdir() else 0o644)
                    manifest = archive_bytes(archive, 'devout-0.2.2/SOURCE-MANIFEST.sha256').decode()
                    for line in manifest.splitlines():
                        digest, rel = line.split('  ', 1)
                        self.assertEqual(hashlib.sha256(archive_bytes(archive, 'devout-0.2.2/' + rel)).hexdigest(), digest)
                    self.assertFalse(any(n.endswith(('.pyc', 'state.json')) for n in names))
            self.assertEqual(archives[0], archives[1], 'Source archive depends on timestamps or modes')


if __name__ == '__main__':
    unittest.main()
