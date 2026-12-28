# Poland implementation cells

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

## Remaining work in dependency order

1. **Network engineering.** Explicit junctions and interchange ramps, route grades from terrain, stations with catchments and schedules, bridge clearance and shipping fairways. Validate connectivity against crossing and grade-separation fixtures.
2. **Housing and production.** Connect parcel development, employment, energy and supply orders to real district inventories. Calibrate prices, quantities and migration against withheld historical periods. Missing dwelling or occupancy records must remain marked unknown.
3. **Water and land.** Build a drainage graph from a corrected ground model. Add reservoirs, treatment outfalls, pumping head, seasonal weather, soil suitability and licensed mineral layers. Test mass balance before expanding the map.
4. **Visual engine.** Replace the oblique renderer with a streamed GPU terrain mesh, instanced architecture, proper intersections, shadows and material variation. Profile frame times during camera movement and construction on multiple GPUs.
5. **Regional expansion.** Standardize country-specific statistical IDs, tile projections, border crossings and external trading partners. Validate a second country before enabling a custom international rectangle or a European economy.
