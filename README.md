<p align="center">
  <img src="pkgbuild/icons/parcel-256.png" alt="Parcel 3D Application Icon" width="112" height="112" />
</p>

<h1 align="center">Parcel for Omarchy</h1>

<p align="center">
  <strong>Native Omarchy &amp; Arch Linux App Installer, Cross-Distro Pacman Converter, and AUR Publisher</strong>
</p>

<p align="center">
  <a href="https://omarchy.org"><img src="https://img.shields.io/badge/Built%20for-Omarchy-7aa2f7?style=flat-square" alt="Built for Omarchy" /></a>
  <a href="https://archlinux.org"><img src="https://img.shields.io/badge/Platform-Arch%20Linux-1793d1?style=flat-square&logo=archlinux&logoColor=white" alt="Arch Linux" /></a>
  <a href="https://hyprland.org"><img src="https://img.shields.io/badge/Desktop-Hyprland%20%2F%20Wayland-58e1ff?style=flat-square" alt="Hyprland / Wayland" /></a>
  <img src="https://img.shields.io/badge/Stack-C%2B%2B17%20%2F%20Qt%206%20Quick-41cd52?style=flat-square&logo=qt&logoColor=white" alt="C++17 / Qt 6 Quick" />
  <a href="https://github.com/asteng88/parcel/releases/latest"><img src="https://img.shields.io/github/v/release/asteng88/parcel?style=flat-square&color=f7768e" alt="Latest Release" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-e0af68?style=flat-square" alt="MIT License" /></a>
</p>

<p align="center">
  <img src="screenshot.png" alt="Parcel on Omarchy — Installed apps, Wayland toggle, AUR publishing, and rollback" width="960" />
</p>

---

## Built for Omarchy & Arch Linux

**Parcel** is a fast, native **C++17 / Qt Quick** desktop application crafted specifically for **Omarchy** and **Arch Linux**. It unifies discovering, verifying, converting, installing, updating, and publishing Linux apps into a single keyboard-first desktop experience that feels right at home on Hyprland:

- **Native Omarchy look, live** — follows your active Omarchy theme palette (`colors.toml` dark & light modes), `[controls]`/`[font]`/`[spacing]` tokens (`shell.toml` + user overrides), system `monospace` font, Hyprland corner rounding and reduced motion (`hyprctl`), and Omarchy language with flat foreground-glass controls.
- **Native Arch first** — always ranks native Omarchy & Arch `pacman` packages above AUR, Flatpak, GitHub Releases, and cross-distro formats, and greys out options that won't install cleanly on your architecture or setup.
- **Cross-distro to native `pacman` conversion** — converts `.AppImage`, Ubuntu/Debian `.deb`, Fedora `.rpm`, and Linux `.tar.*`/`.zip` archives into native Arch packages (`makepkg` + `pacman -U`) with automatic ELF dependency detection (`readelf -d` → `depends=()`).
- **Zero launcher clutter** — automatically prevents duplicate `.desktop` entries, detects broken launchers with one-click **Clean Duplicates**, and offers a per-app **Force native Wayland (`--ozone-platform-hint=auto`)** toggle for crisp HiDPI rendering on Hyprland.

---

## Screenshots

### Installed Apps, Wayland Flags, AUR Publishing & Rollback
![Installed Apps](docs/screenshots/installed.png)

### Multi-Source Discover (Best Options First)
![Discover Multi-Source Search](docs/screenshots/discover.png)

### Downloads Inspector, SHA-256 Verification & Pacman Conversion
![Downloads Inspector and Conversion](docs/screenshots/downloads.png)

### Parcel Options, AUR Account Auto-Setup & Omarchy Maintenance
![Options, AUR Auto-Setup and Maintenance](docs/screenshots/options.png)

---

## Key Features

### Multi-Source Discovery (Best Options First)
- Searches **Omarchy & Arch repositories** (`pacman`), **AUR** (AUR RPC v5), **Flathub / Flatpak** (API v2 + `flatpak`), **GitHub Releases** (`.pkg.tar.*`, `.AppImage`, `.deb`, `.rpm`, `.tar.*`/`.zip`, `.flatpakref`), **DuckDuckGo Web Search** with **Scan Page for Linux Downloads**, and your local **`~/Downloads`** folder.
- Paste any `owner/repo` or GitHub URL directly to inspect compatible Linux release assets.
- Incompatible architectures (e.g. `arm64` on `x86_64`), repos with no Linux releases, or missing prerequisites are automatically greyed out with a clear reason and sorted to the bottom.

