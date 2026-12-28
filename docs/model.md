# How a month works

## National transport

The four initial polylines retain their mapped length. Project costs use metric distance. Urban districts connect through short access links to the nearest point of each eligible route, with smaller catchments for rural units. Initial road and rail catchments are 11 and 4 km. Player routes use 9% of route length clamped to 550–6,000 m. Rural radii are 45% of these values. Transfers can happen through a town. A project endpoint within 30 m of an alignment can also connect to it. Put an endpoint at a crossing where a junction is intended. Two through-lines crossing midway do not automatically interchange.

A shortest-time search sends trips toward up to twelve nearby centres. Settlements with at least 80,000 people also exchange demand with reachable large hubs. Travel time depends on mode, road tier and service level. Passenger demand responds to population, journey time and terminals. Industry and agriculture create freight demand. The busiest link on a journey limits delivered demand. One tonne uses two capacity units. The dashboard shows served totals and separate peak passenger and freight demand by route. Peak load is measured on a single shared section. These are designed capacities and gravity-model estimates, not measured daily counts.

Ferries require two endpoints near water. The player supplies the intervening shape. The game has no depth, lock, clearance or all-water path check. Road and rail bridge and tunnel choices change the design cost and display. The player can construct implausible gradients. The simulation does not calculate excavation or structural loads.

## People, production and public services

The engine holds one record per city or rural unit plus player-founded places. Starting vital events and migration use the six-month GUS totals divided by six. Natural change scales with population. Movers leave according to district conditions. The same pool is allocated to receiving districts using prior arrivals, jobs, spare capacity and quality of life. International migration enters separately as a net flow, including a bootstrap for settlements with new housing. Other countries are not individually simulated. Historical rates are short-window estimates.

Capacity starts from population, adjusted for residential and workplace floor area where the ten base city surveys exist. Player buildings add persistent capacity. For example, medium-density housing has four units of 28 places each. The 112 places are a game assumption. The district overview shows housing places rather than dwellings. Private investment changes capacity in the accounts without drawing fictitious surveyed buildings.

Residents respond to jobs, network access, service coverage, housing pressure, parks, forest, water quality, industrial impacts, taxes and the difference between rent and wage indices. The simulation uses fractional people internally to avoid biased rounding in small settlements. Power limits the effective supply of pumps, sewage treatment, heat and telecom. The service panel reports population coverage. Heat, broadband and radio use district capacities. Internet and radio share a single indicator.

Each month a normalized water store changes with season, local water, demand and pumping capacity. Excess moves toward a lower district within 25 km. Industrial and untreated discharges reduce water quality. This model does not resolve a riverbed, groundwater, real drainage basins, water pressure or flood heights. Mill and farm output contribute to a common construction stock. No mineral inventory has been inferred from terrain.

## Government accounts

[Government budgets](government.md) describes the four treasuries affecting each settlement, tax and service settings, grants, current obligations, route classification and save migration.

## Market and planning

Tax revenue reflects employment, wages and activity. Transport links and public projects have upkeep. The empty start receives a monthly development grant. Market inputs reprice gradually with demand, output and delivered freight. The planning share moves exposure away from this price toward a physical stock of materials. Public allocation replenishes stock at a fiscal cost and reduces private investment. Private home and job capacity respond to scarcity, taxes, wages, appeal and the market input index. The two mechanisms run in the same tick. The game does not model individual firms, procurement queues or a real Polish budget.

## Local simulation

The display loads only nearby kilometre cells. Housing and industry projects are national records even with agents off. The selected home limits traffic display to 6 km. At sufficiently close zoom, local travellers choose connected street ends, turn at junctions and wait at alternating approaches. Paths and traveller samples are rebuilt when the viewport changes. The sample is capped at 550 travellers, or 140 at low detail. Travellers do not own homes or independently change freight, money or migration. Switching views cannot create a second population.

The game draws generalized street axes and footprints in an oblique projection. Known storey counts determine heights, with a fallback of two. Building style, glazing, tree placement and unknown heights are procedural. The screen does not reproduce an aerial photograph. Road and building tools do not enforce zoning law, parcel boundaries or clearance from every existing imported structure.
