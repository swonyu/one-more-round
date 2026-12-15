"""Combine an Unreal development viewport and the game's stereo mixer on macOS.

Run from the project folder with ffmpeg and ffprobe on PATH. Supply an editor
-game command with one development scenario after the separator. Example

  python3 Tools/Build/record.py Title.mp4 -- /path/to/UnrealEditor \
      "$PWD/OneMoreRound.uproject" -game -OMRCheck=Title -windowed -ResX=1600 -ResY=900 \
      -NoSound -RenderOffscreen -NoSplash -unattended

Only game pixels and the game audio stream travel through the pipe.
"""
import argparse
import contextlib
import json
import os
from pathlib import Path
import select
import shutil
import struct
import subprocess as sp
import tempfile
import time

PIPE = Path(__file__).resolve().parents[2] / 'Saved' / 'RoundReview' / 'Viewport.fifo'
FRAME = struct.Struct('<4I')
FPS = 60
AUDIO = 48000 // FPS * 4


def read_bytes(stream, count, timeout=90):
    # The pipe remains nonblocking. A hung writer can never hold an
    # unfinished frame open indefinitely.
    if not select.select([stream], [], [], timeout)[0]:
        raise TimeoutError('The game paused the review stream for too long')
    return os.read(stream, count)


def reap(proc, grace):
    try:
        return proc.wait(timeout=grace)
    except sp.TimeoutExpired:
        proc.terminate()
    try:
        return proc.wait(timeout=12)
    except sp.TimeoutExpired:
        proc.kill()
        return proc.wait(timeout=10)


def exact(stream, count):
    pieces = bytearray()
    while len(pieces) < count:
        packet = read_bytes(stream, min(65536, count - len(pieces)))
        if not packet:
            raise EOFError('Review ended during a frame')
        pieces.extend(packet)
    return pieces


@contextlib.contextmanager
def open_pipe(path):
    path.parent.mkdir(parents=True, exist_ok=True)
    os.mkfifo(path, 0o600)
    created = path.lstat()
    try:
        reader = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW)
        try:
            yield reader
        finally:
            os.close(reader)
    finally:
        if path.exists() and os.path.samestat(path.lstat(), created):
            path.unlink()


def encode(video, width, height):
    return sp.Popen([
        'ffmpeg', '-nostdin', '-loglevel', 'error', '-threads', '1', '-filter_threads', '1',
        '-f', 'rawvideo', '-pixel_format', 'bgra', '-video_size', f'{width}x{height}',
        '-framerate', str(FPS), '-i', 'pipe:0', '-vf', 'scale=out_color_matrix=bt709',
        '-c:v', 'libx264', '-preset', 'veryfast', '-threads:v', '1', '-crf', '16',
        '-pix_fmt', 'yuv420p', '-color_primaries', 'bt709', '-color_trc', 'bt709',
        '-colorspace', 'bt709', str(video)
    ], stdin=sp.PIPE, bufsize=0)


def send_video(encoder, frame):
    data = memoryview(frame)
    pipe = encoder.stdin.fileno()
    while data:
        if not select.select([], [pipe], [], 30)[1]:
            raise TimeoutError('Video encoder stalled')
        try:
            amount = os.write(pipe, data[:65536])
        except BlockingIOError:
            continue
        if not amount:
            raise BrokenPipeError('Encoder stopped accepting frames')
        data = data[amount:]


def pump(reader, child, video, pcm):
    deadline = time.monotonic() + 600
    while True:
        try:
            first = os.read(reader, 1)
        except BlockingIOError:
            first = b''
        if first:
            break
        if child.poll() is not None or time.monotonic() > deadline:
            raise RuntimeError('No captured frames arrived')
        time.sleep(.1)
    n = 0
    size = None
    ended = False
    encoder = None
    try:
        while first:
            tag, seq, width, height = FRAME.unpack(first + exact(reader, FRAME.size - 1))
            if (tag, seq, width, height) == (0x31444e45, n, 0, 0):
                ended = n > 0 and not read_bytes(reader, 1)
                break
            if tag != 0x31524d4f or seq != n:
                raise ValueError(f'Out of order frame at {n}')
            if width % 2 or height % 2 or not (2 <= width <= 4096 and 2 <= height <= 2304):
                raise ValueError(f'Use an even viewport size, got {width} x {height}')
            if not size:
                size = width, height
                encoder = encode(video, width, height)
                os.set_blocking(encoder.stdin.fileno(), False)
            if size != (width, height):
                raise ValueError('The viewport changed during capture')
            pcm.write(exact(reader, AUDIO))
            send_video(encoder, exact(reader, width * height * 4))
            n += 1
            if n % 300 == 0:
                print('Review frames', n, flush=True)
            first = read_bytes(reader, 1)
    finally:
        if encoder:
            try:
                encoder.stdin.close()
            finally:
                status = reap(encoder, 120)
                if status:
                    raise RuntimeError(f'Video encoder exited with {status}')
    if not ended:
        raise EOFError('The review was interrupted before the end of the scenario')
    return n


def finish(root, target, n):
    mux = root / 'master.mp4'
    sp.run([
        'ffmpeg', '-nostdin', '-loglevel', 'error', '-i', str(root / 'frames.mp4'),
        '-f', 's16le', '-ac', '2', '-ar', '48000', '-i', str(root / 'sound.pcm'),
        '-map', '0:v:0', '-map', '1:a:0', '-c:v', 'copy', '-c:a', 'aac',
        '-b:a', '224k', '-movflags', '+faststart', str(mux)
    ], check=True, timeout=240)
    data = json.loads(sp.check_output([
        'ffprobe', '-v', 'error', '-show_streams', '-of', 'json', str(mux)
    ], timeout=45))['streams']
    video, audio = data
    if (video['codec_type'] != 'video' or int(video['nb_frames']) != n or
            abs(float(video['duration']) - n / FPS) > .002 or
            audio['codec_type'] != 'audio' or int(audio['sample_rate']) != 48000 or
            int(audio['channels']) != 2 or abs(float(audio['duration']) - n / FPS) > .025):
        raise RuntimeError('Review length or format check failed')
    os.link(mux, target)
    print('Review verified', n, 'frames', video['width'], video['height'], 'stereo 48 kHz')


def run(output, command, pipe=PIPE):
    if not command or not any(a.startswith('-OMRCheck=') for a in command):
        raise ValueError('Supply a development scenario with -OMRCheck')
    if output.exists() or output.suffix.lower() != '.mp4':
        raise ValueError('Choose a new .mp4 output path')
    for item in ('ffmpeg', 'ffprobe'):
        if not shutil.which(item):
            raise FileNotFoundError(item)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as folder:
        root = Path(folder)
        proc = None
        try:
            with open_pipe(pipe) as reader, (root / 'sound.pcm').open('xb') as pcm:
                proc = sp.Popen([*command, '-OMRTape'])
                count = pump(reader, proc, root / 'frames.mp4', pcm)
        except BaseException:
            # Closing the reader lets Unreal bail out on its next write.
            if proc:
                reap(proc, 60)
            raise
        status = reap(proc, 120)
        if status:
            raise RuntimeError(f'Unreal review exited with {status}')
        finish(root, output, count)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('output', type=Path)
    cli.add_argument('command', nargs=argparse.REMAINDER)
    args = cli.parse_args()
    run(args.output, args.command)
