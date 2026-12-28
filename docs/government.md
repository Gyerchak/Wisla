# Government budgets

Press **F2** or click the treasury in the top bar. The budget window pauses the simulation. The four cards follow the selected settlement. Choose a level to change its tax and service spending. **Show area** fits the map to the territory. **Economy** in the district panel switches between the same accounts.

[Local budget](government.png) · [Regional map](region.png) · [State budget](state-budget.png)

## Who pays

| Level | Accounts | Default tax | Responsibilities in the game |
|---|---:|---:|---|
| Local · gmina | 2,479 | 4% | Streets within a municipality, homes, offices, farms, industry, parks, pumping, wastewater and heat |
| County · powiat | 380 | 2% | Terminals and roads between municipalities in one county |
| Region · voivodeship | 16 | 2% | Roads between counties, rail and ferries within the region, electricity and telecom |
| State · Poland | 1 | 10% | Starter corridors, motorways, routes crossing regional borders and the planning share of national materials |

The location and type of project determine its payer independently of the card on screen. Check the preview before building. Select an existing project and click its budget name to open the payer's accounts. A council pays both the construction cost and monthly maintenance. Removing a player project returns 25% of its original cost to the payer. Moving a building outside its paying authority is blocked. A row is charged one lot at a time and stops at the first unaffordable or invalid site.

Municipalities use [GUGiK PRG geometry and TERYT codes](../government/README.md). Urban and rural parts of a mixed municipality share a treasury. Founding a settlement adds residents to the existing jurisdiction without giving it another starting balance. City counties have separate municipal and county service accounts in this model. The tier assignments and rates are gameplay choices, not a reconstruction of Polish tax law.

Route classification checks every vertex and samples the intervening line at most 500 m apart. A short border excursion between samples can be missed. Municipal boundaries are simplified to about 15 m. For a small gap in the polygon coverage the nearest settlement supplies the jurisdiction.

## Manage a budget

1. Select **Piaseczno**. Open **F2 → Local**. Look at the combined tax rate and projected operating balance. Increase the local rate one point. The change also applies to the rural part of Piaseczno, leaving other municipalities' local rates alone.
2. Compare **Lean**, **Standard** and **Enhanced**. These set spending to 80%, 100% and 125% of baseline. Local service capacity affects water, treatment and heat. Regional service capacity affects electricity and telecom. County and state services affect quality of life. A negative treasury reduces service effectiveness by another 15% and blocks new spending beyond the available balance.
3. To support a smaller government, select the receiving card and choose a grant amount. Money moves immediately from the next higher level. For example, transfer from Poland to Mazowieckie, then to powiat piaseczyński, then to Piaseczno. A grant is rejected if the sender lacks funds. There is no automatic withdrawal from a different treasury.
4. Use **State → Public allocation** to adjust the country-wide balance of planned and market inputs. The materials stock remains national. All levels share the market price.

## Read the numbers

The four tax rates sum to the rate paid in a settlement. Their caps are 8%, 6%, 6% and 20% from local to state. Revenue uses the local payroll base and an apportioned freight component. The combined rate affects private investment and quality of life. Population is aggregated separately at each level, so adding the four population totals would count everyone four times.

Last month's change includes operating revenue, services, upkeep, construction, refunds and grants. Construction and grants settle immediately and appear under **This month** until the tick closes. The forecast shows the next recurring result under the current policy and project list. It excludes already settled transfers and orders. Money is displayed in millions or thousands of złoty.

New games assign opening reserves once per authority. Municipalities start with zł 110 million plus zł 120 per resident, counties with zł 180 million plus zł 180 per resident, regions with zł 1,800 million plus zł 650 per resident and Poland with zł 5,000 million. These are starting game resources. Empty mode also retains the monthly state development grant.

Old version 1 saves load with their previous cash and projects in the state account. The old combined rate is split across levels. Other accounts start at zero and can collect revenue or receive grants. Version 2 saves store each account by stable code, including its policy, posted transactions and project funding. The earlier executable cannot read version 2 saves.
