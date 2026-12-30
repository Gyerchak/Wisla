# Wisła · Continental atlas

Build a rail connection from Berlin to Warsaw. Choose stops, set departures and watch how much freight gets through. Then go down to a single street, add housing or improve a water main. These decisions affect the same monthly world simulation.

Wisła is a **native C++23** transport and economy game with a Qt 6 interface. Python prepares geographic data and packages releases. The playable prototype covers Poland and a second, connected map with 76 countries and territory groups across Europe, the Mediterranean, North Africa, Turkey, the Caucasus, Central Asia, Russia and Mongolia.

![Perspective view of central Warsaw in the game](docs/warsaw-flight.png)

**[Atlas](docs/whole-atlas.png) · [Find a town](docs/place-picker.png) · [Street grid](docs/grid.png) · [Rail operations](docs/operations.png) · [Trade](docs/supply.png) · [Utilities](docs/services.png)**

## Multiplayer

Choose the same map, then **F3 → Host a new game** or **Join a game**. Up to eight players can select separate areas in different countries. Each player runs local travel, jobs and deliveries. The host manages the shared clock, national policies and intercity and international routes. Use a trusted LAN or private VPN. Traffic is unencrypted.

[How to host, join and resume](docs/multiplayer.md) · [Shared network](docs/network.png) · [Atlas sources](atlas/README.md)

## Housing

Choose **Homes** to set a style and 1–30 floors. **District → Housing** opens the household browser. **N → Housing ledger** compares the district with the whole map. Everyone sharing an overcrowded dwelling receives a quality-of-life penalty. [Capacities, screenshots, data sources and modelling assumptions](docs/housing.md)

## Government finances

Press **F2** or click the treasury. Manage separate budgets for the selected municipality, county, region and state. Each atlas country sets its own public allocation. The host funds cross-border links through the international works account. Set taxes, fund services and transfer grants. Construction previews identify the paying government. [Budget controls and funding rules](docs/government.md) · [Regional view](docs/region.png)

## Play

