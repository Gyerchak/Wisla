"""Write the continental extension with the existing block encoding."""
import hashlib
import importlib.util
import json
from pathlib import Path
import struct
from concurrent.futures import ThreadPoolExecutor

root = Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('packer',root/'packaging/release/map.py')
module=importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
package={'name':'Continents-2026.1.wmap','files':[]}
target=root/'dist'/package['name']
target.parent.mkdir(exist_ok=True)
sha=hashlib.sha256()
with target.open('wb') as stream, ThreadPoolExecutor(4) as pool:
    for name in ['landscape/relief.grid','landscape/land.grid','landscape/centres.json','landscape/centres.grid','landscape/README.md','geography/License-COPDEM-30.pdf']:
        path=root/name
        with path.open('rb') as f:
            data=f.read()
        parts=[data[i:i+module.CHUNK] for i in range(0,len(data),module.CHUNK)]
        for block in pool.map(module.encode,parts):
            piece=struct.pack('>I',len(block))+block
            stream.write(piece)
            sha.update(piece)
        package['files'].append(dict(path=name,size=len(data),sha256=hashlib.sha256(data).hexdigest()))
package.update(bytes=target.stat().st_size,sha256=sha.hexdigest())
(root/'landscape/pack.json').write_text(json.dumps(package,indent=2)+'\n')
print(package['bytes'],package['sha256'])
