"""Fetch public OSM relation member ways with an on-disk cache."""
from pathlib import Path
import requests, json, time
Path('inputs').mkdir(exist_ok=True)

def fetch(key, q):
    p = Path('inputs') / (key + '.json')
    if p.exists():
        return json.loads(p.read_bytes())['elements']
    for wait in (10, 20, 40, 80):
        r = requests.get('https://overpass-api.de/api/interpreter', params={'data': '[out:json][timeout:100];' + q}, timeout=150, headers={'User-Agent': 'WislaMapBuilder/1.0'})
        if r.status_code not in (429, 502, 503, 504):
            break
        time.sleep(wait)
    r.raise_for_status()
    print(key, r.status_code, len(r.content), flush=True)
    d = r.json()
    if d.get('remark'):
        raise RuntimeError(d['remark'])
    p.write_bytes(r.content)
    time.sleep(5)
    return d['elements']
if __name__ == '__main__':
    ids = dict(A4=114014, S7=112778, DK7=334164, EC=20685869, EIP=19817251, LK278=6006795, LK282=4755009, LK275=319206, LK137=319218, LK91=176889)
    for name, rid in ids.items():
        fetch(name, f'rel({rid});way(r);out geom;')
    import gaps
