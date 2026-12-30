"""Stage the two BDOT10k data layers by HTTPS byte range; never extract member paths."""

import json
import struct
import sys
import threading
import time
import zlib
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor, as_completed

from sources import BASE, LAYERS, ROOT, SETTLEMENTS, read_range


def missing(info):
    return [
        c
        for c in sorted(info, key=lambda c: (int(c[2:]) < 61, -info[c]["population"]))
        if c not in BASE
        and not (SETTLEMENTS / "extra" / c).exists()
        and not (ROOT / "extra" / c).exists()
    ]


def verify_bytes(data, meta):
    if (
        len(data) != meta["size"]
        or zlib.crc32(data) != meta["crc"]
        or data[:16] != b"SQLite format 3\0"
        or data[68:72] not in (b"GPKG", b"GP10", b"GP11")
    ):
        raise ValueError("Invalid data, size or CRC")


def save(code, record, kind):
    meta = record[kind]
    dest = ROOT / "cache" / code / (kind + ".gpkg")
    if dest.exists():
        return
    if not 0 < meta["size"] <= 650_000_000 or meta["compressed"] > 170_000_000:
        raise ValueError("Invalid layer size")
    start = meta["offset"]
    raw, n, date = read_range(code, start, start + meta["compressed"] + 4095)
    if n != record["bytes"] or date != record["modified"]:
        raise ValueError("Archive changed. Refresh metadata")
    if raw[:4] != b"PK\x03\x04" or raw[8:10] != b"\x08\x00":
        raise ValueError("Invalid local header")
    a, b = struct.unpack_from("<HH", raw, 26)
    if raw[30 : a + 30].decode() != meta["name"]:
        raise ValueError("Unexpected member")
    pos = a + b + 30
    decoder = zlib.decompressobj(-15)
    data = decoder.decompress(raw[pos : pos + meta["compressed"]], meta["size"] + 1)
    if not decoder.eof:
        raise ValueError("Invalid deflate stream")
    verify_bytes(data, meta)
    dest.parent.mkdir(parents=True, exist_ok=True)
    temp = dest.with_suffix(".partial")
    with temp.open("xb") as f:
        f.write(data)
    temp.replace(dest)


class RetryBudget:
    def __init__(self, budget):
        self.budget = budget
        self.lock = threading.Lock()

    def spend(self, n):
        with self.lock:
            if self.budget < n:
                return False
            self.budget -= n
            return True


def process(code, record):
    for k in LAYERS:
        for attempt in range(4):
            try:
                save(code, record, k)
                break
            except Exception as e:
                if attempt == 3 or not retries.spend(record[k]["compressed"] + 4096):
                    raise
                print("Retry", code, k, repr(e), flush=True)
                time.sleep(3 * 2**attempt)
    return code


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("codes", nargs="*")
    parser.add_argument("--all", action="store_true")
    parser.add_argument("--province-first", action="store_true")
    parser.add_argument("--workers", type=int, default=3, choices=range(1, 9))
    parser.add_argument("--limit", type=int, required=True, help="Maximum MB to transfer")
    args = parser.parse_args()
    info = json.loads((ROOT / "counties.json").read_text())
    wanted = missing(info)
    if not args.all:
        if not args.codes or any(c not in info for c in args.codes):
            parser.error("Specify four-digit TERYTs or --all")
        wanted = [c for c in wanted if c in args.codes]
    amount = sum(
        info[c][k]["compressed"] + 4096
        for c in wanted
        for k in LAYERS
        if not (ROOT / "cache" / c / (k + ".gpkg")).exists()
    )
    if args.province_first:
        from collections import Counter

        remaining = Counter(c[:2] for c in wanted)
        wanted.sort(key=lambda c: (remaining[c[:2]], c[:2], -info[c]["population"]))
    print("Counties", len(wanted), "bytes", amount, flush=True)
    if amount > args.limit * 1_000_000:
        parser.error("Exceeds transfer limit")
    retries = RetryBudget(args.limit * 1_000_000 - amount)
    failures = []
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        items = {pool.submit(process, c, info[c]): c for c in wanted}
        for f in as_completed(items):
            c = items[f]
            try:
                print("Staged", f.result(), flush=True)
            except Exception as e:
                failures.append(c)
                print("Failed", c, e, flush=True)
    if failures:
        sys.exit(1)
