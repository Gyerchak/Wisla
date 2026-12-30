"""Read native regional COP30 windows near atlas city centres, ordered for local storage."""
import math, os, json
from pathlib import Path
import numpy as np
from osgeo import gdal
os.chdir(Path(__file__).parent)
gdal.UseExceptions()
gdal.SetCacheMax(384*1024**2)
src=gdal.Open(os.environ['COP30'])
left,dx,_,top,_,dy=src.GetGeoTransform()
assert abs(dx-1/3600)<1e-8 and dy<0
cities=[c for country in json.load(open('../atlas/countries.json')) if country['code']!='PL' for c in country['cities']]
cities.sort(key=lambda c:(int(c['lat']),int(c['lon']),float(c['lat']),float(c['lon'])))
rows=[]
size=256
with open('cache/centres.partial','wb') as out:
    for i,c in enumerate(cities):
        lon=c['lon'];lat=c['lat']
        ew=.035/math.cos(math.radians(lat));ns=.035
        w=round(2*ew/dx);h=round(-2*ns/dy)
        x=round(((lon+180)%360-180-ew-left)/dx);y=round((lat+ns-top)/dy)
        try:
            if x<0 or x+w>=src.RasterXSize:
                x%=src.RasterXSize-1
                cut=src.RasterXSize-1-x
                field=np.hstack([src.ReadAsArray(x,y,cut,h),src.ReadAsArray(0,y,w-cut,h)])
                import cv2
                field=cv2.resize(field,(size,size),interpolation=cv2.INTER_LINEAR)
            else:
                field=src.GetRasterBand(1).ReadAsArray(x,y,w,h,buf_xsize=size,buf_ysize=size,resample_alg=gdal.GRIORA_Bilinear)
            if field.shape!=(size,size) or not np.isfinite(field).all() or field.min()<-480 or field.max()>9000:
                raise ValueError("outside elevation bounds")
        except Exception as e:
            print("ERROR",i,c['name'],str(e),flush=True);continue
        origin=left+dx*x
        if origin< -100:origin+=360
        rows.append([c['id'],origin,top+dy*y,dx*w,-dy*h])
        np.rint(field).astype('<i2').tofile(out)
        if i%150==0:print('Imported',i,'of',len(cities),flush=True)
assert len(rows)>.985*len(cities)
Path('cache/centres.partial').replace('centres.grid')
Path('centres.json').write_text(json.dumps(rows,separators=(',',':'))+'\n')
print('Completed',len(rows),flush=True)
