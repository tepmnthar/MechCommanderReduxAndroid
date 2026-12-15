#!/usr/bin/env python3
"""Inspect a built APK without installing it or needing game files."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('apk', type=Path)
    parser.add_argument('--sdk', type=Path, default=os.environ.get('ANDROID_HOME'))
    parser.add_argument('--distribution', action='store_true', help='Also verify the generated filename, sidecars and signing state')
    args = parser.parse_args()
    if not args.sdk:
        parser.error('Set ANDROID_HOME or provide --sdk')
    version = json.loads((ROOT / 'version.json').read_text())['version']
    code = re.search(r'^mcgVersionCode=(\d+)$', (ROOT / 'src/android/gradle.properties').read_text(), re.M)[1]
    aapt = args.sdk / 'build-tools/36.0.0' / ('aapt2.exe' if os.name == 'nt' else 'aapt2')
    badging = subprocess.check_output([str(aapt), 'dump', 'badging', str(args.apk)]).decode()
    assert f"versionName='{version}'" in badging and f"versionCode='{code}'" in badging
    package = re.search(r"package: name='([^']+)'", badging)[1]
    assert package in {'org.mcg.redux', 'org.mcg.redux.test'}, package
    assert "application-label:'Mech Commander: Gold'" in badging
    with zipfile.ZipFile(args.apk) as archive:
        files = archive.namelist()
        forbidden = {'.exe', '.fst', '.pak', '.pkk', '.sol', '.mpk', '.smk', '.rar', '.sav', '.mcz4', '.keystore', '.jks', '.p12', '.pfx'}
        assert not [name for name in files if Path(name).suffix.lower() in forbidden]
        libraries = [name for name in files if name.startswith('lib/') and name.endswith('.so')]
        assert {Path(name).name for name in libraries} == {'libmain.so', 'libSDL3.so', 'libc++_shared.so', 'libmcg_localization_jni.so'}
        for name in libraries:
            data = archive.read(name)
            assert name.startswith('lib/arm64-v8a/') and data[:4] == b'\x7fELF' and data[4:6] == b'\x02\x01'
            assert struct.unpack_from('<H', data, 18)[0] == 183, name
        # Release resource optimization can shorten the ZIP member name.
        resources = subprocess.check_output([str(aapt), 'dump', 'resources', str(args.apk)]).decode()
        shortcut = re.search(r'xml/shortcuts\b[^\n]*\n\s*\([^\n]*\) \(file\) ([^\s]+)', resources)
        assert shortcut and shortcut[1] in files, 'Shortcut XML resource is missing'
        shortcut_xml = subprocess.check_output(
            [str(aapt), 'dump', 'xmltree', '--file', shortcut[1], str(args.apk)]).decode()
        target = re.search(r'android:targetPackage[^\n]*="([^"]+)"', shortcut_xml)
        assert target and target[1] == package, 'Shortcut must target the literal application ID'
    result = {'package':package, 'version':version, 'versionCode':int(code),
              'bytes':args.apk.stat().st_size, 'sha256':hashlib.sha256(args.apk.read_bytes()).hexdigest(),
              'nativeAbi':'arm64-v8a', 'gameDataIncluded':False}
    if args.distribution:
        metadata = json.loads(args.apk.with_suffix('.apk.json').read_text())
        for key in ('package', 'version', 'versionCode', 'bytes', 'sha256', 'nativeAbi'):
            assert metadata[key] == result[key], 'Distribution metadata mismatch: ' + key
        assert isinstance(metadata['signed'], bool)
        variant = 'debug' if 'application-debuggable' in badging else 'release'
        assert metadata['variant'] == variant
        assert package == ('org.mcg.redux.test' if variant == 'debug' else 'org.mcg.redux')
        properties = (ROOT / 'src/android/gradle.properties').read_text()
        prefix = re.search(r'^mcgArtifactName=(.+)$', properties, re.M)[1]
        suffix = '' if metadata['signed'] else '-unsigned'
        assert args.apk.name == f'{prefix}-arm64-{version}-{variant}{suffix}.apk', 'Distribution filename mismatch'
        assert args.apk.with_suffix('.apk.sha256').read_text() == f"{result['sha256']}  {args.apk.name}\n"
        signer = aapt.with_name('apksigner.bat' if os.name == 'nt' else 'apksigner')
        signature = subprocess.run([str(signer), 'verify', str(args.apk)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        assert (signature.returncode == 0) == metadata['signed'], 'APK signing state differs from the distribution name'
        if not metadata['signed']:
            assert b'DOES NOT VERIFY' in signature.stdout, 'Signature tool could not check the unsigned APK'
        elif variant == 'release':
            manifest = (args.apk.parent / 'recompa.json').read_bytes()
            assert manifest == (ROOT / 'recompa.json').read_bytes(), 'Stale Recompa manifest'
            if '-preview.' not in version:
                pattern = json.loads(manifest.decode('utf-8'))['asset_pattern']
                assert re.fullmatch(pattern, args.apk.name), 'Recompa cannot select this release APK'
        result.update(variant=variant, signed=metadata['signed'], distributionVerified=True)
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
