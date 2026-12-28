# Wisła · Poland

Wisła is a **C++23** transport and economy game built with Qt 6. The engine, interface and housing simulation run natively. Python is used for data preparation and release tooling. The national simulation advances one month at a time. Opening a local area gives you its roads, building tools and optional moving traffic. You can close it without losing projects or interrupting the rest of the country.

![Wisła Poland starting map](docs/start.png)

**[National view](docs/start.png) · [Warszawa](docs/warszawa.png) · [Przeworsk](docs/przeworsk.png) · [Route building](docs/construction.png) · [National accounts](docs/statistics.png)**

## Multiplayer

**F3 → Host a new game** or **Join a game**. Up to eight players can select separate municipalities in Poland, Germany, Czechia and Slovakia. Each player runs local travel, jobs and deliveries. The host manages intercity and international routes. Use a trusted LAN or private VPN. Traffic is unencrypted.

[How to host, join and resume](docs/multiplayer.md) · [Shared network](docs/network.png) · [Additional cities and sources](international/README.md)

## Housing

Choose **Homes** to set a style and 1–30 floors. **District → Housing** opens the household browser. **N → Housing ledger** compares the district with Poland. Everyone sharing an overcrowded dwelling receives a quality-of-life penalty. [Capacities, screenshots, data sources and modelling assumptions](docs/housing.md)

## Government finances

Press **F2** or click the treasury. Manage separate budgets for the selected municipality, county, voivodeship and Poland. Set taxes, fund services and transfer grants. Construction previews identify the paying government. [Budget controls and funding rules](docs/government.md) · [Regional view](docs/region.png)

## Play

