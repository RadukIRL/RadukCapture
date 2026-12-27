#!/usr/bin/env bash
# Removes everything setup.sh created: the service, both secrets and the
# runtime account. Run in Cloud Shell: bash teardown.sh
set -euo pipefail
PROJECT="${PROJECT:-radukcapture}"
REGION="${REGION:-us-west1}"
gcloud config set project "${PROJECT}" >/dev/null
gcloud run services delete live-relay --region "${REGION}" --quiet || true
for s in live-publish-token live-viewer-key; do gcloud secrets delete "${s}" --quiet || true; done
gcloud iam service-accounts delete "live-relay-runtime@${PROJECT}.iam.gserviceaccount.com" --quiet || true
echo "Removed. The container images stay in Artifact Registry (cloud-run-source-deploy) until you delete them."
