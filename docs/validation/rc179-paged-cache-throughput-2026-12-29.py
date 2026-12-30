"""Linux, Python 3.10+. First profile RC178 with one binary. Supply two for AB/BA."""
from pathlib import Path
import hashlib
import json
import math
import os
import resource
import statistics
import struct
import subprocess
import sys
import tempfile

assert __debug__ and len(sys.argv) in (2, 3)
programs = [str(Path(x).resolve(strict=True)) for x in sys.argv[1:]]
sha = lambda data: hashlib.sha256(data).hexdigest()


def generate(path, kind, short=False):
    n = 24581 if kind == 'spill' else 131101
    head = f"""ply
format binary_little_endian 1.0
comment unit m
element vertex {n}
property float x
property float y
property float z
property uchar red
property uchar green
property uchar blue
property uchar gsw_point_intensity_code
property ushort intensity
end_header
"""
    row = struct.Struct('<fffBBBBH')
    with path.open('xb') as f:
        f.write(head.encode())
        for i in range(n):
            x, y, z = i / 1024, (i % 211 - 105) / 16, (i % 113 - 56) / 8
            if kind == 'sparse' and i % 31 and i != n - 1:
                x = math.nan
            if kind == 'spill':
                x, y, z = (0 if i < 8192 else 8 if i < 24579 else 4), 0, 0
            f.write(row.pack(x, y, z, i & 255, (i >> 8) & 255, i >> 16, i % 256, i % 65536))
        if short:
            f.truncate(f.tell() - 1)
    os.utime(path, ns=(1700000000000000000,) * 2)
    return n


def limit():
    for name, value in [(resource.RLIMIT_AS, 512 << 20), (resource.RLIMIT_FSIZE, 32 << 20),
                        (resource.RLIMIT_CPU, 12), (resource.RLIMIT_CORE, 0)]:
        resource.setrlimit(name, (value, value))


def launch(prog, path, kind, mode):
    proc = subprocess.run([programs[prog], kind, mode], cwd=path.parent,
                          capture_output=True, timeout=20, preexec_fn=limit)
    assert proc.returncode == 0, (prog, kind, mode, proc.returncode, proc.stderr.decode()[-500:])
    return json.loads(proc.stdout)


def inspect(cache, path, n, result, masked):
    digest = ''
    if masked:
        bits = bytearray((n + 7) // 8)
        for i in range(0, n, 23):
            bits[i // 8] |= 1 << (i % 8)
        digest = sha(bits)
    key = sha(os.fsencode(path) + (b'\0' + digest.encode() if masked else b''))[:20]
    index = cache / (key + '.json')
    info = json.loads(index.read_bytes())
    size = path.stat().st_size
    assert info['sourcePath'] == str(path) and info['sourceSize'] == size
    assert info['sourceModifiedMilliseconds'] == 1700000000000 and info['formatVersion'] == 3
    assert info['fullPointCount'] == result['full'] and info.get('deletionDigest', '') == digest
    data = info.pop('dataFile')
    assert data.startswith(f'{key}-v3-{size}-1700000000000-') and data.endswith('.bin')
    assert sorted(f.name for f in cache.iterdir()) == sorted([data, index.name])
    assert sha((cache / data).read_bytes()) == result['payload']
    return info


def snapshot(cache):
    return {f.name: sha(f.read_bytes()) for f in cache.iterdir()}


def run(kind, mode):
    with tempfile.TemporaryDirectory(prefix='rc179-') as folder:
        path = Path(folder).resolve() / 'scan.ply'
        n = generate(path, kind, mode == 'short')
        source = sha(path.read_bytes())
        cache = path.parent / '.gsw-cache'
        out = dict(rows=n, source=source, size=path.stat().st_size, samples=[])
        stages = list(range(len(programs)))
        if mode in ('ordinary', 'mask'):
            stages = [0, 1, 1, 0, 0, 1, 1, 0]
        reference = None
        for ix, prog in enumerate(stages):
            assert not cache.exists()
            result = launch(prog, path, kind, mode)
            if mode == 'short':
                assert not cache.exists() or not list(cache.iterdir())
                key = result
            else:
                info = inspect(cache, path, n, result, mode == 'mask')
                key = (info, result['payload'], result.get('profile', {}).get('polls'))
                if mode == 'profile' and kind == 'dense':
                    frozen = snapshot(cache)
                    cancelled = launch(prog, path, kind, 'cancel')
                    assert cancelled['error'] == 'point_cache_refresh_cancelled'
                    assert frozen == snapshot(cache)
                    key += (cancelled,)
                    result['cancel'] = cancelled
                out.update({k: result.pop(k) for k in ('nodes', 'leaves', 'full', 'payload')})
                info['sourcePath'] = '<fixture>'
                out['indexWithoutPathOrDataFile'] = sha(json.dumps(info, sort_keys=True).encode())
            assert sha(path.read_bytes()) == source
            if reference is None:
                reference = key
            assert key == reference, (kind, mode, prog, ix)
            if cache.exists():
                with tempfile.TemporaryDirectory(dir=folder) as tmp:
                    cache.rename(Path(tmp) / 'completed')
            out['samples'].append(dict(prog=prog, **result))
        if mode in ('ordinary', 'mask'):
            out['medians'] = [{k: statistics.median(row[k] for row in out['samples'] if row['prog'] == p)
                               for k in ('wallMs', 'cpuMs', 'hitMs', 'peakKiB')} for p in (0, 1)]
        return out


results = {}
for kind in ('dense', 'sparse', 'spill'):
    results[kind + '-profile'] = run(kind, 'profile')
if len(programs) == 2:
    results['spill-short'] = run('spill', 'short')
    for kind, mode in [('dense', 'ordinary'), ('sparse', 'ordinary'), ('sparse', 'mask')]:
        results[kind + '-' + mode] = run(kind, mode)
print(json.dumps(results, indent=2))
