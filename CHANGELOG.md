# Changelog

All notable changes to **Parcel for Omarchy** are documented here.

## [0.3.0] — 2026-12-10

### Native Omarchy UI Overhaul
- **Full Omarchy theme & shell integration**: Upgraded [`Theme`](src/theme.h) to read the complete active Omarchy palette (`colors.toml` dark and light modes, including `light.mode`), `[controls]`, `[font]`, and `[spacing]` tokens (`shell.toml` + `~/.config/omarchy/shell.toml`), system `monospace` font (`fc-match`), Hyprland corner rounding and reduced motion (`hyprctl`), and `OMARCHY_UI_*` environment overrides.
- **Native Qt Quick Controls (`Basic` style) & Omarchy component library**: Removed `QtQuick.Controls.Material` and all hardcoded hex colors across all 11 QML views and dialogs, replacing them with 9 custom Omarchy primitives (`OmButton`, `OmBadge`, `OmTextField`, `OmDropdown`, `OmCheckbox`, `OmKeycap`, `OmScrollBar`, `OmSpinner`, `OmCard`) using flat foreground-tinted glass controls, sharp/Hyprland-matched corners, and zero drop shadows.
- **Legibility across all Omarchy themes**: Enforced WCAG contrast floors for dimmed and faint text tones so low-contrast palettes (such as Everforest and Catppuccin Latte) stay crisp and readable alongside Tokyo Night, Gruvbox, and custom themes.
- **Layout & polish fixes**: Fixed overlapping keycaps in `ShortcutOverlay`, prevented scrollbar overlap across flickable panes (`InstalledDetailPane`, `DetailInspectorPane`, `OptionsOverlay`), and aligned selected-row accent rails cleanly for both sharp (`radius = 0`) and rounded Hyprland themes.

### Packaging, Installer & Documentation
- **Renamed Arch package to `omarchy-parcel`**: Updated `pkgbuild/PKGBUILD` (`pkgname=omarchy-parcel`, `url=https://github.com/asteng88/parcel`) to avoid AUR name collision with the unrelated `parcel` package.
- **Native Omarchy installer script**: Added `install-omarchy-parcel.sh` to download, SHA-256 verify, and install the native Arch package via `pacman -U`, automatically handling upgrades from legacy `parcel` v0.2.0 installs and falling back to building from source on `aarch64`.
- **Refreshed documentation & screenshots**: Updated `README.md`, `screenshot.png`, and `docs/screenshots/{installed,discover,downloads,options}.png` with the native Omarchy UI, formatted `LICENSE` headers for GitHub MIT detection, and added unit tests covering Omarchy palette/shell tokens and environment overrides.

## [0.2.0] — 2026-11-30

### Highlights
- **Multi-source Discover (best options first)**: Search Arch/Omarchy repos, AUR, Flathub (Flatpak), GitHub Releases, DuckDuckGo web search + Linux download scraper, and `~/Downloads`.
- **Cross-distro to native Arch (`pacman`) conversion**: Convert `.AppImage`, `.deb`, `.rpm`, and Linux archives (`.tar.*` / `.zip`) into native Arch packages with automatic ELF dependency detection (`readelf` → `depends=()`), editable `PKGBUILD` preview, and built-in/`namcap` linting.
- **Built-in AUR Publishing & Account Auto-Setup**: One-click Ed25519 SSH key & `~/.ssh/config` setup, portable `0600` credentials backup/import, direct push to `aur.archlinux.org`, and 1-click Bump & Republish.
- **App Launcher Hygiene & Hyprland Polish**: Duplicate `.desktop` prevention + Clean Duplicates dialog, per-app Force native Wayland toggle, drag-and-drop + MIME associations, SHA-256 verification, 1-click rollback, Arch & Omarchy Maintenance card, and 3D Parcel icon.
