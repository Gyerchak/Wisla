"""Check coordinates, extent, corner angles, corridor lengths and landmarks."""
import json, math
from osgeo import ogr
from graph import xy
corridors = json.load(open('links.json'))
assert [c['mode'] for c in corridors] == ['road', 'road', 'rail', 'rail']
west = [(17.04, 51.1), (17.92, 50.66), (19.03, 50.26), (19.94, 50.06), (22.01, 50.04)]
north = [(19.94, 50.06), (21.01, 52.23), (18.65, 54.35), (18.54, 54.52)]
for item, length, landmarks in zip(corridors, [669, 680, 685, 641], [west, north, west, north]):
    line = ogr.Geometry(ogr.wkbLineString)
    pts = item['points']
    for x, y in pts:
        assert 210000 < x < 810000 and 200000 < y < 800000
        line.AddPoint_2D(x, y)
    assert abs(line.Length() / 1000 - length) < 1
    for a, b, c in zip(pts, pts[1:], pts[2:]):
        assert math.dist(a, b) > 0
        dot = sum(((a[j] - b[j]) * (c[j] - b[j]) for j in [0, 1]))
        assert dot <= 0.1 * math.dist(a, b) * math.dist(b, c), (item['ref'], b)
    for lon, lat in landmarks:
        p = ogr.Geometry(ogr.wkbPoint)
        p.AddPoint_2D(*xy(lon, lat))
        assert line.Distance(p) < (12000 if item['mode'] == 'road' else 2000)
    print(item['ref'], len(pts), round(line.Length() / 1000, 1), 'km')
