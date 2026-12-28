import json, collections, heapq, math
from osgeo import osr, ogr
osr.UseExceptions()
ogr.UseExceptions()
src, dst = (osr.SpatialReference(), osr.SpatialReference())
src.ImportFromEPSG(4326)
src.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
dst.ImportFromEPSG(2180)
dst.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
tx = osr.CoordinateTransformation(src, dst)

def xy(lon, lat):
    return tx.TransformPoint(lon, lat)[:2]

def graph(names, road=False):
    g = collections.defaultdict(dict)
    pts = {}
    refs = {}
    for name in names.split():
        for w in json.load(open('inputs/' + name + '.json'))['elements']:
            t = w['tags']
            if road:
                if t.get('highway') not in ('motorway', 'trunk', 'primary', 'motorway_link', 'primary_link', 'trunk_link'):
                    continue
            elif t.get('railway') != 'rail':
                continue
            prev = None
            for node, pt in zip(w['nodes'], w['geometry']):
                pts[node] = (pt['lon'], pt['lat'])
                if prev:
                    d = math.dist(xy(*pts[prev]), xy(*pts[node]))
                    g[node][prev] = g[prev][node] = d
                    refs[node, prev] = refs[prev, node] = t.get('ref')
                prev = node
    return (g, pts, refs)

def near(pts, lon, lat):
    return min(pts, key=lambda i: ((pts[i][0] - lon) * 0.63) ** 2 + (pts[i][1] - lat) ** 2)

def route(data, origin, end):
    g, pts, refs = data
    src = near(pts, *origin)
    dst = near(pts, *end)
    prev = {src: None}
    cost = {src: 0}
    q = [(0, src)]
    while q:
        d, i = heapq.heappop(q)
        if i == dst:
            path = []
            while i != None:
                path.append(i)
                i = prev[i]
            path.reverse()
            print(origin, end, 'km', round(d / 1000, 3), 'nodes', len(path), list(dict.fromkeys((refs[a, b] for a, b in zip(path, path[1:])))))
            return path
        if d != cost[i]:
            continue
        for j, l in g[i].items():
            if d + l < cost.get(j, 1000000000000000.0):
                cost[j] = d + l
                prev[j] = i
                heapq.heappush(q, (d + l, j))
    print('NO PATH', origin, end, pts[src], pts[dst], len(prev), 'nearest reachable', pts[near({i: pts[i] for i in prev}, *end)])
    return []