[Get the release](https://github.com/Gyerchak/Wisla/releases/latest) and choose your platform. The game uses a separate [Poland-2026.1.wmap](https://github.com/Gyerchak/Wisla/releases/download/v0.3.0/Poland-2026.1.wmap) download (642 MB). Allow about 3.5 GB free during first setup. After the map is installed, play offline.

| System | Package |
|---|---|
| Windows x64 | Setup EXE or portable ZIP |
| macOS on Apple silicon | DMG, ad-hoc signed and not notarized |
| Linux x86-64 | [AppImage, portable archive, DEB, RPM, Arch or container](packaging/linux/README.md) |
| Android ARM64 | Test-signed APK |
| iPhone and iPad ARM64 | Unsigned IPA, requires signing before installation |

The mobile ports are experimental. Use landscape orientation. See [mobile notes](packaging/mobile/README.md) for signing information. No Steam client, game assets or mod files are needed.

1. Choose **Populated country** or **Empty country**. Click a marker, press **F** to search, or click dry land to put a new settlement near a named place. Press **Start simulation**.
2. On the populated map try linking **Poznań** and **Wrocław**. Press **G** for rail, then click each city dot. The tooltip quotes the project cost in millions of złoty. Right-click returns to Inspect. Select the track and compare **Lean**, **Normal** and **Boost** service.
3. Press **Space**. Use **N** to watch the national population and compare the five busiest routes. The top bar counts served journeys and tonnes. The table shows peak demand before rationing. A load above 100% indicates a bottleneck.
4. For a first empty game, select a location, press **L**, place a row of Homes and an Office nearby, then add power, water, treatment, heating and telecom. Run a few months. Repeat in a second place and connect them. Place the ends of routes at district markers to make transfers reliable.
5. In **Economy → Manage budget**, each authority sets its own rate. Choose **State** to change the public share of construction inputs. At 100% public allocation the game draws the largest quantity from your materials stock and stops new private development. At 0% private investment is strongest and construction is exposed to the market price. Player projects always have a public money cost.

### Controls

| Input | Effect |
|---|---|
| Drag, wheel, double-click | Move, zoom at pointer, zoom closer |
| F, Home, Tab, F11 | Search, fit Poland, hide side panel, fullscreen |
| Space, 1× / 3× / 8× buttons | Run, pause or change simulation speed |
| F3 | Host, join or manage multiplayer |
| F2 or click the treasury | Government budgets and policies |
| N or click population | Population chart, access, capacity and route demand |
| L | Enter the selected place or return to country view |
| T or Agents button | Toggle optional sampled traffic in local view. Run time to move. |
| Set home | Reassign the active 6 km traffic area to the current selection |
| R, G, B | Road, rail, remove a player project |
| Enter, Backspace, right-click | Finish chain, remove last point, cancel construction |
| F1, F5, Esc | Field guide, save, close tool or open menu |

Roads support three widths, curves, connected chains, point and axis snapping, bridges and tunnels. For a curve pick start, control, end. Use Move for your buildings. With Inspect active, click an imported roof for its footprint, KŚT use code and available storey count. The layer menu includes elevation, land cover, network load, administrative borders and low detail. Turn tilt off for a plan view.

The active save is `saves/poland.json` under the application data directory, or the project root for a fully prepared development tree. Closing the window saves. Starting another game archives an existing save under `saves/archive/`. Restore a chosen archive by copying it over the active slot while the game is closed. Keep your saves when upgrading.

## Coverage

- Poland uses real metre coordinates in EPSG:2180. The terrain is an 819.2 km square cache at 32 m spacing. Building is restricted to the national polygon. Geometry and route length use projected metres independent of zoom.
- [GUS and GUGiK inputs](settlements/README.md) give 37,242,958 residents on 30 June 2026 in 1,026 cities and 2,177 rural units. Rural locations are representative markers. Empty mode retains names, terrain, water and starter corridors, with no imported population, houses or local streets. COP30 is a surface model and still contains the elevation of existing structures.
- Both starts use A4, the Kraków–Warszawa–Gdynia corridor including S7, DK7 and connecting roads, plus the E30 and EIP 3504 rail alignments. See [mapped alignments, bridge and tunnel sources](transport/README.md). Local streets in the populated start are distinct from national routes.
- Ten city counties and Przeworsk county contain **723,031 operating building footprints and 268,521 street sections**. Included cities are Warszawa, Kraków, Wrocław, Łódź, Poznań, Gdańsk, Katowice, Gdynia, Rzeszów and Sopot. Przeworsk county also covers surrounding towns and villages.
- On a Linux source build with Python and GDAL, select a place outside this coverage in populated mode and press **L → Add county detail**. Confirm the single official Geoportal download. The importer accepts files up to 350 MB each, checks the county and projection, and installs independent 1 km cells. The player can continue building while it runs. The national demographic record stays fixed. Areas without a local pack use land cover and player projects.

## What the simulation models

The [simulation notes](docs/model.md) explain assumptions and limits. Source observations end at the starting snapshot. Occupancy, jobs, budgets, construction prices, service coverage, flows, migration after the start and all projections are game estimates. This prototype has no Google Maps export or dwelling register, and makes no claim to exact housing or a validated demographic forecast.

The renderer is a CPU-based orthographic map with relief shading, extruded buildings, shadows and six selectable architectural treatments. Roofs, windows, trees and unreported heights are illustrative. This build has no photorealistic 3D terrain, continent-wide economy, passenger timetables, full vehicle physics or engineering-grade utility networks. The project is original and independent of the installed games.

## Build and verification

Use a C++23 compiler, CMake, Ninja and Qt 6.4+ Widgets and Network. OpenMP is optional. Python 3 and the system GDAL bindings support the optional county importer. The full GIS rebuild also uses Requests, NumPy and OpenCV. Prepare the full map before running world tests.

```sh
cd Wisla
mkdir -p scratch
export TMPDIR="$PWD/scratch" PYTHONDONTWRITEBYTECODE=1 GDAL_PAM_ENABLED=NO
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 3
./build/wisla --install-map /path/to/Poland-2026.1.wmap .
ctest --test-dir build --output-on-failure
COP30=/path/to/COP30_hh.vrt python3 geography/check.py
python3 government/verify.py
(cd transport && python3 verify.py)
python3 settlements/verify.py
python3 settlements/test_expand.py
```

The six CTest cases cover housing, city workloads, multiplayer TCP sessions, the world simulation, the offscreen UI and government finances. Captures go to `scratch/ui/`. The GIS checks additionally require the original COP30 mosaic and source caches. See [verification](docs/verification.md), [geography credits](geography/README.md) and [implementation cells](docs/cells.md).

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0. Terrain produced using Copernicus WorldDEM-30. Land cover © ESA WorldCover project 2021. Detailed notices are included in [geography/README.md](geography/README.md).
