"""Map source structure tags to the unsplit starter corridors."""
from bisect import bisect_left, bisect_right
from collections import Counter
import json
from itertools import groupby, pairwise
from pathlib import Path

import build
from graph import xy

links = json.loads(Path("links.json").read_text())
assert links == build.out, "Saved links and cached source paths disagree"
routes = [(build.a4, build.ap), (build.s7, build.sp),
          (build.east, build.ep), (build.north, build.np)]

tags = {}
for src in sorted(Path("inputs").glob("*.json")):
    for way in json.loads(src.read_bytes())["elements"]:
        t = way["tags"]
        kind = None
        if t.get("tunnel") == "yes":
            kind = "tunnel"
        if t.get("bridge") in ("yes", "viaduct", "covered"):
            kind = "bridge"
        for a,b in pairwise(way["nodes"]):
            key = min(a,b), max(a,b)
            if key in tags:
                assert tags[key] == kind
            tags[key] = kind

exact, coarse = [], []
for link,(path,coords) in zip(links,routes):
    ref = link["ref"]
    pts = link["points"]
    raw = [xy(*coords[n]) for n in path]
    # Douglas–Peucker retains a subsequence of source vertices.
    retained = []
    for i,(x,y) in enumerate(raw):
        if len(retained)<len(pts) and [round(x),round(y)] == pts[len(retained)]:
            retained.append(i)
    assert len(retained)==len(pts) and retained[-1]==len(raw)-1
    kinds = [tags[min(a,b),max(a,b)] for a,b in pairwise(path)]
    coverage = [Counter() for _ in pts[:-1]]

    def fraction(segment,index):
        x,y = raw[index]
        ax,ay = raw[retained[segment]]
        bx,by = raw[retained[segment+1]]
        dx,dy = bx-ax,by-ay
        u = ((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy)
        return round(max(0,min(1,u)),7)

    pos = 0
    for kind, group in groupby(kinds):
        start = pos
        pos += sum(1 for _ in group)
        if not kind:
            continue
        i = bisect_right(retained,start)-1
        j = bisect_left(retained,pos)
        u,v = fraction(i,start),fraction(j-1,pos)
        assert i+u < j-1+v
        exact.append(dict(ref=ref,begin=i,end=j,kind=kind,beginFraction=u,endFraction=v))
        for seg in range(i,j):
            coverage[seg][kind] += (v if seg==j-1 else 1)-(u if seg==i else 0)
    for i,c in enumerate(coverage):
        assert c.total() <= 1.00001
        for kind,count in c.items():
            if count <= .5:
                continue
            if coarse and coarse[-1]["ref"]==ref and coarse[-1]["kind"]==kind and coarse[-1]["end"]==i:
                coarse[-1]["end"] = i+1
            else:
                coarse.append(dict(ref=ref,begin=i,end=i+1,kind=kind))
    for label,items in [("whole",coarse), ("partial",exact)]:
        print(ref,label,Counter(v["kind"] for v in items if v["ref"]==ref))
        if ref=="EIP 3504":
            print([v for v in items if v["ref"]==ref and v["kind"]=="tunnel"])

for name,data in [("structures",coarse),("structures_exact",exact)]:
    Path(name+".json").write_text(json.dumps(data,separators=(",",":")))
