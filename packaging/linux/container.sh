#!/usr/bin/env bash
# Run with bash from the directory containing the downloaded image.
set -euo pipefail
version='@VERSION@'
if command -v podman >/dev/null; then
  cli=podman
  extra=(--userns=keep-id)
else
  cli=docker
  extra=()
fi
image="wisla:$version"
if ! "$cli" image inspect "$image" >/dev/null 2>&1; then
  "$cli" load -i "Wisla-$version-container-linux-x86_64.tar.gz"
fi
data="${XDG_DATA_HOME:-$HOME/.local/share}/wisla-container"
mkdir -p "$data"
opts=(--rm --cap-drop=ALL --security-opt=no-new-privileges -v "$data:/data" --user "$(id -u):$(id -g)")
if [[ ${1:-} == --smoke ]]; then
  opts+=(-e QT_QPA_PLATFORM=offscreen --network none)
elif [[ -n ${WAYLAND_DISPLAY:-} && -S "${XDG_RUNTIME_DIR:-}/$WAYLAND_DISPLAY" ]]; then
  opts+=(-e QT_QPA_PLATFORM=wayland -e WAYLAND_DISPLAY=/tmp/wisla-wayland -v "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY:/tmp/wisla-wayland:ro")
elif [[ -n ${DISPLAY:-} && -d /tmp/.X11-unix ]]; then
  opts+=(-e DISPLAY -e QT_QPA_PLATFORM=xcb -v /tmp/.X11-unix:/tmp/.X11-unix:ro --hostname "$(hostname)")
  auth=${XAUTHORITY:-$HOME/.Xauthority}
  if [[ -f $auth ]]; then opts+=(-v "$auth:/tmp/wisla-auth:ro" -e XAUTHORITY=/tmp/wisla-auth); fi
else
  echo "Start Wisła from a Wayland or X11 desktop." >&2
  exit 1
fi
exec "$cli" run "${extra[@]}" "${opts[@]}" "$image" "$@"
