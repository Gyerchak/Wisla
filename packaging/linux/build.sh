#!/usr/bin/env bash
# Run from the repository root in an Ubuntu 24.04 release runner.
set -euo pipefail
export LC_ALL=C.UTF-8
version=${1:?pass a numeric release version}
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || exit 2
out=$PWD/dist-linux
work=$(mktemp -d)
mkdir -p "$out"
root=$work/root
doc=$root/usr/share/doc/wisla
install -Dm755 build/wisla "$root/usr/bin/wisla"
install -Dm644 packaging/linux/wisla.desktop "$root/usr/share/applications/wisla.desktop"
install -Dm644 packaging/linux/wisla.svg "$root/usr/share/icons/hicolor/scalable/apps/wisla.svg"
mkdir -p "$doc"
cp -R NOTICE.md licenses "$doc/"
name=Wisla-$version
title='Wisła transport and settlement simulation'
url=https://github.com/Gyerchak/Wisla

# Native packages share a filesystem layout and depend on distribution Qt.
deb=$work/deb
cp -a "$root" "$deb"
mkdir "$deb/DEBIAN"
cat > "$deb/DEBIAN/control" <<META
Package: wisla
Version: $version-1
Architecture: amd64
Section: games
Priority: optional
Maintainer: Gyerchak <Gyerchak@users.noreply.github.com>
Homepage: $url
Depends: libc6 (>= 2.39), libstdc++6 (>= 13), libgomp1, libqt6widgets6t64 (>= 6.4), libqt6network6t64 (>= 6.4), qt6-qpa-plugins, libxcb-cursor0, ca-certificates, libssl3t64
Recommends: qt6-wayland, fonts-noto-core
Description: $title
META
dpkg-deb --build --root-owner-group "$deb" "$out/Wisla-${version}-1_amd64.deb"
dpkg-deb -I "$out/"*.deb

rpm=$work/rpmbuild
mkdir -p "$rpm"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}
cat > "$rpm/SPECS/wisla.spec" <<META
Name: wisla
Version: $version
Release: 1
Summary: $title
License: LicenseRef-Wisla
URL: $url
Requires: qt6-qtbase-gui, openssl-libs, ca-certificates
%global debug_package %{nil}
%description
$title
%install
mkdir -p "%{buildroot}"
cp -a "$root/usr" "%{buildroot}/"
%files
/usr/bin/wisla
/usr/share/applications/wisla.desktop
/usr/share/icons/hicolor/scalable/apps/wisla.svg
/usr/share/doc/wisla
META
rpmbuild -bb --define "_topdir $rpm" "$rpm/SPECS/wisla.spec"
cp "$rpm"/RPMS/x86_64/wisla-*.rpm "$out/$name-1.x86_64.rpm"
rpm -qip "$out/"*.rpm

arch=$work/arch
cp -a "$root" "$arch"
cat > "$arch/.PKGINFO" <<META
pkgname = wisla
pkgbase = wisla
pkgver = $version-1
pkgdesc = $title
url = $url
builddate = $(date +%s)
packager = Gyerchak
size = $(du -sb "$arch" | cut -f1)
arch = x86_64
license = LicenseRef-Wisla
depend = qt6-base
depend = gcc-libs
depend = openssl
depend = ca-certificates
META
(
  cd "$arch"
  bsdtar -czf .MTREE --format=mtree --options='!all,type,uid,gid,mode,time,size,sha256' --uid 0 --gid 0 .PKGINFO usr
  bsdtar -cf - --uid 0 --gid 0 .PKGINFO .MTREE usr | zstd -T2 -o "$out/$name-1-x86_64.pkg.tar.zst"
)
bsdtar -xOf "$out/"*.pkg.tar.zst .PKGINFO

# Ship dynamically linked Qt and its selected plugins. Keep libc, graphics
# drivers, OpenSSL and the main desktop stack from the host.
app=$work/$name-linux-x86_64
cp -a "$root" "$app"
cp packaging/linux/{AppRun,wisla.desktop,wisla.svg} "$app/"
chmod +x "$app/AppRun"
printf '[Paths]\nPrefix=..\nPlugins=plugins\nLibraries=lib\n' > "$app/usr/bin/qt.conf"
plugins=/usr/lib/x86_64-linux-gnu/qt6/plugins
for group in platforms tls wayland-decoration-client wayland-graphics-integration-client wayland-shell-integration xcbglintegrations; do
  [[ -d "$plugins/$group" ]] || continue
  mkdir -p "$app/usr/plugins/$group"
  cp "$plugins/$group/"*.so "$app/usr/plugins/$group/"
done
test -e "$app/usr/plugins/tls/libqopensslbackend.so"
test -e "$app/usr/plugins/platforms/libqxcb.so"
test -e "$app/usr/plugins/platforms/libqoffscreen.so"
mkdir -p "$app/usr/lib" "$app/usr/share/doc/wisla/dependencies"
notice=$app/usr/share/doc/wisla/dependencies
# Collect copyright records for each package supplying a bundled file.
record() {
  local lib pkg
  lib=$(realpath "$1")
  pkg=$( { dpkg-query -S "$lib" 2>/dev/null || dpkg-query -S "${lib#/usr}"; } | awk -F: 'NR==1 {print $1}')
  cp -L "/usr/share/doc/$pkg/copyright" "$notice/$pkg.txt"
  dpkg-query -W -f='${source:Package} ${source:Version}\n' "$pkg" >> "$work/sources"
}
for file in "$app"/usr/plugins/*/*.so; do
  record "$plugins/${file#"$app/usr/plugins/"}"
done
ldd "$app/usr/bin/wisla" "$app"/usr/plugins/*/*.so |
  awk '$2=="=>" && $3~/^\// {print $3}' | sort -u > "$work/shared"
while read -r file; do
  case ${file##*/} in
    libQt6*|libicu*|libdouble-conversion*|libb2.*|libmd4c.*|libxcb-*|libxkbcommon*|libpcre2-16*|libgomp.*)
      cp -L "$file" "$app/usr/lib/"
      record "$file"
      ;;
  esac
done < "$work/shared"
sort -u "$work/sources" > "$notice/ubuntu-source-packages.txt"
cp /usr/share/common-licenses/{GPL-3,LGPL-3} "$notice/"
cat > "$notice/source.txt" <<META
Portable libraries are unmodified Ubuntu 24.04 (noble) binaries. See the accompanying
copyright files and ubuntu-source-packages.txt. Obtain source packages with
apt source PACKAGE=VERSION using the corresponding Ubuntu deb-src repositories,
or https://launchpad.net/ubuntu/+source/PACKAGE/VERSION.
The AppImage runtime is from https://github.com/AppImage/type2-runtime/releases/tag/20251108.
META
export QT_QPA_PLATFORM=offscreen
"$app/AppRun" --smoke
tar -C "$work" -czf "$out/$name-linux-x86_64.tar.gz" "${app##*/}"

# A type-2 AppImage is a runtime followed by a SquashFS filesystem.
curl -fLsS --retry 3 https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 -o "$work/runtime"
echo "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d  $work/runtime" | sha256sum --check
mksquashfs "$app" "$work/filesystem" -noappend -all-root -comp gzip -no-progress
image=$out/$name-x86_64.AppImage
cat "$work/runtime" "$work/filesystem" > "$image"
chmod +x "$image"
"$image" --appimage-extract-and-run --smoke
