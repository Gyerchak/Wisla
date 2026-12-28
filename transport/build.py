"""Generate one centreline per corridor using real OSM graph edges only."""
from graph import graph, route, xy, near
from osgeo import ogr
import math, json

def select(sources, road, start, end):
    data = graph(sources, road)
    path = route(data, start, end)
    assert path
    return (path, data[1])

def simplify(path, pts, keep=0):
    line = ogr.Geometry(ogr.wkbLineString)
    for i in path:
        line.AddPoint_2D(*xy(*pts[i]))
    if keep:
        return simplify(path[:keep + 1], pts)[:-1] + simplify(path[keep:], pts)
    simple = line.Simplify(12)
    return [[round(x), round(y)] for x, y in simple.GetPoints()]

def emit(mode, ref, path, pts, keep=0):
    points = simplify(path, pts, keep)
    lengths = [math.dist(a, b) for a, b in zip(points, points[1:])]
    print(ref, len(points), points[0], points[-1], round(sum(lengths) / 1000, 1), 'km, longest straight', round(max(lengths)), 'm')
    return dict(mode=mode, ref=ref, points=points)
a4, ap = select('A4', True, (15.0087, 51.1808), (23.1115, 49.9573))
s7, sp = select('S7 DK7 Warsaw', True, (19.9167, 49.9908), (18.456, 54.543))
common = set(a4) & set(s7)
s7 = s7[max((i for i, v in enumerate(s7) if v in common)):]
east, ep = select('EC LK278 LK282 LK275 LK137 LK91 RailGaps Kedzierzyn', False, (14.9958, 51.1411), (22.9616, 49.8051))
north, np = select('EIP RailGaps', False, (19.9481, 50.0684), (18.5272, 54.5218))
station = near({i: ep[i] for i in east}, *np[north[0]])
out = [emit('road', 'A4', a4, ap, a4.index(s7[0])), emit('road', 'S7', s7, sp), emit('rail', 'E30', east, ep, east.index(station)), emit('rail', 'EIP 3504', north, np)]
assert out[1]['points'][0] in out[0]['points']
assert min((math.dist(p, out[3]['points'][0]) for p in out[2]['points'])) < 150
if __name__ == '__main__':
    with open('links.json', 'w') as f:
        json.dump(out, f, separators=(',', ':'))
