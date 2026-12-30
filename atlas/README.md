# Continental atlas

This snapshot has 76 countries and territory groups. It uses WGS84 longitude first. The east side of the antimeridian in Russia uses longitudes above 180° so the country stays connected across the map. All rings lie within −31.284901° to 191.005382° east and 8.681642° to 81.858710° north. Fill the rings by the odd-even rule to preserve islands, enclaves and holes.

## Sources and changes

- [Natural Earth 1:10m Admin 0](https://github.com/nvkelso/natural-earth-vector/tree/ca96624a56bd078437bca8184e78163e5039ad19/geojson), [public domain](https://www.naturalearthdata.com/about/terms-of-use/). The atlas uses the default layer with its Polish-perspective shapes for Ukraine and Russia and its ISO variants for Morocco and Western Sahara. The outlines follow the selected map sources, without a position on sovereignty. In particular Crimea is in the Ukraine shape. Much of Western Sahara lies in the Moroccan shape in the Natural Earth ISO layer. Northern Cyprus, the buffer zone and UK base polygons are merged into one island-wide Cyprus play area. The Baikonur polygon is included with Kazakhstan. Kosovo has the code XK. Unassigned Bir Tawil has no national group. The atlas excludes remote French, Dutch and Norwegian possessions south of 25° N. Svalbard and Jan Mayen are grouped with Norway. Small islands and harbour edges can be missing at this source scale.
- © [GeoNames](https://www.geonames.org/), [cities1000 gazetteer](https://download.geonames.org/export/dump/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The name and population fields come from GeoNames, with distinct source IDs. Population dates vary. We omit subdivisions of populated places, abandoned, historic and destroyed places, grouped place records, zero counts and locations that cannot be placed inside their own mapped territory. Of the 72,848 exported non-Polish places, 982 have an adjusted display anchor. For these, the original point is in `sourceLon` and `sourceLat`. The placement search samples 32 directions at increasing radii up to 3 km. The map cannot resolve fine shoreline discrepancies. The importer skips 80 candidate points within the atlas extent when no nearby interior anchor exists. This also happens when territorial assignments disagree.
- [World Bank, World Development Indicators, population total SP.POP.TOTL](https://data.worldbank.org/indicator/SP.POP.TOTL), [World Bank open data terms](https://www.worldbank.org/en/about/legal/terms-of-use-for-datasets), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The latest non-null year through 2026 in the December 2026 export is 2025 for all 71 returned groups. The other five groups (AX, EH, GG, JE, VA) lack separate totals in this export. The source definitions can include territory outside the displayed outline.

## Tables

`countries.json` contains 4,884 overview markers including Poland, with population at least 30,000 plus national capitals and selected island or remote groups. `places.json` is the larger index excluding Poland. The two tables share GeoNames IDs and must not be added together. `population.json` contains the separate national headcounts and reference years. Raw city populations are heterogeneous and can overlap. In BE, FI, XK, LI, MK, RO and SM the dense place sum exceeds the World Bank figure. Use national numbers as separate controls, not additional people. Poland's GUS records are a separate baseline. These tables provide boundaries and locations, not street or parcel geometry.

## Regional keys and Polish localities

`admin.json` joins each GeoNames ID in either site table to [region key, region name, county key, county name]. Keys use the country and exact admin fields from each gazetteer record. A missing component is a hyphen. Source codes such as 00 remain literal. Svalbard and Jan Mayen use the NO.SJ prefix. Names come from the GeoNames [admin1CodesASCII and admin2Codes tables](https://download.geonames.org/export/dump/), CC BY 4.0. The join covers 73,013 site IDs, with 1,588 level-one and 10,018 level-two keys including unassigned groups. There are 97 missing region names and 12,886 missing county names. These are explicitly marked unassigned. They do not imply that every country uses the same tiers of government. These keys describe sites without defining administrative boundary polygons.

`polish.json` contains 51,193 additional official locality markers from the [GUGiK PRNG export of 23 December 2026](../settlements/README.md). Each has a PRNG identifier, name, WGS84 position and the exact simulation district TERYT code. Mixed areas use the rural suffix 5. The importer takes official villages, settlements, colonies, forest settlements, standalone hamlets and estates. It excludes subordinate place parts, one unmatched record and the 2,177 points already used for the rural dataset. Ten sites plot outside their own generalized PRG municipal polygons. The verifier reports these IDs. Their original coordinates and registry assignments are retained. The labels carry no population counts and should not be added as independent residents.

## Shared coordinates on Madeira

Two GeoNames records, São Roque (2263228) and Corujeira de Dentro (2268937), share the same coordinates. The game places São Roque at the parish position from [Wikidata Q2652635, revision 2576550340](https://www.wikidata.org/w/index.php?title=Q2652635&oldid=2576550340), 32.67002778° N, 16.92680556° W. This CC0 record links both the parish and settlement IDs. The other marker keeps the original location. Both locations are inside the existing high-resolution terrain window. Source tables preserve the original coordinates.

## Rebuild

Run from this directory with Python, curl and GDAL Python bindings with GEOS. The importer reads cached sources, so inspect downloaded archives before extraction. No raw archives are needed at game startup.

```sh
python3 fetch.py
python3 build.py
# Needs ../settlements/raw/prng.zip from the settlements pipeline
python3 administrative.py
python3 aliases.py
python3 verify.py
sha256sum --check SHA256SUMS
```

GeoNames and World Bank URLs are live snapshots. New releases can change counts or bytes. Review those changes before updating hashes. The verifier reconstructs polygons from the game JSON, checks validity, tests country pairs for overlapping interiors, probes islands and transmeridian locations and checks every exported site against its own polygon.
