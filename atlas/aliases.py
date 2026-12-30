"""Alternative source labels for the overview settlement search."""
import json,zipfile,unicodedata
from pathlib import Path
src=Path(__file__).parent
wanted={c["id"] for n in json.loads((src/"countries.json").read_text()) for c in n["cities"]}
result={}
with zipfile.ZipFile(src/"cache/cities1000.zip") as z:
    for row in z.open("cities1000.txt"):
        if row.split(b'\t',1)[0].decode() not in wanted:continue
        row=row.decode().split('\t')
        aliases=[row[1],row[2],*row[3].split(',')]
        result[row[0]]='|'.join(sorted({unicodedata.normalize("NFC",s) for s in aliases if 3<=len(s)<=45}))
assert 'Ulaanbaatar' in result['2028462']
(src/'aliases.json').write_text(json.dumps(result,ensure_ascii=False,separators=(',',':'),sort_keys=True)+'\n')
