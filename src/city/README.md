# Owner-side city simulation

Each player runs one `CitySimulation` for their claimed local budget. Mixed urban and rural parts of a municipality feed the same instance. Editing another municipality changes no local result unless the host supplies new cross-city flows. Active street-level animations and camera position have no effect on these calculations.

For each calendar day, a player computes available workers from housing, utilities and inbound travel, with fewer shifts on weekends. Offices can reduce travel with broadband. Homes and workplaces create road demand, shipments add trucks, and overloaded streets increase journey time and lateness. Dispatch capacity depends on roads, terminals, power and host-reported accessibility. Harvest season raises farm shipments. Unserved tonnes roll forward, capped at two weeks of local orders to represent withdrawals and spoilage.

The owner reports the fraction of planned shifts effectively worked and the fraction of available freight dispatched. Both lie in [0, 1]. Mean commute time is journey-weighted in minutes. Backlog is measured in tonnes. The service and capacity coefficients are gameplay assumptions. This is a municipal aggregate, without independent national routing.

The first update runs the current host month. Repeated and older snapshots for the same area are ignored. Gaps of up to twelve months use the latest inputs. A longer gap restarts from that month without a stale queue. A new area starts with its own empty history unless restored from a matching snapshot. State includes up to twelve monthly samples. The session layer must match the sender to the claimed area and month before applying reports.

The `check_city` test uses the prepared Poland map and runs from the project root.
