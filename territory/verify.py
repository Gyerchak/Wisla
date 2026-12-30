"""Recompute the release manifest from indexed offline packs with an independent block reader."""
from pathlib import Path
import hashlib,json,struct,zlib,sys
ROOT=Path(__file__).resolve().parent
def verify(path):
    size=path.stat().st_size
    with path.open('rb') as f:
        sha=hashlib.file_digest(f,'sha256').hexdigest()
    with path.open('rb') as f:
        start,n,roads,houses,unused=struct.unpack('<5q',f.read(48)[8:])
        f.seek(0)
        assert f.read(8)==b'WISLCEL1' and size==start+24*n and unused==0
        f.seek(start)
        entries=list(struct.iter_unpack('<Qqq',f.read()))
        assert all(t[0]<u[0] for t,u in zip(entries,entries[1:]))
        totals=[0,0]
        f.seek(48)
        for key,offset,span in sorted(entries,key=lambda r:r[1]):
            assert f.tell()==offset
            stop=offset+span
            assert offset<stop<=start
            while f.tell()<stop:
                raw,packed=struct.unpack('<II',f.read(8))
                assert 0<raw<=17*1024*1024 and packed<=17*1024*1024
                block=f.read(packed or raw)
                if packed:
                    assert int.from_bytes(block[:4],'big')==raw
                    block=zlib.decompress(block[4:])
                assert len(block)==raw
                pos=0
                while pos<raw:
                    count=0
                    for shift in range(0,35,7):
                        b=block[pos]
                        pos+=1
                        count|=(b&127)<<shift
                        if b<128:break
                    assert b<128 and 0<count<=16*1024*1024
                    pos+=count
                    totals[key>>40]+=1
                assert pos==raw
            assert f.tell()==stop
        assert f.tell()==start and totals==[roads,houses] and min(totals)>0
    return dict(bytes=size,sha256=sha,buildings=houses,lines=roads,cells=n)
def main():
    allowed={v['id'] for v in json.loads((ROOT/'catalog.json').read_text())}
    files=list(sys.argv[1:]) or sorted(allowed)
    data={}
    for key in files:
        assert key in allowed
        path=ROOT/'installed'/(key+'.wcity')
        if not path.exists():continue
        row=verify(path)
        print(key,row['buildings'],row['lines'],row['bytes'],flush=True)
        data[key]=row
    print(len(data),'regional packs checked')
    print(json.dumps(data,ensure_ascii=False,indent=2),file=sys.stderr)
if __name__=='__main__':main()
