#!/usr/bin/env python3
"""Verify a Windows distribution, sidecars, file hashes and resource exclusion."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile


def verify(archive):
    checksum = hashlib.sha256(archive.read_bytes()).hexdigest()
    expected = archive.with_suffix('.zip.sha256').read_text(encoding='ascii').strip()
    if expected != f'{checksum}  {archive.name}':
        raise ValueError('Archive checksum sidecar mismatch')
    sidecar = json.loads(archive.with_suffix('.json').read_text(encoding='utf-8'))
    if sidecar.pop('sha256') != checksum:
        raise ValueError('Metadata archive checksum mismatch')
    allowed = {'MCLauncher.exe', 'MCRedux.exe', 'SDL3.dll', '使用说明.txt', 'build-info.json',
               'licenses/SDL.txt', 'licenses/miniz.txt', 'licenses/json.txt',
               'licenses/PicoSHA2.txt', 'licenses/mimalloc.txt', 'licenses/Redux.txt'}
    with zipfile.ZipFile(archive) as package:
        names = package.namelist()
        if len(names) != len(set(names)) or set(names) != allowed:
            raise ValueError('Distribution contains missing, duplicate or unexpected files')
        metadata = json.loads(package.read('build-info.json'))
        if metadata != sidecar:
            raise ValueError('Embedded metadata and sidecar differ')
        if set(metadata['files']) != allowed - {'build-info.json'}:
            raise ValueError('Incomplete file hash manifest')
        for name, digest in metadata['files'].items():
            if hashlib.sha256(package.read(name)).hexdigest() != digest:
                raise ValueError(f'File checksum mismatch: {name}')
        if metadata['platform'] != 'windows' or metadata['architecture'] != 'x64':
            raise ValueError('Unexpected platform or architecture')
    print(f'PASS: {archive.name}: exact file list, SHA-256 and metadata; no game/localization data')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path, nargs='+')
    for item in parser.parse_args().archive:
        verify(item)
