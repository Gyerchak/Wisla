"""Offline geometry, bounds, identifiers and population regression checks."""
import json
from pathlib import Path
from math import isfinite
rows=json.loads(Path(__file__).with_name('cities.json').read_bytes())
expected={'DE62430':95140,'DE409676':55065,'CZ437002':55109,'CZ437354':283187,'CZ439073':108090,'SK1859537':79873}
assert len(rows)==len(expected)
assert {row['code']:row['pop'] for row in rows}==expected
for row in rows:
    x,y=row['x'],row['y']
    inside=False
    for ring in row['rings']:
        assert len(ring)>=4 and ring[-1]==ring[0]
        for (u,v),(s,t) in zip(ring,ring[1:]):
            assert all(isfinite(a) and 90400<a<909600 for a in (u,v))
            if (v>y)!=(t>y) and x<(s-u)*(y-v)/(t-v)+u:inside=not inside
    assert inside
    assert row['year']==2025 and row['source']['populationDate'].startswith('2025-')
    print(row['code'],row['name'],x,y,row['pop'],len(row['rings']))
