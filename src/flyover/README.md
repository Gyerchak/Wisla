# Street-scale flyover

The local scene is frozen at entry. It uses metre coordinates east, north and above sea level. The renderer projects genuine triangles, clips the near plane and uses perspective-correct attributes and a per-pixel depth buffer. Shadows come from a fixed daytime orthographic light map. The CPU rasterizer requires only Qt Gui and Widgets.

Drag to orbit, right-drag or Shift-drag to pan, and use the wheel to zoom. Double-click to approach a point. WASD pan, the arrows adjust bearing and pitch, Q and E change height, Home resets, and Escape returns to the map. Pan also works as an on-screen toggle. During interaction the preview uses a smaller buffer. After 150 ms it resolves to the stationary view.

The renderer extrudes survey and player geometry. Roof style, façade material, canopy placement, lane markings and inferred heights are illustrative. Level height is 3.15 m. Surface heights are smoothed to reduce canopy and roof artefacts. Roads and tracks follow the ground mesh and do not resolve bridge deck elevations. The view is bounded by the supplied tile and fades at the edges. Extremely detailed rings above 2,500 total vertices are skipped. A mesh budget limits very dense views. Only vehicles explicitly provided in the scene appear.

The standalone `gallery.cpp` fixture writes renders under `checks/` in its working directory. It exercises six building styles, signed heights, road clipping, courtyard openings, depth occlusion, traffic placement, keyboard controls, pointer orbit and pan, zoom and reset. The fixture uses synthetic geometry. Run with `QT_QPA_PLATFORM=offscreen`.
