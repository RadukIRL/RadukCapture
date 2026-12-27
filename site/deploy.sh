#!/usr/bin/env bash
# ============================================================
# site/deploy.sh -- deploy radukcapture.com (Firebase Hosting, site radukcapture)
#
# Run in Cloud Shell from this folder:   bash deploy.sh
# Writes the live view relay's address into public/live-config.json
# (read from Cloud Run, so nothing is typed by hand), then deploys.
# The page holds no key or token: it reads the relay's public status
# and shows the stream only when the relay is public and live.
# ============================================================
set -euo pipefail
PROJECT="${PROJECT:-radukcapture}"
REGION="${REGION:-us-west1}"
HERE="$(cd "$(dirname "$0")" && pwd)"
gcloud config set project "${PROJECT}" >/dev/null
URL="$(gcloud run services describe live-relay --region "${REGION}" --format='value(status.url)' 2>/dev/null || true)"
if [[ -z "${URL}" ]]; then
  echo "No live-relay service found: the page will always say 'No live view at this time'."
fi
printf '{ "relay": "%s" }\n' "${URL}" > "${HERE}/public/live-config.json"
echo "Relay for the page: ${URL:-none}"
cd "${HERE}"
firebase deploy --only hosting --project "${PROJECT}"
