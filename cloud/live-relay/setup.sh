#!/usr/bin/env bash
# ============================================================
# cloud/live-relay/setup.sh -- deploy the live view relay (LV1a)
#
# Run in Cloud Shell, from this folder, signed in as the project owner:
#     cp relay.env.example relay.env     (once; fill in your project and site)
#     bash setup.sh
#
# Phase 236: nothing here names a project or a site. PROJECT, REGION,
# SERVICE and SITE_ORIGINS come from relay.env (gitignored) or the
# environment, so anyone can run a relay for their own website.
#
# Creates, in your project and region, only what the relay needs
# (docs/LIVE-VIEW-SPEC.md 4.4): a runtime service account, two secrets
# (the publish token and a viewer key, random, never printed in full
# unless you ask), read access to those two secrets for that account and
# nothing wider, and the Cloud Run service "live-relay" capped at one
# instance. Safe to run again: it creates what is missing and redeploys.
#
# The viewer key keeps the page private while you test. To make the page
# public later: bash setup.sh --public   (redeploys without the key).
# ============================================================
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
# shellcheck disable=SC1091
[[ -f "${HERE}/relay.env" ]] && set -a && . "${HERE}/relay.env" && set +a
PROJECT="${PROJECT:-}"
REGION="${REGION:-us-west1}"
SERVICE="${SERVICE:-live-relay}"
SITE_ORIGINS="${SITE_ORIGINS:-}"
if [[ -z "${PROJECT}" || "${PROJECT}" == "my-project-id" || -z "${SITE_ORIGINS}" || "${SITE_ORIGINS}" == *example.com* ]]; then
  echo "Stopped: set PROJECT and SITE_ORIGINS in ${HERE}/relay.env first (cp relay.env.example relay.env)."
  exit 1
fi
SA_NAME="${SERVICE}-runtime"
SA="${SA_NAME}@${PROJECT}.iam.gserviceaccount.com"
PUBLIC=0
[[ "${1:-}" == "--public" ]] && PUBLIC=1

echo "== Project ${PROJECT}, region ${REGION}"
gcloud config set project "${PROJECT}" >/dev/null

echo "== The organization must allow a public (allUsers) invoker"
POLICY="$(gcloud resource-manager org-policies describe iam.allowedPolicyMemberDomains \
          --project "${PROJECT}" --effective --format='value(listPolicy.allValues)' 2>/dev/null || true)"
if [[ -n "${POLICY}" && "${POLICY}" != "ALLOW" ]]; then
  echo "Stopped: the organization restricts sharing (iam.allowedPolicyMemberDomains), so viewers could not reach the relay."
  exit 1
fi

echo "== APIs"
gcloud services enable run.googleapis.com artifactregistry.googleapis.com \
  cloudbuild.googleapis.com secretmanager.googleapis.com >/dev/null

echo "== Runtime service account"
gcloud iam service-accounts describe "${SA}" >/dev/null 2>&1 || \
  gcloud iam service-accounts create "${SA_NAME}" --display-name="Live view relay (runtime)" >/dev/null

echo "== Secrets"
for s in live-publish-token live-viewer-key; do
  if ! gcloud secrets describe "${s}" >/dev/null 2>&1; then
    openssl rand -hex 32 | tr -d '\n' | \
      gcloud secrets create "${s}" --replication-policy=automatic --data-file=- >/dev/null
    echo "   created ${s}"
  fi
  gcloud secrets add-iam-policy-binding "${s}" --member="serviceAccount:${SA}" \
    --role=roles/secretmanager.secretAccessor >/dev/null
done

SECRETS="PUBLISH_TOKEN=live-publish-token:latest"
if [[ "${PUBLIC}" == 0 ]]; then
  SECRETS="${SECRETS},VIEWER_KEY=live-viewer-key:latest"
  CLEAR=""
else
  CLEAR="--remove-secrets=VIEWER_KEY"
fi

echo "== Deploy (builds the container from this folder)"
# shellcheck disable=SC2086
gcloud run deploy "${SERVICE}" --source "${HERE}" --region "${REGION}" \
  --service-account "${SA}" \
  --max-instances 1 --min-instances 0 --concurrency 1000 --timeout 3600 \
  --cpu 1 --memory 256Mi \
  --allow-unauthenticated \
  --set-env-vars "^|^MAX_VIEWERS=25|MAX_PER_ADDRESS=3|MAX_FPS=2|SITE_ORIGINS=${SITE_ORIGINS}" \
  --update-secrets "${SECRETS}" ${CLEAR} --quiet

URL="$(gcloud run services describe "${SERVICE}" --region "${REGION}" --format='value(status.url)')"

echo "== Smoke test: the token check (publishes nothing)"
CODE="$(curl -s -o /dev/null -w '%{http_code}' -X POST \
  -H "Authorization: Bearer $(gcloud secrets versions access latest --secret live-publish-token)" \
  "${URL}/check")"
echo "   check answered ${CODE} (204 is right)"

echo
echo "Relay:        ${URL}"
echo "Site origins: ${SITE_ORIGINS}"
if [[ "${PUBLIC}" == 0 ]]; then
  echo "Viewer link:  ${URL}/?key=\$(gcloud secrets versions access latest --secret live-viewer-key)"
  echo "              run that line's \$(...) part to see the key; share the link only with people you choose"
else
  echo "Viewer link:  ${URL}/   (public)"
fi
echo
echo "In RadukCapture: PREFS > LIVE STREAMING"
echo "  Relay address:  ${URL}"
echo "  Publish token:  paste the output of the next line (shown only when you run it):"
echo "                  gcloud secrets versions access latest --secret live-publish-token"
echo "  then SAVE and TEST CONNECTION. The token goes to Windows Credential Manager only."
echo
echo "Why a publish was refused, if it was: gcloud run services logs read ${SERVICE} --region ${REGION} --limit 30"
