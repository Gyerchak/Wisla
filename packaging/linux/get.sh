#!/usr/bin/env bash
# Download a release package into a new directory and check it before installation.
set -euo pipefail
version='@VERSION@'
base="https://github.com/Gyerchak/Wisla/releases/download/v$version"
case ${1:-} in
  ubuntu|debian|deb) suffix=1_amd64.deb ;;
  arch) suffix=1-x86_64.pkg.tar.zst ;;
  fedora|rpm) suffix=1.x86_64.rpm ;;
  portable) suffix=linux-x86_64.tar.gz ;;
  appimage) suffix=x86_64.AppImage ;;
  container) suffix=container-linux-x86_64.tar.gz ;;
  *) echo "Use bash Wisla-linux.sh [ubuntu|debian|arch|fedora|portable|appimage|container]" >&2; exit 2 ;;
esac
[[ $(uname -m) == x86_64 ]] || { echo "Requires Linux x86-64" >&2; exit 1; }
path=$(mktemp -d "./Wisla-$version.XXXXXXXX")
cd "$path"
get_file(){
  curl --proto '=https' --proto-redir '=https' --fail --location --retry 3 "$base/$1" --output "$1"
}
verify_file(){
  local sum
  sum=$(awk -v file="$1" '$2 == file {print $1}' SHA256SUMS)
  [[ $sum =~ ^[0-9a-f]{64}$ ]] || { echo "Missing or ambiguous checksum" >&2; exit 1; }
  printf '%s  %s\n' "$sum" "$1" | sha256sum --check
}
file="Wisla-$version-$suffix"
get_file SHA256SUMS
get_file "$file"
verify_file "$file"
echo "Verified download in $path"
case $suffix in
  *.deb) echo "Install with sudo apt install $path/$file" ;;
  *.rpm) echo "Install with sudo dnf install $path/$file" ;;
  *.pkg.tar.zst) echo "Install with sudo pacman -U $path/$file" ;;
  *.AppImage) chmod +x "$file"; echo "Run $path/$file" ;;
  container*) get_file Wisla-container.sh; verify_file Wisla-container.sh; echo "Run cd $path && bash Wisla-container.sh" ;;
  *) echo "Extract $file and launch AppRun" ;;
esac
