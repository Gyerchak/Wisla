"""Install checked Geoportal county layers to the same grid format as Wisła."""

import argparse
import hashlib
import json
import sys
import time
from pathlib import Path
from tempfile import mkdtemp

from osgeo import gdal

from fetch import missing, verify_bytes
from sources import LAYERS, ROOT, url
from buildings import convert  # isort: skip

gdal.UseExceptions()
INDEX = json.loads((ROOT / "counties.json").read_text())


def verify_grid(folder, kind):
    pos = features = cells = 0
    with (folder / (kind + ".ndjson")).open("rb") as data:
        for record in (folder / (kind + ".tsv")).read_text().splitlines():
            x, y, start, size = map(int, record.split())
            if not (90 <= x <= 909 and 90 <= y <= 909 and start == pos and size > 0):
                raise ValueError(f"Invalid index row {record}")
            blob = data.read(size)
            if len(blob) != size or not blob.endswith(b"\n"):
                raise ValueError("Invalid data span")
            features += blob.count(b"\n")
            pos += size
            cells += 1
        if data.read(1) or not features:
            raise ValueError("Unexpected grid size")
    return features, cells


def publish(code, folder, out):
    if code not in INDEX:
        raise ValueError("Invalid TERYT")
    if out.exists() or out.is_symlink():
        raise ValueError(f"Target already exists: {out}")
    out.parent.mkdir(exist_ok=True, parents=True)
    stage = Path(mkdtemp(prefix="stage-", dir=out.parent))
    summary = {"county": code, "source": url(code), "modified": INDEX[code]["modified"]}
    for kind, layer in LAYERS.items():
        path = folder / (kind + ".gpkg")
        if path.is_symlink():
            raise ValueError("Unexpected symlink")
        blob = path.read_bytes()
        verify_bytes(blob, INDEX[code][kind])
        sha = hashlib.sha256(blob).hexdigest()
        del blob
        db = gdal.OpenEx(str(path), gdal.OF_VECTOR | gdal.OF_READONLY, allowed_drivers=["GPKG"])
        table = db.GetLayer()
        if (
            db.GetLayerCount() != 1
            or table.GetName() != layer
            or table.GetSpatialRef().GetAuthorityCode(None) != "2180"
        ):
            raise ValueError(f"Invalid layer {kind} for {code}")
        table.SetAttributeFilter(f"TERYT IS NULL OR TERYT <> '{code}'")
        if table.GetNextFeature() is not None:
            raise ValueError(f"County mismatch {code}")
        table.SetAttributeFilter("KATEGORIAISTNIENIA='eksploatowany'")
        expected = table.GetFeatureCount()
        table = None
        db = None
        convert(path, code, kind, stage / kind)
        count, cells = verify_grid(stage, kind)
        if count != expected:
            raise ValueError(f"Incomplete {kind} in {code}")
        summary[kind] = {"features": count, "cells": cells, "source_sha256": sha}
    (stage / "source.json").write_text(json.dumps(summary, indent=2) + "\n")
    stage.rename(out)
    print(f"Published {code}", flush=True)


def approved():
    log = ROOT / "inspection.log"
    if not log.is_file():
        return set()
    ok = set()
    for line in log.read_text().splitlines():
        report = json.loads(line)
        path = ROOT / report["file"]
        if (
            not report["failed"]
            and path.is_file()
            and report["bytes"] == path.stat().st_size
            and ["artifact", "ok"] in report["checks"]
            and ["sqlite", "ok"] in report["checks"]
        ):
            ok.add(path)
    return ok


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("codes", nargs="*")
    parser.add_argument("--all", action="store_true", help="Install all staged counties")
    parser.add_argument(
        "--inspected",
        action="store_true",
        help="Only process files with matching REA checks in inspection.log",
    )
    parser.add_argument(
        "--watch", action="store_true", help="Check for additional files every 5 seconds"
    )
    args = parser.parse_args()
    if __debug__ is False:
        parser.error("Importer requires Python assertions")
    if not (args.all or args.codes) or any(c not in INDEX for c in args.codes):
        parser.error("Use --all or valid four-digit TERYTs")
    skipped = set()
    while True:
        valid = approved() if args.inspected else None
        pending = [code for code in missing(INDEX) if args.all or code in args.codes]
        for c in pending:
            folder = ROOT / "cache" / c
            paths = [folder / (kind + ".gpkg") for kind in LAYERS]
            if c in skipped or not all(p.is_file() for p in paths):
                continue
            if valid is not None and not all(p in valid for p in paths):
                continue
            try:
                publish(c, folder, ROOT / "extra" / c)
            except Exception as e:
                print("Failed", c, repr(e), flush=True)
                skipped.add(c)
        pending = [code for code in missing(INDEX) if args.all or code in args.codes]
        if not args.watch or not pending or (ROOT / "cache" / "STOP").exists():
            break
        time.sleep(5)
    print("Remaining", len(pending), "failed", sorted(skipped), flush=True)
    if pending:
        sys.exit(1)


if __name__ == "__main__":
    main()
