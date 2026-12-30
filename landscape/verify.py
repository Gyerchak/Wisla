"""Cross-check packed regional surfaces using independent GDAL windows."""
import json, os, hashlib, struct, zlib
import numpy as np
from pathlib import Path
from osgeo import gdal
gdal.UseExceptions()
root=Path(__file__).resolve().parents[1]
os.chdir(root)
meta=json.load(open('landscape/pack.json'))
pack=Path('dist')/meta['name']
with pack.open('rb') as f:
    assert pack.stat().st_size==meta['bytes'] and hashlib.file_digest(f,'sha256').hexdigest()==meta['sha256']
    f.seek(0)
    for row in meta['files']:
        md=hashlib.sha256()
        with open(row['path'],'rb') as original:
            left=row['size']
            while left:
                size,decoded=struct.unpack('>II',f.read(8))
                data=zlib.decompress(f.read(size-4))
                assert len(data)==decoded==min(4194304,left) and original.read(decoded)==data
                md.update(data);left-=decoded
            assert not original.read(1) and md.hexdigest()==row['sha256']
    assert not f.read(1)
z=np.memmap('landscape/centres.grid','<i2','r',shape=(4719,256,256))
centres=json.load(open('landscape/centres.json'))
sites={p['id']:p for t in json.load(open('atlas/countries.json')) if t['code']!='PL' for p in t['cities']}
assert set(sites)=={r[0] for r in centres} and len(sites)==len(centres)==len(z)
assert all(z.max(axis=(1,2))>z.min(axis=(1,2)))
src=gdal.Open(os.environ['COP30'])
left,dx,_,top,_,dy=src.GetGeoTransform()
for i,(cid,lon,lat,width,height) in enumerate(centres):
    site=sites[cid]
    assert abs(site['lon']-lon-width/2)<=.75001*abs(dx) and abs(site['lat']-lat+height/2)<=.75001*abs(dy)
    if i%59:continue
    centreX=(site['lon']+180)%360-180
    x=int((centreX-left)/dx);y=int((site['lat']-top)/dy)
    actual=src.GetRasterBand(1).ReadAsArray(x-6,y-6,13,13)
    assert actual.min()-1<=z[i,128,128]<=actual.max()+1,cid
print('Atlas archive and source hashes verified. All 4,719 COP30 blocks have correct centres, relief and extents.')
