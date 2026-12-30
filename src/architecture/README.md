# Building renderer

The geometry uses the projected footprint and extrusion height supplied by the game. A winding test identifies visible walls for exterior and courtyard rings. Overlapping spans are ordered by depth. Footprints with more than 64 visible edges use midpoint sorting to limit redraw cost. The roof remains inside its projected outline and shares the application's picking coordinates. Pitched slopes, equipment, windows and balconies are stylized surface details. They do not establish the real condition of a property.

At street scale the renderer draws individual windows and trim. At intermediate scale it repeats small generated bay textures keyed by building style, colour variant and directional light. The lite pass collapses very small faces to solid colour. Shadow geometry sweeps the footprint along the cast direction and keeps courtyard openings wherever sunlight reaches the ground. Pass a stable seed from the surveyed or player building position.

## Check the six styles

From this directory with Qt 6 Gui and a C++23 compiler on Linux, run

```sh
mkdir -p checks
export TMPDIR="$PWD/checks"
g++ -std=c++23 -O3 -Wall -Wextra -fPIC gallery.cpp buildings.cpp $(pkg-config --cflags --libs Qt6Gui) -o checks/gallery-test
QT_QPA_PLATFORM=offscreen checks/gallery-test
```

The test writes styles, courtyard and zoom examples under `checks/`. It verifies that the centre of a courtyard stays unobstructed with either winding order and reports average time for four passes over synthetic buildings. The timing excludes the terrain, user interface and street renderer.
