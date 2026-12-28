"""Check game files without GDAL."""
from pathlib import Path
from collections import Counter
import json

root = Path(__file__).resolve().parent
cities=json.loads((root/'cities.json').read_text())
rural=json.loads((root/'rural.json').read_text())
assert len(cities)==1026 and len(rural)==2177
assert len(set(place['teryt'] for place in cities+rural))==3203
assert sum(place['pop'] for place in cities)==22094850
assert sum(place['pop'] for place in cities+rural)==37242958
assert all(90400<place['x']<909600 and 90400<place['y']<909600 for place in cities+rural)

for field,total in dict(births=114887,deaths=210046,arrivals=183166,
                        departures=183166,immigrants=9926,emigrants=4319).items():
    assert sum(place[field] for place in cities+rural)==total

coverage=(root/'coverage.txt').read_text().splitlines()
assert coverage and set(coverage)<=set(c['name'] for c in cities)
def verify(folder, layer, places):
    counts=Counter()
    overhang=0.
    with (folder/(layer+'.ndjson')).open('rb') as data:
        for row in (folder/(layer+'.tsv')).read_text().splitlines():
            x,y,start,size=map(int,row.split())
            assert data.tell()==start and size>0 and (x,y) not in counts
            block=data.read(size)
            assert block.endswith(b'\n')
            for line in block.splitlines():
                obj=json.loads(line)
                points=obj['points']
                assert len(points)>=2
                if layer=='buildings':
                    assert len(points)>=4 and points[0]==points[-1] and obj['levels']>=0
                for cell,coords in zip((x,y),zip(*points)):
                    lo,hi=min(coords),max(coords)
                    assert lo//1000<=cell<=hi//1000
                    overhang=max(overhang,cell*1000-lo,hi-(cell+1)*1000)
                counts[x,y]+=1
        assert data.read(1)==b''
    print(layer, sum(counts.values()),'features in',len(counts),'cells. Maximum overhang in metres', round(overhang,2))
    for city in places:
        if city['name'] in coverage or folder!=root:
            n=counts[int(city['x']//1000),int(city['y']//1000)]
            print(city['name'],n)
            assert n>0


for kind in ['buildings','streets']:
    verify(root,kind,[c for c in cities if c['teryt'][2:4]>='61'])
    for path in sorted((root/'extra').glob('[0-9][0-9][0-9][0-9]')):
        print(path.name)
        verify(path,kind,[c for c in cities if c['teryt'].startswith(path.name)])
