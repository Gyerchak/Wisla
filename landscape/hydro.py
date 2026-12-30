"""Reproject supplied Natural Earth 1:10m water features into a compact geographic overlay."""
import json,os,zipfile,hashlib
from pathlib import Path
from osgeo import ogr
ogr.UseExceptions()
os.chdir(Path(__file__).parent)
def parts(g):
    if g.GetGeometryName() in ('MULTILINESTRING','MULTIPOLYGON'):
        for part in g:yield from parts(part)
    else:yield g

def line(g):
    return [[round(x+360 if x<-165 else x,5),round(y,5)] for x,y,*_ in g.GetPoints()]
out=[]
for file in sorted(Path('cache/hydro').glob('*.zip')):
    with zipfile.ZipFile(file) as z:assert not z.testzip()
    print(file.name,hashlib.sha256(file.read_bytes()).hexdigest())
    source=ogr.Open('/vsizip/'+str(file.resolve()))
    for feature in source.GetLayer():
        original=feature.GetGeometryRef()
        x0,x1,y0,y1=original.GetEnvelope()
        if y1<6 or y0>84 or (-160<x0 and x1<-33):continue
        lake=file.stem=='lakes'
        for part in parts(original.SimplifyPreserveTopology(.003)):
            geom=[line(ring) for ring in part] if lake else [line(part)]
            if not geom or any(len(ring)<2 for ring in geom):continue
            if any(max(x for x,_ in r)-min(x for x,_ in r)>165 for r in geom):continue
            out.append([lake,feature['scalerank'] or 1,feature['name'] or '',geom])
print(len(out),'features')
assert any(row[0] for row in out) and any(not row[0] for row in out)
Path('water.json').write_text(json.dumps(out,ensure_ascii=False,separators=(',',':'))+'\n')
