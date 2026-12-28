"""Rebuild 2025 GUS BDL counts for the urban/rural units in Wisła."""
import json
from pathlib import Path
import time
from urllib.request import urlopen
from urllib.error import HTTPError

ROOT = Path(__file__).resolve().parent
API = "https://bdl.stat.gov.pl/api/v1/data/by-variable/"
YEAR = 2025


def fetch(variable, page):
    cache = ROOT.parent / "raw/bdl" / f"{variable}-{page}.json"
    cache.parent.mkdir(parents=True, exist_ok=True)
    if cache.exists():
        return json.loads(cache.read_text(encoding="utf-8"))
    url = f"{API}{variable}?format=json&unit-level=6&year={YEAR}&page-size=100&page={page}"
    print(url, flush=True)
    time.sleep(.5)
    try:
        with urlopen(url, timeout=40) as response:
            data = json.load(response)
    except HTTPError as exc:
        if exc.code == 429:
            raise SystemExit("BDL rate limit. Resume after 15 min. Cached pages are reused.") from exc
        raise
    if data["variableId"] != variable or not data["results"]:
        raise ValueError(url)
    cache.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
    return data


def series(variable):
    data = {}
    count = fetch(variable, 0)["totalRecords"]
    for page in range((count + 99) // 100):
        for row in fetch(variable, page)["results"]:
            code = row["id"][2:4] + row["id"][-5:]
            if code in data:
                raise ValueError((code, row))
            data[code] = row
    if len(data) != count:
        raise ValueError((variable, len(data), count))
    return data


def municipal_counts(variable):
    counts = {}
    for code, row in series(variable).items():
        if code[-1] == "8":  # Warsaw districts are included in Warsaw.
            continue
        value, = row["values"]
        number = value["val"]
        if (value["year"] != str(YEAR) or value["attrId"] != 1
                or not isinstance(number, int) or number <= 0):
            raise ValueError((variable, code, row))
        counts[code] = number
    for code, number in counts.items():
        if code[-1] == "3":  # Combined municipalities duplicate components.
            if number != counts[code[:-1] + "4"] + counts[code[:-1] + "5"]:
                raise ValueError(("Component mismatch", variable, code))
    return {k: v for k, v in counts.items() if k[-1] in "1245"}


def totals(data):
    for suffixes in ("14", "25", "1245"):
        subset = [v for k, v in data.items() if k[-1] in suffixes]
        print(suffixes, "units", len(subset), "dwellings/buildings",
              [sum(column) for column in zip(*subset)])


def main():
    # Run from a project checkout containing the prepared GUS population inputs.
    settlements = next(root / "settlements" for root in (ROOT, *ROOT.parents)
                       if (root / "settlements/cities.json").exists())
    pop = {}
    for group in ("cities", "rural"):
        for town in json.loads((settlements / f"{group}.json").read_text(encoding="utf-8")):
            key = town["teryt"]
            if key in pop or len(key) != 7 or not key.isdigit():
                raise ValueError(key)
            pop[key] = town["pop"]
    dwellings = municipal_counts(60811)  # GUS BDL P2166
    buildings = municipal_counts(196565)  # GUS BDL P2909
    if dwellings.keys() != buildings.keys():
        raise ValueError("GUS series cover different municipalities")
    data = {k: [v, buildings[k]] for k, v in dwellings.items()}
    print("GUS 2025")
    totals(data)
    # Six 2025 rural municipalities gained urban components by June 2026.
    # Split each original total once, using the game's urban population share.
    # Allocate the integer remainder to the rural part to conserve each count.
    split = sorted(data.keys() - pop.keys())
    if split != ["0601052", "1412142", "1416052", "1419142", "1602022", "2404032"]:
        raise ValueError(("Review boundary changes", split))
    for code in split:
        urban, rural = code[:-1] + "4", code[:-1] + "5"
        if urban in data or rural in data:
            raise ValueError(("Duplicate split", code))
        values = data.pop(code)
        total = pop[urban] + pop[rural]
        data[urban] = [(n * pop[urban] + total // 2) // total for n in values]
        data[rural] = [n - city for n, city in zip(values, data[urban])]
        print(code, values, "->", urban, data[urban], rural, data[rural])
    if data.keys() != pop.keys() or len(data) != 3203:
        raise ValueError(("Unmatched TERYT codes", data.keys() ^ pop.keys()))
    if [sum(column) for column in zip(*data.values())] != [sum(dwellings.values()), sum(buildings.values())]:
        raise ValueError("National totals changed")
    print("Wisła 2026 boundaries")
    totals(data)
    (settlements.parent / "src/dwellings.json").write_text(json.dumps(data, sort_keys=True, separators=(",", ":")) + "\n",
                                  encoding="utf-8")


if __name__ == "__main__":
    main()
