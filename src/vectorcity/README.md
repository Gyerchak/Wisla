# Live international streets

[© OpenStreetMap contributors](https://www.openstreetmap.org/copyright). To report or correct geographic errors, visit [Fix the map](https://www.openstreetmap.org/fixthemap). These public tiles are a best-effort service under the [OSMF vector tile usage policy](https://operations.osmfoundation.org/policies/vector/) and [privacy policy](https://osmfoundation.org/wiki/Privacy_Policy).

See [offline regional maps](../../territory/README.md) for country-scale installation. These use public bulk extracts. An installed map takes priority over live detail.

## What enabling it does

**Stream streets** is opt-in for the current session. At street scale in a populated international view, the game requests the visible map tiles from the configured provider, which receives the requested locations and network metadata. Disable streaming before moving to a location you do not want to disclose. Turning streaming off stops queued and active requests. No live vector tiles are bundled, downloaded in advance, requested in a background bulk job or saved to a transferable game archive.

The default endpoint comes from [Shortbread v1 TileJSON](https://vector.openstreetmap.org/shortbread_v1/tilejson.json). Set `WISLA_VECTOR_URL` before launch to an alternative HTTPS Shortbread XYZ endpoint with placeholders `{z}`, `{x}` and `{y}`. Check that provider's terms and attribution before switching. The native application identifies itself as `Wisla/0.5.0` with its [issue tracker](https://github.com/Gyerchak/Wisla/issues). It sends no player name or private game state.

## Transfer limits

- Only zoom 14 supplies Shortbread v1 building polygons. The game asks for tiles intersecting the visible rectangle below 4 metres per pixel. At most the central 20 visible tiles are serviced. Zoom closer if detail stops toward the edges.
- Panning is debounced. There is one active transfer at most, a delay between downloads, no automatic retries and a session stop on provider errors, including HTTP 429. Turning the layer back on cannot bypass a stop in the current process.
- The provider-specific `vector-cache/` directory stores successful replies atomically for at least 7 days. The memory cache holds 24 tiles. The directory is local, untracked and separate from user saves. Do not distribute or scrape the cache.
- If the live service is unavailable the existing game renderer can still use the independently obtained local layers and sample cells.

## Data limits and tests

The bounded C++ decoder reads vector-tile protobuf directly using Qt Core. Tile geometry is converted from Web Mercator into WGS84 longitude and latitude. Polygon winding identifies courtyards. Strokes and rings are clipped to each tile so overlapping buffers are not drawn twice. Complex buildings can have a seam at tile boundaries. Street labels are matched on shared IDs or matching segments where possible. Label coverage is partial. Rail features do not become roads.

The default source advertises no height or level fields for buildings. The decoder uses level tags or a height-derived estimate for providers supplying those fields. Otherwise floor counts remain unknown and the renderer can use its normal visual fallback. Streamed features are visual data and do not add population, monetized assets or census dwellings to the simulation.

The offline test uses synthetic protobuf data and never requests service tiles. It checks courtyards, names, clipping, levels, malformed lengths and varints, unsupported URL configuration and default opt-out. A separate local viewer displayed one explicitly selected Madrid tile from the official service. It drew 4,756 buildings with 2,015 holes and 1,967 road/path sections including 666 name matches. No live sample is part of the repository.

## Combined coverage

Cached Overpass cells take priority separately for buildings and streets. Their detailed names, widths, levels and uses are retained while a neighbouring tile arrives. Live building polygons inside a covered cell or with a vertex there are suppressed so an overlapping roof does not replace the mapped original. Live streets are split at the boundaries of covered cells, leaving the outside sections available. Unknown source IDs and differing clipping at the two providers can leave small discontinuities at cell boundaries. With live mode disabled the offline query is returned unchanged.
