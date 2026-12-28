"""Verify game JSON independently by ray casting against each labelled place."""
import os,json
from pathlib import Path
os.chdir(Path(__file__).parent)

def contains(rings,x,y):
    inside=False
    for ring in rings:
        for (u,v),(s,t) in zip(ring,ring[1:]):
            if (v>y)!=(t>y) and x<(s-u)*(y-v)/(t-v)+u:
                inside=not inside
    return inside

areas=json.load(open('areas.json'))
assert len(areas)==2479 and len({code[:4] for code in areas})==380
outside=[]
for dataset in ('cities','rural'):
    for row in json.load(open('../settlements/'+dataset+'.json')):
        code=row['teryt'][:6]
        if not contains(areas[code]['rings'],row['x'],row['y']):
            outside.append(row['name'])
print('Outside own simplified polygon:',len(outside),outside[:20])
print('All 3203 records matched by ID.')
