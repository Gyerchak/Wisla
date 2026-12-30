"""Rebuild continental relief and land cover from GEBCO and ESA WorldCover."""
from pathlib import Path
import cv2, numpy as np, requests, tifffile, io, os, sys, time, threading, zlib
from concurrent.futures import ThreadPoolExecutor
from osgeo import gdal
gdal.UseExceptions()
os.chdir(Path(__file__).parent)
Path('cache').mkdir(exist_ok=True)
W,H=13680,4680
south,north,west,east=6,84,-33,195
workers=threading.local()
def tile(task):
    lat,lon=task
    ref=(lon+180)%360-180
    tag=f'N{lat:02}'+('W' if ref<0 else 'E')+f'{abs(ref):03}'
    out=Path('cache',tag+'.cell')
    if out.exists() and out.stat().st_size==180*180:return
    url=f'https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/map/ESA_WorldCover_10m_2021_v200_{tag}_Map.tif'
    if not hasattr(workers,'client'):workers.client=requests.Session()
    for trial in range(4):
        try:
            with workers.client.get(url,headers={'Range':'bytes=0-131071'},timeout=45,stream=True) as resp:
                if resp.status_code==404:
                    out.write_bytes(bytes(180*180))
                    return
                assert resp.status_code==206,resp.status_code
                data=resp.content
                with tifffile.TiffFile(io.BytesIO(data)) as tif:
                    page=tif.pages[-1]
                    assert page.compression==8 and page.predictor==1 and len(page.dataoffsets)==1
                    offset=page.dataoffsets[0]
                    block=page.databytecounts[0]
                    if len(data)<offset+block:
                        tail=workers.client.get(url,headers={'Range':f'bytes={len(data)}-{offset+block-1}'},timeout=45)
                        assert tail.status_code==206
                        data+=tail.content
                    a=np.frombuffer(zlib.decompress(data[offset:offset+block]),np.uint8).reshape((page.tilelength,page.tilewidth))
                    a=a[:page.imagelength,:page.imagewidth]
                    assert a.shape[0] in (562,563) and a.max()<=100
                    cv2.resize(a,(180,180),interpolation=cv2.INTER_NEAREST_EXACT).tofile(out)
                    return
        except Exception as e:
            if trial==3:print('FAILED',tag,str(e),flush=True);return
            time.sleep(2**trial)
def cover():
    tasks=[(lat,lon) for lat in range(south,north,3) for lon in range(west,east,3)]
    with ThreadPoolExecutor(max_workers=6) as pool:
        for i,_ in enumerate(pool.map(tile,tasks)):
            if i%100==0:print('WorldCover',i+1,len(tasks),flush=True)
    mask=np.memmap('land.grid',mode='w+',dtype='u1',shape=(H,W))
    for lat,lon in tasks:
        ref=(lon+180)%360-180
        tag=f'N{lat:02}'+('W' if ref<0 else 'E')+f'{abs(ref):03}'
        x=(lon-west)*60;y=(north-lat-3)*60
        mask[y:y+180,x:x+180]=np.fromfile('cache/'+tag+'.cell','u1').reshape((180,180))
    mask.flush()
    print('Cover',np.unique(mask,return_counts=True),flush=True)
def heights():
    src=gdal.Open(os.environ['GEBCO'])
    assert src.RasterXSize==86400 and src.RasterYSize==43200
    field=np.memmap('relief.grid',mode='w+',dtype='<i2',shape=(H,W))
    for i in range(0,H,60):
        start=(90-north)*240+4*i
        row=src.ReadAsArray(0,start,86400,240)
        part=np.hstack((row[:,(180+west)*240:],row[:,:(east-180)*240]))
        field[i:i+60,:]=cv2.resize(part,(W,60),interpolation=cv2.INTER_AREA)
        if i%600==0:print('GEBCO',i,H,flush=True)
    field.flush();print('Heights',field.min(),field.max(),field.mean())
if __name__=='__main__':
    cv2.setNumThreads(1)
    if 'relief' in sys.argv:heights()
    if 'cover' in sys.argv:cover()
