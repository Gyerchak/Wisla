"""Chunk operating BDOT10k city buildings and streets into 1-km cells."""
from collections import defaultdict, Counter
import json
from pathlib import Path
import sys
from zlib import crc32
from zipfile import ZipFile
from osgeo import ogr
ogr.UseExceptions()

root = Path(__file__).resolve().parent
raw = root/'raw'
from counties import select
sources=select(sys.argv[1:] if __name__ in ('__main__','__mp_main__') else [])
staging=raw/'export'
staging.mkdir(exist_ok=True)
def process(county,kind,layer_id):
    with ZipFile(raw/sources[county]) as archive:
        member, = [name for name in archive.namelist() if name.endswith('_OT_'+layer_id+'.gpkg')]
        path = raw/Path(member).name
        if not path.exists() or crc32(path.read_bytes()) != archive.getinfo(member).CRC:
            with path.open('wb') as fp:
                fp.write(archive.read(member))
    convert(path,county,kind,staging/(county+'-'+kind))


def convert(path, county, kind, output):
    cells = defaultdict(bytearray)
    counts = Counter()
    ds = ogr.Open(str(path))
    layer = ds.GetLayer()
    assert layer.GetSpatialRef().GetAuthorityCode(None) == '2180'
    layer.SetAttributeFilter("KATEGORIAISTNIENIA='eksploatowany'")
    ix = {f.name:fidx for fidx, f in enumerate(layer.schema)}
    for f in layer:
        geom = f.GetGeometryRef()
        assert geom and not geom.IsEmpty()
        center = geom.Centroid()
        cell = (int(center.GetX()//1000), int(center.GetY()//1000))
        if kind=='buildings':
            assert geom.GetGeometryName()=='POLYGON'
            levels=f[ix['LICZBAKONDYGNACJI']] or 0
            obj=dict(points=geom.GetGeometryRef(0).GetPoints(),levels=max(0,round(levels)),use=f[ix['KODKST']] or '')
            if geom.GetGeometryCount()>1:
                obj['holes']=[geom.GetGeometryRef(i).GetPoints() for i in range(1,geom.GetGeometryCount())]
            counts[county,'residential']+=obj['use']=='110'
            counts[county,'unknown levels']+=not obj['levels']
        else:
            assert geom.GetGeometryName()=='LINESTRING'
            obj=dict(points=geom.GetPoints(),ref=f[ix['NAZWADROGI']] or f[ix['NUMERDROGI']] or '',
                     width=f[ix['SZEROKOSCNAWIERZCHNI']] or 0)
            obj['class']=f[ix['KLASADROGI']]
        counts[county,kind]+=1
        cells[cell].extend((json.dumps(obj,ensure_ascii=False,separators=(',',':'),allow_nan=False)+'\n').encode())
    print(county,kind,counts[county,kind],flush=True)
    if not counts[county,kind]:
        raise ValueError(f"No operating {kind} features in {county}")
    write_cells(output,cells)


def write_cells(base,cells):
    with base.with_suffix('.ndjson').open('wb') as out, base.with_suffix('.tsv').open('w') as index:
        for (x,y),data in sorted(cells.items()):
            index.write(f'{x}\t{y}\t{out.tell()}\t{len(data)}\n')
            out.write(data)


def merge(kind):
    # Neighbouring counties can contribute to the same kilometre square.
    # Record source spans and stream one square at a time into the final pair.
    spans=defaultdict(list)
    for county in sources:
        base=staging/(county+'-'+kind)
        for row in base.with_suffix('.tsv').read_text().splitlines():
            x,y,start,size=map(int,row.split())
            spans[x,y].append((base.with_suffix('.ndjson'),start,size))
    with (staging/(kind+'.ndjson')).open('wb') as out, (staging/(kind+'.tsv')).open('w') as index:
        for (x,y),parts in sorted(spans.items()):
            offset=out.tell()
            for path,start,size in parts:
                with path.open('rb') as src:
                    src.seek(start)
                    block=src.read(size)
                    assert len(block)==size
                    out.write(block)
            index.write(f'{x}\t{y}\t{offset}\t{out.tell()-offset}\n')


def prepare(county):
    process(county,'buildings','BUBD_A')
    process(county,'streets','SKDR_L')


def publish():
    merge('buildings')
    merge('streets')
    cities = json.loads((root/'cities.json').read_text())
    names = [c['name'] for c in cities if c['teryt'][:4] in sources and c['teryt'][2:4]>='61']
    (staging/'coverage.txt').write_text(''.join(n+'\n' for n in names))
    for name in ['buildings.ndjson','buildings.tsv','streets.ndjson','streets.tsv','coverage.txt']:
        (staging/name).replace(root/name)


if __name__ == '__main__':
    from concurrent.futures import ProcessPoolExecutor
    with ProcessPoolExecutor(max_workers=2) as pool:
        list(pool.map(prepare,sources))
    publish()
