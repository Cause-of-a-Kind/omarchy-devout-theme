#!/usr/bin/env python3
"""Independent native CLI qualification. Python/Pillow are test tools, not app dependencies."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
from PIL import Image


def qualify(binary, theme):
    source_images = list((theme/'scenes').glob('*.png'))
    original = {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in source_images}
    with tempfile.TemporaryDirectory(prefix='devout-qt-cli-', dir=os.environ['TMPDIR']) as tmp:
        root = Path(tmp)
        home = root/'home with spaces'; home.mkdir()
        state = home/'.local/share/devout'; state.mkdir(parents=True)
        text = 'The Lord is my shepherd; I shall not want. He maketh me to lie down in green pastures: he leadeth me beside the still waters.'
        fixture = {'custom': [
            {'id':'custom-native-cap','text':text,'reference':'Psalms 23:1–2','translation':'KJV','dropcap':True},
            {'id':'custom-native-plain','text':text,'reference':'Psalms 23:1–2','translation':'KJV','dropcap':False},
            {'id':'custom-native-edition','text':text,'reference':'','translation':'My edition','dropcap':True},
        ], 'selection': None, 'footer':'TO GOD BE THE GLORY',
            'removed_quotes':['Romans 15:13'], 'custom_footers':['Test fixture footer'],
            'unknown_retained_key': {'generated_fixture': True}}
        raw = (json.dumps(fixture, ensure_ascii=False, indent=2)+'\n').encode()
        (state/'state.json').write_bytes(raw)
        spies = root/'bin'; spies.mkdir()
        spy = spies/'omarchy'
        spy.write_text('#!/bin/sh\nprintf invoked >> "$HOME/forbidden-backend-call"\nexit 91\n')
        spy.chmod(0o755)
        env = dict(os.environ, HOME=str(home), QT_QPA_PLATFORM='offscreen',
                   PATH=str(spies)+os.pathsep+os.environ['PATH'])
        prefix = [str(binary),'--theme',str(theme),'--state',str(state)]
        def run(*args, success=True):
            result = subprocess.run(prefix+list(args),env=env,capture_output=True,text=True,timeout=35)
            if success and result.returncode != 0:
                raise AssertionError(result.stderr)
            if not success and result.returncode == 0:
                raise AssertionError('Expected refusal: '+repr(args))
            assert (state/'state.json').read_bytes() == raw, 'Read-only CLI changed state'
            assert not (home/'forbidden-backend-call').exists(), 'CLI called desktop backend'
            return result
        listed = json.loads(run('--list').stdout)
        assert len(listed['scenes']) == 3
        ids = [q.get('id',q.get('reference')) for q in listed['quotes']]
        assert 'Romans 15:13' not in ids and all(q['id'] in ids for q in fixture['custom'])
        assert json.loads(run('--status').stdout) == fixture
        renders = []
        for scene in listed['scenes']:
            clean = Path(run('--render','--scene',scene['id'],'--quote','none').stdout.strip())
            assert clean.is_file() and clean.is_relative_to(state)
            assert clean.read_bytes() == (theme/scene['file']).read_bytes(), 'Image-only source was re-encoded'
            pixels = []
            for quote in fixture['custom']:
                result = Path(run('--render','--scene',scene['id'],'--quote',quote['id']).stdout.strip())
                assert result.is_file() and result.is_relative_to(state)
                with Image.open(result) as image:
                    assert image.size == (3840,2160)
                    pixels.append(hashlib.sha256(image.convert('RGB').tobytes()).hexdigest())
                renders.append({'scene':scene['id'],'quote':quote['id'],'image_sha256':pixels[-1]})
            assert len(set(pixels)) == 3, 'Drop cap or version changes did not affect actual pixels'
        monitor_renders = []
        for scene in listed['scenes']:
            paths = []
            for width, height in ((1920,1200),(3840,2400),(1920,1080),(3840,2160)):
                args = ('--render','--scene',scene['id'],'--quote','custom-native-cap',
                        '--target-size',f'{width}x{height}')
                path = Path(run(*args).stdout.strip()); paths.append(path)
                assert Path(run(*args).stdout.strip()) == path, 'Target cache identity is not deterministic'
                with Image.open(path) as image:
                    assert image.size == (width,height)
                clean = Path(run('--render','--scene',scene['id'],'--quote','none',
                                 '--target-size',f'{width}x{height}').stdout.strip())
                assert clean.read_bytes() == (theme/scene['file']).read_bytes()
                monitor_renders.append({'scene':scene['id'],'size':[width,height]})
            assert len(set(paths)) == 4, 'Target dimensions missing from cache key'
            default = Path(run('--render','--scene',scene['id'],'--quote','custom-native-cap').stdout.strip())
            assert default == paths[-1], 'Explicit source size and default must share a cache key'
        for size in ('0x1200','-1x1200','1920X1200','1920x','1920x1200junk','16385x1200'):
            run('--render','--target-size',size,success=False)
        run('--status','--target-size','1920x1200',success=False)
        run('--target-size','1920x1200',success=False)
        run('--render','--scene','clouds','--quote','Romans 15:13',success=False)
        run('--render','--scene','not-a-scene','--quote','none',success=False)
        run('--render','--scene','clouds','--quote','not-a-quote',success=False)
        assert original == {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in source_images}
        deps = subprocess.run(['ldd',str(binary)],capture_output=True,text=True,timeout=10)
        assert deps.returncode == 0, deps.stderr
        assert 'not found' not in deps.stdout
        assert not any(word in deps.stdout.lower() for word in ('libpython','libtk8','libtk9'))
        return {'scene_count':len(listed['scenes']),'quote_render_count':len(renders),
                'image_only_byte_equality':True,'legacy_state_readonly_compatible':True,
                'monitor_renders':monitor_renders,'target_size_refusals':True,
                'hidden_and_unknown_refused':True,'zero_backend_calls':True,
                'source_images_unchanged':True,'no_python_or_tk_link_dependency':True,'renders':renders}

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary',type=Path,required=True)
    parser.add_argument('--theme',type=Path,default=Path(__file__).resolve().parents[2])
    args = parser.parse_args()
    print(json.dumps(qualify(args.binary.resolve(strict=True),args.theme.resolve(strict=True)),indent=2))
