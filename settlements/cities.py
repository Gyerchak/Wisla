"""Join Polish city-only counts to official PRNG place-name points."""
from pathlib import Path
from zipfile import ZipFile
import json
from osgeo import ogr
ogr.UseExceptions()

raw = Path(__file__).resolve().parent / 'raw'
with ZipFile(raw/'gus.zip') as archive:
    data = archive.read('Tabela_III.xls')
    table = raw/'migration.xls'
    if not table.exists() or table.read_bytes() != data:
        table.write_bytes(data)
ds = ogr.Open(str(table))
rows = {f[1]: f for f in ds.GetLayer() if str(f[0]).startswith('M.')}
assert len(rows) == 1026
rural = {f[1]: f for f in ds.GetLayer() if str(f[0]).startswith('G.')}
assert len(rural)==2177
prng = ogr.Open('/vsizip/' + str(raw/'prng.zip'))
layer = prng.GetLayer()
assert layer.GetSpatialRef().GetAuthorityCode(None) == '2180'
layer.SetAttributeFilter("rodzaj='miasto' AND statusNazw='urzędowa'")
def aggregate(name, key, r, x, y, province):
    def count(i):
        return 0 if r[i]=='-' else int(r[i])
    assert count(4)-count(5)==count(7)
    assert count(8)-count(9)+count(11)-count(12)==count(14)
    return dict(name=name,pop=count(2),x=round(x,2),y=round(y,2),
                       teryt=key,province=province,births=count(4),deaths=count(5),
                       arrivals=count(8),departures=count(9),immigrants=count(11),emigrants=count(12))

cities=[]
for place in layer:
    key = place['idGminy']
    if key.endswith('3'):  # mixed gmina -> strictly its urban component
        key = key[:6] + '4'
    name = place['nazwaGlown']
    r = rows.pop(key)
    assert r[0][2:].strip() == name, (key, name, r[0])
    point = place.GetGeometryRef()
    cities.append(aggregate(name,key,r,point.GetX(),point.GetY(),place['wojewodz']))
assert not rows
cities.sort(key=lambda c:-c['pop'])
print(len(cities),sum(c['pop'] for c in cities))
assert sum(c["pop"] for c in cities)==22094850
(raw.parent/'cities.json').write_text(json.dumps(cities,ensure_ascii=False,indent=1)+'\n')

# Rural municipalities may share their seat with a distinct city.
# Use the village nearest the unweighted mean of the municipality’s villages.
from collections import defaultdict
villages=defaultdict(list)
layer.SetAttributeFilter("rodzaj IN ('wieś','osada','osada leśna','kolonia') AND statusNazw='urzędowa'")
for place in layer:
    key = place['idGminy'] or ''
    if key.endswith('3'):
        key = key[:6]+'5'
    if key not in rural:
        continue
    point=place.GetGeometryRef()
    villages[key].append((point.GetX(),point.GetY(),place['wojewodz'],place['nazwaGlown']))
missing = {key:r[0] for key,r in rural.items() if not villages[key]}
assert not missing, missing
areas=[]
for key,r in rural.items():
    places=villages[key]
    east=sum(p[0] for p in places)/len(places)
    north=sum(p[1] for p in places)/len(places)
    x,y,province,village=min(places,key=lambda p:(p[0]-east)**2+(p[1]-north)**2)
    areas.append(aggregate("Gm. "+r[0][2:].strip(),key,r,x,y,province) | {"anchor":village})
areas.sort(key=lambda c:-c['pop'])
print(len(areas),sum(c['pop'] for c in areas),sum(c['pop'] for c in areas+cities))
assert sum(c['pop'] for c in areas+cities)==37242958
(raw.parent/'rural.json').write_text(json.dumps(areas,ensure_ascii=False,indent=1)+'\n')
