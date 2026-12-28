"""Cross-check projection, border, surface and official population inputs."""
import pathlib,os,json
import numpy as np
from osgeo import osr,gdal,ogr
import cv2
os.chdir(pathlib.Path(__file__).parent)
gdal.UseExceptions()
proj=osr.SpatialReference('EPSG:2180')
proj.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
geo=osr.SpatialReference('EPSG:4326')
geo.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
transform=osr.CoordinateTransformation(proj,geo)
raster=gdal.Open(os.environ["COP30"])
def grid(name,dtype):
    ar=np.memmap(name,dtype,'r',shape=(25600,25600))
    a=gdal.Open(name)
    assert a.GetGeoTransform()==(90400.,32.,0.,909600.,0.,-32.)
    return ar
elev=grid('dem.dat','<i2')
land=grid('cover.dat','u1')
mask=np.zeros((6400,6400),'u1')
for polygon in json.load(open('border.json')):
    pts=[((x-90400)//128,(909600-y)//128) for x,y in polygon]
    cv2.fillPoly(mask,[np.int32(pts)],1)
z=elev[2::4,2::4][mask==1]
types=land[2::4,2::4][mask==1]
print('128 m sample: area km² and elevation m',mask.sum()*.016384,z.min(),z.max(),round(z.mean(),2))
print('Land codes',dict(zip(*[a.tolist() for a in np.unique(types,return_counts=True)])))
assert z.max()>2250 and z.min()>-500 and 311000<mask.sum()*.016384<315000
assert np.mean(types==0)<.002
cities=json.load(open('../settlements/cities.json'))
rural=json.load(open('../settlements/rural.json'))
assert sum(c['pop'] for c in cities+rural)==37242958
assert len(set(c['teryt'] for c in cities+rural))==3203
extremes=[]
for i in [elev.argmin(),elev.argmax()]:
    y,x=map(int,np.unravel_index(i,elev.shape))
    extremes.append(dict(name="extreme",x=90400+x*32+16,y=909600-y*32-16))
for c in cities[:12]+extremes:
    x,y=c['x'],c['y']
    lon,lat,_=transform.TransformPoint(x,y)
    if c["name"]!="extreme":assert 14<lon<25 and 49<lat<55
    i,j=(909600-y)//32,(x-90400)//32
    z=elev[int(i),int(j)]
    x0,s,_,y0,_,t=raster.GetGeoTransform()
    raw=raster.ReadAsArray(int((lon-x0)/s)-2,int((lat-y0)/t)-2,5,5)
    assert raw.min()-2<=z<=raw.max()+2
    print(c['name'],round(lon,4),round(lat,4),z,'m')
