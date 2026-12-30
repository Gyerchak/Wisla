# Offline buildings, roads and railways

Choose **World atlas → Map packs**, or press **F9**. Type a country or an island name. Select **Install selected** for one or more extracts, or **Install whole atlas** for every missing region and Polish province. Existing installations are reused. The application asks before downloading. Use **Open files** for a matching local `.wcity` or `.osm.pbf`. On Android choose the region before opening its document. Wait for **Ready**, choose a populated start, then zoom into a town or village. Press **F7** to see a 3D snapshot. The empty start keeps its original rules.

![Map manager](../docs/offline-atlas.png)

## What is available

The catalogue covers the 75 atlas groups outside Poland with 69 Geofabrik extracts. Some countries share a source and Spain uses a separate Canary Islands file. The game checks every one of the 72,848 foreign place markers against the source index during data preparation. This is a containment check. Individual streets and houses can be absent, incomplete or dated in the source.

| Data | Source and installation | Download |
|---|---|---|
| Terrain and Poland | Existing core packs and 16 province packs from [0.4.0](https://github.com/Gyerchak/Wisla/releases/tag/v0.4.0) | 2.36 GB including both core maps |
| Prepared regional maps | 45 verified `.wcity` files in [0.5.0](https://github.com/Gyerchak/Wisla/releases/tag/v0.5.0) | 2.21 GB |
| Other regions | 24 OpenStreetMap extracts, converted locally on the device | 32.76 GB at the catalogue date |

Allow for working space during conversion. The largest source is roughly 5.14 GB. Budget approximately six times the source size for a large conversion in addition to the maps already installed. This is a planning estimate. File sizes, RAM demand and processing time depend on the extract and device. Install a smaller selection on space-constrained devices. Completed regions stay available when cancelling. Repeat the command to continue. Verified raw downloads survive interruption during conversion and can be reused. A later source edition can have different contents.

The local conversion list is Austria, Belarus, Belgium, Czechia, Denmark, Finland including Åland, France, Germany, Greece, Hungary, Ireland and Northern Ireland, Italy including San Marino and Vatican City, the Netherlands, Norway, Portugal, Romania, Russia, Slovakia, mainland and Balearic Spain including Gibraltar, Sweden, Switzerland, Turkey, Ukraine and the United Kingdom.

## Measurements and limits

The [prepared file list](ready.json) gives exact per-file counts, sizes and SHA-256 values. Across those 45 files there are 41,294,948 building records, 14,699,947 street or path records and 135,276 rail segments. Adjacent source files can share border features. The renderer suppresses duplicate IDs and keeps the separate outer rings of multipart buildings. These are counts of mapped features, not households or unique physical properties. A total of 2,184,867 buildings have a positive floor count from a tag or a height estimate. The importer recorded 246 incomplete building cases and two incomplete ways.

[The area audit](coverage.json) queried a square about 1 km across centred on each of 7,870 named places in prepared regions. 7,077 returned at least one building and 7,854 returned a street, path or rail segment. A marker can sit away from its settlement. A hit does not establish complete local mapping. The other 24 source files were catalogued and checked for availability. They were not converted for this distribution.

The renderer keeps courtyards, active railways, road classes, available names, widths and explicit building levels. If levels are absent, it estimates floors from height at three metres per floor. If neither field exists the building uses the game's two-floor fallback. Missing outlines are not invented. Power lines, signals, the condition of a property and the identity of its residents cannot be inferred. Rail and street geometry shows the existing layout for local traffic and inspection. The four intercity starter projects are unchanged. Extra layers never add national capacity or housing twice. Multiplayer clients may have different detail installed.

## Source and terms

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), available under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/). [Geofabrik](https://download.geofabrik.de/) provides the public regional files. The [download index](https://download.geofabrik.de/index-v1.json) supplies region names and clipping extents. Our [catalogue](catalog.json) gives the official source URLs, size and MD5 transfer checks for the 29 December 2026 edition. The catalogue retains the original geography even where territorial assignments differ between map sources. The client uses HTTPS and checks the published digest. If a dated source has expired it can use Geofabrik's current edition after retrieving its matching checksum. Prepared maps are checked with SHA-256.

The downloadable regional databases and this derived coverage data are distributed under ODbL 1.0. Preserve attribution when redistributing them. The program and third-party data have separate terms in [NOTICE.md](../NOTICE.md). No public map tile service is used to assemble offline packs. Installing a region requests that named file from GitHub or Geofabrik. Local browsing of installed data does not require the separate live vector service.

## Rebuild or audit

From a built checkout, supply a file matching the chosen catalogue entry. The final argument is the game data directory. This operation does not require a live map service.

```sh
./build/wisla --install-detail mongolia /data/mongolia-261229.osm.pbf .
./build/wisla --install-detail monaco /data/monaco.wcity .
cmake --build build --target audit_regions
./build/audit_regions . > scratch/coverage.json
python3 territory/verify.py monaco mongolia
```

The C++ reader stores sorted node pages in temporary storage, re-reads way and relation blocks, assembles closed building outlines, then indexes features in spatial cells. Neighbouring ways with the same endpoints can form an outer polygon or an inner courtyard. Unresolved ways are skipped. The final pack has a sorted index and compressed blocks. A failed or cancelled import leaves the existing pack intact. The game reads only cells intersecting the viewport. The [independent verifier](verify.py) decompresses blocks and compares all record counts and hashes. The catalogue generator uses GDAL, Requests, the public Geofabrik index and the checked-in atlas. Run `python3 territory/prepare.py --help` for the metadata refresh procedure.
