#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
mkdir -p scratch saves
export TMPDIR="$PWD/scratch" XDG_CACHE_HOME="$PWD/scratch/cache"
export PYTHONDONTWRITEBYTECODE=1 GDAL_PAM_ENABLED=NO
if [[ ! -x build/wisla ]]; then
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 3
fi
exec ./build/wisla "$@"
