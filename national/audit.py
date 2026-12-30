"""Reproduce the published grids from verified source and validate every JSON row."""

import argparse
import hashlib
import json
import shutil
import tempfile
import time
from pathlib import Path


from install import INDEX, approved, verify_bytes, convert
from sources import LAYERS, ROOT


def audit(code, repair):
    folder = ROOT / "extra" / code
    source = json.loads((folder / "source.json").read_text())
    digests = {}
    for kind in LAYERS:
        file = ROOT / "cache" / code / (kind + ".gpkg")
        raw = file.read_bytes()
        verify_bytes(raw, INDEX[code][kind])
        if hashlib.sha256(raw).hexdigest() != source[kind]["source_sha256"]:
            raise ValueError(f"Source SHA mismatch: {code} {kind}")
        del raw
        stage = Path(tempfile.mkdtemp(dir=ROOT / "cache"))
        convert(file, code, kind, stage / kind)
        for ext in ["ndjson", "tsv"]:
            name = f"{kind}.{ext}"
            path = folder / name
            old = path.read_bytes()
            new = (stage / name).read_bytes()
            if ext == "ndjson":
                lines = new.splitlines()
                if len(lines) != source[kind]["features"]:
                    raise ValueError("Feature count mismatch")
                expected = (
                    {"points", "levels", "use"}
                    if kind == "buildings"
                    else {"points", "width", "ref", "class"}
                )
                for i, row in enumerate(lines):
                    o = json.loads(row)
                    if set(o) != expected and not (
                        kind == "buildings" and set(o) == expected | {"holes"}
                    ):
                        raise ValueError(f"Unexpected schema {code} {kind} {i}")
                    if not o["points"] or not all(
                        90400 <= x <= 909600 and 90400 <= y <= 909600 for x, y, *_ in o["points"]
                    ):
                        raise ValueError(f"Invalid geometry {code} {kind} {i}")
                del lines
            if old != new:
                if not repair:
                    raise ValueError(f"Rebuild differs: {code} {kind} {name}")
                bad = ROOT / "cache" / "rejected" / code
                bad.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(path, bad / (name + str(time.time_ns())))
                (stage / name).replace(path)
                print("Corrected", code, name, flush=True)
            digests[name] = hashlib.sha256(new).hexdigest()
            if hashlib.sha256(path.read_bytes()).hexdigest() != digests[name]:
                raise ValueError(f"Final bytes mismatch {code} {name}")
            del old, new
    return digests


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--watch", action="store_true")
    parser.add_argument(
        "--repair",
        action="store_true",
        help="Retain mismatches under cache/rejected and replace with validated reconstruction",
    )
    parser.add_argument("--inspected", action="store_true")
    args = parser.parse_args()
    file = ROOT / "digests.json"
    digests = {}
    failed = set()
    while True:
        valid = approved() if args.inspected else None
        for path in sorted((ROOT / "extra").glob("????")):
            c = path.name
            if not c.isdigit() or c in digests or c in failed:
                continue
            if valid is not None and not all(
                (ROOT / "cache" / c / (k + ".gpkg")) in valid for k in LAYERS
            ):
                continue
            try:
                digests[c] = audit(c, args.repair)
                temp = file.with_suffix(".partial")
                temp.write_text(json.dumps(digests, sort_keys=True, indent=2) + "\n")
                temp.replace(file)
                print("Verified", c, len(digests), flush=True)
            except Exception as e:
                failed.add(c)
                print("Failure", c, repr(e), flush=True)
        if (
            not args.watch
            or len(digests) + len(failed) >= 369
            or (ROOT / "cache" / "STOP").exists()
        ):
            break
        time.sleep(8)
    if failed:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