[Download Wisła 0.5.0](https://github.com/Gyerchak/Wisla/releases/tag/v0.5.0) and choose a package below. First launch offers verified downloads or offline import of both [Poland](https://github.com/Gyerchak/Wisla/releases/download/v0.4.0/Poland-2026.1.wmap) and [Continents](https://github.com/Gyerchak/Wisla/releases/download/v0.4.0/Continents-2026.1.wmap). Allow 4 GB free for the core maps. The Poland pack is unchanged from 0.3.0.

Choose **Full Poland** on first launch or **Map packs → Download all** for building and street detail in all 380 counties. The 16 provincial downloads add 1.46 GB compressed and 5.88 GB installed. Use **Open files** for offline installation. Allow 10 GB free for the core maps with full Polish detail. [Each province](docs/region-packs.png) works independently. The simulation includes the national housing summary even if you install only one province.

For the rest of the map, use **World atlas → Map packs** or press **F9**. Select a region or choose **Install whole atlas**. The game can install mapped buildings, street axes and railways across the full playable extent. The 45 prepared packs take 2.21 GB. The 24 remaining regional downloads use about 32.76 GB and are indexed on the device. Read [coverage, disk requirements and file import](territory/README.md) before installing the entire set.

**[Offline map manager](docs/offline-atlas.png) · [Monaco](docs/monaco-flight.png) · [Belgrade](docs/belgrade.png) · [Erdenet](docs/erdenet.png) · [Ulaanbaatar](docs/ulaanbaatar.png)**

| System | Package |
|---|---|
| Windows x64 | Setup EXE or portable ZIP |
| macOS on Apple silicon | DMG, ad-hoc signed and not notarized |
| Linux x86-64 | [AppImage, portable archive, DEB, RPM, Arch or container](packaging/linux/README.md) |
| Android ARM64 | Test-signed APK |
| iPhone and iPad ARM64 | Unsigned IPA, requires signing before installation |

The mobile ports are experimental. Use landscape orientation. See [mobile notes](packaging/mobile/README.md) for signing information. No Steam client, game assets or mod files are needed.

1. Pick **Poland** or **World atlas**. In the atlas, use **F4** to select a country and 50–1,000 km starting square. Zoom in and select a site. Choose **Populated country** or **Empty country**. Click a marker, press **F** to search, or click dry land to put a new settlement near a named place. Press **Start simulation**.
2. On the populated map try linking **Poznań** and **Wrocław**. Press **G** for rail, then click each city dot. The tooltip quotes the project cost in millions of złoty. Right-click returns to Inspect. Select the track and compare **Lean**, **Normal** and **Boost** service. Press **F8** with a route selected for the timetable, elevation profile, upgrades and utilities.
3. Press **Space**. Use **N** to watch the national population and compare the five busiest routes. The top bar counts served journeys and tonnes. The table shows peak demand before rationing. A load above 100% indicates a bottleneck.
4. For a first empty game, select a location, press **L**, place a row of Homes and an Office nearby, then add power, water, treatment, heating and telecom. Run a few months. Repeat in a second place and connect them. Place the ends of routes at district markers to make transfers reliable.
5. In **Economy → Manage budget**, each authority sets its own rate. Choose **State** to change the public share of construction inputs. At 100% public allocation the game draws the largest quantity from your materials stock and stops new private development. At 0% private investment is strongest and construction is exposed to the market price. Player projects always have a public money cost.

### Controls

| Input | Effect |
|---|---|
| Drag, wheel, double-click | Move, zoom at pointer, zoom closer |
| F, Home, Tab, F11 | Search, fit the map, hide side panel, fullscreen |
| Space, 1× / 3× / 8× buttons | Run, pause or change simulation speed |
| F3 | Host, join or manage multiplayer |
| F4 | Enter the atlas during setup or open the place finder |
| F6 | Compare national depots, imports, exports and production orders |
| F7 | Open a local 3D snapshot. Orbit by dragging, pan with WASD, return with Esc |
| F8 | Configure a selected route |
| F9 | Manage offline buildings, roads and rail across the atlas |
| F2 or click the treasury | Government budgets and policies |
| N or click population | Population chart, access, capacity and route demand |
| L | Enter the selected place or return to country view |
| T or Agents button | Toggle optional sampled traffic in local view. Run time to move. |
| Set home | Reassign the active 6 km traffic area to the current selection |
| R, G, B | Road, rail, remove a player project |
| Enter, Backspace, right-click | Finish chain, remove last point, cancel construction |
| F1, F5, Esc | Field guide, save, close tool or open menu |

Roads support three widths, curves, chains, point and axis snapping, bridges and tunnels. Choose Grid, set spacing and click the start, baseline end and block depth. Parallel draws two alignments. Survey compares terrain along a corridor. For a curve pick start, control, end. Use Move for your buildings. With Inspect active, click an imported roof for its footprint, KŚT use code and available storey count. The layer menu includes elevation, land cover, network load, administrative borders and low detail. Turn tilt off for a plan view.

Solo saves are `saves/poland.json` and `saves/continents.json` under the application data directory, or the project root for a fully prepared development tree. Closing the window saves. Starting another game archives an existing save under `saves/archive/`. Restore a chosen archive by copying it over the active slot while the game is closed. Keep your saves when upgrading.

## Coverage

- Poland uses real metre coordinates in EPSG:2180. The terrain is an 819.2 km square cache at 32 m spacing. The Poland scenario restricts building to its national polygon. Geometry and route length use projected metres independent of zoom.
- [GUS and GUGiK inputs](settlements/README.md) give 37,242,958 residents on 30 June 2026 in 1,026 cities and 2,177 rural units. Rural locations are representative markers. Empty mode retains names, terrain, water and starter corridors, with no imported population, houses or local streets. COP30 is a surface model and still contains the elevation of existing structures.
- Both starts use A4, the Kraków–Warszawa–Gdynia corridor including S7, DK7 and connecting roads, plus the E30 and EIP 3504 rail alignments. See [mapped alignments, bridge and tunnel sources](transport/README.md). Local streets in the populated start are distinct from national routes.
- [Polish map packs](national/README.md) together supply **16,113,383 mapped buildings and 6,648,345 street sections in all 380 counties**. Ten city counties and Przeworsk county ship in the core. BDOT10k data represents mapped structures and street axes. It cannot establish individual dwelling layouts or residents.
- [The atlas](docs/atlas.md) adds 4,719 simulation centres and thousands of smaller searchable places. [Terrain sources](landscape/README.md) include a high-resolution COP30 window around each centre plus continental land cover, relief, lakes and rivers. National totals are drawn from different years. Household and employment estimates outside Poland are synthetic.
- [Regional extracts](territory/README.md) cover every atlas group. Prepared packs contain 41.29 million building records. Mapping varies, and local construction inventories should not be read as a housing census. With no region installed, twelve [offline cells](src/neighbourhood/README.md) remain available. **Stream streets** requests [visible OpenStreetMap tiles](src/vectorcity/README.md) only after opt-in. **Save centre cell** requests an individual area. These options send approximate geographic requests.
- Each of the 4,719 foreign market centres uses a [finer WorldCover grid](landscape/citycover/README.md) around the local terrain. Small piers, waterways and coastlines can still appear simplified.

## What the simulation models

The [simulation notes](docs/model.md) explain assumptions and limits. Source observations end at the starting snapshot. Occupancy, jobs, budgets, construction prices, service coverage, flows, migration after the start and all projections are game estimates. This prototype has no Google Maps export or dwelling register, and makes no claim to exact housing or a validated demographic forecast.

The main map uses CPU relief shading, shadows, building extrusions and [street detail](src/streets/README.md). The [3D viewer](src/flyover/README.md) renders a frozen local scene from actual geometry with procedural surfaces. Styles, unknown heights, trees, road markings and visible travellers are illustrative. Weather, water, utilities and freight are aggregate game models. Traffic samples can be switched off. The commercial games and their assets are independent of this project.

## Build and verification

Use a C++23 compiler, CMake, Ninja and Qt 6.4+ Widgets and Network. OpenMP is optional. Python 3 and the system GDAL bindings support the optional county importer. The full GIS rebuild also uses Requests, NumPy and OpenCV. Prepare the full map before running world tests.

```sh
cd Wisla
mkdir -p scratch
export TMPDIR="$PWD/scratch" PYTHONDONTWRITEBYTECODE=1 GDAL_PAM_ENABLED=NO
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 3
./build/wisla --install-map /path/to/Poland-2026.1.wmap .
./build/wisla --install-map /path/to/Continents-2026.1.wmap .
# For all Polish street-level detail
for pack in /path/to/Poland-??-2026.1.wmap; do ./build/wisla --install-map "$pack" .; done
ctest --test-dir build --output-on-failure
COP30=/path/to/COP30_hh.vrt python3 geography/check.py
python3 government/verify.py
(cd transport && python3 verify.py)
python3 settlements/verify.py
python3 settlements/test_expand.py
```

The 21 CTest suites cover geography, production, housing, government accounts, construction, transport, multiplayer, street details, 3D rendering, the world simulation and offscreen UI. Captures go to `scratch/ui/`. The GIS checks additionally require the original COP30 mosaic and source caches. See [verification](docs/verification.md), [geography credits](geography/README.md) and [implementation cells](docs/cells.md).

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0. Terrain produced using Copernicus WorldDEM-30. Land cover © ESA WorldCover project 2021. See [credits and licences](NOTICE.md) for all sources.
