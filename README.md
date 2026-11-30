# Parcel

<p align="center">
  <img src="pkgbuild/icons/parcel-128.png" alt="Parcel 3D icon" width="96" height="96" />
</p>

![Parcel showing installed apps and pending updates](screenshot.png)

Parcel is a native Omarchy & Arch Linux desktop app (C++ / Qt Quick) for searching, inspecting, converting, installing, updating, publishing, and removing Linux applications across Arch & Omarchy repositories, the AUR, Flathub (Flatpak), GitHub Releases, the web, and your local `~/Downloads` folder.

Every app installed or discovered through Parcel is tracked in `~/.local/share/parcel/installed.json`, with automatic app launcher integration, duplicate-entry prevention & cleanup, native Wayland toggles, online update tracking (even for local downloads and archives), desktop toast notifications, rollback support, and clean uninstalls.

## What it does

- **Search everywhere (best options first)**: Query Arch & Omarchy repositories (`pacman`), the AUR (AUR RPC v5), Flathub (API v2 + `flatpak`), GitHub Releases (`.AppImage`, `.pkg.tar.*`, `.deb`, `.rpm`, and Linux archives), the web (DuckDuckGo + **Scan Page for Linux Downloads**), and your `~/Downloads` folder — or paste any `owner/repo` or GitHub URL directly. Results automatically rank the best native installation options first and grey out options that cannot install cleanly on your system (wrong CPU architecture, missing release assets, or missing prerequisites).
- **Convert cross-distro packages to native Arch (`pacman`) packages**:
  - **`.AppImage`**, **Ubuntu/Debian `.deb`**, **Fedora `.rpm`**, and **Linux Archives (`.tar.gz`, `.tar.xz`, `.tar.bz2`, `.tar.zst`, `.zip`)** can be installed locally without root (`~/.local/opt`) or **converted into native Arch `pacman` packages** via `makepkg` + `pacman -U`.
  - **Automatic ELF dependency detection**: scans extracted binaries with `readelf -d` + `ldconfig` + `pacman -Qo` to populate real Arch `depends=()` in both `PKGBUILD` and `.PKGINFO` (excluding bundled app libraries).
  - **Preview, edit & lint `PKGBUILD`s**: inspect generated `PKGBUILD`s before converting, edit saved `PKGBUILD`s, and run built-in + `namcap` checks.
  - **Drag-and-drop & SHA-256 verification**: drop packages straight onto Parcel (or double-click in your file manager); automatically verifies sibling `.sha256` / `SHA256SUMS` files and blocks tampered downloads.
  - **Arch `.pkg.tar.*`, Flatpak / `.flatpakref`, & shell scripts**: installs natively via `pacman -U`, `flatpak` (auto-installing `flatpak` and adding Flathub if needed), or with safety confirmation for shell installers.
- **Built-in AUR Publishing & Account Auto-Setup**:
  - One-click **Auto-Setup New AUR Account** in Options (`O` / `Ctrl+,`) generates a dedicated Ed25519 SSH key, configures `~/.ssh/config`, saves a portable `0600` credentials backup (exportable & re-importable on future machines), copies your public key, and opens `aur.archlinux.org/register`.
  - Publish verified converted packages directly to the AUR (with `# Maintainer:` header, real `sha256sums`, and `.SRCINFO`) and **Bump & Republish** on future updates.
- **App launcher hygiene & Hyprland/Omarchy polish**:
  - Infers or lets you choose the FreeDesktop XDG Main Category, refreshes desktop/icon caches, **automatically prevents duplicate `.desktop` entries**, and includes a **Clean Duplicates** review dialog for broken or duplicate launchers.
  - Per-app **Force native Wayland (`--ozone-platform-hint=auto`)** toggle for crisp HiDPI rendering on Hyprland.
  - Post-install cleanup prompt when a newer version doesn't overwrite an older install (uninstalls old app, menu entry, and old download).
- **Updates, Rollback & System Maintenance**:
  - Checks repo packages (`checkupdates`), AUR packages, Flatpaks, GitHub Releases, and custom online sources (`latest-linux.yml`, GitHub, AUR, download pages), with desktop toast notifications (`notify-send`).
  - Saves the previous built `.pkg.tar.zst` for **1-click Roll Back** on converted packages.
  - Built-in **Arch & Omarchy Maintenance** card in Options: remove orphaned packages, prune `pacman`/`yay` caches (`paccache -rk2`), and create pre-upgrade **Snapper** snapshots.
- **Omarchy native**: Follows your Omarchy theme accent, Hyprland corner rounding, and Omarchy language setting live.

## Install from Release

Download the latest `parcel-*-x86_64.pkg.tar.zst` from [GitHub Releases](https://github.com/asteng88/parcel/releases) and install with `pacman`:

```sh
sudo pacman -U parcel-0.2.0-1-x86_64.pkg.tar.zst
```

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| `1` / `2` / `3` | Switch between Installed, Discover, and Downloads |
| `/` or `Ctrl+F` / `Ctrl+K` | Jump to search |
| `Space` | Install, scan page, update selected app, or check updates |
| `U` | Check all Parcel apps for updates |
| `Shift+U` | Update all outdated apps |
| `D` | Discover existing AppImages, local installs & Flatpaks |
| `X` | Uninstall selected app |
| `J` / `K` | Move selection down / up |
| `L` | Toggle the Activity Log drawer |
| `O` or `Ctrl+,` | Toggle Parcel & AUR Options |
| `?` | Toggle keyboard shortcuts overlay |
| `Esc` | Close overlay, blur search, or close Activity Log |
| `Q` or `Ctrl+Q` | Quit Parcel (asks first if busy) |

## CLI

Parcel also works without a display for scripts and agents:

```sh
parcel list --json
parcel discover --json
parcel downloads --json
parcel search ripgrep --source all --json
parcel check-updates --json
parcel install ~/Downloads/my-app.AppImage
parcel skill install
parcel open
```

## Build, test, and install

```sh
./bin/build
./bin/test
./bin/install
```

## License

MIT — see [LICENSE](LICENSE).
