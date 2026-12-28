# Housing and households

Choose **Homes** and a building style. Set **1–30 floors** with the minus and plus buttons or jump to 2, 6 or 16. The displayed price, places and dwelling count are per building. The row tool repeats the same floor plan. Offices also use the floor selector. Floor count drives height, cost and office employment.

![Seven-floor construction](seven-floors.png)

Open **District → Housing** for the selected place. **N → Housing ledger** opens the nationwide figures. Switch between the district and Poland without moving the map. Select a dwelling size and use the arrows or **Fullest** and **Least full** to see how individual homes are doing. The home browser always refers to the selected district. Inspect a player building to see its residents and the number living above their limits.

![National housing ledger](national-housing.png)

## What is measured

The populated game starts from Statistics Poland's 2025 Local Data Bank counts for [dwellings, series 60811](https://bdl.stat.gov.pl/api/v1/data/by-variable/60811?format=json&unit-level=6&year=2025) and [residential buildings, series 196565](https://bdl.stat.gov.pl/api/v1/data/by-variable/196565?format=json&unit-level=6&year=2025). The two series measure different things. Some districts report more buildings than dwellings. Both totals are retained.

The country starts with **16,162,234 dwellings in 7,102,211 residential buildings** across 3,203 simulation districts. The importer excludes duplicate parent rows and Warsaw subdivisions. It matches 3,191 records directly to the June 2026 population map. Six municipalities changed classification between snapshots. Janów Podlaski, Stanisławów, Małkinia Górna, Staroźreby, Branice and Janów each supply two estimated records split by population, preserving the original totals.

The [local BDOT10k data](../settlements/README.md) contains 457,556 residential footprints in 11 counties covering 22 simulation districts. Their footprint areas exclude holes. Storey counts and procedural styles give a mix of dwelling sizes and a mean height. A missing height falls back to two floors. The game scales this mix to the district's official totals. Simplified borders required twelve nearest-boundary assignments and moved one footprint between Gdańsk and Gdynia. Within three mixed municipalities, the importer assigns the nearest buildings to the town until the estimated capacity share approximates its population share.

In other districts the simulation estimates the mix from the local ratio of dwellings to residential buildings. Small houses average 1.5 floors. Apartment blocks use roughly four flats per floor. The resulting nationwide floor total, dwelling sizes, comfortable limits and occupancies are **model estimates**. A local roof inspection shows an approximate capacity. Mapped polygons and statistical buildings do not have a one-to-one correspondence. No nationwide address-level household register is used. Importing additional local graphics alone leaves the national model unchanged.

## Floors and capacity

Each player building has a 20 × 15.6 m footprint. Gross floor area is 312 m² times storeys. The usable share makes room for walls, stairs and shared spaces. A repeating mix of dwelling sizes fits within that area. The six designs use these game assumptions.

| Style | Usable floor area | Studio / 1-bed / 2-bed / family per 20 | 2 floors | 6 floors | 16 floors |
|---|---:|---|---:|---:|---:|
| Old town | 74% | 2 / 5 / 8 / 5 | 19 | 64 | 170 |
| Modernist | 79% | 3 / 7 / 7 / 3 | 21 | 66 | 177 |
| Brutalist | 77% | 2 / 7 / 9 / 2 | 21 | 64 | 170 |
| Panel | 82% | 4 / 7 / 7 / 2 | 22 | 67 | 180 |
| Glass | 72% | 5 / 8 / 5 / 2 | 19 | 59 | 154 |
| New build | 81% | 3 / 8 / 6 / 3 | 21 | 68 | 180 |

The final three columns are comfortable resident places. Removing or moving a building updates its district. Private investment produces whole dwellings as enough capacity accumulates. An empty start has no inherited housing. Saves written by this build use format 3. Older formats 1 and 2 load with their original visible heights of 2, 6 or 16 storeys, then use the new capacity rules. Keep a backup before using the new save with an older game.

## Overcrowding

| Type | Nominal usable area | Comfortable residents |
|---|---:|---:|
| Studio | 30 m² | 1 |
| One bedroom | 48 m² | 2 |
| Two bedrooms | 65 m² | 3 |
| Family | 98 m² | 5 |

Residents can exceed these limits. Demand is weighted by 1.4, 2.1, 2.8 and 3.7 people per available dwelling respectively, then scaled to the district population. This allows overcrowded studios and spare family rooms in the same town. Population flows keep fractions. Household inspection rounds the population of each district once. The engine tracks four groups per district and computes a dwelling by occupancy rank on demand. Individual ranks can change after a move or a month.

Everyone in an overfilled dwelling loses **10 + 40 × (residents − limit) / residents** quality points. Two people in a studio each lose 30 points. Three people sharing a two-person home each lose 23⅓ points. Within-limit homes have zero direct loss. People without any housing lose 50 points. The district average uses every resident, and the nationwide view combines local losses without offsetting them against vacant homes elsewhere. The resulting district quality affects migration, investment and payroll.

![Crowding in a test settlement](crowding.png)

## Rebuild and verify

The two compact tables are embedded at compile time. Ordinary play requires no BDL calls. To refresh them from the project root on a development machine, use the commands below. The first call downloads and caches official JSON pages under `settlements/raw/bdl/` and checks municipal totals. The second program reads the prepared base and optional county layers. The verifier checks the original 11-county snapshot.

```sh
mkdir -p scratch
export TMPDIR="$PWD/scratch"
python3 settlements/housing/bdl.py
g++ -std=c++23 -O2 -Isrc settlements/housing/stock.cpp src/housing.cpp $(pkg-config --cflags --libs Qt6Gui) -o scratch/housing-stock-tool
scratch/housing-stock-tool > scratch/survey.json
python3 settlements/housing/check.py scratch/survey.json
cmp scratch/survey.json src/survey.json
```

Review any differences before updating `src/survey.json`. The housing unit tests cover all 180 style and floor combinations, conservation of residents across buildings, and direct checks of per-resident losses. The world and interaction tests verify national totals, old saves, floor selection, row placement and the ledger at two screen sizes.
