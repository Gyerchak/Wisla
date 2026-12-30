# Polish building and street packs

**Complete snapshot, 30 December 2026.** The 16 province packs add 15,390,352 operating buildings and 6,379,824 road sections. With the base map, the national totals are **16,113,383 buildings and 6,648,345 road sections across 380 counties**. The additional download is 1,457,018,418 bytes and the expanded grids occupy 5,875,992,594 bytes. These counts include residential and nonresidential buildings.

The base map contains ten city counties and Przeworsk county. This directory covers the other 369 county codes, including the countryside inside mixed municipalities. It uses two real BDOT10k layers per county. The buildings are operating OT_BUBD_A footprints with reported storeys and use where available. OT_SKDR_L supplies operating road axes. A polygon does not establish a household count, a particular façade or the current occupancy of an address.

The source is the [Polish Head Office of Geodesy and Cartography, BDOT10k](https://www.geoportal.gov.pl/pl/dane/baza-danych-obiektow-topograficznych-bdot10k/). Example [Szczecin GeoPackage archive](https://opendata.geoportal.gov.pl/bdot10k/schemat2021/GPKG/32/3262_GPKG.zip). Source identifiers, HTTP Last-Modified, layer checksums, sizes and offsets for all 380 official archives are in `counties.json`. The two-digit province prefix and four-digit county code select the archive. The full ZIP set measured 18,273,781,643 bytes on 30 December 2026. Fetching only the two layers for the missing counties requires 3,118,854,691 response bytes before retries and metadata refresh. Measurement is specific to the indexed edition.

Each provincial pack contains per-county NDJSON data and 1 km cell indexes in the [same format](../settlements/README.md) as the base map. The C++ game streams only nearby cells. A county belongs to exactly one province. Imported geometry may cross cell boundaries. Sources use EPSG:2180 in easting, northing order. These layers are visual and transport detail; they must never be added as extra people or dwelling counts on top of the GUS baseline.

## Offline build

Use Python 3, Requests and GDAL with the GeoPackage driver in a Linux checkout. Run these commands from this directory. The trusted network source is fixed to `opendata.geoportal.gov.pl`. Data production uses no shell content or code from the downloads. Close the game while preparing packs. Keep the 11 core counties in place.

```sh
export TMPDIR="$PWD" PYTHONDONTWRITEBYTECODE=1 GDAL_PAM_ENABLED=NO
python3 fetch.py 3262 --limit 15
python3 install.py 3262
python3 coverage.py --verify
```

For the remaining counties, run the following. The transfer limit is explicit decimal MB for the whole invocation, including retry allowance. The updater uses three concurrent requests by default. The optional --province-first flag completes regions with the fewest outstanding counties first. Local storage must also accommodate expanded SQLite and indexed layers. A changed archive is rejected. Run `python3 sources.py --refresh` to remeasure the complete source index when adopting a new release. Keep a separate clean cache per edition.

```sh
python3 fetch.py --all --province-first --limit 3400
python3 install.py --all
python3 audit.py
python3 coverage.py --verify
python3 provinces.py
python3 provinces.py --verify
```

When running inside an environment requiring static file inspections, inspect the two GeoPackages in `cache/<code>` before converting them. The `--inspected` option gates conversion on successful, matching REA artifact and SQLite reports in the local `inspection.log`. Inspection tooling supplies those records, one JSON object per line. The `--watch` option checks for arriving counties until all requested layers have been published or a `cache/STOP` marker appears. The published `extra/<code>/source.json` records SHA-256 digests of the verified sources and the tile and feature counts.

`fetch.py` reads the exact byte ranges containing the two compressed members, validates the names, archive date, sizes, DEFLATE streams, CRCs and GeoPackage magic, and stores them under fixed names. No package paths are extracted. `install.py` verifies the county TERYT field, layer identifiers, CRS and operating feature counts, calls the existing converter and checks offset continuity and counts before atomically publishing a county. `test.py` compares a rebuild of county 1814 against all four existing game files, using the developer's original GeoPackage cache.

`provinces.py` generates `../dist/national/Poland-XX-2026.1.wmap` for each province and `provinces.json` for the native installer. The format is the base map's 4 MiB qCompress blocks, with SHA-256 for each pack and each expanded file. `--ready` builds complete provinces only. `--smoke` generates a one-county test under the ignored cache and never publishes it as a province.

## Integrity checks

`audit.py` regenerates every new county from its verified GeoPackages. It parses every regenerated JSON record, checks the expected keys and coordinate limits, then compares the bytes of all four files with the published grids. It records SHA-256 values in `digests.json`. Each invocation starts a fresh audit. The repair option preserves the original mismatched file under ignored `cache/rejected/` before replacing it with a validated reproduction. Normal audit mode reports discrepancies without altering installed grids.

The figures in `coverage.json` describe surveyed content in the development checkout. Installed pack coverage on another computer may be smaller. County population is the GUS population of the geographic area, not the number of people identified in the buildings.
