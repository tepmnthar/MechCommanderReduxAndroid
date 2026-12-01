#!/usr/bin/env python3
"""Check Android source contracts without a game installation or SDK."""
from pathlib import Path
import json
import re
import subprocess
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
ANDROID = ROOT / 'src/android'
RES = ANDROID / 'app/src/main/res'


def main():
    version = json.loads((ROOT / 'version.json').read_text())['version']
    assert re.fullmatch(r'\d+\.\d+\.\d+(?:-preview\.\d+)?', version), 'Invalid release version'
    entries = re.findall(r'^MC_TOUCH_ACTION\((\w+),\s*(\w+),\s*(\d+)\)$',
                         (ANDROID / 'TouchActions.def').read_text(), re.M)
    assert len(entries) == 21, 'Review protocol compatibility when adding actions'
    for column in range(3):
        assert len({entry[column] for entry in entries}) == len(entries), 'Duplicate input action'
    assert [int(entry[2]) for entry in entries] == list(range(21)), 'Wire IDs changed'

    strings = {}
    for path in RES.rglob('*.xml'):
        tree = ET.parse(path).getroot()
        if path.parent.name == 'values':
            for entry in tree.findall('string'):
                assert entry.get('name') not in strings, entry.get('name')
                strings[entry.get('name')] = ''.join(entry.itertext())
    commands = re.findall(r'\{"(battle_\w+)", Kind::', (ANDROID / 'BattlefieldCommands.cpp').read_text())
    assert len(commands) == len(set(commands)) == 49
    assert set(commands) <= strings.keys(), 'A native command has no English label'
    layout = json.loads((RES / 'raw/battlefield_layouts.json').read_text())
    for name, spec in layout['buttons'].items():
        if name.startswith('battle_'):
            assert name in commands, name
        for key in ('label', 'shortLabel'):
            if key in spec:
                assert spec[key] in strings, spec[key]
        if 'icon' in spec:
            assert (RES / 'drawable' / (spec['icon'] + '.xml')).is_file(), spec['icon']

    def check_references(value):
        if isinstance(value, dict):
            for key, item in value.items():
                if key == 'commands':
                    assert set(item) <= layout['buttons'].keys(), item
                check_references(item)
        elif isinstance(value, list):
            for item in value:
                check_references(item)
    check_references(layout)
    tracked = subprocess.check_output(['git', 'ls-files', '-z'], cwd=ROOT).decode().split('\0')
    forbidden = {'.fst', '.pak', '.pkk', '.sol', '.mpk', '.smk', '.sav', '.mcz4', '.rar', '.apk', '.aab', '.keystore', '.jks', '.p12', '.pfx'}
    for name in filter(None, tracked):
        assert Path(name).suffix.lower() not in forbidden, 'Local/game artifact tracked: ' + name
        assert Path(name).name.lower() not in {'mcx.exe', 'local.properties', 'keystore.properties'}, name
        assert not Path(name).match('release-signing*.json'), 'Private signing configuration tracked: ' + name
    for path in (ANDROID / 'app/src/main/java').rglob('*.java'):
        text = path.read_text()
        assert '/Users/' not in text and 'org.mechcommander.redux.test' not in text, path
    print(f'PASS: version {version}, 21 input IDs, 49 commands, layouts/resources and tracked-file exclusions')


if __name__ == '__main__':
    main()
