# City land cover

`centres.qz` contains 4,719 consecutive 96 × 96 byte grids in the order of [centres.json](../centres.json). Decode once with Qt's `qUncompress`. Each byte keeps its original WorldCover class. The byte at `(index * 96 + row) * 96 + column` describes the following pixel centre, with row zero in the north and column zero in the west.

```text
longitude = left + (column + 0.5) * width / 96
latitude  = top  - (row    + 0.5) * height / 96
```

The importer uses the 4,500 × 4,500 overview of each 3° source raster. The spacing is 1/1,500 degree, about 74 m north to south. It takes the class of the source pixel containing each sample centre, wrapping longitudes at the date line. Across 385 GeoTIFFs, 2,379 compressed blocks supply the windows. Samples near a coastline can still miss a narrow pier, channel or seawall.

Class 50 represents built land and 80 represents permanent water. The following counts are from the sampled 2021 land cover. Both atlas centre coordinates resolve to class 50 at column 48, row 47, counting from zero. The Qt round-trip check reproduced these counts and the raw SHA-256 digest.

| City | Window | Source tile | Built cells | Water cells |
| --- | ---: | --- | ---: | ---: |
| Baku | 1652 | N39E048 | 5,244 | 3,627 |
| Monaco | 2091 | N42E006 | 1,131 | 4,415 |

## Rebuild

From the project directory, run the following with the Python packages used by [the continental importer](../prepare.py). Run one process at a time. The first command retrieves only the TIFF headers and reports the range sizes for each candidate overview.

```sh
python3 landscape/citycover/prepare.py --plan
python3 landscape/citycover/prepare.py
```

The script caches header metadata and sampled pixels in `scratch/footprint-research/`. Its transfer ledger reserves each requested byte range before issuing the request, including retries, plus 4 KiB per exchange and an allowance for two initial probes. The limit is 320,000,000 bytes. Keep the ledger with the cache when resuming. [metadata.json](metadata.json) records source counts, classes and SHA-256 digests. The uncompressed digest can be compared across zlib versions.

The reference build transferred 230,330,496 payload bytes, including two initial ranges, 385 headers and 2,379 blocks. No retries were needed. The ledger reserved 241,660,032 bytes including the per-exchange allowance.

## Source and licence

© ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium. Zanaga et al. (2022), [WorldCover v200](https://doi.org/10.5281/zenodo.7254221), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The rebuild reads official ESA WorldCover cloud-optimized GeoTIFFs from the public S3 bucket and crops and resamples the overview classes to game windows.
