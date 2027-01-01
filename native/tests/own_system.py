"""Start each set of system checks with empty drives under build/native."""
import os
import struct
import subprocess
import tempfile
from pathlib import Path

import build
from beside import TIME_LIMIT


def run(program, name, wanted):
    with tempfile.TemporaryDirectory(dir=build.OUT) as folder:
        result = subprocess.run([program, folder], env=dict(os.environ, NATIVE_CASE=name), timeout=TIME_LIMIT, capture_output=True)
        if result.returncode or result.stdout != (name + '\n').encode():
            return f'exit {result.returncode}, {result.stderr[-300:].decode(errors="replace")}'
        for path, content in wanted.items():
            file = Path(folder, 'partition1', path)
            if not file.is_file() or file.stat().st_size != len(content) or file.read_bytes() != content:
                return f'{path} missing or wrong contents'
        if name == 'files':
            return utility_drives(Path(folder))
    return ''


def utility_drives(folder):
    """Z takes the last free partition and N the next one. Each format reserves the media and root entries."""
    disk = folder / 'partition0.bytes'
    if not disk.is_file() or disk.stat().st_size < 0x814:
        return 'missing cache partition entry'
    with disk.open('rb') as file:
        file.seek(0x808)
        if struct.unpack('<III', file.read(12)) != (0x12340064, 2, 1):
            return 'Z did not keep partition 5 for the title'
    for number in (4, 5):
        volume = folder / f'partition{number}.bytes'
        if not volume.is_file():
            return f'partition {number} missing'
        with volume.open('rb') as file:
            if file.read(4) != b'FATX':
                return f'partition {number} has no FATX header'
            file.seek(4096)
            if file.read(6) != bytes.fromhex('f8 ff ff ff 00 00'):
                return f'partition {number} has the wrong initial allocation entries'
    secondary = folder / 'partition4' / 'score.bin'
    if not secondary.is_file() or secondary.read_bytes() != b'second':
        return 'formatting Z changed N'
    return ''


def streams(program):
    """Binary updates preserve all other bytes. Text files have one CR per line."""
    return run(program, 'streams', {
        'TDATA/12340064/input.txt': b'42;bc\r\nX\x1aY',
        'TDATA/12340064/bytes.bin': (bytes(range(256)) * 32)[:-2] + b'end',
        'TDATA/12340064/lines.txt': b'line\r\n' * 1000 + b'last\r\n',
        'TDATA/12340064/length.bin': b'abcd',
        **{f'TDATA/12340064/part{i}': f'T:\\part{i}'.encode() for i in range(40)},
    })


def files(program):
    """T and U hold separate title directories. A save name is a base-65536 integer reduced modulo 2^48 - 59."""
    name = 'Room Ω'
    folder = int.from_bytes(name.encode('utf-16-be'), 'big') % ((1 << 48) - 59)
    save = f'UDATA/12340064/{folder:012X}'
    return run(program, 'files', {
        'TDATA/12340064/offset.bin': bytes(3) + b'tail',
        'TDATA/12340064/score.bin': b'01abc5',
        'TDATA/12340064/maps/one.map': b'home',
        f'{save}/hero.sav': b'hero',
        f'{save}/SaveMeta.xbx': f'\ufeffName={name}\r\nNoCopy=1\r\n'.encode('utf-16-le'),
    })


def heap(program):
    """Heap construction and destruction leave the kernel with its original allocation counts."""
    return run(program, 'heap', {})
