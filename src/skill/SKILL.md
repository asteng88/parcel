---
name: parcel
description: Search, inspect, discover, and check updates for apps managed by Parcel on Omarchy via its CLI.
---

# Parcel CLI

Use `parcel` without a display to query apps tracked by Parcel, search repositories, AUR, Flathub, GitHub releases, the web, and Downloads, discover existing installs, or check for pending updates.

## Commands

- `parcel list [--json]` — list apps tracked by Parcel, their source (`repo`, `aur`, `flatpak`, `github`, `local`), installed version, launcher category, and latest version.
- `parcel discover [--json]` — auto-discover existing AppImages, `~/.local/opt` apps, and Flatpaks.
- `parcel downloads [--json]` — list installable packages (`.AppImage`, `.pkg.tar.*`, `.deb`, Linux archives, `.flatpakref`, shell installers) in the Downloads folder.
- `parcel install <file>` — install a local `.AppImage`, `.pkg.tar.*`, `.deb`, Linux archive, or `.flatpakref`.
- `parcel search <query> [--source all|downloads|repo|aur|flatpak|github|web] [--json]` — search Arch/Omarchy repositories, AUR, Flathub, GitHub releases, the web, and Downloads.
- `parcel check-updates [--json]` — check all Parcel-tracked apps (including online feeds for local apps) for newer versions.
- `parcel open` — launch the Parcel desktop window.

All headless commands exit `0` on success and `1` with an error message on `stderr` on failure.
