"""Reproject surface heights and ESA land cover to matching metric grid."""
import os, sys, json, pathlib, time, io, zipfile, requests, subprocess
from osgeo import osr, ogr, gdal
import numpy as np
os.chdir(pathlib.Path(__file__).parent)
gdal.UseExceptions()
gdal.SetCacheMax(420000000)
gdal.SetConfigOption("GDAL_PAM_ENABLED","NO")
gdal.SetConfigOption("GDAL_HTTP_MAX_RETRY","3")
gdal.SetConfigOption('GDAL_HTTP_MULTIRANGE','SERIAL')
extent=(90400,90400,909600,909600)
def warp(src,target,datatype,method):
    ds=gdal.Warp(target,src,format="ENVI",dstSRS="EPSG:2180",outputBounds=extent,
        width=25600,height=25600,outputType=datatype,resampleAlg=method,warpMemoryLimit=320,
        warpOptions=['NUM_THREADS=3'],multithread=True)
    ds.Close()
if "dem" in sys.argv:
    src=os.environ["COP30"]
    subprocess.run(["gdalwarp","-overwrite","-of","ENVI","-ot","Int16","-t_srs","EPSG:2180",
                    "-te",*map(str,extent),"-ts","25600","25600","-r","bilinear","-wm","320",
                    "-multi","-wo","NUM_THREADS=3",src,"dem.dat"],check=True)
if "cover" in sys.argv:
    os.makedirs("cover",exist_ok=True)
    sources=[]
    for lat in range(48,55,3):
        for lon in range(12,25,3):
            tile=f'ESA_WorldCover_10m_2021_v200_N{lat:02}E{lon:03}_Map.tif'
            dest='cover/'+tile+'.dat'
            sources.append(dest)
            if os.path.exists(dest) and os.stat(dest).st_size==81000000:continue
            print(tile,flush=True)
            url='https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/map/'+tile
            for trial in range(3):
                try:
                    d=gdal.Open('/vsicurl/'+url)
                    arr=d.GetRasterBand(1).GetOverview(1).ReadAsArray()
                    assert arr.shape==(9000,9000) and 0<arr.max()<=100 and arr.mean()>0
                    a=gdal.GetDriverByName('ENVI').Create(dest,9000,9000)
                    a.SetGeoTransform((lon,1/3000,0,lat+3,0,-1/3000))
                    a.SetProjection(d.GetProjection())
                    a.GetRasterBand(1).WriteArray(arr)
                    a.Close()
                    break
                except Exception as e:
                    print(e,flush=True)
                    if trial==2:raise
                    time.sleep(2)
    v=gdal.BuildVRT('',sources)
    warp(v,'cover.dat',gdal.GDT_Byte,"near")
if "border" in sys.argv or "cached" in sys.argv:
    url='https://opendata.geoportal.gov.pl/prg/granice/00_jednostki_administracyjne.zip'
    class Remote(io.RawIOBase):
        def __init__(self):
            self.size=int(requests.head(url, timeout=30).headers['content-length'])
            self.i=0
        def seekable(self):return True
        def tell(self):return self.i
        def seek(self,offset,whence=0):
            self.i=offset+[0,self.i,self.size][whence]
            return self.i
        def read(self,n=-1):
            if n==0:return b""
            end=self.size if n<0 else min(self.size,self.i+n)
            r=requests.get(url,headers={"Range":f"bytes={self.i}-{end-1}"},timeout=60)
            assert r.status_code==206 and len(r.content)==end-self.i
            self.i=end
            return r.content
    base='prg/'
    os.makedirs(base,exist_ok=True)
    if 'border' in sys.argv:
      with zipfile.ZipFile(Remote()) as z:
        for name in z.namelist():
            if name.startswith('A01_') and name.endswith(('.dbf','.shp','.prj','.shx')):
                pathlib.Path(base,name).write_bytes(z.read(name))
    ds=gdal.OpenEx(base+'A01_Granice_wojewodztw.shp')
    target=osr.SpatialReference('EPSG:2180')
    target.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
    parts=[]
    union=ogr.Geometry(ogr.wkbMultiPolygon)
    for feat in ds.GetLayer(0):
        geom=feat.GetGeometryRef().Clone()
        geom.TransformTo(target)
        parts.append(geom)
        for poly in (geom if geom.GetGeometryName()=="MULTIPOLYGON" else [geom]):
            union.AddGeometry(poly)
    assert len(parts)==16
    outline=union.UnionCascaded()
    print(outline.GetEnvelope(),outline.GetArea()/1e6)
    assert 311000 < outline.GetArea()/1e6 < 315000
    for name,geoms,tol in [('regions',parts,100),('border',[outline],6),('outline',[outline],180)]:
        rings=[]
        for g in geoms:
            geom=g.SimplifyPreserveTopology(tol)
            for poly in (geom if geom.GetGeometryName()=="MULTIPOLYGON" else [geom]):
                rings.append([[round(x),round(y)] for x,y,*_ in poly.GetGeometryRef(0).GetPoints()])
        with open(name+'.json','w') as f:json.dump(rings,f,separators=(',',':'))
