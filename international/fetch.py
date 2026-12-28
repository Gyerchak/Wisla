"""Fetch official OSM and Wikidata JSON. Existing snapshot files are reused."""
import json, time, requests, pathlib, os
os.chdir(pathlib.Path(__file__).parent)
cache=pathlib.Path('cache')
cache.mkdir(exist_ok=True)
def get(name,url,params=None):
    f=cache/(name+'.json')
    if f.exists():return json.loads(f.read_bytes())
    for delay in (5,15,45):
        r=requests.get(url,params=params,timeout=140,headers={'User-Agent':'WislaMapBuilder/1.0 (https://github.com/Gyerchak/Wisla)'})
        if r.status_code not in (429, 502, 503, 504):break
        time.sleep(delay)
    r.raise_for_status()
    obj=r.json()
    if obj.get('remark'):raise RuntimeError(obj['remark'])
    f.write_bytes(r.content)
    print(name,len(r.content),flush=True)
    time.sleep(2)
    return obj

if __name__=='__main__':
    data=get('osm','https://overpass-api.de/api/interpreter',{'data':'[out:json][timeout:120];rel(id:62430,409676,437002,437354,439073,1859537);out geom;'})
    for item in data['elements']:
        q=item['tags']['wikidata']
        get(q,'https://www.wikidata.org/wiki/Special:EntityData/'+q+'.json')
