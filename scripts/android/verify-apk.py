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
        forbidden = {'.exe', '.fst', '.pak', '.pkk', '.mpk', '.smk', '.rar', '.sav', '.keystore', '.jks'}
        assert not [name for name in files if Path(name).suffix.lower() in forbidden]
        libraries = [name for name in files if name.startswith('lib/') and name.endswith('.so')]
        assert {Path(name).name for name in libraries} == {'libmain.so', 'libSDL3.so', 'libc++_shared.so'}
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
    print(json.dumps({'package':package, 'version':version, 'versionCode':int(code),
                      'bytes':args.apk.stat().st_size, 'sha256':hashlib.sha256(args.apk.read_bytes()).hexdigest(),
                      'nativeAbi':'arm64-v8a', 'gameDataIncluded':False}, indent=2))


if __name__ == '__main__':
    main()
