# Population and building data for Wisła

All projected coordinates are EPSG:2180 metres, easting first. The game reads the prepared files directly.

## National population

[Statistics Poland (GUS), population as of 30 June 2026](https://stat.gov.pl/obszary-tematyczne/ludnosc/ludnosc/ludnosc-stan-i-struktura-oraz-ruch-naturalny-w-przekroju-terytorialnym-w-2026-r-stan-w-dniu-30-czerwca,6,41.html), published 15 October 2026. Table III contains municipal population and first-half 2026 vital events and migration. Table 8 provides an independent urban count. The import identifies the urban and rural components separately and skips their combined parent rows. The event fields are **six-month counts**. Arrivals and departures refer to internal migration. Immigrants and emigrants refer to international migration.

[Head Office of Geodesy and Cartography (GUGiK) PRNG locality export](https://opendata.geoportal.gov.pl/prng/PRNG_MIEJSCOWOSCI_SHP.zip), snapshot dated 23 December 2026. The 1,026 city names and TERYT codes in `cities.json` match both sources, mapping mixed municipality type 3 to its urban component 4. City population totals 22,094,850.

The 2,177 records in `rural.json` total 15,148,108 people in rural municipalities and rural components of mixed municipalities. Each marker represents an aggregate. To keep it on a real named settlement and separate from any central city, the importer chooses the official village, colony or settlement nearest the arithmetic mean of those places within that rural unit. This is a visualization choice. The `anchor` identifies that place. Its own population is unknown here. Combined population matches the GUS national total of **37,242,958**.

## Local detail

[GUGiK BDOT10k](https://www.geoportal.gov.pl/pl/dane/baza-danych-obiektow-topograficznych-bdot10k/), schema 2021, operating features only. County package dates below are server last-modified dates. Individual records can be older.

| County | TERYT | Package date | Buildings | Road sections |
|---|---|---|---:|---:|
| [Kraków](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/12/1261_GPKG.zip) | 1261 | 2026-10-03 | 88,998 | 31,790 |
| [Gdynia](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/22/2262_GPKG.zip) | 2262 | 2026-12-01 | 27,790 | 14,099 |
| [Warszawa](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/14/1465_GPKG.zip) | 1465 | 2026-10-31 | 164,825 | 61,650 |
| [Wrocław](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/02/0264_GPKG.zip) | 0264 | 2026-10-03 | 68,925 | 27,506 |
| [Łódź](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/10/1061_GPKG.zip) | 1061 | 2026-10-03 | 95,824 | 24,523 |
| [Poznań](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/30/3064_GPKG.zip) | 3064 | 2026-12-06 | 80,084 | 25,429 |
| [Gdańsk](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/22/2261_GPKG.zip) | 2261 | 2026-10-03 | 51,221 | 26,228 |
| [Katowice](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/24/2469_GPKG.zip) | 2469 | 2026-11-17 | 50,964 | 21,356 |
| [Rzeszów](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/18/1863_GPKG.zip) | 1863 | 2026-10-03 | 42,799 | 15,155 |
| [Sopot](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/22/2264_GPKG.zip) | 2264 | 2026-11-20 | 4,113 | 2,697 |

The ten pilot counties contain 675,543 operating buildings and 250,433 road sections. The data are local visual detail. The nationwide counts remain in the population files.

Building footprints come from OT_BUBD_A. The outer ring is in `points` and interior rings in `holes` where present. `levels` is the rounded reported floor count with zero for unknown. `use` is KODKST (110 means residential). OT_SKDR_L road axes include `width` in metres (0 unknown), `class` and `ref` (name, number or empty). These are generalized topographic records. They do not establish individual addresses, dwelling counts, occupancy, current lane layouts, façade styles or Google Maps equivalence.

Each headerless TSV row covers a 1 km cell and stores east index, north index, absolute byte offset and byte length for a UTF-8 NDJSON block. Each object occurs once, assigned by centroid. Read neighbouring cells to include objects crossing the viewport boundary.

## Rebuild

From this directory, using curl, Python and GDAL bindings with XLS, SHP and GeoPackage drivers, run the following.

```sh
python fetch.py
sha256sum -c SHA256SUMS
python cities.py
python buildings.py
python verify.py
```

The raw archives and extracted source files live under `raw/`. The two GUGiK download endpoints are rolling datasets. If hashes change, use a fresh raw directory and review changed TERYT matches and source dates. To add more counties, supply the same additional four-digit powiat TERYT codes to both fetch.py and buildings.py. Rebuilding replaces the two entire local layers. Keep the game closed until both indices are complete. Two workers process separate counties. Intermediate files under raw/export allow the merger to stream adjacent county data into shared cells. The game uses only the top-level prepared data files.

REA identified the downloaded ZIP packages and SQLite GeoPackages. Legacy Excel sheets were unsupported by /rea and were checked with the GDAL XLS reader and cross-table totals.

## Add a county on demand

The Linux game invokes `python3 settlements/expand.py 1814` from the project directory when the player requests Przeworsk county. Replace `1814` with another four-digit TERYT county code appearing in the supplied GUS data. The command needs Python 3 and the system GDAL Python bindings. Existing county imports and the ten base counties return immediately. The command never downloads a neighbour or a national archive.

For a new county, this requests its single BDOT10k GPKG ZIP from the GUGiK HTTPS host. Redirects, unknown lengths and archives over 350 MB are rejected. The utility checks archive sizes, CRCs, GeoPackage headers, layer names, TERYT and CRS. It caches the package and the two selected SQLite files in `raw/optional/<code>/`. The two indexes and two NDJSON layers are built together in a staging directory and renamed into `extra/<code>/` after completion. Nothing is added to the base datasets. Standard output reports progress. Errors use standard error and a nonzero exit status. Rerunning after a network interruption starts a new request. To verify the contents run `python3 settlements/verify.py`.

The included [Przeworsk county package](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/18/1814_GPKG.zip) was downloaded separately before import for REA inspection. Its 60,092,670-byte ZIP was last modified 3 October 2026 and has SHA-256 `b352be77b3c6619e383593fb402e83f0eb93824a10c5faeda6fa22c029722e49`. Import and repeat no-op tests passed. GDAL counts independently matched all 47,488 operating buildings and 18,088 operating street sections. Both grids have detail in the central cells of Przeworsk, Kańczuga, Sieniawa and Jawornik Polski. A live HTTP HEAD request confirmed the size. The automated download tests in `test_expand.py` use simulated response bodies and check bad codes, redirect rejection, size limits and incomplete transfers.
