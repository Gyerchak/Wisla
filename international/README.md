# Cross-border multiplayer areas

Six municipalities fit within the Polish game's existing terrain cache. The areas cover the named municipalities alone. Their populations are independent 2025 observations and must be kept separate from Poland's June 2026 GUS baseline.

| Country | Municipal boundary | Centre | Population | Date | Source revision |
|---|---|---|---:|---|---|
| Germany | [Cottbus / Chóśebuz](https://www.openstreetmap.org/relation/62430) | [admin centre](https://www.openstreetmap.org/node/1628927045) | 95,140 | 2025-12-31 | [Q3214](https://www.wikidata.org/w/index.php?title=Q3214&oldid=2582774892#P1082) |
| Germany | [Görlitz](https://www.openstreetmap.org/relation/409676) | [admin centre](https://www.openstreetmap.org/node/240127287) | 55,065 | 2025-12-31 | [Q4077](https://www.wikidata.org/w/index.php?title=Q4077&oldid=2582775687#P1082) |
| Czechia | [Opava](https://www.openstreetmap.org/relation/437002) | [admin centre](https://www.openstreetmap.org/node/1601511326) | 55,109 | 2025-01-01 | [Q156080](https://www.wikidata.org/w/index.php?title=Q156080&oldid=2582796189#P1082) |
| Czechia | [Ostrava](https://www.openstreetmap.org/relation/437354) | [admin centre](https://www.openstreetmap.org/node/1601523251) | 283,187 | 2025-01-01 | [Q8385](https://www.wikidata.org/w/index.php?title=Q8385&oldid=2588684499#P1082) |
| Czechia | [Liberec](https://www.openstreetmap.org/relation/439073) | [admin centre](https://www.openstreetmap.org/node/1587363366) | 108,090 | 2025-01-01 | [Q146351](https://www.wikidata.org/w/index.php?title=Q146351&oldid=2582795220#P1082) |
| Slovakia | [Žilina](https://www.openstreetmap.org/relation/1859537) | [label](https://www.openstreetmap.org/node/26037035) | 79,873 | 2025-12-31 | [Q25797](https://www.wikidata.org/w/index.php?title=Q25797&oldid=2590042177#P1082) |

Geometry © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), obtained via Overpass, snapshot 2026-12-28 20:05:43 UTC. The derived database in `cities.json` is available under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). Population figures come from [Wikidata structured data](https://www.wikidata.org/wiki/Wikidata:Licensing) under CC0. Each row records the Wikidata revision, P1082 statement identifier and observation date. The importer takes the latest preferred, referenced, dated population statement.

## Build and verification

Run in this directory with Python 3, Requests and the GDAL Python bindings.

```sh
python3 fetch.py
python3 build.py
python3 verify.py
sha256sum -c SHA256SUMS
```

The cache is optional at runtime. New upstream snapshots may change statistics or geometry. Review changed statements before changing expected counts or the checksum.

Coordinates are traditional easting, northing in EPSG:2180 metres for alignment with the base map. The original OpenStreetMap ways must form closed rings. The builder checks polygon validity and centre containment before and after 5 m topology-preserving simplification, then exports vertices at 0.1 m precision. Use odd-even fill for all rings. Liberec contains a hole, while Cottbus, Görlitz and Žilina have detached components. The offline verifier independently tests containment by ray casting, checks every projected vertex against the terrain extent and confirms the dated population snapshot. The database supplies no street addresses, dwelling counts, physical border crossings or national infrastructure.
