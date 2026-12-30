# Play together

Wisła 0.5.0 supports **2–8 players including the host** over a trusted LAN or private VPN. Each person needs the same game version and both core maps installed. No separate server program or online account is required.

![Host and guest on the network map](network.png)

## Host a game

1. Choose the same map on each device. Use **World atlas** for continental play. On the start screen select **Populated country** or **Empty country**, then **Multiplayer** or **F3**.
2. Select **Host a new game**, enter your player name and choose one municipality. Leave port **32731** unless another application uses it.
3. Click **Host game**. Share the appropriate LAN or VPN IPv4 address, TCP port and room code privately. Do not send the loopback address 127.0.0.1 to a different machine.
4. Use **Start time** in the room or press **Space** on the map. The clock starts paused. F3 opens the room again.

**Trust boundary.** Hosting starts a TCP listener on all IPv4 interfaces. The room code and simulation traffic are unencrypted. Use a trusted private network, avoid public port forwarding, and only allow the application on your intended private network. The code controls entry. There are no permanent identity checks or anti-cheat guarantees.

## Join a game

1. Open **Multiplayer → Join a game**. Enter a unique player name, the host address, the matching port and the 16-character code.
2. Filter by country or municipal name. Select a free area and click **Join game**. Urban and rural components of one Polish municipality share the same seat.
3. Click **My city** to return home after looking at other cities. **T** toggles the optional visible travellers on your machine. **F2** opens budgets. **F3** lists players and local operating results.

![Choose a municipality](multiplayer.png)

If joining fails, check that the host is still running, both devices can reach one another on the selected network, the game versions match, and both the area and name are free. The first map setup is independent of the host. Before joining, press **F9** and install the relevant regional maps. These are local files and do not travel over the room connection.

## Who simulates what

| Owner | Work |
|---|---|
| Each player, including the host | One municipal simulation for local travel, jobs, attendance, service availability, delivery queues and optional visible traffic. Each controls their own streets, housing, employment, terminals, utilities, local rates and service spending. |
| Host | Shared clock, planning, public grants, shared materials, regional and state finances, aggregate population and migration, the intercity and international transport graph, project validation and persistence. |
| Other clients | View the shared world and route loads without rerunning the national transport solver. They cannot spend another player's local budget or change the shared clock. |

A city runs a calendar of daily shifts and deliveries for each new host month. Its owner sends bounded staffing and shipment fractions back to the host. They influence payroll, local production, job availability and freight demand. The host checks the sender, municipality and month. Only one report can enter per city and month. The [local model](../src/city/README.md) runs independently of the visible traffic switch. Its checkpoints include up to twelve months of results.

Shared time continues when someone opens a menu. The host can pause explicitly. In the network scenario local buildings, including utilities and terminals, use the local treasury. Shared infrastructure uses the host's upper-level accounts. Poland network reserves start at zł 25 billion and 2,500 kt of materials. Atlas rooms have separate state budgets, 30,000 kt of shared materials and zł 350 billion for international works. Only the host changes national allocations and freight orders.

## Build a connection

The host can choose two player centres in **F3**, select **Rail** or **Road**, check the quotation and buy a straight link. For a custom alignment use the normal map tools. The host controls motorways, long-distance railways, ferry routes and links between municipalities. A city player can draw local streets inside the boundary. Selecting another player's city is for inspection and does not transfer ownership.

For example, one player can take Kraków and another Ostrava. A host-built rail link between them crosses the Polish–Czech border. Change its service level and observe the resulting passenger and freight flows. Local staffing and delivery conditions feed into subsequent months.

## Areas and saves

The **Poland** room includes all **2,479 Polish municipalities** and six [additional municipalities](../international/README.md) in the existing terrain extent. Germany has Cottbus and Görlitz, Czechia has Liberec, Opava and Ostrava, and Slovakia has Žilina. These are individual areas, not full national maps. They use mapped boundaries and 2025 population observations with estimated housing. Their local street and building inventories are not included. Unmapped land between cities can carry international links. Shared totals combine these areas with Poland. Solo Poland retains the original GUS snapshot.

The **World atlas** room adds 4,719 selectable foreign market areas. Each foreign seat groups nearby places inside a mapped country. Its jurisdiction follows the nearest centre, so it can differ from a legal boundary. At local zoom the pointer indicates your area. Street geometry and sampled traffic stay on each device. A city still participates in trade when another player has different detail packs.

The host saves to **saves/multiplayer.json** or **saves/continents-room.json**, separately from the solo games. Use **F5**, **Save world**, or **Save & end room**. Autosaves occur every six months. Select **Resume hosted game** to restore the world with a new code. A new room archives the previous room save. No room password, address or player identities are saved.

Leaving releases a seat. Any invited player can reclaim it and its city history. The host's aggregate simulation continues with baseline local factors for unattended areas. A disconnected player can rejoin with the current room code. When the host leaves, all guests return to the menu. There is no host migration.

Rooms are capped at 2,400 projects including starter corridors and 36,000 player-drawn vertices. Full snapshots travel over TCP. Slower connections may need a lower shared speed. This version targets a small trusted group, not a public matchmaking service.
