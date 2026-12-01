#!/usr/bin/env python3
"""Build and run the existing game-backed input regressions without windows or sound."""
import argparse
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, required=True, help='Complete external MCG data root')
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'out/host-input')
    parser.add_argument('--cmake', default='cmake')
    parser.add_argument('--jobs', type=int, default=4)
    args = parser.parse_args()
    game, build = args.game.resolve(), args.build_dir.resolve()
    if not game.is_dir():
        parser.error('Game directory does not exist')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
    subprocess.run([args.cmake, '-S', str(ROOT / 'src/android'), '-B', str(build), '-G', 'Ninja',
                    '-DCMAKE_BUILD_TYPE=Release'], env=env, check=True)
    subprocess.run([args.cmake, '--build', str(build), '--target', 'menu_smoke', 'battlefield_input_test',
                    '--parallel', str(args.jobs)], env=env, check=True)
    subprocess.run([str(build / 'menu_smoke'), '--game', str(game), '--screenshot', str(build / 'menu.png')],
                   env=env, check=True)
    subprocess.run([str(build / 'battlefield_input_test'), '--game', str(game)], env=env, check=True)


if __name__ == '__main__':
    main()
