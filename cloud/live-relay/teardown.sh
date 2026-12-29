#!/usr/bin/env bash
# Removes everything setup.sh created: the service, both secrets and the
# runtime account. Run in Cloud Shell: bash teardown.sh
# Reads PROJECT, REGION and SERVICE from relay.env, as setup.sh does.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
# shellcheck disable=SC1091
[[ -f "${HERE}/relay.env" ]] && set -a && . "${HERE}/relay.env" && set +a
PROJECT="${PROJECT:-}"
REGION="${REGION:-us-west1}"
SERVICE="${SERVICE:-live-relay}"
if [[ -z "${PROJECT}" || "${PROJECT}" == "my-project-id" ]]; then
  echo "Stopped: set PROJECT in ${HERE}/relay.env first."
  exit 1
fi
gcloud config set project "${PROJECT}" >/dev/null
gcloud run services delete "${SERVICE}" --region "${REGION}" --quiet || true
for s in live-publish-token live-viewer-key; do gcloud secrets delete "${s}" --quiet || true; done
gcloud iam service-accounts delete "${SERVICE}-runtime@${PROJECT}.iam.gserviceaccount.com" --quiet || true
echo "Removed. The container images stay in Artifact Registry (cloud-run-source-deploy) until you delete them."
