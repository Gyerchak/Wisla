"""Measure gross floor area of BDOT10k city buildings by source county."""
import json, pathlib, os
root=pathlib.Path(__file__).resolve().parents[1]
src=root/'settlements'
def area(ring):
    return abs(sum(a[0]*b[1]-a[1]*b[0] for a,b in zip(ring,ring[1:])))*.5
def survey(file):
    buildings=residential=floors=0
    living=work=0.
    with file.open() as f:
        for line in f:
            obj=json.loads(line)
            surface=area(obj['points'])-sum(area(r) for r in obj.get('holes',[]))
            buildings+=1
            if obj['levels']:floors+=1
            estimate=surface*(obj['levels'] or 2)
            if obj['use']=='110':
                residential+=1
                living+=estimate
            elif obj['use'] in ('105','103','101','102'):work+=estimate
    return dict(count=buildings,residential=residential,knownLevels=floors,resArea=round(living),jobArea=round(work))
if __name__=='__main__':
    data={}
    for path in sorted((src/'raw/export').glob('????-buildings.ndjson')):
        data[path.name[:4]]=survey(path)
    assert sum(v['count'] for v in data.values())==675543
    (root/'geography/stock.json').write_text(json.dumps(data,indent=2))
    print(data)
