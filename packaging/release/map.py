"""Pack only the published game inputs. The program embeds the trusted manifest."""
import hashlib
import json
from pathlib import Path
import struct
import zlib
from concurrent.futures import ThreadPoolExecutor

ROOT = Path(__file__).resolve().parents[2]
FILES = {
    'geography': 'dem.dat cover.dat overview4.grid overview16.grid overview32.grid border.json outline.json regions.json stock.json README.md License-COPDEM-30.pdf',
    'transport': 'links.json structures_exact.json README.md',
    'government': 'areas.json README.md',
    'settlements': 'cities.json rural.json coverage.txt buildings.ndjson buildings.tsv streets.ndjson streets.tsv README.md',
    'settlements/extra/1814': 'buildings.ndjson buildings.tsv streets.ndjson streets.tsv',
}
CHUNK = 4 * 1024**2
def encode(data):
    return struct.pack('>I', len(data)) + zlib.compress(data, 6)

def main():
    out = ROOT/'dist'
    out.mkdir(exist_ok=True)
    pack = out/'Poland-2026.1.wmap'
    manifest = {'name':pack.name, 'files':[]}
    digest = hashlib.sha256()
    with pack.open('wb') as stream, ThreadPoolExecutor(max_workers=5) as pool:
        for folder,names in FILES.items():
            for name in names.split():
                path = ROOT/folder/name
                assert not path.is_symlink() and path.stat().st_size>0
                sha = hashlib.sha256()
                with path.open('rb') as f:
                    while True:
                        parts = []
                        for _ in range(10):
                            data = f.read(CHUNK)
                            if not data:break
                            sha.update(data)
                            parts.append(pool.submit(encode,data))
                        if not parts:break
                        for part in parts:
                            blob = part.result()
                            record = struct.pack('>I',len(blob)) + blob
                            digest.update(record)
                            stream.write(record)
                manifest['files'].append(dict(path=path.relative_to(ROOT).as_posix(),size=path.stat().st_size,sha256=sha.hexdigest()))
                print(name,stream.tell(),flush=True)
    manifest.update(sha256=digest.hexdigest(),bytes=pack.stat().st_size)
    (ROOT/'packaging/release/map.json').write_text(json.dumps(manifest,indent=2)+'\n')

if __name__=='__main__':main()
