"""Reproject OSM ways and choose a dated, referenced Wikidata population."""
import pathlib, json, os
from osgeo import osr,ogr
os.chdir(pathlib.Path(__file__).parent)
ogr.UseExceptions()
osr.UseExceptions()
countries={'DE':'Germany','CZ':'Czechia','SK':'Slovakia'}
codes={62430:'DE',409676:'DE',437002:'CZ',437354:'CZ',439073:'CZ',1859537:'SK'}
a,b=osr.SpatialReference('EPSG:4326'),osr.SpatialReference('EPSG:2180')
for s in (a,b):s.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
tr=osr.CoordinateTransformation(a,b)
def xy(item):
    return tr.TransformPoint(item['lon'],item['lat'])[:2]
def rings(members,role):
    paths=[[xy(p) for p in m['geometry']] for m in members if m['type']=='way' and m['role']==role]
    while paths:
        line=paths.pop()
        while line[-1]!=line[0]:
            matches=[p for p in paths if line[-1] in (p[0],p[-1])]
            assert len(matches)==1
            rest=matches[0]
            paths.remove(rest)
            if line[-1]==rest[-1]:rest.reverse()
            line.extend(rest[1:])
        ring=ogr.Geometry(ogr.wkbLinearRing)
        for x,y in line:ring.AddPoint_2D(x,y)
        yield ring

def population(q):
    entity=json.loads(pathlib.Path('cache',q+'.json').read_bytes())['entities'][q]
    vals=[]
    for statement in entity['claims']['P1082']:
        if statement['rank']!='preferred' or not statement.get('references'):continue
        dates=statement.get('qualifiers',{}).get('P585',[])
        if not dates:continue
        date=dates[0]['datavalue']['value']['time'][1:11]
        value=int(statement['mainsnak']['datavalue']['value']['amount'])
        vals.append((date,value,statement['id']))
    return max(vals)+(entity['lastrevid'],)

def feature(e):
    m=e['members']
    point,=[p for p in m if p['type']=='node' and p['role'] in ('admin_centre','label')]
    centre=ogr.Geometry(ogr.wkbPoint)
    x,y=xy(point)
    centre.AddPoint_2D(x,y)
    shape=ogr.Geometry(ogr.wkbMultiPolygon)
    parts=list(rings(m,'outer'))
    holes=list(rings(m,'inner'))
    assert len(parts)==1 or not holes
    for ring in parts:
        poly=ogr.Geometry(ogr.wkbPolygon)
        poly.AddGeometry(ring)
        for hole in holes:poly.AddGeometry(hole)
        shape.AddGeometry(poly)
    assert shape.IsValid() and shape.Contains(centre)
    output=shape.SimplifyPreserveTopology(5)
    assert abs(output.Area()/shape.Area()-1)<0.001
    if output.GetGeometryName()=="POLYGON":output=[output]
    coords=[[[[round(x,1),round(y,1)] for x,y in ring.GetPoints()] for ring in polygon] for polygon in output]
    geometry=ogr.CreateGeometryFromJson(json.dumps(dict(type='MultiPolygon',coordinates=coords)))
    assert geometry.IsValid() and geometry.Contains(centre)
    assert all(90400<val<909600 for val in geometry.GetEnvelope())
    iso=codes[e['id']]
    q=e['tags']['wikidata']
    date,pop,stmt,revision=population(q)
    name='Cottbus' if e['id']==62430 else e['tags']['name']
    print(name,len(coords),round(shape.Area()/1e6,2),date,pop,q,revision)
    return dict(code=iso+str(e['id']),country=countries[iso],name=name,x=round(x,2),y=round(y,2),
                pop=pop,year=int(date[:4]),rings=[ring for poly in coords for ring in poly],source=dict(relation=e['id'],node=point['ref'],
                role=point['role'],populationDate=date,wikidata=q,revision=revision,statement=stmt))
data=json.loads(pathlib.Path('cache/osm.json').read_bytes())
print(data['osm3s']['timestamp_osm_base'])
assert set(codes)=={e['id'] for e in data['elements']}
output=[feature(e) for e in data['elements']]
pathlib.Path('cities.json').write_text(json.dumps(output,ensure_ascii=False,separators=(',',':'))+'\n')
