# Implementation and verification

| Cell | Working result | Verification |
|---|---|---|
| 01 · Ground | COP30, land cover, PRG build mask, three overview resolutions | `geography/check.py` |
| 02 · Settlements | GUS demographic baseline, TERYT identities, PRNG locations | `settlements/verify.py` |
| 03 · Starter network | Two road and two rail alignments with tagged bridges and tunnels | `transport/verify.py`, `transport/structures.py` |
| 04 · National flow | District access, shortest time, freight and passenger demand, constrained throughput, service levels | `tests/check.cpp`, country statistics |
| 05 · Construction | Routes, lots, rows, density and style, relocation and removal | `tests/interaction.cpp` |
| 06 · Economy | Private investment, input pricing, materials, tax and upkeep | Monthly world checks and Economy tab |
| 07 · People and water | Births, deaths, migration, service ratios, runoff and quality | Migration balance and supply checks |
| 08 · Local view | Indexed BDOT10k, footprint inspection, traffic within the active region | Warszawa and Przeworsk captures |
| 09 · Expansion | Optional county ZIP validation, 1 km indexes and atomic publication | Przeworsk import and importer unit tests |
| 10 · Persistence | Atomic saves, prior-game archives, offscreen smoke test | State equality for populated and empty games |
| 11 · Government | TERYT-based treasuries, public services, grants, fiscal forecast and automatic project funding | `tests/finance.cpp`, `government/verify.py`, [budget guide](government.md) |
| 12 · Atlas | 76 territory groups, 4,719 additional centres, locality search and map saves | `atlas/verify.py`, `tests/atlas.cpp` |
| 13 · Local inventory | Indexed Polish street and building data in all counties, calibrated residential summaries | `national/coverage.py --verify`, `settlements/housing/check.py` |
| 14 · Freight | Production, depots, service orders, market surplus and construction stocks | `src/supply/test.cpp`, [monthly quantities](../src/supply/README.md) |
| 15 · Engineering | Parallel alignments, grade surveys, street grids, operations and utility links | `tests/construction.cpp` |
| 16 · International play | Independent municipalities, national policy, shared investment and transport | `tests/multiplayer.cpp` |
| 17 · Local maps | Neighbourhood import, visible vector tiles and 3D snapshots | CTest neighbourhood, vectorcity, flyover, streets and interaction |
| 18 · Offline atlas | Country extracts, named roads, multipart buildings, courtyards and active rail alignments | `osmreader`, `cellpack`, `osm_import`, `osm_paged`, `territory`, `map_fetch` and [the regional readback](../territory/coverage.json) |

## Limits

Local utility flows use service capacities. Bridges and shipping need further engineering checks for grade, clearance and navigability. Regional data quality varies with OpenStreetMap coverage. Statistical calibration outside Poland, complete historical architecture, a continuous GPU-rendered street scene, and detailed vehicle and traffic rule editors remain open.
