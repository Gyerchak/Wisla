# Linux x86-64 packages

Choose one package. The optional [download helper](https://github.com/Gyerchak/Wisla/releases/latest/download/Wisla-linux.sh) checks SHA-256 and prints installation instructions. Save it, review it, then use e.g. `bash Wisla-linux.sh arch` or `bash Wisla-linux.sh appimage`. The map is downloaded separately at first start. The executable and packages use the same local game data format.

| Package | Installation |
|---|---|
| Ubuntu 24.04 or Debian 13 | `sudo apt install ./Wisla-*-1_amd64.deb` |
| Fedora | `sudo dnf install ./Wisla-*-1.x86_64.rpm` |
| Arch Linux | `sudo pacman -U ./Wisla-*-1-x86_64.pkg.tar.zst` |
| AppImage | Mark the file executable and run it. Use `--appimage-extract-and-run` without FUSE. |
| Portable tarball | Extract `Wisla-<version>-linux-x86_64.tar.gz`, then run `AppRun` in the extracted directory. |
| Container | Place `Wisla-container.sh` and the matching container archive together. Run `bash Wisla-container.sh` from that directory. |

Native installs provide the `wisla` command and desktop menu entry. Uninstall using the system package manager and package name `wisla`. The portable and AppImage builds bundle Qt and selected dependencies, and need a desktop system compatible with Ubuntu 24.04 libraries including glibc 2.39 and OpenSSL 3. Use a single version per download directory so the commands above match exactly one package.

The container helper prefers Podman with a user namespace and otherwise uses Docker. It mounts the display socket, X11 authorization file if needed, and a writable data directory at `${XDG_DATA_HOME:-$HOME/.local/share}/wisla-container`. Run only trusted, verified releases. The image includes the application runtime, while the initial map download still requires network access. The smoke check, `bash Wisla-container.sh --smoke`, disables networking.

## Build

The reusable workflow in `.github/workflows/linux.yml` builds on Ubuntu 24.04 and checks the executable, portable tree, AppImage and container with the offscreen Qt platform. The container installs the release DEB. RPM and Arch package metadata are inspected independently. AppImage generation joins a SHA-256-pinned official type-2 runtime with the portable SquashFS filesystem.
