"""Generate GeoNames administrative joins and Polish locality labels."""
import json
import os
from collections import Counter
from pathlib import Path
from zipfile import ZipFile
from osgeo import osr, ogr

os.chdir(Path(__file__).parent)
ogr.UseExceptions()

def save(name, value):
    Path(name).write_text(json.dumps(value,ensure_ascii=False,separators=(',',':'),allow_nan=False)+'\n',encoding='utf-8')

def read(name):
    return json.loads(Path(name).read_text(encoding='utf-8'))

def codes(filename):
    out={}
    for line in Path('cache',filename).read_text(encoding='utf-8').splitlines():
        key,name,*_=line.split('\t')
        out[key]=name
    return out

regions=codes('admin1CodesASCII.txt')
counties=codes('admin2Codes.txt')
places={p['id']:p['code'] for p in read('places.json')}
for country in read('countries.json'):
    for p in country['cities']:
        places[p['id']]=country['code']
joined={}
with ZipFile('cache/cities1000.zip') as archive:
    for line in archive.open('cities1000.txt'):
        a=line.decode('utf-8').split('\t')
        if a[0] not in places:continue
        region=a[8]+'.'+a[10]
        county=region+'.'+a[11]
        parent=places[a[0]]
        prefix=parent if parent==a[8] else parent+'.'+a[8]
        key1=prefix+'.'+(a[10] or '-')
        key2=key1+'.'+(a[11] or '-')
        joined[a[0]]=[key1,regions.get(region) or 'Unassigned region',key2,counties.get(county) or 'Unassigned county']
assert joined.keys()==places.keys()
save('admin.json',joined)
print('admin keys',len(joined),'names missing',sum(v[1]=='Unassigned region' for v in joined.values()),sum(v[3]=='Unassigned county' for v in joined.values()),flush=True)
rural={r['teryt']:r for r in read('../settlements/rural.json')}
dataset=ogr.Open('/vsizip/'+str(Path('../settlements/raw/prng.zip').resolve()))
layer=dataset.GetLayer()
source=layer.GetSpatialRef()
assert source.GetAuthorityCode(None)=='2180'
wgs=osr.SpatialReference('EPSG:4326')
wgs.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
tr=osr.CoordinateTransformation(source,wgs)
layer.SetAttributeFilter("statusNazw='urzędowa' AND rodzaj IN ('wieś','osada','kolonia','osada leśna','przysiółek','osiedle')")
labels=[]
seen=set()
anchors=set()
skipped=Counter()
for f in layer:
    t=f['idGminy'] or ''
    if t.endswith('3'):t=t[:6]+'5'
    if t not in rural:
        skipped['unmatched']+=1
        continue
    anchor=rural[t]
    p=f.GetGeometryRef()
    pos=(round(p.GetX(),2),round(p.GetY(),2))
    if pos==(anchor['x'],anchor['y']):
        anchors.add(t)
        continue
    name=f['nazwaGlown']
    assert f['idPRNG'] and name
    if (t,name,pos) in seen:
        skipped['identical']+=1
        continue
    seen.add((t,name,pos))
    lon,lat,_=tr.TransformPoint(*pos)
    labels.append(dict(id='PRNG-'+str(f['idPRNG']),name=name,lon=round(lon,6),lat=round(lat,6),teryt=t))
labels.sort(key=lambda e:(e['teryt'],e['name'],e['id']))
assert len({r['id'] for r in labels})==len(labels)
assert all(14<r['lon']<25 and 49<r['lat']<55 for r in labels)
assert anchors==rural.keys()
save('polish.json',labels)
print('labels',len(labels),'anchors already present',len(anchors),'skipped',skipped)
