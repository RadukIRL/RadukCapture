#!/usr/bin/env bash
# ============================================================
# site/deploy.sh -- deploy the site (Firebase Hosting)
#
# Run in Cloud Shell from this folder:
#     cp site.env.example site.env     (once; fill in your project and site)
#     bash deploy.sh
#
# Phase 236: nothing in this folder names a project, a site or a relay.
# They come from site.env (gitignored) or the environment, so anyone can
# deploy these pages for their own domain the way radukcapture.com is.
#
# The pages are deployed from a staging copy, so no tracked file changes:
#   - live-config.json is written there with the relay's address (read from
#     Cloud Run, or RELAY_URL), never kept in the repository;
#   - firebase.json there names SITE_ID, and its Content-Security-Policy
#     allows exactly that relay (https and wss), not every run.app address.
# The home page's "Live view" link opens /live in its own window, which
# shows the stream while the relay is public and live, and "No live view at
# this time" otherwise. No key or token is in any page.
# ============================================================
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
# shellcheck disable=SC1091
[[ -f "${HERE}/site.env" ]] && set -a && . "${HERE}/site.env" && set +a
PROJECT="${PROJECT:-}"
SITE_ID="${SITE_ID:-}"
SERVICE="${SERVICE:-live-relay}"
REGION="${REGION:-us-west1}"
RELAY_URL="${RELAY_URL:-}"
if [[ -z "${PROJECT}" || "${PROJECT}" == "my-project-id" || -z "${SITE_ID}" || "${SITE_ID}" == "my-site-id" ]]; then
  echo "Stopped: set PROJECT and SITE_ID in ${HERE}/site.env first (cp site.env.example site.env)."
  exit 1
fi
gcloud config set project "${PROJECT}" >/dev/null

URL="${RELAY_URL%/}"
if [[ -z "${URL}" ]]; then
  URL="$(gcloud run services describe "${SERVICE}" --region "${REGION}" --format='value(status.url)' 2>/dev/null || true)"
fi
if [[ -n "${URL}" && ! "${URL}" =~ ^https://[A-Za-z0-9.-]+(:[0-9]+)?(/[A-Za-z0-9._/-]*)?$ ]]; then
  echo "Stopped: the relay address must be https://host[/path], not '${URL}'."
  exit 1
fi
[[ -z "${URL}" ]] && echo "No relay found: the page will always say 'No live view at this time'."

# The home page's gallery images live outside the repository.
for img in jupiter.png saturn.png; do
  if [[ ! -f "${HERE}/public/${img}" ]]; then
    for src in "${HOME}/${SITE_ID}-site/${img}" "${HOME}/${SITE_ID}-site/public/${img}"; do
      [[ -f "${src}" ]] && cp "${src}" "${HERE}/public/${img}" && break
    done
    if [[ ! -f "${HERE}/public/${img}" ]]; then
      echo "Stopped: ${img} not found. Copy it to ${HERE}/public/ and run again."
      exit 1
    fi
  fi
done

STAGE="$(mktemp -d)"
trap 'rm -rf "${STAGE}"' EXIT
cp -r "${HERE}/public" "${STAGE}/public"
cp "${HERE}/firebase.json" "${STAGE}/firebase.json"
printf '{ "relay": "%s" }\n' "${URL}" > "${STAGE}/public/live-config.json"
ORIGIN=""
if [[ -n "${URL}" ]]; then
  ORIGIN="$(printf '%s' "${URL}" | sed -E 's#^(https://[^/]+).*#\1#')"
fi
python3 - "${STAGE}/firebase.json" "${SITE_ID}" "${ORIGIN}" <<'PY'
import json, sys
path, site, origin = sys.argv[1], sys.argv[2], sys.argv[3]
with open(path) as f:
    cfg = json.load(f)
cfg["hosting"]["site"] = site
relay = (origin + " " + origin.replace("https://", "wss://", 1)) if origin else ""
for h in cfg["hosting"]["headers"]:
    for kv in h["headers"]:
        if kv["key"] == "Content-Security-Policy":
            kv["value"] = kv["value"].replace("https://*.run.app wss://*.run.app", relay).replace("  ", " ")
with open(path, "w") as f:
    json.dump(cfg, f, indent=2)
PY
echo "Site:  ${SITE_ID} in ${PROJECT}"
echo "Relay: ${URL:-none}"
cd "${STAGE}"
firebase deploy --only hosting --project "${PROJECT}"
