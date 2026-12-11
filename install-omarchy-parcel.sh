#!/usr/bin/env bash
# Native Omarchy & Arch Linux installer for Parcel (omarchy-parcel)
set -euo pipefail

REPO="${PARCEL_REPO:-asteng88/parcel}"
VERSION="${PARCEL_VERSION:-0.3.0}"
PKGREL="${PARCEL_PKGREL:-1}"
TAG="v${VERSION}"
AUTO_CONFIRM=0

for arg in "$@"; do
  case "$arg" in
    -y|--yes|--noconfirm) AUTO_CONFIRM=1 ;;
    -h|--help)
      cat <<EOF
Parcel for Omarchy — Native Installer (v${VERSION})

Usage:
  install-omarchy-parcel.sh [--yes]

Environment overrides:
  PARCEL_VERSION   Release version to install (default: ${VERSION})
  PARCEL_REPO      GitHub repository (default: ${REPO})
EOF
      exit 0
      ;;
  esac
done

info()  { printf '\033[1;34m==>\033[0m %s\n' "$*"; }
ok()    { printf '\033[1;32m==>\033[0m %s\n' "$*"; }
warn()  { printf '\033[1;33m==>\033[0m %s\n' "$*"; }
die()   { printf '\033[1;31mError:\033[0m %s\n' "$*" >&2; exit 1; }

command -v pacman >/dev/null 2>&1 || die "pacman not found — this installer targets Omarchy and Arch Linux."

ARCH="$(uname -m)"
PKG_NAME="omarchy-parcel-${VERSION}-${PKGREL}-${ARCH}.pkg.tar.zst"
SHA_NAME="${PKG_NAME}.sha256"
BASE_URL="https://github.com/${REPO}/releases/download/${TAG}"

TMPDIR="$(mktemp -d -t omarchy-parcel-install.XXXXXX)"
cleanup() { rm -rf "$TMPDIR"; }
trap cleanup EXIT

PACMAN_FLAGS=(--needed)
if [[ "$AUTO_CONFIRM" -eq 1 || ! -t 0 ]]; then
  PACMAN_FLAGS+=(--noconfirm)
fi

remove_legacy_parcel_pkg() {
  if pacman -Qi parcel >/dev/null 2>&1; then
    local pkg_info
    pkg_info="$(pacman -Qi parcel 2>/dev/null || true)"
    if grep -qE 'asteng88/parcel|apps on Omarchy' <<<"$pkg_info"; then
      warn "Detected legacy 'parcel' package (pre-0.3.0); replacing with 'omarchy-parcel'..."
      sudo pacman -R --noconfirm parcel
    fi
  fi
}

install_from_source() {
  command -v git >/dev/null 2>&1 || die "git is required to build from source on ${ARCH}."
  command -v makepkg >/dev/null 2>&1 || die "makepkg is required to build from source on ${ARCH}."
  info "No prebuilt package for ${ARCH}; building omarchy-parcel ${VERSION} from source..."
  git clone --depth 1 --branch "$TAG" "https://github.com/${REPO}.git" "${TMPDIR}/parcel"
  remove_legacy_parcel_pkg
  (cd "${TMPDIR}/parcel" && ./bin/install "${PACMAN_FLAGS[@]}")
}

if [[ "$ARCH" != "x86_64" ]]; then
  install_from_source
else
  SCRIPT_DIR=""
  if [[ -n "${BASH_SOURCE[0]:-}" && -f "${BASH_SOURCE[0]}" ]]; then
    SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
  fi

  if [[ -f "./${PKG_NAME}" && -f "./${SHA_NAME}" ]]; then
    info "Using local ${PKG_NAME}..."
    cp "./${PKG_NAME}" "./${SHA_NAME}" "${TMPDIR}/"
  elif [[ -n "$SCRIPT_DIR" && -f "${SCRIPT_DIR}/${PKG_NAME}" && -f "${SCRIPT_DIR}/${SHA_NAME}" ]]; then
    info "Using bundled ${PKG_NAME}..."
    cp "${SCRIPT_DIR}/${PKG_NAME}" "${SCRIPT_DIR}/${SHA_NAME}" "${TMPDIR}/"
  else
    command -v curl >/dev/null 2>&1 || die "curl is required to download ${PKG_NAME}."
    info "Downloading ${PKG_NAME} (${TAG})..."
    curl -fsSL -o "${TMPDIR}/${PKG_NAME}" "${BASE_URL}/${PKG_NAME}"
    curl -fsSL -o "${TMPDIR}/${SHA_NAME}" "${BASE_URL}/${SHA_NAME}"
  fi

  info "Verifying SHA-256 checksum..."
  (cd "${TMPDIR}" && sha256sum -c "${SHA_NAME}")

  remove_legacy_parcel_pkg

  info "Installing omarchy-parcel ${VERSION} with pacman..."
  sudo pacman -U "${PACMAN_FLAGS[@]}" "${TMPDIR}/${PKG_NAME}"
fi

if command -v update-desktop-database >/dev/null 2>&1; then
  sudo update-desktop-database /usr/share/applications >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  sudo gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor >/dev/null 2>&1 || true
fi

ok "Installed $(parcel --version 2>/dev/null || echo "omarchy-parcel ${VERSION}")! Launch from your Omarchy app launcher or run 'parcel'."
