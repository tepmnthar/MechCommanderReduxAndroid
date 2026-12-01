#!/usr/bin/env python3
"""ADB inspection and real touch injection for an explicitly selected test device.

Use a disposable, headless emulator with audio disabled. This tool never starts
an emulator or downloads game data. Run with --help for commands.
"""
import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]


class Device:
    def __init__(self, sdk, serial, package, output):
        self.sdk, self.package, self.output = Path(sdk).resolve(), package, Path(output).resolve()
        self.output.mkdir(parents=True, exist_ok=True)
        exe = 'adb.exe' if os.name == 'nt' else 'adb'
        self.adb = [str(self.sdk / 'platform-tools' / exe), '-s', serial]

    def run(self, *args):
        return subprocess.check_output(self.adb + [str(a) for a in args], timeout=120)

    def shell(self, *args):
        return self.run('shell', shlex.join(str(a) for a in args)).decode(errors='replace')

    def capture(self, name):
        target = self.output / (name + '.png')
        target.write_bytes(self.run('exec-out', 'screencap', '-p'))
        return target

    def ui(self):
        remote = '/data/local/tmp/mcg-port-ui.xml'
        self.shell('uiautomator', 'dump', remote)
        data = self.shell('cat', remote)
        (self.output / 'ui.xml').write_text(data)
        return ET.fromstring(data)

    @staticmethod
    def find(tree, label):
        return next((n for n in tree.iter('node') if label in (n.get('text'), n.get('content-desc'))
                     or n.get('resource-id', '').endswith('/' + label)), None)

    @staticmethod
    def bounds(node):
        return tuple(map(int, re.findall(r'\d+', node.get('bounds'))))

    def tap(self, x, y):
        self.shell('input', 'tap', int(x), int(y))

    def press(self, label):
        node = self.find(self.ui(), label)
        if node is None:
            raise ValueError('Control is not visible: ' + label)
        left, top, right, bottom = self.bounds(node)
        self.tap((left + right) // 2, (top + bottom) // 2)

    def activity(self, name, *extras):
        return self.shell('am', 'start', '-W', '-n', self.package + '/org.mechcommander.redux.' + name, *extras)

    def compile_probe(self):
        classes = self.output / 'probe-classes'
        classes.mkdir(exist_ok=True)
        android = self.sdk / 'platforms/android-36/android.jar'
        java_home = os.environ.get('JAVA_HOME')
        javac = str(Path(java_home) / 'bin' / ('javac.exe' if os.name == 'nt' else 'javac')) if java_home else 'javac'
        subprocess.run([javac, '-source', '8', '-target', '8', '-cp', str(android), '-d', str(classes),
                        str(ROOT / 'src/android/test/TouchGestureProbe.java')], check=True)
        d8 = self.sdk / 'build-tools/36.0.0' / ('d8.bat' if os.name == 'nt' else 'd8')
        jar = self.output / 'gestures.jar'
        subprocess.run([str(d8), '--lib', str(android), '--min-api', '26', '--output', str(jar),
                        *[str(p) for p in classes.glob('*.class')]], check=True)
        return self.run('push', jar, '/data/local/tmp/mcg-port-gestures.jar').decode()

    def gesture(self, *tokens):
        return self.shell('env', 'CLASSPATH=/data/local/tmp/mcg-port-gestures.jar', 'app_process',
                          '/system/bin', 'TouchGestureProbe', *tokens)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path, default=os.environ.get('ANDROID_HOME'))
    parser.add_argument('--serial', required=True)
    parser.add_argument('--package', default='org.mcg.redux.test')
    parser.add_argument('--output', type=Path, default=ROOT / 'out/device')
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('install').add_argument('apk', type=Path)
    commands.add_parser('capture').add_argument('name')
    commands.add_parser('press').add_argument('label')
    commands.add_parser('tap').add_argument('point', nargs=2, type=int)
    commands.add_parser('key').add_argument('keycode')
    commands.add_parser('gesture').add_argument('tokens', nargs='+')
    for name in ('settings', 'launch', 'ui', 'logs', 'compile-probe', 'stop'):
        commands.add_parser(name)
    args = parser.parse_args()
    if not args.sdk:
        parser.error('Set ANDROID_HOME or provide --sdk')
    device = Device(args.sdk, args.serial, args.package, args.output)
    if args.command == 'install': print(device.run('install', '-r', args.apk.resolve()).decode())
    elif args.command == 'capture': print(device.capture(args.name))
    elif args.command == 'press': device.press(args.label)
    elif args.command == 'tap': device.tap(*args.point)
    elif args.command == 'key': print(device.shell('input', 'keyevent', args.keycode))
    elif args.command == 'gesture': print(device.gesture(*args.tokens))
    elif args.command == 'compile-probe': print(device.compile_probe())
    elif args.command == 'settings': print(device.activity('PortSettingsActivity', '--ez', 'gameFiles', 'true'))
    elif args.command == 'launch': print(device.activity('PrepareActivity'))
    elif args.command == 'stop': print(device.shell('am', 'force-stop', args.package))
    elif args.command == 'ui':
        for node in device.ui().iter('node'):
            if node.get('text') or node.get('content-desc'):
                print({key: node.get(key) for key in ('text', 'content-desc', 'bounds', 'selected', 'checked')})
    elif args.command == 'logs':
        target = device.output / 'logcat.txt'
        target.write_bytes(device.run('logcat', '-d'))
        print(target)


if __name__ == '__main__':
    main()
