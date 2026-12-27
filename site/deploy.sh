#!/usr/bin/env bash
# ============================================================
# site/deploy.sh -- deploy radukcapture.com (Firebase Hosting, site radukcapture)
#
# Run in Cloud Shell from this folder:   bash deploy.sh
# Writes the live view relay's address into public/live-config.json
# (read from Cloud Run, so nothing is typed by hand), copies the two
# gallery images from ~/radukcapture-site, then deploys. The home page's
# "Live view" link opens /live in its own window, which shows the stream
# while the relay is public and live, and "No live view at this time"
# otherwise. No key or token is in either page.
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

# The home page's two gallery images live in the original site folder.
for img in jupiter.png saturn.png; do
  if [[ ! -f "${HERE}/public/${img}" ]]; then
    if [[ -f "${HOME}/radukcapture-site/${img}" ]]; then
      cp "${HOME}/radukcapture-site/${img}" "${HERE}/public/${img}"
    elif [[ -f "${HOME}/radukcapture-site/public/${img}" ]]; then
      cp "${HOME}/radukcapture-site/public/${img}" "${HERE}/public/${img}"
    else
      echo "Stopped: ${img} not found in ~/radukcapture-site. Copy it to ${HERE}/public/ and run again."
      exit 1
    fi
  fi
done
echo "Relay for the page: ${URL:-none}"
cd "${HERE}"
firebase deploy --only hosting --project "${PROJECT}"
