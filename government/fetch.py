"""Obtain selected shapefile components from the official PRG ZIP using byte ranges."""
from pathlib import Path
import requests, io, zipfile, os, time
from concurrent.futures import ThreadPoolExecutor

os.chdir(Path(__file__).parent)
url = 'https://opendata.geoportal.gov.pl/prg/granice/00_jednostki_administracyjne.zip'
cache = Path("prg")
cache.mkdir(exist_ok=True)
class Remote(io.RawIOBase):
    def __init__(self):
        header = requests.head(url, timeout=30)
        header.raise_for_status()
        self.size=int(header.headers['content-length'])
        self.i=0
        print(header.headers.get("last-modified"), flush=True)
    def seekable(self):return True
    def tell(self):return self.i
    def seek(self,offset,whence=0):
        self.i=offset+[0,self.i,self.size][whence]
        return self.i
    def chunk(self,start):
        end=min(start+2_000_000,self.end)
        for retry in range(3):
            try:
                r=requests.get(url,headers={"Range":f"bytes={start}-{end-1}"},timeout=90,stream=True)
                with r:
                    if r.status_code!=206 or len(r.content)!=end-start:raise ValueError("Range mismatch")
                    return r.content
            except requests.RequestException:
                if retry==2:raise
                time.sleep(2)
    def read(self,n=-1):
        if n==0:return b""
        self.end=self.size if n<0 else min(self.size,self.i+n)
        with ThreadPoolExecutor(max_workers=4) as pool:
            result=b''.join(pool.map(self.chunk,range(self.i,self.end,2_000_000)))
        self.i=self.end
        return result

with zipfile.ZipFile(Remote()) as z:
    names=[name for name in z.namelist() if name.startswith(('A02_', 'A03_')) and Path(name).name==name]
    print(names,flush=True)
    for name in sorted(names,key=lambda n:z.getinfo(n).compress_size):
        if name.startswith('A02_') and not name.endswith(('.dbf','.cpg')): continue
        if not name.endswith(('.shp','.prj','.cpg','.dbf','.shx')):continue
        print(name,z.getinfo(name).compress_size,flush=True)
        (cache/name).write_bytes(z.read(name))