### Cross-Distro Package Inspector & Native Pacman Converter
- **`.AppImage`**: install locally without root (`~/.local/share/parcel/apps/`) or unpack natively via `--appimage-extract` into a FUSE-free `/opt/<app>` Arch `pacman` package.
- **Linux Archives (`.tar.gz`, `.tar.xz`, `.tar.bz2`, `.tar.zst`, `.zip`)**: auto-inspects Electron `product.json`, `package.json`, `app.asar` (including binary ASAR icon extraction), `app-update.yml`, executables, CLI wrappers, URL schemes, and `chrome-sandbox`.
- **Ubuntu/Debian `.deb` & Fedora `.rpm`**: inspects metadata, desktop files, icons, and `chrome-sandbox`; extract locally to `~/.local/opt/<slug>` or convert directly into a native Arch `pacman` package.
- **Automatic ELF Dependency Detection**: scans extracted ELF binaries with `readelf -d`, ignores bundled libraries, maps external `.so` dependencies via `ldconfig` + `pacman -Qoq`, and bakes real `depends=()` into both `PKGBUILD` and `.PKGINFO`.
- **Editable `PKGBUILD` Preview & Linting**: preview generated `PKGBUILD`s before converting, edit saved `PKGBUILD`s, and run built-in + `namcap` checks.
- **Drag-and-Drop & SHA-256 Verification**: drag files directly onto Parcel (or double-click in your file manager); auto-verifies sibling `.sha256` / `SHA256SUMS` files and blocks tampered downloads.

### Built-In AUR Publishing & Credentials Backup
- **Auto-Setup New AUR Account** (`Options` → `O` or `Ctrl+,`): generates a dedicated Ed25519 SSH key (`~/.ssh/parcel_aur_ed25519`), adds a managed `Host aur.archlinux.org` block to `~/.ssh/config`, saves a portable `0600` credentials backup bundle, copies your public key to the clipboard, and opens `aur.archlinux.org/register`.
- **Export & Import Credentials Backup**: back up your AUR profile and SSH keypair (`0600`) to restore on any future Omarchy or Arch installation in one click.
- **Publish & Bump to AUR**: push verified converted packages directly to `ssh://aur@aur.archlinux.org/<name>-bin.git` with `# Maintainer:` header, real `sha256sums`, and `.SRCINFO`, plus 1-click **Bump & Republish** on newer versions.

### Launcher Hygiene, Updates, Rollback & Omarchy Maintenance
- **Automatic Duplicate Prevention & Cleanup**: detects and removes broken or duplicate `.desktop` files in `~/.local/share/applications/` automatically and via the **Clean Duplicates** review dialog.
- **Previous-Version Cleanup Prompt**: when a newer version installs alongside an older version without overwriting it, Parcel prompts to uninstall the old version, clean its launcher entry, and delete the old download.
- **1-Click Rollback**: preserves the previous converted `.pkg.tar.zst` so you can roll back immediately if an update regresses.
- **Arch & Omarchy Maintenance Card**: inspect and remove orphaned packages (`pacman -Qtdq`), prune `pacman` (`paccache -rk2`) and `yay` caches, and create pre-upgrade **Snapper** snapshots.

---

## Install on Omarchy / Arch Linux

### Option 1 — Native Omarchy Installer (Recommended)

Downloads, verifies the SHA-256 checksum, replaces any legacy `parcel` v0.2.0 package cleanly, and installs `omarchy-parcel` via `pacman`:

```bash
curl -fsSL https://github.com/asteng88/parcel/releases/download/v0.3.0/install-omarchy-parcel.sh | bash
```

### Option 2 — Manual Prebuilt Arch Package

Download `omarchy-parcel-0.3.0-1-x86_64.pkg.tar.zst` (and `.sha256`) from [GitHub Releases](https://github.com/asteng88/parcel/releases/latest):

```bash
sha256sum -c omarchy-parcel-0.3.0-1-x86_64.pkg.tar.zst.sha256
sudo pacman -U omarchy-parcel-0.3.0-1-x86_64.pkg.tar.zst
```

### Option 3 — Build & Install from Source

```bash
git clone https://github.com/asteng88/parcel.git
cd parcel
./bin/build
./bin/test
./bin/install
```

---

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `1` / `2` / `3` | Switch between **Installed**, **Discover**, and **Downloads** |
| `/` or `Ctrl+F` / `Ctrl+K` | Focus search |
| `Space` | Install, scan page, update selected app, or check updates |
| `U` | Check all tracked apps for updates |
| `Shift+U` | Update all outdated apps |
| `D` | Discover existing AppImages, `~/.local/opt` apps & Flatpaks |
| `X` | Uninstall selected app |
| `J` / `K` | Move selection down / up |
| `L` | Toggle Activity Log drawer |
| `O` or `Ctrl+,` | Open Parcel, AUR Publishing & Maintenance Options |
| `?` | Toggle keyboard shortcuts overlay |
| `Esc` | Close overlay, blur search, or close Activity Log |
| `Q` or `Ctrl+Q` | Quit Parcel (prompts if an operation is running) |

---

## Headless CLI & Agent Skill

Parcel runs cleanly without a display (`QT_QPA_PLATFORM=offscreen`) for scripts and coding agents:

```bash
parcel --version
parcel list --json
parcel discover --json
parcel downloads --json
parcel search ripgrep --source all --json
parcel check-updates --json
parcel install ~/Downloads/my-app.AppImage
parcel skill install
parcel open
```

---

## Repository Tags & Topics

`omarchy` · `arch-linux` · `archlinux` · `pacman` · `aur` · `hyprland` · `wayland` · `qt6` · `qml` · `cpp17` · `appimage` · `flatpak` · `package-manager` · `linux-desktop`

---

## License

Released under the **MIT License** — see [LICENSE](LICENSE) for full details.

- Copyright © 2026 `asteng88`
- Theme, translator, and Omarchy app scaffolding adapted from Omacut and Monologue, Copyright © David Heinemeier Hansson.
