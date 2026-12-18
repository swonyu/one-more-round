"""Offline reader format, stereo and failure checks without starting Unreal."""
from pathlib import Path
import array
import math
import struct
import subprocess as sp
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'Tools' / 'Build'))
import record


def write_test_stream(path, mode):
    frames = 60 if mode == 'normal' else 2
    with open(path, 'wb', buffering=0) as f:
        for i in range(frames):
            f.write(struct.pack('<4I', 0x31524d4f, i if mode != 'sequence' else 6, 192, 108))
            if mode == 'sequence':
                return
            # Two distinct channels and a blue first half, red second half.
            f.write(array.array('h', (int(8192*math.sin(2*math.pi*t*hz/48000))
                       for t in range(i*800, (i+1)*800) for hz in (480,960))).tobytes())
            f.write(bytes((255,0,0,255) if i < 30 else (0,0,255,255))*192*108)
        if mode in ('normal', 'trailing'):
            f.write(struct.pack('<4I', 0x31444e45, frames, 0, 0))
            if mode == 'trailing':
                f.write(b'x')


def test():
    with tempfile.TemporaryDirectory() as trial:
        folder = Path(trial)
        movie, pipe = folder / 'review.mp4', folder / 'private.fifo'

        def export(mode):
            record.run(movie, [sys.executable, '-B', __file__, str(pipe), '-OMRCheck='+mode], pipe)

        for mode in ('missing', 'sequence', 'trailing'):
            try:
                export(mode)
                raise AssertionError('short stream published')
            except (EOFError, ValueError):
                assert not movie.exists() and not pipe.exists()

        pipe.write_bytes(b'existing')
        try:
            export('normal')
            raise AssertionError('replaced an existing pipe')
        except FileExistsError:
            assert pipe.read_bytes() == b'existing'
            pipe.unlink()
        export('normal')
        assert movie.exists() and not pipe.exists()
        cmd = ['ffmpeg', '-v', 'error', '-threads', '1', '-filter_threads','1', '-i', str(movie)]
        raw = sp.check_output(cmd+['-an','-f','rawvideo','-pix_fmt','rgb24','-'])
        assert len(raw) == 60*192*108*3
        assert raw[2] > 246 and raw[0] < 8 and raw[-3] > 246 and raw[-1] < 8
        data = array.array('h', sp.check_output(cmd+['-vn','-f','s16le','-']))
        assert len(data) >= 96000
        for ch, hz in enumerate((480, 960)):
            mono = data[ch:96000:2]
            crossings = sum(1 for i in range(1,len(mono)) if mono[i-1] <= 0 < mono[i])
            assert abs(crossings-hz) < 4, crossings
        print('Checked channel order, block boundaries, frame order and rejected incomplete streams')


if __name__ == '__main__':
    if len(sys.argv) > 2:
        write_test_stream(sys.argv[1], sys.argv[2].split('=')[1])
    else:
        test()
