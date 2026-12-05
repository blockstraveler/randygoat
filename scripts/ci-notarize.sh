#!/usr/bin/env bash
# Notarize and staple every bundle that scripts/ci-codesign.sh signed in this job.
#
# Usage: bash scripts/ci-notarize.sh
#
# Needs the NOTARY_KEY_P8 (base64 of the App Store Connect .p8 key),
# NOTARY_KEY_ID and NOTARY_ISSUER_ID secrets. Skipped, with a warning, when the
# bundles were only ad-hoc signed or the secrets are missing.
set -euo pipefail

TMP="${RUNNER_TEMP:-/tmp}"
LIST="$TMP/signed-bundles.txt"

if [ ! -s "$LIST" ]; then
  echo "::warning::No Developer ID-signed bundles - skipping notarization."
  exit 0
fi
if [ -z "${NOTARY_KEY_P8:-}" ] || [ -z "${NOTARY_KEY_ID:-}" ] || [ -z "${NOTARY_ISSUER_ID:-}" ]; then
  echo "::warning::Notarization secrets not available - bundles are signed but not notarized."
  exit 0
fi

KEY="$TMP/AuthKey_${NOTARY_KEY_ID}.p8"
printf '%s' "$NOTARY_KEY_P8" | base64 --decode > "$KEY"
trap 'rm -f "$KEY"' EXIT

# One submission for all bundles of this job.
STAGE="$TMP/notarize-stage"
mkdir -p "$STAGE"
sort -u "$LIST" | while IFS= read -r b; do
  ditto "$b" "$STAGE/$(basename "$b")"
done
ZIP="$TMP/notarize-submission.zip"
ditto -c -k --keepParent "$STAGE" "$ZIP"

OUT="$TMP/notary-result.json"
xcrun notarytool submit "$ZIP" \
  --key "$KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER_ID" \
  --wait --timeout 45m --output-format json | tee "$OUT"

STATUS="$(/usr/bin/plutil -extract status raw -o - "$OUT" 2>/dev/null || true)"
SUB_ID="$(/usr/bin/plutil -extract id raw -o - "$OUT" 2>/dev/null || true)"
if [ "$STATUS" != "Accepted" ]; then
  echo "::error::Notarization status: ${STATUS:-unknown}"
  [ -n "$SUB_ID" ] && xcrun notarytool log "$SUB_ID" \
    --key "$KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER_ID" || true
  exit 1
fi

# Staple the ticket into each original bundle so it validates offline too.
sort -u "$LIST" | while IFS= read -r b; do
  xcrun stapler staple "$b"
  xcrun stapler validate "$b"
  spctl --assess --type install --verbose=2 "$b" || spctl --assess --verbose=2 "$b"
done
rm -rf "$STAGE" "$ZIP"
echo "Notarized and stapled:"; sort -u "$LIST"
