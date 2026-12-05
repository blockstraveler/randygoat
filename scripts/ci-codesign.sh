#!/usr/bin/env bash
# Code-sign macOS plug-in / app bundles for distribution.
#
# Usage: bash scripts/ci-codesign.sh <bundle> [<bundle> ...]
#
# With the MACOS_CERT_P12 / MACOS_CERT_PASSWORD secrets present this signs with
# the "Developer ID Application" certificate, the hardened runtime and a secure
# timestamp, which is what notarization requires. Without them (e.g. pull
# requests from forks) it falls back to an ad-hoc signature, as before.
#
# Every bundle signed is appended to $RUNNER_TEMP/signed-bundles.txt so that
# scripts/ci-notarize.sh can notarize and staple them afterwards.
set -euo pipefail

[ $# -gt 0 ] || { echo "usage: $0 <bundle>..." >&2; exit 2; }

TMP="${RUNNER_TEMP:-/tmp}"
LIST="$TMP/signed-bundles.txt"
KEYCHAIN="$TMP/devid-signing.keychain-db"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

setup_keychain() {
  [ -f "$TMP/devid-identity" ] && return 0
  local kc_pass p12
  kc_pass="$(uuidgen)"
  p12="$TMP/devid.p12"
  printf '%s' "$MACOS_CERT_P12" | base64 --decode > "$p12"

  security create-keychain -p "$kc_pass" "$KEYCHAIN"
  security set-keychain-settings -lut 21600 "$KEYCHAIN"
  security unlock-keychain -p "$kc_pass" "$KEYCHAIN"
  security import "$p12" -k "$KEYCHAIN" -P "$MACOS_CERT_PASSWORD" -f pkcs12 \
    -T /usr/bin/codesign -T /usr/bin/security
  rm -f "$p12"

  # Apple's Developer ID G2 intermediate, so codesign can build the full chain.
  if curl -fsSL -o "$TMP/DeveloperIDG2CA.cer" https://www.apple.com/certificateauthority/DeveloperIDG2CA.cer; then
    security import "$TMP/DeveloperIDG2CA.cer" -k "$KEYCHAIN" || true
  fi

  security set-key-partition-list -S apple-tool:,apple:,codesign: -s -k "$kc_pass" "$KEYCHAIN" >/dev/null
  # Put our keychain first in the search list, keeping the existing ones.
  # shellcheck disable=SC2046
  security list-keychains -d user -s "$KEYCHAIN" $(security list-keychains -d user | tr -d '"')

  security find-identity -v -p codesigning "$KEYCHAIN" \
    | awk -F'"' '/Developer ID Application/ {print $2; exit}' > "$TMP/devid-identity"
  if [ ! -s "$TMP/devid-identity" ]; then
    echo "::error::No 'Developer ID Application' identity found in MACOS_CERT_P12"
    rm -f "$TMP/devid-identity"
    exit 1
  fi
  echo "Signing identity: $(cat "$TMP/devid-identity")"
}

if [ -n "${MACOS_CERT_P12:-}" ] && [ -n "${MACOS_CERT_PASSWORD:-}" ]; then
  setup_keychain
  IDENTITY="$(cat "$TMP/devid-identity")"
  for b in "$@"; do
    args=(--force --deep --timestamp --options runtime --sign "$IDENTITY")
    # A standalone app reading the audio input needs this entitlement under the
    # hardened runtime; plug-ins inherit their host's entitlements instead.
    case "$b" in
      *.app) args+=(--entitlements "$HERE/standalone.entitlements") ;;
    esac
    codesign "${args[@]}" "$b"
    codesign --verify --strict --verbose=2 "$b"
    printf '%s\n' "$(cd "$(dirname "$b")" && pwd)/$(basename "$b")" >> "$LIST"
  done
else
  echo "::warning::MACOS_CERT_P12 secret not available - ad-hoc signing only (not distributable)."
  for b in "$@"; do
    codesign --force --deep --sign - "$b"
  done
fi
