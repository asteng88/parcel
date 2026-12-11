Name:           parcel
Version:        0.3.0
Release:        2%{?dist}
Summary:        Native Fedora software manager for DNF, COPR, Flatpak, and local packages

License:        MIT
URL:            https://github.com/asteng88/parcel
Source0:        parcel-%{version}.tar.gz

BuildRequires:  gcc-c++
BuildRequires:  make
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  desktop-file-utils

Requires:       qt6-qtbase
Requires:       qt6-qtbase-gui
Requires:       qt6-qtdeclarative
Requires:       qt6-qtwayland
Requires:       xdg-desktop-portal
Requires:       bsdtar
Requires:       (dnf5 or dnf)
Requires:       hicolor-icon-theme

Recommends:     flatpak
Recommends:     fwupd
Recommends:     rpm-build
Recommends:     rpmlint
Recommends:     binutils
Recommends:     libnotify
Recommends:     diffutils

%description
Parcel for Fedora is a native C++ / Qt Quick desktop application and CLI for
searching, inspecting, converting, installing, updating, downgrading, and
removing Linux applications across Fedora DNF repositories, RPM Fusion,
Fedora COPR, Flathub (Flatpak), GitHub Releases, the web, and ~/Downloads.

Inspired by Shelly's power-user toolkit, Parcel includes selective batch
updates, DNF package downgrade and version locking, a System Utilities toolbox
(repositories, COPR, RPM Fusion, .rpmnew/.rpmsave diff viewer, DNF history
and 1-click undo, RPM database repair, orphan and cache cleanup), optional
LVFS firmware updates via fwupd, cross-distribution package-to-RPM conversion
with ELF dependency detection, and live portal-aware themes.

%prep
%autosetup -n parcel-%{version}

%build
QMAKE="$(command -v qmake6 || command -v qmake-qt6)"
mkdir -p build
pushd build
"$QMAKE" ../parcel.pro QMAKE_CXXFLAGS+="%{optflags}" QMAKE_LFLAGS+="%{?__global_ldflags}"
%make_build
popd

%install
install -Dm755 build/parcel %{buildroot}%{_bindir}/parcel
install -Dm644 LICENSE %{buildroot}%{_licensedir}/%{name}/LICENSE
install -Dm644 rpm/parcel.desktop %{buildroot}%{_datadir}/applications/parcel.desktop
for sz in 512 256 128 64 48 32; do
    install -Dm644 pkgbuild/icons/parcel-${sz}.png \
        %{buildroot}%{_datadir}/icons/hicolor/${sz}x${sz}/apps/parcel.png
done

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/parcel.desktop

%files
%license LICENSE
%doc README.md
%{_bindir}/parcel
%{_datadir}/applications/parcel.desktop
%{_datadir}/icons/hicolor/*/apps/parcel.png

%changelog
* Fri Dec 11 2026 Parcel Maintainers <parcel@localhost> - 0.3.0-2
- Fix severe Fedora latency: use DNF5 --cacheonly (-C) and --installed flags with automatic fallback
- Move startup reconciliation, Repositories, History, Config Diffs, Maintenance, Firmware, and Downgrade queries to background threads
- Make Freedesktop Portal D-Bus color-scheme lookup non-blocking with a 1.5s timeout
- Cache QML installedApps/searchResults lists and executable/OS lookups, and lazy-load Utilities sub-tabs

* Fri Dec 11 2026 Parcel Maintainers <parcel@localhost> - 0.3.0-1
- Port Parcel v0.2.0 to Fedora with native DNF5/DNF4, RPM, COPR, and RPM Fusion support
- Add Shelly-inspired Utilities toolbox (repos, .rpmnew/.rpmsave diffs, DNF history undo, RPM DB rebuild, stale lock cleanup, orphan/cache cleanup)
- Add optional LVFS firmware update page via fwupd
- Add selective batch updates, multi-package DNF downgrade dialog, and DNF versionlock
- Add cross-distro .AppImage/.deb/archive to native .rpm converter with ELF dependency detection and rpmlint
- Add Freedesktop Portal dark/light theming, curated color palettes, live corner radius, and expanded CLI
