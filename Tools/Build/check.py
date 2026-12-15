"""Run One More Round's offline development checks on macOS.

    python3 Tools/Build/check.py
    python3 Tools/Build/check.py ScenePlayback Season
    python3 Tools/Build/check.py SavePolicy HarborAudio Record
    python3 Tools/Build/check.py Season -f EndingFixtures

Requires Python 3.9+ and clang++ with C++20 support. Set CXX to another
compiler path if needed. Record additionally needs ffmpeg with libx264 and
ffprobe. Each run builds serially in a new temporary directory, including
all test journals. No Unreal installation or player profile is used.

The optional -f directory must be new. It receives four complete synthetic
Season journals for the Finals scenario and a SHA256SUMS file. The default
run discards all temporary files.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib


SUITES = ('SavePolicy', 'HarborAudio', 'OpeningAudio', 'OpeningPose', 'ScenePlayback', 'HarborJourney', 'Fleet', 'Season', 'Sunday', 'Practice', 'Interruption', 'Record')
WARNINGS = ['-Wall', '-Wextra', '-Werror', '-Wshadow', '-fno-exceptions', '-fno-rtti']


def read_generation(path):
    # RoundSave.cpp protects the sequence and the entire game payload.
    data = path.read_bytes()
    if not 24 <= len(data) <= 4096:
        raise SystemExit(f'Unexpected journal size in {path.name}')
    magic, crc, sequence = struct.unpack_from('<4sIQ', data)
    if magic != b'OMR1' or not 0 < sequence <= 10**12 or crc != zlib.crc32(data[8:]):
        raise SystemExit(f'Invalid journal header or checksum in {path.name}')
    plain, sep, stored = data[16:].partition(b'#')
    if not sep or stored != f'{zlib.crc32(plain)}\n'.encode('ascii'):
        raise SystemExit(f'Invalid career checksum in {path.name}')
    return sequence, data, plain.split()


def export_finals(careers, destination):
    # Season earns the first four records with keyboard input. Purchase and
    # retry counts can change which of the two slots has the final receipt.
    files = {}
    for branch in range(4):
        a, b = (read_generation(careers / f'career-{branch}_{slot}.sav') for slot in 'AB')
        if a[0] == b[0]:
            raise SystemExit(f'Ambiguous generations for ending {branch}')
        _, data, fields = max(a, b)
        # OMR6 has 38 numeric fields. Check completion, rent and the sixth
        # result bit against the branch expected by RoundVisit.cpp.
        if (len(fields) != 39 or fields[0] != b'OMR6' or fields[13:16] != [b'1', b'1', b'6']
                or not fields[16].isdigit() or not fields[31].isdigit()
                or (int(fields[16]) >= 340) != bool(branch & 2)
                or bool(int(fields[31]) & 32) != bool(branch & 1)):
            raise SystemExit(f'Wrong completed record for ending {branch}')
        files[f'ReplayFinal{branch}.sav'] = data
    destination.mkdir(mode=0o700)
    with (destination / 'SHA256SUMS').open('x', encoding='ascii') as manifest:
        for name, data in files.items():
            path = destination / name
            with path.open('xb') as output:
                output.write(data)
            if path.read_bytes() != data:
                raise SystemExit(f'Export verification failed for {path}')
            manifest.write(f'{hashlib.sha256(data).hexdigest()}  {name}\n')
    print('Exported four completed test journals to', destination)


def check(project, suites, folder):
    tests = project / 'Tests'
    runtime = project / 'Content' / 'Runtime'
    source = project / 'Source' / 'Siraj'
    shared, private = source / 'Shared', source / 'Private'
    compiler = os.environ.get('CXX', 'clang++')
    if any(s != 'Record' for s in suites):
        compiler = shutil.which(compiler)
        if not compiler:
            raise SystemExit('Cannot find the C++ compiler. Install clang++ or set CXX to its path.')
        compiler = Path(compiler).absolute()
    if 'Record' in suites:
        for tool in ('ffmpeg', 'ffprobe'):
            if not shutil.which(tool):
                raise SystemExit(f'Record requires {tool} on PATH.')
    inputs = [tests / (s + ('.py' if s == 'Record' else '.cpp')) for s in suites]
    if {'ScenePlayback', 'Season', 'Sunday', 'Practice', 'Interruption'}.intersection(suites):
        inputs.append(runtime / 'Press.bin')
    if {'Season', 'Practice'}.intersection(suites):
        inputs.append(runtime / 'Motion.bin')
    if 'Record' in suites:
        inputs.append(project / 'Tools' / 'Build' / 'record.py')
    for path in inputs:
        if not path.is_file() or not path.stat().st_size:
            raise SystemExit(f'Missing or empty input at {path}')

    env = dict(os.environ, TMPDIR=str(folder), CLANG_MODULE_CACHE_PATH=str(folder / 'modules'))

    def run(*args):
        command = list(map(str, args))
        try:
            subprocess.run(command, cwd=folder, env=env, check=True)
        except subprocess.CalledProcessError as err:
            raise SystemExit(f'{suite} failed ({err.returncode})\n{shlex.join(command)}') from err

    flags = [compiler, *WARNINGS, '-I', shared]
    save = ['-DOMR_SAVE_STANDALONE', '-I', private, private / 'RoundSave.cpp']
    objects = []
    for suite in suites:
        print(f'\nRunning {suite}', flush=True)
        test = tests / (suite + '.cpp')
        binary = folder / suite
        if suite == 'Record':
            # Ignore PYTHONOPTIMIZE so that the stream checks keep their assertions.
            run(sys.executable, '-I', '-B', tests / 'Record.py')
        elif suite == 'SavePolicy':
            strip = '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections'
            run(*flags, '-std=c++20', '-ffunction-sections', *save, test,
                shared / 'RoundGame.cpp', strip, '-o', binary)
            run(binary, folder / 'journals')
        elif suite == 'HarborAudio':
            run(*flags, '-std=c++17', '-O2', '-Wpedantic', shared / 'Spatial.cpp', test, '-o', binary)
            run(binary)
        else:
            # Rebuild even when only a header or an included scene has changed.
            # Share these objects only within this invocation.
            if not objects:
                for path in sorted(shared.glob('*.cpp')):
                    obj = folder / (path.stem + '.o')
                    print('  Compiling', path.name, flush=True)
                    run(*flags, '-std=c++17', '-O2', '-Wno-unknown-pragmas', '-c', path, '-o', obj)
                    objects.append(obj)
            if suite == 'Season':
                run(*flags, '-std=c++17', '-O1', '-Wno-unknown-pragmas', *save, test,
                    *objects, '-o', binary)
                run(binary, runtime, folder / 'careers')
            elif suite == 'Interruption':
                # A mock replaces the Apple controller reader. No HID access.
                adapter = ['-I', private, private / 'RoundPad.cpp'] if sys.platform == 'darwin' else []
                run(*flags, '-std=c++17', *adapter, test, *objects, '-o', binary)
                run(binary, runtime / 'Press.bin')
            else:
                run(*flags, '-std=c++17', test, *objects, '-o', binary)
                data = {'Practice': runtime, 'ScenePlayback': runtime / 'Press.bin',
                        'Sunday': runtime / 'Press.bin'}
                run(binary, *([data[suite]] if suite in data else []))
        print(f'Passed {suite}', flush=True)


def main():
    cli = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_argument('-p', type=Path, default=Path(__file__).resolve().parents[2],
                     help='Project directory containing OneMoreRound.uproject')
    cli.add_argument('-f', type=Path, metavar='DIR',
                     help='Export synthetic Finals journals from Season to a new directory')
    cli.add_argument('tests', nargs='*', help='Defaults to all of ' + ', '.join(SUITES))
    args = cli.parse_args()
    project = args.p.expanduser().resolve()
    if not (project / 'OneMoreRound.uproject').is_file():
        cli.error(f'No OneMoreRound.uproject in {project}. Use -p to select the project.')
    suites = list(dict.fromkeys(args.tests or SUITES))
    for name in suites:
        if name not in SUITES:
            cli.error(f'Unknown check {name}. Choose from ' + ', '.join(SUITES))
    if args.f:
        args.f = args.f.expanduser().absolute()
        if 'Season' not in suites:
            cli.error('Fixture export requires Season.')
        if os.path.lexists(args.f) or not args.f.parent.is_dir():
            cli.error('Choose a new fixture directory with an existing parent.')
    try:
        with tempfile.TemporaryDirectory(prefix='round-check-') as directory:
            folder = Path(directory).resolve()
            check(project, suites, folder)
            if args.f:
                export_finals(folder / 'careers', args.f)
    except OSError as err:
        raise SystemExit(f'Could not run checks. {err}') from err
    print('\nPassed ' + ', '.join(suites))


if __name__ == '__main__':
    main()
