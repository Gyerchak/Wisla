"""Rebuild country polygons and settlement positions from the documented public sources."""
import os, json, zipfile, collections, math
from pathlib import Path
from osgeo import ogr
os.chdir(Path(__file__).parent)
ogr.UseExceptions()
countries = collections.defaultdict(list)
names = {}
skip = collections.Counter()
extras = set('CY IL PS LB SY JO MR MN TR GE AM AZ AF'.split())
features = []
for source in ['countries','iso','pol']:
    for f in json.load(open('cache/'+source+'.geojson'))['features']:
        iso=f['properties']['ISO_A2_EH']
        if source==('pol' if iso in ('UA','RU') else 'iso' if iso in ('MA','EH') else 'countries'):
            features.append(f)
for feature in features:
    p = feature['properties']
    code = p['ISO_A2_EH']
    if p['ADM0_A3'] in {'CNM','ESB','WSB','CYN'}:
        code='CY'
    if code == '-99' or not (p['CONTINENT']=='Europe' or p['SUBREGION'] in {'Northern Africa','Central Asia'} or code in extras):
        continue
    if code not in names or p['ADM0_A3'] in {'CYP','KAZ'}:
        names[code]=p['NAME_EN']
    g = feature['geometry']
    for poly in (g['coordinates'] if g['type']=='MultiPolygon' else [g['coordinates']]):
        if any(lat<25 for lon,lat in poly[0]) and code in {'FR','NO','NL'}:
            continue
        if code=='RU' and min(pt[0] for pt in poly[0])<0:
            assert max(pt[0] for pt in poly[0])<=0
            poly=[[[x+360,y] for x,y in ring] for ring in poly]
        countries[code].append(poly)

def dump(obj):
    return json.dumps(obj,ensure_ascii=False,separators=(',',':'),allow_nan=False)
shapes={}
prepared={}
records={}
for code,polys in sorted(countries.items()):
    m=ogr.CreateGeometryFromJson(dump(dict(type='MultiPolygon',coordinates=polys)))
    shape=m.UnionCascaded()
    assert shape.IsValid(), code
    shapes[code]=shape
    prepared[code]=shape.CreatePreparedGeometry()
    rings=[]
    for poly in (shape if shape.GetGeometryName()=='MULTIPOLYGON' else [shape]):
        for ring in poly:
            rings.append([[round(x,6),round(y,6)] for x,y,*_ in ring.GetPoints()])
    records[code]=dict(code=code,name=names[code],rings=rings,cities=[])

def anchor(code,lon,lat):
    point=ogr.Geometry(ogr.wkbPoint)
    point.AddPoint_2D(lon,lat)
    if prepared[code].Contains(point):return lon,lat
    # Label positions only. Never change demographic source coordinates silently.
    scale=111320*math.cos(math.radians(lat))
    for distance in (25,50,100,150,200,300,450,700,1000,1500,2000,3000):
        for k in range(32):
            x=round(lon+distance*math.sin(math.pi*k/16)/scale,6)
            y=round(lat+distance*math.cos(math.pi*k/16)/111320,6)
            point.SetPoint_2D(0,x,y)
            if prepared[code].Contains(point):return x,y

places=[]
with zipfile.ZipFile('cache/cities1000.zip') as archive:
    assert archive.namelist()==['cities1000.txt'] and not archive.testzip()
    for line in archive.open('cities1000.txt'):
        a=line.decode('utf-8').split('\t')
        code='NO' if a[8]=='SJ' else a[8]
        if code not in records:continue
        lat,lon=float(a[4]),float(a[5])
        if lon<0 and code=='RU':lon+=360
        pop=int(a[14])
        if a[7] in {'PPLX','PPLH','PPLQ','PPLW','PPLS'} or pop<=0:continue
        island=(a[8]=='SJ' or code=='RU' and lon>180 or code=='PT' and lon< -15)
        site=anchor(code,lon,lat)
        if not site:
            if 8<lat<83 and -33<lon<192:
                print('outside',code,a[1],a[7],pop,lon,lat)
                skip[code]+=1
            continue
        entry=dict(name=a[1],lon=site[0],lat=site[1],pop=pop,id=a[0])
        if site!=(lon,lat):entry.update(sourceLon=lon,sourceLat=lat)
        if code!='PL':places.append(dict(code=code,**entry))
        if pop>=30000 or a[7]=='PPLC' or island or code=='EH':
            records[code]['cities'].append(entry)

places.sort(key=lambda p:(-p['pop'],p['id']))
Path('places.json').write_text(dump(places)+'\n',encoding='utf-8')
worldbank=json.load(open('cache/worldbank.json'))
assert worldbank[0]['pages']==1
population={}
for row in worldbank[1]:
    code=row['country']['id']
    if row['countryiso3code']=='XKX':code='XK'
    if code not in records or not row['value']:continue
    year=int(row['date'])
    if population.get(code,{}).get('year',0)<year:
        population[code]=dict(pop=row['value'],year=year)
print('totals missing:', sorted(set(records)-set(population)))
Path('population.json').write_text(dump(population)+'\n',encoding='utf-8')
for group in records.values():
    group['cities'].sort(key=lambda row:(-row['pop'],row['id']))
    if not group['cities']:print('empty',group['code'])
print('omitted sites',sum(skip.values()))
print('totals',len(records),sum(len(group['cities']) for group in records.values()))
Path('countries.json').write_text(dump(list(records.values()))+'\n',encoding='utf-8')
