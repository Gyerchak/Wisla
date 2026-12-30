"""Report surveyed vs missing detail without confusing municipal and county counts."""

import argparse
import json

from sources import BASE, LAYERS, ROOT, SETTLEMENTS


def counts(folder, kind):
    return sum(1 for _ in (folder / (kind + ".ndjson")).open("rb"))


def summary(full=False):
    index = json.loads((ROOT / "counties.json").read_text())
    out = dict(counties={}, buildings=675543, streets=250433, coveredPopulation=0, remainingBytes=0)
    if full:
        for kind in LAYERS:
            if out[kind] != counts(SETTLEMENTS, kind):
                raise ValueError(f"Unexpected base count: {kind}")
    for code, meta in index.items():
        local = ROOT / "extra" / code
        old = SETTLEMENTS / "extra" / code
        if code in BASE:
            out["counties"][code] = {"layer": "base"}
        elif old.is_dir() or local.is_dir():
            county = old if old.is_dir() else local
            if (county / "source.json").exists():
                info = json.loads((county / "source.json").read_text())
                if info["county"] != code:
                    raise ValueError("Wrong source code")
                n = {k: info[k]["features"] for k in LAYERS}
            else:
                n = {k: counts(county, k) for k in LAYERS}
            if full:
                from install import verify_grid

                for kind in LAYERS:
                    if verify_grid(county, kind)[0] != n[kind]:
                        raise ValueError(f"{code}: count mismatch")
            out["counties"][code] = {"layer": "extra" if county == old else "national", **n}
            for k in LAYERS:
                out[k] += n[k]
        else:
            out["remainingBytes"] += sum(
                meta[k]["compressed"] + 4096
                for k in LAYERS
                if not (ROOT / "cache" / code / (k + ".gpkg")).exists()
            )
            continue
        out["coveredPopulation"] += meta["population"]
    out["coveredCounties"] = len(out["counties"])
    out["missingCounties"] = sorted(set(index) - set(out["counties"]))
    return out


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", action="store_true", help="Scan installed layer grids")
    args = parser.parse_args()
    result = summary(args.verify)
    target = ROOT / "coverage.json"
    target.with_suffix(".partial").write_text(
        json.dumps(result, ensure_ascii=False, indent=2) + "\n"
    )
    target.with_suffix(".partial").replace(target)
    result.pop("counties")
    print({k: v if k != "missingCounties" else len(v) for k, v in result.items()})
