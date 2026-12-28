# Poland geography

Every game coordinate is easting followed by northing, in metres in ETRF2000-PL / CS92 (EPSG:2180). Source imports use traditional GIS axis ordering. The terrain cache extends from 90,400 to 909,600 on each axis. Row zero is the north side. The first cell centre is (90,416, 909,584).

## Elevation

The source is a local `COP30_hh.vrt` mosaic, with its neighbouring `COP30_hh/` tiles. Keep those together. GDAL reprojected only the game extent using bilinear resampling. The output is a signed 16-bit ENVI surface with heights rounded to metres. It measures the visible surface including vegetation and buildings. Elevation values can be negative even well inland. No change was made to the supplied mosaic.

Source notice from [the supplied licence](License-COPDEM-30.pdf)

> © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved.

Adapted output notice

> produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved.

> The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-30.

## Land, borders and attribution

- © ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium. Zanaga et al. (2022), [ESA WorldCover 10 m 2021 v200](https://doi.org/10.5281/zenodo.7254221), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The importer reads the 4× overview of each of 15 [official cloud-optimized tiles](https://esa-worldcover.org/en/data-access) and resamples categorical values onto the surface grid. Local colour smoothing is visual. Class 40 represents observed cropland, not all potentially arable soil. Class 80 is permanent water, not a navigation chart.
- GUGiK [Państwowy Rejestr Granic](https://www.geoportal.gov.pl/pl/dane/panstwowy-rejestr-granic-prg/), [administrative units](https://opendata.geoportal.gov.pl/prg/granice/00_jednostki_administracyjne.zip). The national mask is the union of the 16 A01 voivodeship polygons, measured at 313,731.19 km² before simplification. The exact coast and inclusion of inland waters depend on that administrative definition. Game edges simplify by 6 m, country view by 180 m. The original A00 polygon index and shape disagree on record length. No part of A00 is needed.
- © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0, used for the starter alignments. Keep the [derived database and source notes](../transport/README.md) with distributed copies.
- [GUS population and GUGiK PRNG and BDOT10k](../settlements/README.md) supply population, place markers, buildings and streets. Their detailed layers have different observation dates from the surface model.

## Rebuild

Only rebuild with the game closed. Commands run from the project root and replace generated files. The full pipeline needs existing system GDAL, Requests, NumPy and OpenCV, plus the original mosaic. Set the environment variable `COP30` to an absolute path if it moves.

```sh
export TMPDIR="$PWD/scratch" PYTHONDONTWRITEBYTECODE=1 GDAL_PAM_ENABLED=NO
python3 geography/fetch.py dem cover border
python3 geography/pyramid.py
python3 geography/stock.py
python3 geography/check.py
```

Use `cached` instead of `border` to read the retained PRG components. `stock.py` expects the ten base counties’ individual exports in `settlements/raw/export`. The output is estimated gross floor area by KŚT use, with two floors assumed when unreported. The optional counties remain visual additions, so downloading a map cell never changes a save's population or economic results.

The runtime reads `dem.dat`, `cover.dat`, the three overview grids, the three polygon JSON files and `stock.json`. Both 25,600-square base grids are memory-mapped. Overviews are interleaved little-endian elevation and six one-byte coverage fractions at 128, 512 and 1,024 m. The 2021 source overview is coarser than its nominal 10 m full-resolution product.
