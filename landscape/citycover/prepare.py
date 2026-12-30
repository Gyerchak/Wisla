"""Resample ESA WorldCover overviews to the city windows in centres.json."""
import argparse
import base64
import hashlib
import io
import json
import threading
import time
import zlib
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
import requests
import tifffile

HERE = Path(__file__).resolve().parent
CENTRES = HERE.parent / 'centres.json'
SCRATCH = HERE.parents[1] / 'scratch/footprint-research'
OUT = HERE / 'centres.qz'
SAMPLE = 96
SOURCE = ('https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/map/'
          'ESA_WorldCover_10m_2021_v200_{}_Map.tif')
LIMIT = 320_000_000
# Two initial range probes. Allow 4 KiB per HTTP exchange beyond payload.
PROBES = 16384 + 32768 + 2 * 4096
LEDGER = SCRATCH / 'ranges.jsonl'
LOCAL = threading.local()
LOCK = threading.Lock()
HEADER = 32768


def spent():
    if not LEDGER.exists():
        return PROBES
    return PROBES + sum(json.loads(line)[2] + 4096 for line in LEDGER.read_text().splitlines())


RESERVED = spent()

def fetch(tag, offset, length):
    global RESERVED
    if not hasattr(LOCAL, 'client'):
        LOCAL.client = requests.Session()
    end = offset + length - 1
    for attempt in range(3):
        with LOCK:
            if RESERVED + length + 4096 > LIMIT:
                raise RuntimeError('Network cap reached')
            RESERVED += length + 4096
            with LEDGER.open('a') as f:
                print(json.dumps([tag, offset, length]), file=f)
        try:
            with LOCAL.client.get(SOURCE.format(tag), headers={
                    'Range': f'bytes={offset}-{end}', 'Accept-Encoding': 'identity'},
                    allow_redirects=False, stream=True, timeout=30) as resp:
                if resp.status_code == 404:
                    raise FileNotFoundError(tag)
                if (resp.status_code != 206 or int(resp.headers['Content-Length']) != length or
                        not resp.headers['Content-Range'].startswith(f'bytes {offset}-{end}/')):
                    raise ValueError(f'Unexpected range for {tag}: HTTP {resp.status_code}')
                data = resp.raw.read(length)
                if len(data) != length:
                    raise IOError('short range read')
                return data
        except (requests.RequestException, IOError) as exc:
            if isinstance(exc, FileNotFoundError) or attempt == 2:
                raise
            time.sleep(2**attempt)


def headers(tag):
    path = SCRATCH / (tag+'.json')
    if path.exists():
        return json.loads(path.read_text())
    result = {}
    with tifffile.TiffFile(io.BytesIO(fetch(tag, 0, HEADER))) as tif:
        for i, page in enumerate(tif.pages):
            if i not in (2, 3, 4, 5):
                continue
            if (page.compression != 8 or page.predictor != 1 or page.tilewidth != 1024 or
                    page.tilelength != 1024 or page.shape != (36000 >> i, 36000 >> i)):
                raise ValueError(f'Unexpected overview geometry in {tag}')
            result[str(1 << i)] = list(zip(page.dataoffsets, page.databytecounts))
    path.write_text(json.dumps(result))
    return result


def windows():
    result = defaultdict(list)
    rows = json.loads(CENTRES.read_text())
    fraction = (np.arange(SAMPLE) + .5) / SAMPLE
    for i, (_, west, north, width, height) in enumerate(rows):
        xs = west + width * fraction
        ys = north - height * fraction
        for lat in np.unique(np.floor(ys / 3).astype(int) * 3):
            for lon in np.unique(np.floor(xs / 3).astype(int) * 3):
                ref = (lon + 180) % 360 - 180
                tag = f'N{lat:02}'+('W' if ref < 0 else 'E')+f'{abs(ref):03}'
                result[tag].append((i, xs - lon, lat + 3 - ys))
    return rows, result


