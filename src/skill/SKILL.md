---
name: parcel
description: Search, install, upgrade, downgrade, and maintain apps, COPR repos, and firmware on Fedora via the Parcel CLI.
---

# Parcel CLI (Fedora)

Use `parcel` headlessly (`QT_QPA_PLATFORM=offscreen`) to manage Fedora packages, COPR repositories, Flatpaks, AppImages, DNF history, versionlocks, `.rpmnew`/`.rpmsave` config diffs, and `fwupd` firmware.

## Commands

- `parcel list [--explicit] [--json]` — list Parcel-tracked apps, versions, lock status, and pending updates.
- `parcel search <query> [--source all|downloads|repo|copr|flatpak|github|web] [--json]` — search Fedora repos, COPR, Flathub, GitHub Releases, Web, and Downloads.
- `parcel install <file|pkg> [--convert-rpm|--local|--user|--system]` — install or convert a local `.rpm`, `.AppImage`, `.deb`, `.flatpak`, `.flatpakref`, Linux archive, or Fedora repo package.
- `parcel remove <id|pkg>` — uninstall a tracked app or Fedora package.
- `parcel check-updates [--json]` / `parcel upgrade [--no-flatpak] [--no-appimage]` — check or apply updates.
- `parcel downgrade <pkg> [pkg2...] [--list-options] [--json]` — list older versions or downgrade multiple packages together.
- `parcel versionlock [list|add <pkg>|delete <pkg>] [--json]` — lock or unlock package versions.
- `parcel repo [list|enable <id>|disable <id>|copr-enable <o/p>|copr-disable <o/p>|rpmfusion] [--json]` — manage Fedora, COPR, and RPM Fusion repositories.
- `parcel history [list|undo <id>] [--json]` — inspect DNF history or undo a transaction.
- `parcel firmware [list|updates|refresh|update] [--json]` — inspect or update UEFI/peripheral firmware via `fwupd`.
- `parcel config-diffs [--json]` — inspect `.rpmnew` / `.rpmsave` diffs in `/etc`.
- `parcel cleanup [--orphans|--cache|--flatpak|--locks|--rpmdb]` — clean unused packages, caches, locks, or rebuild RPM DB.
- `parcel open` — launch the Parcel desktop window.
