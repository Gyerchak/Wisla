"""Fetch the original atlas inputs into the project-local cache."""
from pathlib import Path
from subprocess import run

cache = Path(__file__).resolve().parent / "cache"
cache.mkdir(exist_ok=True)
ne = ("https://raw.githubusercontent.com/nvkelso/natural-earth-vector/"
      "ca96624a56bd078437bca8184e78163e5039ad19/geojson/ne_10m_admin_0_countries")
urls = {
    "countries.geojson": ne + ".geojson",
    "pol.geojson": ne + "_pol.geojson",
    "iso.geojson": ne + "_iso.geojson",
    "cities1000.zip": "https://download.geonames.org/export/dump/cities1000.zip",
    "admin1CodesASCII.txt": "https://download.geonames.org/export/dump/admin1CodesASCII.txt",
    "admin2Codes.txt": "https://download.geonames.org/export/dump/admin2Codes.txt",
    "worldbank.json": ("https://api.worldbank.org/v2/country/all/indicator/SP.POP.TOTL"
                       "?date=2020:2026&format=json&per_page=3000"),
}
for name, url in urls.items():
    path = cache / name
    if not path.exists():
        part = path.with_suffix(path.suffix+".partial")
        run(["curl", "-fLSs", "--retry", "3", "-o", str(part), url], check=True)
        part.rename(path)
    print(path.name, path.stat().st_size)
