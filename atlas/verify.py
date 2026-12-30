"""Validate the shipped rings (not the source shapes), place join and country coverage."""
import itertools, json, os, math
from pathlib import Path
from osgeo import ogr
os.chdir(Path(__file__).parent)
ogr.UseExceptions()
countries=json.load(open('countries.json'))
sites=json.load(open('places.json'))
population=json.load(open('population.json'))
ref=set('AD AF AL AM AT AX AZ BA BE BG BY CH CY CZ DE DK DZ EE EG EH ES FI FO FR GB GE GG GI GR HR HU IE IL IM IS IT JE JO KG KZ LB LI LT LU LV LY MA MC MD ME MK MN MR MT NL NO PL PS PT RO RS RU SD SE SI SK SM SY TJ TM TN TR UA UZ VA XK'.split())
assert {r['code'] for r in countries}==ref and len(countries)==len(ref)
assert ref-set(population)=={'AX','EH','GG','JE','VA'}
assert all(row['year']==2025 and row['pop']>0 for row in population.values())
shapes={}
for item in countries:
    polys=[]
    for ring in item['rings']:
        assert len(ring)>=4 and ring[0]==ring[-1]
        assert all(-32<x<192 and 8<y<82 for x,y in ring)
        signed=sum(x*v-y*u for (x,y),(u,v) in zip(ring,ring[1:]))
        if signed<0:
            polys.append([ring])
        else:
            assert signed>0
            polys[-1].append(ring)
    shape=ogr.CreateGeometryFromJson(json.dumps(dict(type='MultiPolygon',coordinates=polys)))
    assert shape.IsValid(),item['code']
    shapes[item['code']]=shape
assert len(shapes)==76
for (a,x),(b,y) in itertools.combinations(shapes.items(),2):
    if not x.Intersects(y):continue
    z=x.Intersection(y)
    if z.GetDimension()==2:
        assert z.GetArea()<1e-10,(a,b,z.GetArea())
print('No overlapping country interiors')
prep={code:g.CreatePreparedGeometry() for code,g in shapes.items()}
def contains(code,x,y):
    p=ogr.Geometry(ogr.wkbPoint)
    p.AddPoint_2D(x,y)
    assert prep[code].Contains(p),(code,x,y)
for code,x,y in [('RU',188.29613,65.50306),('UA',34.11079,44.95719),('NO',15.64689,78.219298),('XK',21.16,42.66),('CY',33.15,35.27),('TR',32.85,39.93),('MN',106.88,47.91),('PT',-25.5,37.78),('MT',14.45,35.89),('MA',-8.,31.65),('AM',44.51,40.18),('KG',74.6,42.87)]:
    contains(code,x,y)
dense={r['id']:r for r in sites}
assert len(dense)==len(sites)
sparse=set()
def check(code,row):
    assert row['name'] and row['id'].isdigit() and row['pop']>0
    contains(code,row['lon'],row['lat'])
    if 'sourceLon' in row:
        dx=(row['lon']-row['sourceLon'])*111320*math.cos(math.radians(row['sourceLat']))
        dy=(row['lat']-row['sourceLat'])*111320
        assert math.hypot(dx,dy)<3001
for row in sites:
    assert row['code']!='PL'
    check(row['code'],row)
for item in countries:
    assert item['cities'],item['name']
    for row in item['cities']:
        check(item['code'],row)
        assert row['id'] not in sparse
        sparse.add(row['id'])
        if item['code']!='PL':assert dense[row['id']]==dict(code=item['code'],**row)
print('Verified',len(countries),'territories,',len(sparse),'overview sites,',len(sites),'non-Polish places,',len(population),'population totals')
print('Display anchors',sum('sourceLon'in p for p in sites))

admin=json.load(open('admin.json'))
ids={p['id']:p['code'] for p in sites}
for c in countries:
    for t in c['cities']:ids[t['id']]=c['code']
assert set(ids)==set(admin)
for gid,(reg,regname,county,countyname) in admin.items():
    assert reg.startswith(ids[gid]+'.') and county.startswith(reg+'.') and regname and countyname
print('Administrative joins',len(ids))
from osgeo import osr
source=osr.SpatialReference('EPSG:4326')
source.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
dest=osr.SpatialReference('EPSG:2180')
dest.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
tr=osr.CoordinateTransformation(source,dest)
rural={r['teryt']:r for r in json.load(open('../settlements/rural.json'))}
areas=json.load(open('../government/areas.json'))
labels=json.load(open('polish.json'))
assert len({r['id'] for r in labels})==len(labels)
def checklabel(entry):
    key=entry['teryt']
    anchor=rural[key]
    x,y,_=tr.TransformPoint(entry['lon'],entry['lat'])
    assert math.hypot(anchor['x']-x,anchor['y']-y)>.1
    inside=False
    for ring in areas[key[:6]]['rings']:
        for (u,v),(s,t) in zip(ring,ring[1:]):
            if (v>y)!=(t>y) and x<(s-u)*(y-v)/(t-v)+u:inside=not inside
    return inside
outside=[r['id'] for r in labels if not checklabel(r)]
print('Polish labels',len(labels),'outside own simplified territory',len(outside),outside[:30])
