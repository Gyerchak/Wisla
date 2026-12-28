# Municipal boundaries

The official [GUGiK state boundaries register](https://www.geoportal.gov.pl/pl/dane/panstwowy-rejestr-granic-prg/) provides the [administrative units ZIP](https://opendata.geoportal.gov.pl/prg/granice/00_jednostki_administracyjne.zip). The server reported 18 December 2026 as its last modification. Only the A03 municipality shapefile components and the A02 county name table and encoding file are required. The fetcher reads those components by byte range, verifies each ZIP CRC and caches them under `prg/`.

Run in this directory with Python 3, Requests and the system GDAL Python bindings.

```sh
python3 fetch.py
sha256sum --check SHA256SUMS
python3 build.py
python3 verify.py
```

The official archive changes over time. Review mismatches before replacing this snapshot. Only `areas.json` is read by the game.

The six-digit key is the first six characters of the PRG municipality identifier. This joins a mixed municipality’s urban and rural reference rows under the same jurisdiction. Its four-digit prefix identifies the county and its first two digits the voivodeship. Each entry contains the PRG name, full county label and closed polygon rings, including holes. Apply odd-even containment across all rings. Coordinates are EPSG:2180 metres, easting first. Individual polygons use 15 m topology-preserving simplification then metre rounding. Shared edges can differ slightly, so classifications on a boundary are approximate.

The snapshot includes 2,479 municipalities and 380 county identifiers. All 3,203 city and rural reference markers matched by identifier and independent ray casting after rounding. Unsimplified municipal area totals 313,731.188 km², consistent with the separate voivodeship union. REA could not inspect SHP or DBF components. ZIP checks, GDAL reads and the game-format verification were carried out separately.
