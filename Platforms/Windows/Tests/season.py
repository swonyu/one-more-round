"""Run the eight offline campaigns on Windows. Pass a new .exe path to build only."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile


here = Path(__file__).resolve().parent
windows = here.parent
shared = windows.parents[1] / 'Source' / 'Siraj' / 'Shared'


def compile_check(output, platform, game, units):
    compiler = os.getenv('CXX') or shutil.which('x86_64-w64-mingw32-g++') or 'g++'
    target = subprocess.check_output([compiler, '-dumpmachine'], text=True).strip()
    if 'x86_64' not in target or 'mingw' not in target:
        raise SystemExit(f'Expected x64 MinGW-w64. Found {target}. Set CXX.')
    if output.exists():
        raise SystemExit(f'Choose a fresh executable path. {output} already exists.')
    subprocess.run([
        compiler, '-std=c++17', '-O1', '-Wall', '-Wextra', '-Wpedantic',
        '-D_WIN32_WINNT=0x0A00', '-DUNICODE', '-D_UNICODE', '-DNOMINMAX',
        '-DWIN32_LEAN_AND_MEAN', '-I', game, '-I', platform, '-static',
        here / 'SeasonCheck.cpp', *units, '-lole32', '-lshell32', '-luuid', '-o', output,
    ], check=True)


def main():
    units = sorted(shared.glob('*.cpp')) + [windows / 'Journal.cpp', windows / 'Input.cpp']
    if len(sys.argv) == 2 and Path(sys.argv[1]).suffix.lower() == '.exe':
        compile_check(Path(sys.argv[1]).resolve(), windows, shared, units)
        return 0
    if len(sys.argv) != 1 or os.name != 'nt':
        raise SystemExit('Run on Windows or pass a new .exe path to cross-compile.')
    scratch = Path(tempfile.mkdtemp(prefix='OneMoreRoundSeasonBuild-'))
    executable = scratch / 'SeasonCheck.exe'
    try:
        compile_check(executable, windows, shared, units)
        return subprocess.run([executable], cwd=scratch).returncode
    finally:
        if executable.is_file():
            executable.unlink()
        scratch.rmdir()  # Never recursively delete unexpected files.


if __name__ == '__main__':
    sys.exit(main())
