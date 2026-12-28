"""Fetch the original GUS, PRNG and BDOT10k open data archives."""
from pathlib import Path
from subprocess import run
from zipfile import ZipFile
from hashlib import file_digest
import sys

raw = Path(__file__).resolve().parent/'raw'
raw.mkdir(exist_ok=True)
urls={
    'gus.zip':'https://stat.gov.pl/download/gfx/portalinformacyjny/pl/defaultaktualnosci/5468/6/41/1/ludnosc_stan_i_struktura_30.06.2026.zip',
    'prng.zip':'https://opendata.geoportal.gov.pl/prng/PRNG_MIEJSCOWOSCI_SHP.zip'
}
from counties import select
for county,name in select(sys.argv[1:]).items():
    urls[name]=f'https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/{county[:2]}/{county}_GPKG.zip'

for name,url in urls.items():
    path=raw/name
    if not path.exists():
        temp=path.with_suffix('.partial')
        run(['curl','-fSL','--retry','3','--continue-at','-','--output',str(temp),url],check=True)
        with ZipFile(temp) as archive:
            if bad:=archive.testzip():
                raise ValueError(f'Invalid CRC in {bad}')
        temp.rename(path)
    with path.open('rb') as fp:
        print(file_digest(fp,'sha256').hexdigest(), ' raw/'+name)
