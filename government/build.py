"""Build the game's municipal lookup from locally cached GUGiK boundary files."""
from pathlib import Path
from osgeo import osr,ogr
from collections import defaultdict
import os,json

os.chdir(Path(__file__).parent)
ogr.UseExceptions()
target=osr.SpatialReference('EPSG:2180')
target.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
places=defaultdict(list)
for dataset in ['cities','rural']:
    for row in json.loads(Path('../settlements',dataset+'.json').read_text()):
        places[row['teryt'][:6]].append(row)
src=ogr.Open('prg/A02_Granice_powiatow.dbf')
counties={feat['JPT_KOD_JE']:feat['JPT_NAZWA_'] for feat in src.GetLayer()}
assert len(counties)==380
src=ogr.Open('prg/A03_Granice_gmin.shp')
areas={}
surface=0
n=0
holes=0
outside=[]
for feat in src.GetLayer():
    code=feat['JPT_KOD_JE'][:6]
    assert code not in areas
    g=feat.GetGeometryRef().Clone()
    g.TransformTo(target)
    surface+=g.GetArea()
    geom=g.SimplifyPreserveTopology(15.)
    rings=[]
    for poly in geom if geom.GetGeometryName()=='MULTIPOLYGON' else [geom]:
        holes+=poly.GetGeometryCount()-1
        for ring in poly:
            points=[]
            for x,y,*_ in ring.GetPoints():
                p=[round(x),round(y)]
                if not points or p!=points[-1]:points.append(p)
            if len(points)<4:
                points=[[round(x,2),round(y,2)] for x,y,*_ in ring.GetPoints()]
            assert points[0]==points[-1] and len(points)>=4
            rings.append(points)
            n+=len(points)
    areas[code]=dict(name=feat['JPT_NAZWA_'], county=counties[code[:4]],rings=rings)
    for row in places[code]:
        p=ogr.Geometry(ogr.wkbPoint)
        p.AddPoint_2D(row['x'],row['y'])
        if not geom.Contains(p):outside.append([row['name'],code,g.Distance(p)])
    if len(areas)%500==0:print(len(areas),n,flush=True)
print(len(areas),surface/1e6,n,holes,outside[:20],len(outside))
assert len(areas)==2479 and set(places)==set(areas)
assert 313600<surface/1e6<313850
assert set(counties)=={k[:4] for k in areas}
with open('areas.tmp','w') as f:json.dump(areas,f,ensure_ascii=False,separators=(',',':'),sort_keys=True)
os.replace('areas.tmp','areas.json')
