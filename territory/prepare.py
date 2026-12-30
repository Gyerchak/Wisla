"""Rebuild the OSM map catalogue from the Geofabrik download index and file metadata.

Usage from the project root: python3 territory/prepare.py INDEX PROBE_DIRECTORY
The input is the public index-v1.json and a directory of saved HEAD and checksum
metadata. Use --probe YYMMDD for a new snapshot. This never downloads map data.
"""
import argparse
from collections import defaultdict, Counter
import json
from pathlib import Path
from osgeo import ogr
import re
import requests

ogr.UseExceptions()
ROOT = Path(__file__).resolve().parent
ATLAS = ROOT.parent / 'atlas'
HOST = 'https://download.geofabrik.de/'
def read(p):
    return json.loads(p.read_bytes())
def write(p, data):
    p.write_text(json.dumps(data, ensure_ascii=False, indent=2)+'\n')

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('index',type=Path)
    parser.add_argument('probe_directory',type=Path)
    parser.add_argument('--probe',help='YYMMDD release, metadata only')
    args=parser.parse_args()
    args.probe_directory.mkdir(exist_ok=True,parents=True)
    names={c['code']:c['name'] for c in read(ATLAS/'countries.json') if c['code']!='PL'}
    groups={'AX':'finland','EH':'morocco','GG':'guernsey-jersey','GI':'spain','IM':'isle-of-man',
            'JE':'guernsey-jersey','SM':'italy','VA':'italy','XK':'kosovo'}
    layers={}
    for feature in read(args.index)['features']:
        p=feature['properties']
        layers[p['id']]=feature
        for cc in p.get('iso3166-1:alpha2',[]):
            if cc in names:groups[cc]=p['id']
    assert groups.keys()==names.keys() and len(names)==75
    members=defaultdict(list)
    for cc,group in groups.items():members[group].append(cc)
    members['canary-islands']=['ES']
    assert len(members)==69
    # Match the clipping polygon, not only the spelling of a country name.
    shapes={k:ogr.CreateGeometryFromJson(json.dumps(layers[k]['geometry'])).MakeValid() for k in members}
    masks={k:v.CreatePreparedGeometry() for k,v in shapes.items()}
    picks=defaultdict(list)
    n=Counter()
    for site in read(ATLAS/'places.json'):
        place=ogr.Geometry(ogr.wkbPoint)
        x,y=site['lon'],site['lat']
        place.AddPoint_2D(x if x<=180 else x-360,y)
        k=groups[site['code']]
        if not masks[k].Contains(place):
            k=next((area for area,m in masks.items() if m.Contains(place)),None)
            if not k:raise ValueError("Missing source for "+site['name'])
            picks[k].append(site['code']+'-'+site['id'])
        n[k]+=1
    assert sum(n.values())==72848
    output=[]
    for k in sorted(members):
        p=layers[k]['properties']
        file=args.probe_directory/(k+'.json')
        if args.probe:
            assert re.fullmatch('[0-9]{6}',args.probe)
            url=p['urls']['pbf'];assert url.startswith(HOST)
            dated=url.replace('-latest.', '-'+args.probe+'.')
            reply=requests.head(dated,timeout=30,allow_redirects=False)
            assert reply.status_code==200, (k,reply.status_code)
            checksum=requests.get(dated+'.md5',timeout=30,allow_redirects=False)
            assert checksum.status_code==200
            md5,name=checksum.text.split()
            assert dated.endswith('/'+name)
            write(file,dict(id=k,label=p['name'],url=url,dated=dated,bytes=int(reply.headers['Content-Length']),
                            md5=md5,modified=reply.headers['Last-Modified']))
        row=read(file)
        assert row['id']==k and row['url']==p['urls']['pbf'] and row['url'].startswith(HOST)
        assert row['bytes']>0 and re.fullmatch('[a-f0-9]{32}',row['md5'])
        assert re.sub('-[0-9]{6}\\.osm\\.pbf$','-latest.osm.pbf',row['dated'])==row['url']
        x0,x1,y0,y1=shapes[k].GetEnvelope()
        if k=='russia':x0,x1=18,195
        row.update(countries=members[k],name=' · '.join(names[c] for c in members[k]),places=n[k],
                   bounds=[x0,y0,x1,y1],nearby=picks[k])
        if k=='canary-islands':row['name']='Spain · Canary Islands'
        if k=='spain':row['name']='Spain · Gibraltar · Balearic Islands'
        output.append(row)
    write(ROOT/'catalog.json',sorted(output,key=lambda row:row['name']))
    print(len(names),'territories',len(output),'extracts',sum(n.values()),'mapped place anchors',sum(r['bytes'] for r in output),'bytes')
if __name__=='__main__':main()
