"""Small memory-mapped overview levels. 8 bytes/sample. Rerun after fetch.py dem cover."""
import numpy as np, cv2, pathlib, os
os.chdir(pathlib.Path(__file__).parent)
cv2.setNumThreads(3)
n=25600
h=np.memmap('dem.dat','<i2','r',shape=(n,n))
land=np.memmap('cover.dat','u1','r',shape=(n,n))
def resize(src,w,h):
    return cv2.resize(src,(w,h),interpolation=cv2.INTER_AREA)
for scale in (4,16,32):
    size=n//scale
    out=np.memmap(f'overview{scale}.grid','u1','w+',shape=(size,size,8))
    for j in range(0,n,512):
        sl=slice(j,j+512)
        dest=out[j//scale:(j+512)//scale]
        sub=land[sl]
        def avg(src):
            return resize(src,size,512//scale)
        dest[:,:,:2]=avg(h[sl]).view('u1').reshape(len(dest),size,2)
        for k,code in enumerate([10,40,50,80,30,90],2):
            dest[:,:,k]=avg((sub==code).astype('u1')*255)
    out.flush()
    print(scale,out[:,:,2:].mean(axis=(0,1)),flush=True)
