"""Build the self-contained x64 Windows player with Python 3 and MinGW-w64."""
from pathlib import Path
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile


here = Path(__file__).resolve().parent
project = here.parents[1]
shared = project / 'Source' / 'Siraj' / 'Shared'
runtime = project / 'Content' / 'Runtime'
art = project / 'Tools' / 'Art'
output_name = 'One More Round.exe'
support = {
    'SDL3.dll': ('SDL3.dll', '6cffcf8abea2d0368ac7685e1e9bdf02a4f8d02bc33f623801f5898de70c9aa1'),
    'LICENSE.txt': ('SDL3-LICENSE.txt', '1c040b8271b37e5076359f8fd54240e371114112924d2df81ef87c7d6a1dfdfd'),
}


def run(*command):
    subprocess.run([str(arg) for arg in command], cwd=here, check=True)


def tool(key, suffix):
    for name in [os.getenv(key), 'x86_64-w64-mingw32-' + suffix, suffix]:
        if name and shutil.which(name):
            return shutil.which(name)
    raise SystemExit(f'Install a 64-bit MinGW-w64 toolchain or set {key}.')


def package(destination):
    compiler, windres = tool('CXX', 'g++'), tool('WINDRES', 'windres')
    target = subprocess.check_output([compiler, '-dumpmachine'], text=True).strip()
    if 'x86_64' not in target or 'mingw' not in target:
        raise SystemExit(f'Expected x64 MinGW-w64. Found {target}. Set CXX and WINDRES.')
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='round_', dir=destination) as scratch:
        build = Path(scratch)
        for src, (name, digest) in support.items():
            source = here / 'ThirdParty' / 'SDL3' / src
            shutil.copyfile(source, build / name)
            if hashlib.sha256((build / name).read_bytes()).hexdigest() != digest:
                raise ValueError(f'Unexpected SDL distribution file: {source}')
        # Use the same original material function as the Unreal content build.
        material = (art / 'Tideway.ush').read_text(encoding='utf8')
        frame = (here / 'Frame.hlsli').read_text(encoding='utf8')
        def shader(name):
            return (here / name).read_text(encoding='utf8').replace('/* FRAME */', frame)
        scene = shader('Venue.hlsl')
        (build / 'Post.hlsl').write_text(shader('Post.hlsl'), encoding='utf8')
        if scene.count('/* TIDEWAY_MATERIAL */') != 1:
            raise ValueError('The venue shader needs a Tideway material injection point.')
        (build / 'Venue.hlsl').write_text(
            scene.replace('/* TIDEWAY_MATERIAL */', material), encoding='utf8')
        assets = {
            'TYPE': runtime / 'Type.png', 'PHOTO': runtime / 'Daigo.png',
            'CAST': runtime / 'Team.png', 'PRESS': runtime / 'Press.bin',
            'MOTION': runtime / 'Motion.bin', 'SCENE': build / 'Venue.hlsl',
            'POST': build / 'Post.hlsl', 'UI': here / 'Print.hlsl'
        }
        for name in ['Faces', 'Pores', 'Finish', 'Relief']:
            assets[name.upper()] = art / 'Baked' / (name + '.png')
        trophy = runtime / 'Trophy.bin'
        if trophy.exists():
            assets['TROPHY'] = trophy
        # Quoted paths with forward slashes also handle spaces in a project name.
        def reference(file):
            if not file.is_file() or not file.stat().st_size:
                raise FileNotFoundError(file)
            return '"' + file.as_posix() + '"'

        resources = [
            '#include "Resources.h"',
            'ROUND_ICON ICON ' + reference(project / 'Build' / 'Windows' / 'Application.ico'),
            '1 24 ' + reference(here / 'OneMoreRound.manifest'),
            (here / 'Version.rc').read_text(encoding='utf8'),
        ]
        resources.extend(f'ROUND_{name} RCDATA {reference(path)}' for name, path in assets.items())
        (build / 'Resources.rc').write_text('\n'.join(resources) + '\n', encoding='utf8')
        print('Packing motion, art, type and shaders', flush=True)
        run(windres, '-I', here, '-J', 'rc', '-O', 'coff',
            '-i', build / 'Resources.rc', '-o', build / 'Resources.o')
        print('Compiling Windows player and shared game', flush=True)
        sources = sorted(shared.glob('*.cpp')) + sorted(here.glob('*.cpp'))
        run(compiler, '-std=c++17', '-O2', '-Wall', '-Wextra', '-Wpedantic',
            '-finput-charset=UTF-8', '-fexec-charset=UTF-8', '-ffunction-sections',
            '-fdata-sections', '-D_WIN32_WINNT=0x0A00', '-DUNICODE', '-D_UNICODE',
            '-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-DNDEBUG', '-I', shared,
            *(['-DROUND_HAS_TROPHY'] if trophy.exists() else []),
            *sources, build / 'Resources.o', '-municode', '-mwindows', '-static',
            '-Wl,--gc-sections,--no-insert-timestamp,--dynamicbase,--nxcompat,--high-entropy-va',
            '-s', '-ld3d11', '-ldxgi', '-ld3dcompiler_47', '-lwindowscodecs',
            '-lole32', '-luuid', '-lshell32', '-luser32', '-lgdi32',
            '-o', build / output_name)
        executable = destination / output_name
        for name, _ in support.values():
            (build / name).replace(destination / name)
        (build / output_name).replace(executable)
    digest = hashlib.sha256()
    with executable.open('rb') as binary:
        for block in iter(lambda: binary.read(1 << 20), b''):
            digest.update(block)
    print(executable)
    print('SHA256', digest.hexdigest())


if __name__ == '__main__':
    if len(sys.argv) > 2:
        raise SystemExit('Usage: python build.py [destination-directory]')
    package(Path(sys.argv[1]).resolve() if len(sys.argv) == 2 else here / 'Release')
