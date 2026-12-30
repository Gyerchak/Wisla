# Food, timber and factory goods

Supply counts are gameplay estimates. The initial population, land cover and grid conditions influence what each district can make. Empty starts have no inherited production. Quantities use **tonnes per month**, except public building materials in kilotonnes. The route table elsewhere in the game measures **tonnes per day**.

## A practical comparison

A district with 1,000 residents needs 50 tonnes of food and 7 tonnes of factory goods per month. A route serving one tonne per day allows up to 30 tonnes of listed commodities in June. If the destination needs both food and wood, prioritising food can reserve all 30 tonnes for rations. Prioritising construction loads finished goods and mill inputs first. Empty capacity carries none of these commodities.

1. Find a district with cropland and a nearby industrial town. Build farms, industry and a transport link.
2. Run one month. Compare the stocks, the share of household needs covered and the traffic carried.
3. Switch the destination’s freight order and run another month. Improve its road or rail service if the route is saturated. A better connection cannot supply goods that the origin does not produce.
4. Increase the planning share to reserve more output for public construction. Decrease it to leave more room for private sales.

## Orders

| Order | Effect |
|---|---|
| Balanced | Replace missing food first, then feed mills. When the destination has enough food, load timber and finished goods first. |
| Food first | Hold 135% of local food and mill input requirements before dispatch. Target two months of rations at receiving depots. |
| Construction first | Request finished goods, timber and finally food. During conversion to public materials protect only 72% of current household goods demand and offer up to 95% of the balance to the plan. |
| Export surplus | Make output available after protecting 65% of household and mill requirements. Offer just 12% of the remaining goods to the plan. Exports can leave shortages at home. |

Export orders also apply to domestic shipments. Actual trade requires a reachable destination. No implicit global warehouse balances shortages. Export food and factory goods come from the sender’s own stores, not from forwarding new receipts during the same month.

## Accounting

The host runs production, dispatch, conversion and consumption in that order. Local food output depends on available labour, working utilities, cropland, water stocks and a Northern Hemisphere harvest cycle. Forestry and mills depend on trees, jobs and electricity. Mills turn 1.25 tonnes of timber into one tonne of goods up to their processing capacity. The balance represents processing loss. New factory goods first become available to export in the following month.

Each origin–destination pair gets the daily freight allocation that the main transport solver has already limited for congestion, multiplied by calendar days. Mixed journeys are counted once under their longest mode by distance. The model uses the route solver’s order, so the first service may exhaust a supplier before later ones arrive. The three commodity loads are a subset of total freight. Imports and exports count cross-border shipments only.

Households take food and factory goods from the local depot. A full food shortage reduces quality of life by 9 percentage points and a full goods shortage by 3. Prices respond gradually to scarcity and available food stocks. Private market margins on retail sales and exports scale with the market share. The following month's state budget receives a 15% dividend. At full planning there are no private margins. At full market the chain contributes no physical material to the public construction stock.

Between months 4% of stored food, 1% of timber and 0.5% of goods expire or are lost. Storage limits allow approximately two months of food, five months of mill capacity in timber and three months of the larger of goods demand or manufacturing capacity. Excess stock leaves the model. The saved depot array follows the stable order of districts and newly founded places. The national ledger sums those depots rather than creating duplicate stock.
