# Street details

The renderer takes the visible mapped street polylines, the base pass's carriageway widths in metres and the same logical screen scale. Draw it after roads and before buildings. No traffic state is changed.

Crossings need at least three distinct geometry arms meeting at shared coordinates, including at least two road arms. A crossing of disconnected lines does not create an intersection. Motorways skip zebra and priority decorations. On skewed approaches the renderer estimates clearance from the widths and relative directions, and skips markings that cannot fit before another junction or a bend.

These are illustrative furnishings, not surveyed traffic regulations. Wide approaches suggest priorities, signal housings or optional parked vehicles. The sign symbols do not set right of way. A plate can only display a label supplied with that segment. The Polish treatment uses yellow yield signs and blue plates with a red lower band. Arrow placement follows the side of travel. Small features fall away at distance, and low detail disables this pass.

The `gallery.cpp` fixture renders four zoom levels into a local `checks/` directory and checks for spill onto grass, unstable decorations after an integer pan, markings on unconnected crossings, and incorrect building occlusion. It times the overlay separately from the scene. The street names in the synthetic scene are test inputs, unrelated to the illustrated locations.