def blocks(group, factor):
    # Allocate one tile per unique source block, even for overlapping centres.
    result = defaultdict(list)
    scale = 12000 // factor
    ncols = (3 * scale + 1023) // 1024
    for i, x, y in group:
        px = np.floor(x * scale).astype(int)
        py = np.floor(y * scale).astype(int)
        for ty in np.unique(py // 1024):
            for tx in np.unique(px // 1024):
                if not (0 <= ty < ncols and 0 <= tx < ncols):
                    continue
                cols = np.flatnonzero((px // 1024 == tx) & (px < scale * 3))
                rows = np.flatnonzero((py // 1024 == ty) & (py < scale * 3))
                if rows.size and cols.size:
                    result[int(ty*ncols + tx)].append((i, rows, cols, py[rows] % 1024, px[cols] % 1024))
    return result


def plan(pool):
    rows, sources = windows()
    print(len(rows), 'windows from', len(sources), 'COGs', flush=True)
    metadata = dict(zip(sources, pool.map(headers, sources)))
    print('Header stage reserved', spent(), 'bytes', flush=True)
    for factor in (4, 8, 16, 32):
        groups = {tag: blocks(group, factor) for tag,group in sources.items()}
        sizes = [metadata[tag][str(factor)][i][1] for tag, group in groups.items() for i in group]
        print('Factor', factor, 'blocks', len(sizes), 'payload', sum(sizes), 'projected',
              spent()+sum(sizes)+4096*len(sizes), flush=True)


FACTOR = 8


def samples(task):
    tag, group = task
    plan = blocks(group, FACTOR)
    positions = headers(tag)[str(FACTOR)]
    # Retain only selected pixels in scratch so an interrupted run can resume.
    key = hashlib.sha256(CENTRES.read_bytes()).hexdigest()[:16]
    cache = SCRATCH / f'{tag}-{FACTOR}-{SAMPLE}-{key}.json'
    if not cache.exists():
        output = []
        for number, pieces in plan.items():
            offset, length = positions[number]
            decoded = zlib.decompress(fetch(tag, offset, length))
            pixels = np.frombuffer(decoded, dtype='u1').reshape(1024, 1024)
            for _, _, _, sy, sx in pieces:
                output.append(pixels[np.ix_(sy, sx)].tobytes())
        packed = zlib.compress(b''.join(output))
        cache.write_text(json.dumps(base64.b64encode(packed).decode('ascii')))
    pixels = zlib.decompress(base64.b64decode(json.loads(cache.read_text())))
    return plan, np.frombuffer(pixels, dtype='u1'), sum(positions[n][1] for n in plan)


def build(pool):
    rows, sources = windows()
    result = np.full((len(rows), SAMPLE, SAMPLE), 255, dtype='u1')
    blocks_read = payload = 0
    for done, (plan, pixels, size) in enumerate(pool.map(samples, sources.items()), 1):
        offset = 0
        for parts in plan.values():
            for i, y, x, _, _ in parts:
                n = len(y) * len(x)
                result[i][np.ix_(y, x)] = pixels[offset:offset+n].reshape(len(y),len(x))
                offset += n
        if offset != len(pixels):
            raise ValueError('Inconsistent overview sample cache')
        payload += size
        blocks_read += len(plan)
        if done % 50 == 0:
            print(done, 'COGs, reserved', RESERVED, 'bytes', flush=True)
    values, counts = np.unique(result, return_counts=True)
    if not set(values) <= {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 95, 100}:
        raise ValueError(f'Unexpected WorldCover class: {values}')
    if not np.all(np.any(result != 0,axis=(1,2))):
        raise ValueError('Entire window missing')
    data = result.tobytes()
    compressed = len(data).to_bytes(4, 'big') + zlib.compress(data, 9)
    OUT.write_bytes(compressed)
    info = {
        'dataset': 'ESA WorldCover 2021 v200',
        'source': SOURCE,
        'source_cogs': len(sources),
        'overview_factor': FACTOR,
        'source_blocks': blocks_read,
        'block_bytes': payload,
        'centres_sha256': hashlib.sha256(CENTRES.read_bytes()).hexdigest(),
        'shape': list(result.shape),
        'classes': {int(k):int(n) for k,n in zip(values,counts)},
        'raw_bytes': len(data),
        'raw_sha256': hashlib.sha256(data).hexdigest(),
        'file': OUT.name,
        'bytes': len(compressed),
        'sha256': hashlib.sha256(compressed).hexdigest()
    }
    (HERE/'metadata.json').write_text(json.dumps(info,indent=2)+'\n')
    print(info, 'Total reserved', RESERVED, flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plan',action='store_true',help='Only read headers and estimate transfer sizes')
    args = parser.parse_args()
    SCRATCH.mkdir(parents=True,exist_ok=True)
    with ThreadPoolExecutor(max_workers=6) as pool:
        if args.plan:
            plan(pool)
        else:
            build(pool)
