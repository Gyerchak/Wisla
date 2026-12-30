"""Offline regression on the prefetched 1814 input cache."""

from pathlib import Path
from tempfile import mkdtemp

from fetch import missing
from install import INDEX, publish
from sources import BASE, LAYERS, ROOT, SETTLEMENTS

assert len(INDEX) == 380
assert sum(v["population"] for v in INDEX.values()) == 37242958
assert len(BASE) == 10 and not any(c in missing(INDEX) for c in (*BASE, "1814"))
cache = SETTLEMENTS / "raw/optional/1814"
out = Path(mkdtemp(dir=ROOT / "cache")) / "test"
publish("1814", cache, out)
for kind in LAYERS:
    for suffix in ["tsv", "ndjson"]:
        name = kind + "." + suffix
        assert (out / name).read_bytes() == (SETTLEMENTS / "extra/1814" / name).read_bytes()
print("1814 reproduces all four game files byte for byte")
