---
name: parcel
description: Search, inspect, and check updates for apps managed by Parcel on Omarchy via its CLI.
---

# Parcel CLI

Use `parcel` without a display to query apps tracked by Parcel, search repositories and GitHub releases, or check for pending updates.

## Commands

- `parcel list [--json]` — list apps installed through Parcel, their source (`repo`, `aur`, `github`), installed version, and known latest version.
- `parcel search <query> [--source all|repo|aur|github] [--json]` — search Arch/Omarchy repositories, the AUR, and GitHub releases.
- `parcel check-updates [--json]` — check all Parcel-managed apps for newer versions.
- `parcel open` — launch the Parcel desktop window.

All headless commands exit `0` on success and `1` with an error message on `stderr` on failure.
