# Wisła notices

Wisła is an independent simulation project. The Gyerchak project publishes the original game source and binaries for inspection and play. No general open-source license is granted for the original game code or artwork by publication alone. This notice does not restrict rights in third-party components, including modification of Qt, replacement or relinking with modified Qt, and reverse engineering for debugging such changes. Platform builds and the corresponding project source are published together.

## Software

Wisła uses Qt Core, Gui, Widgets and Network under the GNU LGPL version 3. See [LGPL](licenses/LGPL-3.0-only.txt) and [GPL](licenses/GPL-3.0-only.txt). Qt releases and source packages are available from [The Qt Project](https://download.qt.io/archive/qt/6.10/6.10.3/single/). Linux builds use Ubuntu 24.04's [qt6-base](https://launchpad.net/ubuntu/noble/+source/qt6-base). The workflows in this repository give the toolchains and build steps for rebuilding and relinking the game. iOS installation requires a signing identity. Android bundles OpenSSL through [KDAB's Qt integration](https://github.com/KDAB/android_openssl). See [OpenSSL license](licenses/OpenSSL.txt). Additional package notices are included where applicable.

## Data

Terrain produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved.

The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-30.

Use and redistribution of the terrain are subject to the [supplied licence](geography/License-COPDEM-30.pdf), including its attribution and downstream obligations. Keep that licence and the data notices with the map.

© ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium. [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [geographic sources and modifications](geography/README.md).

Starter route data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), available under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). The [derived database](transport/links.json), [structure data](transport/structures_exact.json) and [rebuild instructions](transport/README.md) are included in this repository.

[Statistics Poland](settlements/README.md) provides the population baseline. Poland's Head Office of Geodesy and Cartography provides the [PRG administrative boundaries](government/README.md), PRNG locality coordinates and BDOT10k local detail. Geometry and statistics were processed for this game. The simulation's results do not represent official forecasts or endorsement.


## International multiplayer

[Municipal boundaries and centres](international/cities.json) © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0. The 2025 population observations come from [Wikidata](https://www.wikidata.org/wiki/Wikidata:Licensing) under CC0. See the [source revisions and import notes](international/README.md).


## Continental data

The [territory and population tables](atlas/README.md) adapt public-domain Natural Earth shapes, © [GeoNames](https://www.geonames.org/) place names and administrative data, and [World Bank World Development Indicators](https://data.worldbank.org/indicator/SP.POP.TOTL) population figures. GeoNames and the World Bank datasets are used under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The atlas joins, simplifies, filters, adjusts display anchors and estimates catchments. In-game totals and projections are independent game estimates.

[GEBCO Compilation Group (2024), GEBCO 2024 Grid](https://doi.org/10.5285/1c44ce99-0a0d-5f4f-e063-7086abc0ea0f) supplies averaged relief. The modified product is unsuitable for navigation. Natural Earth provides simplified river and lake outlines. See [landscape sources](landscape/README.md) for modifications and Copernicus credits.

The [Polish provincial packs](national/README.md) use GUGiK BDOT10k. [Neighbourhood extracts](src/neighbourhood/README.md) and [optional visible vector tiles](src/vectorcity/README.md) contain © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) data under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). The [bundled derived database](src/neighbourhood/samples) is available in this repository. No third-party game assets are required.

## Offline street maps

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). Public [Geofabrik regional extracts](https://download.geofabrik.de/) are processed into [regional databases](https://github.com/Gyerchak/Wisla/releases/tag/v0.5.0). The `.wcity` databases and derived coverage data are available under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/). The [regional data notes](territory/README.md) describe filtering, modifications, dates, source access and the rebuilding process.

The additional city windows contain modified Copernicus Sentinel data (2021) processed by the ESA WorldCover consortium. © ESA WorldCover project 2021, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [sampling and modifications](landscape/citycover/README.md).
