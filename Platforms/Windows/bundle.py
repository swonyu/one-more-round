"""Package the x64 companion. Includes only the player and the player-facing documentation."""
import argparse
import hashlib
from io import BytesIO
from pathlib import Path
import struct
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parent
PROJECT = ROOT.parents[1]
APP = 'One More Round.exe'
PREFIX = 'One More Round/'


def digest_stream(stream, output=None):
    value = hashlib.sha256()
    size = 0
    for block in iter(lambda: stream.read(512 * 1024), b''):
        value.update(block)
        size += len(block)
        if output is not None:
            output.write(block)
    if not size:
        raise ValueError('Empty distribution file')
    return value.hexdigest()


def package(folder, destination):
    with (folder / APP).open('rb') as exe:
        header = exe.read(64)
        if len(header) != 64 or not header.startswith(b'MZ'):
            raise ValueError('Expected a Windows executable')
        exe.seek(struct.unpack_from('<I', header, 60)[0])
        if exe.read(6) != b'PE\x00\x00\x64\x86':
            raise ValueError('Expected a 64-bit Windows player')
    if (folder / 'SDL3.dll').read_bytes() != (ROOT / 'ThirdParty/SDL3/SDL3.dll').read_bytes():
        raise ValueError('Gamepad runtime mismatch')
    if (folder / 'SDL3-LICENSE.txt').read_bytes() != (ROOT / 'ThirdParty/SDL3/LICENSE.txt').read_bytes():
        raise ValueError('Gamepad runtime license mismatch')
    instructions = (ROOT / 'README.md').read_text(encoding='utf-8').split('## Rebuild')[0].strip()
    credits = (PROJECT / 'CREDITS.md').read_text(encoding='utf-8')
    credits = credits.replace('Tools/Fonts/', 'Notices/').replace(
        'Platforms/Windows/ThirdParty/SDL3/LICENSE.txt', 'SDL3-LICENSE.txt').replace(
        'Platforms/Windows/ThirdParty/SDL3/SOURCE.md', 'Notices/SDL3-Source.md')
    files = {name: (folder / name) for name in (APP, 'SDL3.dll', 'SDL3-LICENSE.txt')}
    files.update({'Notices/SDL3-Source.md': ROOT / 'ThirdParty/SDL3/SOURCE.md',
                  'Read me.txt': (instructions+'\n').replace('**', '').replace('`','').replace('\n','\r\n').encode('utf-8-sig'),
                  'Credits.md': credits.encode('utf-8')})
    for name in ('barlow-OFL.txt', 'barlowcondensed-OFL.txt'):
        files['Notices/' + name] = PROJECT / 'Tools/Fonts' / name
    hashes = {}
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent) as t:
        scratch = Path(t) / 'check.zip'
        with zipfile.ZipFile(scratch, 'w', zipfile.ZIP_DEFLATED, compresslevel=3) as archive:
            for name, source in files.items():
                with source.open('rb') if isinstance(source, Path) else BytesIO(source) as inp:
                    with archive.open(PREFIX + name, 'w') as out:
                        hashes[name] = digest_stream(inp, out)
            manifest = ''.join(f'{value}  {name}\r\n' for name, value in sorted(hashes.items())).encode('utf-8')
            archive.writestr(PREFIX + 'SHA256SUMS.txt', manifest)
        with zipfile.ZipFile(scratch) as archive:
            if len(archive.namelist()) != len(files)+1:
                raise ValueError('Archive has extra or missing entries')
            if archive.read(PREFIX + 'SHA256SUMS.txt') != manifest:
                raise ValueError('Archive manifest mismatch')
            for name, digest in hashes.items():
                with archive.open(PREFIX + name) as content:
                    if digest_stream(content) != digest:
                        raise ValueError('Archive mismatch '+name)
        # Never clobber the last known good build.
        if destination.exists():
            raise FileExistsError(destination)
        scratch.rename(destination)
    print('Verified', len(hashes), 'payloads in', destination.name)
    print('Windows x64', hashes[APP])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('archive', type=Path)
    args = parser.parse_args()
    package(args.folder, args.archive)
