#!/usr/bin/env bash
set -euo pipefail

# Native Fedora installer for Parcel (DNF5 / DNF4 + RPM)
# Usage:
#   ./install-fedora-parcel.sh                 # build RPM from this checkout & install via dnf
#   ./install-fedora-parcel.sh /path/to/*.rpm  # verify & install a prebuilt .rpm

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
DNF="$(command -v dnf5 || command -v dnf || true)"

if [[ -z "$DNF" ]]; then
    echo "Error: dnf5 or dnf was not found. This installer targets Fedora Linux." >&2
    exit 1
fi

install_prebuilt_rpm() {
    local rpm_path="$1"
    if [[ ! -f "$rpm_path" ]]; then
        echo "Error: RPM file not found: $rpm_path" >&2
        exit 1
    fi

    local sha_file="${rpm_path}.sha256"
    if [[ -f "$sha_file" ]]; then
        echo "Verifying SHA-256 checksum from $(basename "$sha_file")..."
        (cd "$(dirname "$rpm_path")" && sha256sum -c "$(basename "$sha_file")")
    fi

    echo "Installing $(basename "$rpm_path") via $DNF..."
    sudo "$DNF" install -y "$rpm_path"
}

if [[ $# -ge 1 && "$1" == *.rpm ]]; then
    install_prebuilt_rpm "$1"
    echo "Parcel installed successfully. Run 'parcel' or 'parcel --version'."
    exit 0
fi

echo "Installing Fedora build dependencies via $DNF..."
sudo "$DNF" install -y \
    gcc-c++ \
    make \
    qt6-qtbase-devel \
    qt6-qtdeclarative-devel \
    qt6-qtwayland \
    rpm-build \
    desktop-file-utils \
    bsdtar

echo "Building and installing native Fedora RPM from $ROOT..."
exec "$ROOT/bin/install" "$@"
