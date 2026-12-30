"""Build the nationwide package and layer index from official ZIP metadata."""

import io
import json
import re
import sys
import time
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from threading import local

import requests

ROOT = Path(__file__).resolve().parent
SETTLEMENTS = ROOT.parent / "settlements"
sys.path.insert(1, str(SETTLEMENTS))
from counties import select  # noqa: E402

BASE = select([])
LAYERS = {"buildings": "OT_BUBD_A", "streets": "OT_SKDR_L"}
HOST = "https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/"
CLIENT = local()


def url(code):
    if not re.fullmatch("[0-9]{4}", code):
        raise ValueError("Bad TERYT")
    return HOST + code[:2] + "/" + code + "_GPKG.zip"


def read_range(code, start, end=None):
    if not hasattr(CLIENT, "session"):
        CLIENT.session = requests.Session()
        CLIENT.session.headers.update(
            {"User-Agent": "Wisla-PolandIndex/1", "Accept-Encoding": "identity"}
        )
    part = str(start) if end is None else f"{start}-{end}"
    with CLIENT.session.get(
        url(code),
        headers={"Range": "bytes=" + part},
        allow_redirects=False,
        timeout=50,
        stream=True,
    ) as response:
        if response.status_code != 206:
            raise ValueError(f"{code}: range request got {response.status_code}")
        r = re.fullmatch(r"bytes (\d+)-(\d+)/(\d+)", response.headers.get("Content-Range", ""))
        if not r:
            raise ValueError(f"{code}: invalid Content-Range")
        a, b, size = map(int, r.groups())
        wanted = (max(0, size + start), size - 1) if end is None else (start, end)
        if (a, b) != wanted or int(response.headers["Content-Length"]) != b - a + 1:
            raise ValueError(f"{code}: unexpected response length")
        data = response.content
        if len(data) != b - a + 1:
            raise IOError("Short transfer")
        return data, size, response.headers["Last-Modified"]


def describe(code):
    for attempt in range(3):
        try:
            tail, n, date = read_range(code, -65536)
            result = {"bytes": n, "modified": date}
            with zipfile.ZipFile(io.BytesIO(tail)) as z:
                for kind, layer in LAYERS.items():
                    members = [
                        m
                        for m in z.infolist()
                        if re.fullmatch(
                            rf"PL\.PZGiK\.[0-9]+\.BDOT10k\.{code}__{layer}\.gpkg", m.filename
                        )
                    ]
                    if len(members) != 1:
                        raise ValueError(f"{code}: {kind} candidates {len(members)}")
                    m = members[0]
                    if m.compress_type != 8 or m.flag_bits & 1:
                        raise ValueError("Unsupported compression")
                    result[kind] = {
                        "name": m.filename,
                        "offset": m.header_offset + n - len(tail),
                        "compressed": m.compress_size,
                        "size": m.file_size,
                        "crc": m.CRC,
                    }
            return code, result
        except Exception as exc:
            if attempt == 2:
                print(code, repr(exc), flush=True)
                return code, None
            time.sleep(2**attempt)


def districts():
    counties = {}
    areas = json.loads((ROOT.parent / "government/areas.json").read_text())
    for file in ("cities", "rural"):
        for city in json.loads((SETTLEMENTS / (file + ".json")).read_text()):
            key = city["teryt"][:4]
            c = counties.setdefault(
                key,
                {
                    "name": areas[city["teryt"][:6]]["county"],
                    "population": 0,
                    "province": city["province"],
                },
            )
            c["population"] += city["pop"]
    return counties


def main():
    areas = districts()
    index = ROOT / "counties.json"
    if index.exists() and "--refresh" not in sys.argv:
        prior = json.loads(index.read_text())
        for code in areas:
            if "bytes" in prior.get(code, {}):
                areas[code].update(prior[code])
    wanted = sorted(c for c in areas if "bytes" not in areas[c])

    def save():
        staged = index.with_suffix(".partial")
        staged.write_text(
            json.dumps(areas, sort_keys=True, ensure_ascii=False, separators=(",", ":")) + "\n"
        )
        staged.replace(index)

    with ThreadPoolExecutor(max_workers=3) as pool:
        for i, (code, details) in enumerate(pool.map(describe, wanted), 1):
            if details:
                areas[code].update(details)
            if i % 20 == 0:
                save()
                print(i, len(wanted), flush=True)
    save()
    good = [v for v in areas.values() if "bytes" in v]
    print(
        "Resolved",
        len(good),
        "of",
        len(areas),
        "total ZIP bytes",
        sum(v["bytes"] for v in good),
        "layers",
        sum(v[k]["compressed"] for k in LAYERS for v in good),
    )
    if len(good) != len(areas):
        sys.exit(1)


if __name__ == "__main__":
    main()
