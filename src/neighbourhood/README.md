# Neighbourhood details

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). The derived city cells in `samples/` and additional data downloaded by the game are available under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/). Retain attribution and access to the derived database when redistributing. See the [Overpass public service usage guidance](https://dev.overpass-api.de/overpass-doc/en/preface/commons.html).

## What the cells contain

Twelve independent cells cover parts of central Cottbus, Görlitz, Opava, Ostrava, Liberec (two adjoining cells), Žilina, Istanbul, Cairo, London, Berlin and Ulaanbaatar. The OSM base timestamps are 30 December 2026 between 16:38 and 16:40 UTC. The cell filename records the signed integer indices of longitude × 50 and latitude × 100, both rounded down.

The store reads WGS84 positions in longitude, latitude order. It retains closed building ways, street and path axes, names, use classes, mapped levels and explicit widths in metres. Missing level and width tags give zero. Multipolygon relations and their inner courtyards are not reconstructed. Geometry and tags reflect mapping coverage, not an address or dwelling census. Non-operational classes are filtered. The importer omits overlong geometry exceeding 4,096 vertices or half a degree in either direction. A single query suppresses duplicate way IDs across neighbouring cells.

## Privacy and storage

Map queries are offline. Each explicit request for a missing cell sends the selected 0.02° × 0.01° bounding box to the official Overpass HTTPS endpoint. There are no background retries. Only one request may be pending. Additional requests must be eight seconds apart or a minute after HTTP 429. Use this for occasional neighbourhoods. Bulk data needs regional extracts or a separate service.

The store reads embedded samples first and validated `neighbourhoods/` files in the current data directory second. Each received or cached file must fit within 16 MiB, 25,000 ways and 280,000 decoded vertices. Invalid replies and Overpass error messages are not saved. A successful response is written atomically. The in-memory cache holds up to 24 cells. Queries wider or taller than 0.5° or covering over 144 indexed cells return no local geometry.

## Verify

`test.cpp` uses only compiled samples. A stand-alone test with Qt 6.12.1 read 17,110 footprint records and 16,646 roads or paths across the twelve individual queries, including features shared across adjoining cell edges.

Run `sha256sum --check SHA256SUMS` here to check distributed sample bytes. `samples.py` is a one-off development importer requiring Python Requests and GDAL. It selects fixed centre cells from the shared atlas, reuses cached replies and removes unused tags and redundant node IDs and bounds. Running it with an empty cache requests all twelve cells in sequence. Live OSM changes can alter the results.
