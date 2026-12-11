# Parcel for Fedora

<p align="center">
  <img src="pkgbuild/icons/parcel-128.png" alt="Parcel 3D icon" width="96" height="96" />
</p>

Parcel for Fedora is a native C++ / Qt Quick desktop software manager and power-user CLI for **Fedora Linux** (DNF5 & DNF4, RPM, RPM Fusion, Fedora COPR, Flathub/Flatpak, GitHub Releases, the web, and `~/Downloads`), upgraded with a **Shelly-inspired** system maintenance, rollback, downgrade, firmware, and theming toolkit.

Every app installed or discovered through Parcel is tracked in `~/.local/share/parcel/installed.json`, with automatic app launcher integration, duplicate-entry prevention & cleanup, per-app Wayland & launch-environment editing, selective batch updates, version locking, 1-click rollback, and clean uninstalls.

## What's New in Parcel for Fedora (v0.3.0)

### Native Fedora Core
- **DNF5 & DNF4 + RPM backend**: Fast search (`dnf5 repoquery`), installed state reconciliation (`rpm -qa`), update checks (`dnf check-upgrade`), clean installs/upgrades/removals, and configurable DNF flags (`--best`, `--skip-broken`, `--refresh`).
- **Fedora COPR & RPM Fusion**: Search Fedora COPR projects directly via COPR API v3, enable/disable COPR repositories in one click, and enable **RPM Fusion Free & Nonfree** straight from Utilities.
- **Unified multi-source search**: Ranks Fedora official repos, RPM Fusion, COPR, local `.rpm`, Flathub, AppImages, GitHub Releases, and web downloads with architecture and prerequisite validation.

### Shelly-Inspired Power-User Upgrades
1. **System Utilities Toolbox** (`4` tab):
   - **Repositories**: Toggle any DNF repository enabled/disabled, enable/remove COPR repos, and 1-click install RPM Fusion Free/Nonfree.
   - **Config Diffs (`.rpmnew` / `.rpmsave`)**: Scans `/etc` for RPM package config diffs with an inline unified `diff -u` viewer.
   - **DNF Transaction History & 1-Click Undo**: Inspect recent DNF transactions and undo any transaction safely.
   - **System Maintenance**: Rebuild RPM DB (`rpm --rebuilddb`), detect & clear stale DNF locks, remove orphan packages (`dnf autoremove`), prune DNF caches (`dnf clean packages`), remove unused Flatpak runtimes, and clean duplicate/broken desktop launchers.
2. **Optional Firmware Updates (`fwupd` / LVFS)** (`5` tab):
   - Lists firmware-capable devices and pending LVFS updates when `fwupd` is installed, with 1-click metadata refresh and update — gracefully optional if `fwupd` is absent.
3. **Selective Batch Updates, Downgrade & Versionlock**:
   - Checkboxes on every outdated app + **Select All / None** and **Update Selected (N)**.
   - Exclude Flatpak or AppImage sources during combined upgrades (`--no-flatpak`, `--no-appimage`).
   - **Multi-version DNF Downgrade** dialog listing older versions available in enabled Fedora repositories.
   - **DNF Versionlock** toggle to pin any RPM package (`LOCKED` badge) so upgrades won't overwrite it.
4. **Cross-Distro → Native `.rpm` Converter**:
   - Convert **`.AppImage`**, **Debian/Ubuntu `.deb`**, and **Linux archives (`.tar.*`, `.zip`)** into native Fedora `.rpm` packages via editable `.spec` + `rpmbuild -bb`, with automatic ELF dependency detection (`readelf` + `rpm -qf` on `/usr/lib64`), built-in + `rpmlint` linting, and 1-click rollback.
5. **Theme Engine, Launch Options & Expanded CLI**:
   - **Freedesktop Portal (`org.freedesktop.portal.Settings`)** automatic dark/light detection + 6 curated palettes (*Fedora Dark*, *Fedora Light*, *Tokyo Night*, *Catppuccin Mocha*, *Nord*, *Dracula*) and live corner radius picker.
   - Per-app **Launch Environment Variables & Extra Arguments** editor (e.g., `MOZ_ENABLE_WAYLAND=1`, `--ozone-platform-hint=auto`) and **Explicit Only** installed filter.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `1` / `2` / `3` / `4` / `5` | Switch between Installed, Discover, Downloads, Utilities, and Firmware |
| `/` or `Ctrl+F` / `Ctrl+K` | Jump to search |
| `Space` | Install, scan page, update selected app, or check updates |
| `U` | Check all Parcel apps for updates |
| `Shift+U` | Update selected (or all) outdated apps |
| `D` | Discover existing AppImages, local installs & Flatpaks |
| `X` | Uninstall selected app |
| `J` / `K` | Move selection down / up |
| `L` | Toggle the Activity Log drawer |
| `O` or `Ctrl+,` | Toggle Theme, DNF & Parcel Options |
| `?` | Toggle keyboard shortcuts overlay |
| `Esc` | Close overlay, blur search, or close Activity Log |
| `Q` or `Ctrl+Q` | Quit Parcel (asks first if busy) |

## CLI

Parcel ships a full headless CLI for scripts, dotfiles, and agents (supports `--json` across commands):

```sh
parcel list --explicit --json
parcel search ripgrep --source all --json
parcel check-updates --json
parcel upgrade --no-flatpak
parcel downgrade firefox --list-options
parcel versionlock list
parcel versionlock add firefox
parcel repo list --json
parcel repo enable-copr atim/starship
parcel history list --json
parcel history undo 42
parcel config-diffs --json
parcel firmware list --json
parcel cleanup orphans
parcel install ~/Downloads/my-app.rpm
```

## Build, Test, and Install on Fedora

### One-command native Fedora build & install
```sh
./install-fedora-parcel.sh
```

### Manual build, test, and RPM packaging
```sh
sudo dnf install -y gcc-c++ make qt6-qtbase-devel qt6-qtdeclarative-devel \
    qt6-qtwayland rpm-build rpmlint desktop-file-utils libarchive binutils

./bin/build
./bin/test
./bin/install
```

## License

MIT — see [LICENSE](LICENSE).
