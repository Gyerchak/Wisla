"""Pack all real county grids by voivodeship for the native Wisła map installer."""

import argparse
import hashlib
import importlib.util
import json
import struct
import zlib
from concurrent.futures import ThreadPoolExecutor

from sources import BASE, LAYERS, ROOT

INDEX = json.loads((ROOT / "counties.json").read_text())
IN_CORE = set(BASE) | {"1814"}
CODES = sorted({c[:2] for c in INDEX})
OUT = ROOT.parent / "dist/national"
MANIFEST = ROOT / "provinces.json"
# This is also the block writer used to create Poland-2026.1.wmap.
SPEC = importlib.util.spec_from_file_location("wisla_map", ROOT.parent / "packaging/release/map.py")
FORMAT = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(FORMAT)


def members(area):
    for code in sorted(set(INDEX) - IN_CORE):
        if code[:2] != area:
            continue
        for kind in LAYERS:
            for ext in ("ndjson", "tsv"):
                yield ROOT / "extra" / code / (kind + "." + ext)


def generate(area, paths, output):
    name = next(r["province"] for code, r in INDEX.items() if code[:2] == area)
    filename = f"Poland-{area}-2026.1.wmap"
    output.mkdir(parents=True, exist_ok=True)
    pack = output / filename
    temp = pack.with_suffix(".partial")
    digests = json.loads((ROOT / "digests.json").read_text())
    spec = {"code": area, "name": name, "filename": filename, "files": []}
    digest = hashlib.sha256()
    with temp.open("wb") as stream, ThreadPoolExecutor(max_workers=2) as pool:
        for path in paths:
            if (
                path.is_symlink()
                or path.stat().st_size <= 0
                or path.resolve().parent != path.parent
            ):
                raise ValueError(f"Bad source: {path}")
            sha = hashlib.sha256()
            size = 0
            with path.open("rb") as f:
                while True:
                    parts = []
                    for _ in range(4):
                        chunk = f.read(FORMAT.CHUNK)
                        if not chunk:
                            break
                        size += len(chunk)
                        sha.update(chunk)
                        parts.append(pool.submit(FORMAT.encode, chunk))
                    if not parts:
                        break
                    for part in parts:
                        blob = part.result()
                        prefix = struct.pack(">I", len(blob))
                        stream.write(prefix)
                        stream.write(blob)
                        digest.update(prefix)
                        digest.update(blob)
            if sha.hexdigest() != digests[path.parent.name][path.name]:
                raise ValueError(f"Unverified or changed grid: {path}")
            spec["files"].append(
                dict(
                    path=path.relative_to(ROOT.parent).as_posix(), size=size, sha256=sha.hexdigest()
                )
            )
    spec.update(sha256=digest.hexdigest(), bytes=temp.stat().st_size)
    if not spec["files"] or not 0 < spec["bytes"] < 2**31:
        raise ValueError("Invalid pack size")
    temp.replace(pack)
    return spec


def verify(spec, output):
    """Read back the exact native QDataStream and qUncompress framing."""
    pack = output / spec["filename"]
    if pack.stat().st_size != spec["bytes"]:
        raise ValueError("Incorrect archive length")
    with pack.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != spec["sha256"]:
            raise ValueError("Invalid archive digest")
        stream.seek(0)
        for record in spec["files"]:
            n = record["size"]
            sha = hashlib.sha256()
            while n:
                length, raw = struct.unpack(">II", stream.read(8))
                if raw != min(n, FORMAT.CHUNK) or not 5 <= length <= FORMAT.CHUNK + 65536:
                    raise ValueError("Invalid block header")
                data = zlib.decompress(stream.read(length - 4))
                if len(data) != raw:
                    raise ValueError("Short block")
                sha.update(data)
                n -= len(data)
            if sha.hexdigest() != record["sha256"]:
                raise ValueError(record["path"])
        if stream.read(1):
            raise ValueError("Unindexed data")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--ready", action="store_true", help="Pack only provinces that are fully installed"
    )
    parser.add_argument(
        "--verify", action="store_true", help="Independently verify every recorded byte"
    )
    parser.add_argument(
        "--smoke", action="store_true", help="Create a one-county test under the ignored cache"
    )
    args = parser.parse_args()
    if args.smoke:
        out = ROOT / "cache/smoke"
        paths = [p for p in members("32") if p.parent.name == "3262"]
        item = generate("32", paths, out)
        (out / "smoke.json").write_text(json.dumps(item, indent=2))
        return
    if args.verify:
        for item in json.loads(MANIFEST.read_text()):
            if [r["path"] for r in item["files"]] != [
                p.relative_to(ROOT.parent).as_posix() for p in members(item["code"])
            ]:
                raise ValueError(f"Incomplete manifest for {item['code']}")
            verify(item, OUT)
            print("Verified", item["code"], item["name"], item["bytes"])
        return
    results = []
    for area in CODES:
        paths = list(members(area))
        if not all(p.is_file() for p in paths):
            if args.ready:
                continue
            raise ValueError("Missing counties in " + area)
        spec = generate(area, paths, OUT)
        results.append(spec)
        print("Pack", area, spec["bytes"], flush=True)
    if not results:
        raise ValueError("No complete provinces")
    temp = MANIFEST.with_suffix(".partial")
    temp.write_text(json.dumps(results, ensure_ascii=False, indent=2) + "\n")
    temp.replace(MANIFEST)


if __name__ == "__main__":
    main()
