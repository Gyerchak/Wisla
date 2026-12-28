# Poland starter corridors

**© [OpenStreetMap contributors](https://www.openstreetmap.org/copyright)**. The derived geographic database in `links.json` is available under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). Keep attribution visible and include the license and derivative database when redistributing. Data queried via [Overpass](https://overpass-api.de/api/interpreter) with source timestamps between 2026-12-28 18:31:37 and 18:34:48 UTC.

Each entry gives a mode, a short simulation label and an ordered line of integer [easting, northing] pairs in metres (EPSG:2180, traditional GIS order). Use point-to-segment distances for catchments. The longest simplified straight is about 24 km.

| Label | Length | Interpretation |
|---|---:|---|
| A4 | 668.8 km | Jędrzychowice through Wrocław, Katowice and Kraków to Korczowa. [A4](https://www.openstreetmap.org/relation/114014). |
| S7 | 680.2 km | From the A4 junction at Kraków to Gdynia via Warszawa and the Tricity bypass. Includes overlapping routes, sections of [DK7](https://www.openstreetmap.org/relation/334164) and local connectors where [S7](https://www.openstreetmap.org/relation/112778) is discontinuous. |
| E30 | 685.3 km | Western border at Zgorzelec through Węgliniec, Legnica, Wrocław, Opole, Katowice, Kraków and Przemyśl to Medyka. Uses parts of [EC 57](https://www.openstreetmap.org/relation/20685869) and railway relations 6006795, 4755009, 319206, 319218 and 176889. E30 designates the general east–west corridor. |
| EIP 3504 | 640.6 km | Kraków Główny to Gdynia Główna via the Central Rail Line, Warszawa and Gdańsk, following the [mapped train route](https://www.openstreetmap.org/relation/19817251). |

For aggregate interchange, the roads share [575811, 238574]. The rails meet on different tracks at Kraków Główny, approximately 101 m apart at the retained vertices. The city may serve as a logical interchange. Self-crossings can represent grade separation.

## Rebuild

From this directory, with Python 3, Requests and GDAL Python bindings installed, run the following commands.

```sh
python fetch.py
python build.py
python verify.py
```

The cache under `inputs/` is optional at runtime. It includes a separate exploration folder excluded from the build. Live OSM changes may alter paths and require reviewing terminal selection or updating tests. The shipped SHA-256 digest is `64e8ce3d3bae2608ab4e5ac990df78c162652fc64352f00c2bbf95ea007f3593`.

The builder snaps endpoint hints to actual OSM nodes and follows a shortest path using shared OSM node IDs. Small additional queries in `gaps.py` obtain missing ways around junctions, works and stations. Only active highway classes and railway=rail are eligible. No straight-line joins across missing data. One alignment represents both directions. Turn restrictions, lanes, train movements, timetables, electrification and temporary restrictions are outside this model. Simplification tolerance is 12 m before metre rounding. The geometry is intended for country simulation and is unsuitable for navigation or parcel-level engineering.

Verification checks route lengths, abrupt reversals, expected geographic range and proximity to landmark cities. The checks use approximate city-centre points solely for validation. No commercial game files were read. The inputs and output here are ordinary JSON data, not API schemas, media, scripts or executable packages.

## Bridges and tunnels

Run `python structures.py` after rebuilding the corridors. This step uses the same OSM data and license. It checks the existing links against the source node chains without changing them. For each adjacent node pair it takes explicit `tunnel=yes`, `bridge=yes`, `bridge=viaduct` or `bridge=covered` tags. It merges contiguous sections of the same kind and projects their endpoints onto the corresponding simplified segment. It does not infer a bridge from intersecting lines or assume that every cutting is a tunnel.

- `structures_exact.json` retains all 937 bridge/viaduct runs and 48 tunnel runs. Zero-based vertex indices begin and end are inclusive. Interpolate the start on [begin, begin+1] by beginFraction and the finish on [end-1, end] by endFraction, both measured from the first point of the pair. A long segment can contain several structures. The source endpoints inherit the simplification and rounding error.
- `structures.json` is a coarse option for renderers drawing only full segments. A structure type must cover over half of a segment to mark it. Adjacent marked segments are merged, yielding 34 bridge runs and 3 tunnel runs. This deliberately misses short structures.

In Warszawa, the mapped [Tunel Średnicowy](https://www.openstreetmap.org/way/134646872) lies along EIP 3504 vertices 263–270 (partial), about 2,235 m. The [river crossing](https://www.openstreetmap.org/way/134472124) on segment 272–273 spans about 549 m. Reprojection of both tunnel portals agrees with the original way coordinates within the 12 m simplification tolerance.
