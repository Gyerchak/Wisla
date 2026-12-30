# How a month works

The [atlas guide](atlas.md) covers country-specific policies, real terrain and settlement sources, starting areas and international transport. The Polish demographic assumptions below apply to the GUS snapshot. Geographic and economic estimates abroad use the separate atlas model.

## National transport

For the host and client split, see [Multiplayer](multiplayer.md).

The four initial polylines retain their mapped length. Project costs use metric distance. Urban districts connect through short access links to the nearest point of each eligible route, with smaller catchments for rural units. Initial road and rail catchments are 11 and 4 km. Player routes use 9% of route length clamped to 550–6,000 m. Rural radii are 45% of these values. Transfers can happen through a town. A project endpoint within 30 m of an alignment can also connect to it. Put an endpoint at a crossing where a junction is intended. Two through-lines crossing midway do not automatically interchange.

A shortest-time search sends trips toward up to twelve nearby centres. Settlements with at least 80,000 people also exchange demand with reachable large hubs. Travel time depends on mode, road tier and service level. Passenger demand responds to population, journey time and terminals. Industry and agriculture create freight demand. The busiest link on a journey limits delivered demand. One tonne uses two capacity units. The dashboard shows served totals and separate peak passenger and freight demand by route. Peak load is measured on a single shared section. These are designed capacities and gravity-model estimates, not measured daily counts.

Ferries require two endpoints near water. The player supplies the intervening shape. The game has no depth, lock, clearance or all-water path check. Road and rail bridge and tunnel choices change the design cost and display. The player can construct implausible gradients. The simulation does not calculate excavation or structural loads.

## People, production and public services

The engine holds one record per city or rural unit plus player-founded places. Polish starting vital events and migration use the six-month GUS totals divided by six. Natural change scales with population. Movers leave according to district conditions. The same pool is allocated to receiving districts using prior arrivals, jobs, spare capacity and quality of life. International migration enters separately as a net flow, including a bootstrap for settlements with new housing. In multiplayer, the six additional city populations participate in the host network. There are no complete foreign economies. Historical rates are short-window estimates.

[Housing and households](housing.md) describes the 2025 BDL stock mapped to the 2026 population districts, measured and estimated floors, household limits and occupancy. Local capacity changes with construction, relocation, private investment and demolition. Arrivals remain possible under pressure. The quality loss is weighted by the number of people sharing each overfilled home.

Residents respond to jobs, network access, service coverage, housing pressure, parks, forest, water quality, industrial impacts, taxes and the difference between rent and wage indices. The simulation uses fractional people internally to avoid biased rounding in small settlements. Power limits the effective supply of pumps, sewage treatment, heat and telecom. The service panel reports population coverage. Heat, broadband and radio use district capacities. Internet and radio share a single indicator.

Each month a normalized water store changes with season, local water, demand and pumping capacity. Excess moves toward a lower district within 25 km. Industrial and untreated discharges reduce water quality. This model does not resolve a riverbed, groundwater, real drainage basins, water pressure or flood heights. Mill and farm output contribute to a common construction stock. No mineral inventory has been inferred from terrain.

## Government accounts

[Government budgets](government.md) describes the four treasuries affecting each settlement, tax and service settings, grants, current obligations, route classification and save migration.

## Market and planning

Tax revenue reflects employment, wages and activity. Transport links and public projects have upkeep. The empty start receives a monthly development grant. Market inputs reprice gradually with demand, output and delivered freight. The planning share moves exposure away from this price toward a physical stock of materials. Public allocation replenishes stock at a fiscal cost and reduces private investment. Private home and job capacity respond to scarcity, taxes, wages, appeal and the market input index. The two mechanisms run in the same tick. The game does not model individual firms, procurement queues or a real Polish budget.

## Local simulation

The display loads only nearby kilometre cells. Housing and industry projects are national records even with agents off. The selected home limits traffic display to 6 km. At sufficiently close zoom, local travellers choose connected street ends, turn at junctions and wait at alternating approaches. Paths and traveller samples are rebuilt when the viewport changes. The sample is capped at 550 travellers, or 140 at low detail. Travellers do not own homes or independently change freight, money or migration. Switching views cannot create a second population.

The game draws generalized street axes and footprints in an oblique projection. Known storey counts determine heights, with a fallback of two. Building style, glazing, tree placement and unknown heights are procedural. The screen does not reproduce an aerial photograph. Road and building tools do not enforce zoning law, parcel boundaries or clearance from every existing imported structure.


## Production and utility exchanges

[Food, timber and factory goods](../src/supply/README.md) share the existing route solver's freight capacity. A district can lose production to deficits, spoilage or a saturated service. Supplies move before household consumption and market settlement. National orders influence the dispatch queue. Export prices and public allocation affect market margins and the quantity of goods converted into construction materials. The international reserve and procurement market are shared.

The five utility services flow along explicitly enabled roads and railways with separate capacities. Weather and installation type affect output. Map overlays retain the actual source geometry independently of the monthly resource model. [Street markings](../src/streets/README.md) are visual cues and the [3D viewer](../src/flyover/README.md) freezes the local scene at entry.
