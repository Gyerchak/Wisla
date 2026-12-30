"""Fetch the named OSM samples once, retaining the raw replies in cache/."""
import json, math, os, pathlib, requests, time
from osgeo import osr
os.chdir(pathlib.Path(__file__).parent)
osr.UseExceptions()
source=osr.SpatialReference('EPSG:2180')
source.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
dest=osr.SpatialReference('EPSG:4326')
dest.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
tr=osr.CoordinateTransformation(source,dest)
locations=[(c['name'],*tr.TransformPoint(c['x'],c['y'])[:2]) for c in json.load(open('../../international/cities.json'))]
locations.extend((c['name'], c['lon'],c['lat']) for c in json.load(open('../../atlas/places.json')) if c['name'] in ['London','Berlin','Cairo','Istanbul','Ulan Bator','Liberec'])
for folder in ['samples','cache']:pathlib.Path(folder).mkdir(exist_ok=True)
size=0
for name,lon,lat in locations:
    x,y=math.floor(lon*50),math.floor(lat*100)
    rel=f'{x}_{y}.json'
    f=pathlib.Path('cache')/rel
    if not f.exists():
        if size>25500000:break
        bbox=f'{y/100:.2f},{x/50:.2f},{(y+1)/100:.2f},{(x+1)/50:.2f}'
        query=f'[out:json][timeout:35];(way["building"]({bbox});way["highway"]({bbox}););out tags geom;'
        r=requests.get('https://overpass-api.de/api/interpreter',params={'data':query},timeout=65,headers={'User-Agent':'WislaMapBuilder/1.0 (https://github.com/Gyerchak/Wisla)'})
        print(name,r.status_code,len(r.content),flush=True)
        if r.status_code==429:break
        if not r.ok:time.sleep(8);continue
        if r.json().get('remark'):break
        f.write_bytes(r.content)
        time.sleep(7)
    size+=f.stat().st_size
    obj=json.loads(f.read_bytes())
    for item in obj['elements']:
        item.pop('bounds',None)
        item.pop('nodes',None)
        item['tags']={k:v for k,v in item.get('tags',{}).items() if k in ('name','building','building:levels','highway','width')}
    print(name,rel,len(obj['elements']),obj['osm3s']['timestamp_osm_base'],flush=True)
    (pathlib.Path('samples')/rel).write_text(json.dumps(obj,ensure_ascii=False,separators=(',',':'))+'\n')
