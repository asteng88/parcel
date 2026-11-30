# Parcel

![Parcel showing installed apps and pending updates](screenshot.png)

Parcel is a native Omarchy desktop app for searching, installing, updating, and removing apps across Arch & Omarchy repositories, the AUR, and GitHub Releases (Linux AppImages).

Every app installed through Parcel is tracked in `~/.local/share/parcel/installed.json`, so you can see everything you installed with it, check for updates in one click, and uninstall cleanly whenever you want.

## What it does

- **Search everywhere**: Query Arch & Omarchy repositories (`pacman`), the AUR (AUR RPC v5), and GitHub Releases — or paste any `owner/repo` or GitHub URL directly.
- **Install & track**: Installs repo packages via `pacman`, AUR packages via `yay`, and GitHub AppImages into `~/.local/share/parcel/apps/` with a `~/.local/bin/` symlink and Omarchy app launcher entry.
- **Know when updates are ready**: Checks repo packages (`checkupdates`), AUR packages (AUR RPC multi-info), and GitHub Releases (`/releases/latest`) concurrently, with one-click per-app updates or **Update All**.
- **Clean uninstalls**: Removes repo/AUR packages via `pacman -Rns` and removes GitHub AppImages along with their symlinks and `.desktop` entries, always asking for confirmation first.
- **Omarchy native**: Follows your Omarchy theme accent, Hyprland corner rounding, and Omarchy language setting live.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| `1` / `2` | Switch between Installed and Discover |
| `/` or `Ctrl+F` / `Ctrl+K` | Jump to search |
| `Space` | Install or update selected app, or check for updates |
| `U` | Check all Parcel apps for updates |
| `Shift+U` | Update all outdated apps |
| `X` | Uninstall selected app |
| `J` / `K` | Move selection down / up |
| `L` | Toggle the Activity Log drawer |
| `?` | Toggle keyboard shortcuts overlay |
| `Esc` | Close overlay, blur search, or close Activity Log |
| `Q` or `Ctrl+Q` | Quit Parcel (asks first if busy) |

## CLI

Parcel also works without a display for scripts and agents:

```sh
parcel list --json
parcel search ripgrep --source all --json
parcel check-updates --json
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
