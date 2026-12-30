# Playing across borders

Choose **World atlas** before starting or hosting. The map includes 76 country and territory groups. Choose a regional shortcut, search with **F4**, then select a country or a starting square. Zoom until you can click a site or use **Local view**. The square frames your start. It never fences you in.

## From Warsaw to Berlin

1. Choose a populated start. Look up Warszawa, then inspect the A4 and E30 alignments. These are among the four starter routes. Foreign cities have population and local production before you connect them.
2. Select **Rail**. Connect two settlement markers across the border. The international account pays for the line. Set its capacity and operating speed, then use **F8** to review the elevation profile. **Major stops** creates an express stopping pattern. Check the stations you want to serve and apply.
3. Choose Berlin and open **F2 → State**. Try a high public allocation in Germany and a low one in Poland. The two policies coexist. Run a month. Use **F6** to compare industrial goods, market margins and deliveries to public construction. Change freight orders when industry competes with households for scarce capacity.
4. Select the connection again. Passenger and freight priority change who gets scarce capacity. A timetable can increase departures, but that does not create demand. Check passenger-kilometres and tonne-kilometres alongside loads.
5. For a closer look, press **L** and turn visible travellers on. Draw a street grid, add apartment buildings and compare available jobs with the household ledger. Use **F7** to examine the buildings, then **Esc** to return. The 3D view is a snapshot. Permanent projects and district totals remain in the common simulation while you work elsewhere.

## How geography affects play

**Poland** uses GUS population, municipal statistics, BDOT10k footprints, street axes and reported floor counts. Built and empty starts share the same terrain and starter corridors. Empty mode hides inherited local roads and buildings and clears inherited population. It keeps place names and national borders.

**Outside Poland** the game groups smaller locations around 4,719 real settlement centres in the same country. These market areas are gameplay units. Regional and county groupings follow GeoNames where available. A country can have unassigned administrative groups. The place browser distinguishes population at a mapped centre from the larger population served by its economy. World Bank totals and source populations can refer to different years. The [atlas source record](../atlas/README.md) lists adjustments, disputed boundaries and missing population series.

Households, employment, birth and migration rates abroad are game estimates. Domestic movers stay in their country. An operating connection lets people relocate across borders according to relative quality of life and pay. Each cross-border transfer subtracts as many people from one district as it adds to the other. External migration and natural change are separate.

A planning percentage controls private investment, market revenue, conversion of industrial goods into shared construction materials and exposure to input prices. International project quotes average the two endpoint policies. Each country funds its public administration and has its own taxes, treasury and trade orders. **F6** also shows the shared international works balance. All prices use a common unit of millions of złoty. The model omits exchange rates and customs rules.

## Building and operation

| Task | Controls and effects |
|---|---|
| Lay out blocks | In Road, select Grid. Pick the origin, the end of one side and the depth. Spacing sets the block size. The layout must fit the available budget as a whole. |
| Build paired lines | Parallel follows a baseline with a second alignment offset by the chosen spacing. |
| Follow terrain | Survey chooses an alignment between two points by sampling grade, water, trees, developed land and bend penalties. Check the profile before upgrading. |
| Run a service | Select a route, press F8, choose its lanes or tracks, speed, first departure, daily departures, stops and priority. The timetable spaces departures over 24 hours. |
| Supply neighbours | Under F8, add power, water, sewer, heat or fibre to a road or rail corridor. Connections are limited by service reach. The utility report shows local production, demand and transfers. |
| Add generation | Choose gas, wind, solar or hydro. Production depends on the selected technology and modelled local conditions. Hydro needs nearby water. |

Terrain and land cover influence production. Local weather is estimated from geography and season. Visible rivers come from map geometry. Monthly runoff follows the lower-neighbour model in [simulation notes](model.md). A rendered river does not establish a navigable route or engineering-grade water level.

## Data and rendering

The continental surface uses [GEBCO, WorldCover and Copernicus](../landscape/README.md). Local maps stream from installed files. Open **F9** to add countries, islands or the whole atlas. [Regional data](../territory/README.md) describes the 45 prepared packs and 24 larger extracts processed on the device. A populated start shows mapped structures at local zoom, including areas well outside a city centre. Zoom in to reveal smaller features. Empty mode hides inherited local roads and buildings.

Outside installed coverage, optional live OSM tiles and twelve small offline areas remain available. See [visible tiles](../src/vectorcity/README.md) and [offline cells](../src/neighbourhood/README.md) for attribution, cache behaviour and what a request sends.

The six building treatments, materials, roof equipment, street furniture and vehicles are original illustrations. Generalized outlines, missing floors and changes since the source survey limit how closely a street resembles its present appearance. Individual homes and identities cannot be inferred from these data.
