"""Install exactly one player-selected Polish county's local detail."""
import sys
sys.dont_write_bytecode = True

import argparse
from fcntl import flock, LOCK_EX, LOCK_NB
from contextlib import closing
from http.client import HTTPSConnection
import json
from pathlib import Path
import re
from tempfile import mkdtemp
from zipfile import ZipFile
from zlib import crc32

from counties import select

ROOT = Path(__file__).resolve().parent
LIMIT = 350_000_000
HOST = 'opendata.geoportal.gov.pl'
LAYERS = {'buildings':'OT_BUBD_A', 'streets':'OT_SKDR_L'}
FILES = [kind+suffix for kind in LAYERS for suffix in ('.ndjson','.tsv')]


def report(message):
    print(message, flush=True)


def directory(parent, name):
    path = parent / name
    if path.is_symlink():
        raise ValueError(f'Unexpected symlink at {path}')
    path.mkdir(exist_ok=True)
    return path


def download(code, cache):
    path = f'/bdot10k/schemat2021/GPKG/{code[:2]}/{code}_GPKG.zip'
    report(f'Downloading https://{HOST}{path}')
    with closing(HTTPSConnection(HOST, timeout=90)) as connection:
        connection.request('GET', path, headers={'User-Agent':'Wisla-CountyImporter/1'})
        with connection.getresponse() as response:
            if response.status != 200:
                raise RuntimeError(f'Geoportal returned HTTP {response.status} for {code}')
            length = int(response.getheader('Content-Length', '0'))
            if not 0 < length <= LIMIT:
                raise ValueError(f'Archive length missing or outside 350 MB cap ({length} bytes)')
            temp = cache/'download.partial'
            if temp.is_symlink():
                raise ValueError('Unsafe download cache')
            # A failed transfer can be retried from byte zero.
            with temp.open('wb') as stream:
                done = 0
                next_percent = 0
                while done < length:
                    block = response.read(min(128*1024,length-done))
                    if not block:
                        raise ValueError(f'Transfer stopped at {done} of {length} bytes')
                    stream.write(block)
                    done += len(block)
                    percent = done*100//length
                    if percent >= next_percent:
                        report(f'Download {percent}% of {length/1e6:.1f} MB')
                        next_percent = (percent//5+1)*5
            return temp


def extract(code, archive, cache):
    if archive.is_symlink() or not 0 < archive.stat().st_size <= LIMIT:
        raise ValueError('Archive outside 350 MB cap or invalid path')
    report('Checking ZIP integrity and layer names')
    with ZipFile(archive) as z:
        if len(z.filelist)>512 or sum(i.file_size for i in z.filelist)>2_000_000_000:
            raise ValueError('County archive expands beyond allowed size')
        layers = {}
        for kind,layer in LAYERS.items():
            pattern = rf'PL\.PZGiK\.[0-9]+\.BDOT10k\.{code}__{layer}\.gpkg'
            found = [i for i in z.filelist if re.fullmatch(pattern, i.filename)]
            if len(found)!=1 or not 0 < found[0].file_size <= 650_000_000:
                raise ValueError(f'Missing, duplicate or oversized {layer} in county {code}')
            layers[kind] = found[0]
        bad = z.testzip()
        if bad:
            raise ValueError(f'CRC failure for {bad}')
        paths = {}
        for kind,member in layers.items():
            # Never extract paths from the archive. Only two SQLite datasets
            # are copied, to fixed filenames within the private cache.
            dest = cache/(kind+'.gpkg')
            if dest.is_symlink():
                raise ValueError('Unsafe layer cache')
            with z.open(member) as src:
                header=src.read(72)
                if header[:16]!=b'SQLite format 3\0' or header[68:72] not in (b'GPKG',b'GP10',b'GP11'):
                    raise ValueError(f'Invalid GeoPackage header in {kind}')
                if dest.exists() and dest.stat().st_size==member.file_size:
                    actual = 0
                    with dest.open('rb') as local:
                        while block:=local.read(1024*1024):
                            actual = crc32(block,actual)
                    if actual==member.CRC:
                        paths[kind]=dest
                        continue
                with dest.open('wb') as dst:
                    dst.write(header)
                    while block:=src.read(1024*1024):
                        dst.write(block)
            paths[kind]=dest
    return paths


def install(code):
    if not re.fullmatch('[0-9]{4}', code):
        raise ValueError('Use a four-digit powiat TERYT code')
    allowed = {r['teryt'][:4] for file in ('cities.json','rural.json')
               for r in json.loads((ROOT/file).read_text())}
    if code not in allowed:
        raise ValueError(f'Unknown county {code}')
    if code in select([]):
        report(f'County {code} already included in base data')
        return
    extra=directory(ROOT, 'extra')
    target=extra/code
    if target.is_symlink():
        raise ValueError('Unsafe destination path')
    if target.exists():
        if all((target/f).is_file() and (target/f).stat().st_size>0 for f in FILES):
            report(f'County {code} already installed')
            return
        raise ValueError(f'Incomplete destination {target}')
    cache=directory(directory(directory(ROOT,'raw'),'optional'),code)
    # Holding a directory lock keeps retries from racing over the same archive.
    import os
    fd=os.open(cache,os.O_RDONLY | os.O_DIRECTORY)
    try:
        try:
            flock(fd,LOCK_EX | LOCK_NB)
        except BlockingIOError:
            raise RuntimeError(f'Another import of county {code} is active') from None
        if not target.exists():
            build(code,cache,target)
    finally:
        os.close(fd)


def build(code,cache,target):
    from buildings import convert
    from osgeo import gdal
    archive=cache/'archive.zip'
    package=archive if archive.exists() else download(code,cache)
    paths=extract(code,package,cache)
    if package!=archive:
        package.replace(archive)
    stage=Path(mkdtemp(prefix='publish-',dir=cache))
    for kind,path in paths.items():
        report(f'Indexing {kind} for {code}')
        db=gdal.OpenEx(str(path),gdal.OF_VECTOR | gdal.OF_READONLY,allowed_drivers=['GPKG'])
        if db is None or db.GetLayerCount()!=1 or db.GetLayer().GetName()!=LAYERS[kind]:
            raise ValueError(f'Unexpected GeoPackage for {kind}')
        layer=db.GetLayer()
        if layer.GetSpatialRef().GetAuthorityCode(None)!='2180':
            raise ValueError('County data must use EPSG:2180')
        layer.SetAttributeFilter(f"TERYT IS NULL OR TERYT <> '{code}'")
        if layer.GetNextFeature() is not None:
            raise ValueError(f'Unexpected county code in {kind}')
        layer=None
        db=None
        convert(path,code,kind,stage/kind)
    if not all((stage/f).stat().st_size>0 for f in FILES):
        raise ValueError('Empty grid data')
    stage.rename(target)
    report(f'County {code} ready in settlements/extra/{code}')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('teryt',help='Four-digit powiat code such as 1814')
    args=parser.parse_args()
    try:
        install(args.teryt)
    except Exception as error:
        print(f'County import failed: {error}',file=sys.stderr,flush=True)
        sys.exit(1)
