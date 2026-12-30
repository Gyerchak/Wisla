# Continental surface and coast

The continental grid has 13,680 columns and 4,680 rows at 60 samples per degree, starting at 33° W and 84° N. It reaches 195° E to keep Chukotka together. These cells supply relief, forest, crops, built land and water outside the Poland detail grid. Inside the original tile cache, COP30 and the finer WorldCover grids remain authoritative for local height and construction.

Elevation is signed metres from [GEBCO Compilation Group (2024), GEBCO 2024 Grid](https://doi.org/10.5285/1c44ce99-0a0d-5f4f-e063-7086abc0ea0f). The game averages 4 × 4 original 15-arcsecond observations. This is a modified game surface. It is not suitable for navigation. GEBCO and its contributors do not endorse this game.

© ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium. Zanaga et al. (2022), [WorldCover v200](https://doi.org/10.5281/zenodo.7254221), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The importer reads the coarsest overview of each official 3° COG covering the sector, then samples onto the elevation grid. An unavailable ocean tile is recorded as no class. Narrow canals, shorelines, tree stands and individual parcels can disappear at this scale. Known small coastal sites have a 250 m tolerance for modelled water at the mapped centre.

The visual projection blends the Polish CS92 transverse Mercator grid into a cylindrical overview outside Central Europe. Local zoom corrects horizontal scale by latitude. Distances use native projected metres within the Poland tile rectangle and great-circle distances between route vertices elsewhere. A line displayed on the overview can look stretched, particularly in northern Russia.

Run from the project root using the development dependencies in the main README plus tifffile. Supply the official source NetCDF through the GEBCO environment variable. The second command produces the separate, checksummed landscape pack.

```sh
GEBCO=/path/to/GEBCO_2024.nc python3 landscape/prepare.py relief cover
python3 landscape/pack.py
```

## City relief and inland water

The pack includes 4,719 high-resolution windows from the supplied Copernicus WorldDEM-30 mosaic. Each 256 × 256 block spans roughly 7.8 km around a non-Polish simulation centre. Longitude width changes with latitude. The renderer takes the most central available block at overlaps. Elevation is rounded to signed metres. In the Poland cache, the original 32 m grid takes precedence. [Terrain licence and notices](../geography/README.md) apply to the derived regional blocks as well as the original cache.

Produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved. The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-30.

The continental water overlay uses the public-domain Natural Earth 1:10m [rivers](https://naturalearth.s3.amazonaws.com/10m_physical/ne_10m_rivers_lake_centerlines.zip) and [lakes](https://naturalearth.s3.amazonaws.com/10m_physical/ne_10m_lakes.zip) products, simplified to 0.003 degrees. This visual overlay does not determine navigability or replace the hydrology model.

Run `COP30=/path/to/COP30_hh.vrt python3 landscape/cities.py` before packing. For the water overlay, store the official archives under `landscape/cache/hydro/` as `rivers_lake_centerlines.zip` and `lakes.zip` and run `python3 landscape/hydro.py`.
