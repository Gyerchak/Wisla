#!/usr/bin/env bash
# Run on each platform so a queue for one OS cannot hold every build.
set -euo pipefail
[[ $GITHUB_REF == refs/heads/main ]]
[[ $VERSION =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
tr -d '\r' < CMakeLists.txt | grep -Fxq "project(Wisla VERSION $VERSION LANGUAGES CXX)" || {
    echo 'Release version must match the game and its map download URLs.' >&2
    exit 1
}
