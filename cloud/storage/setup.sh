#!/usr/bin/env bash
# ============================================================
# cloud/storage/setup.sh -- the gallery bucket, the SER archive bucket and their guard
#
# Run in Cloud Shell, from this folder, signed in as the project owner:
#     bash setup.sh            create what is missing (safe to run again)
#     bash setup.sh reopen     open the gallery to the public again after the guard closed it
#
# Creates, in project radukcapture (us-west1), only what the gallery and the
# SER archive need (plan: the Claude Doc "RadukCapture gallery and SER
# archive plan"; tools/cloud_publish.py uploads):
#
#   gs://radukcapture-gallery      Standard. Anyone may read a named file
#                                  (roles/storage.legacyObjectReader: get,
#                                  no listing). CORS for radukcapture.com.
#   gs://radukcapture-ser-archive  Archive class. Public access prevention
#                                  on. Nobody but you and the publisher reads it.
#   radukcapture-publisher         service account tools/cloud_publish.py acts as:
#                                  gallery: write and replace files;
#                                  archive: add and read, never delete.
#                                  You (the signed-in account) may act as it,
#                                  so no key file is ever made.
#   budget "radukcapture Cloud Storage"  $10 a month on Cloud Storage only,
#                                  emails at 50%, 90% and 100%, and a message
#                                  on Pub/Sub topic storage-budget.
#   function gallery-autoclose     on that message at 100%, removes public
#                                  read from the gallery bucket. It never
#                                  touches the archive or billing.
#
# Deletes nothing and turns nothing off. Prints your existing budgets first,
# so you can see what the $15 one covers.
# ============================================================
set -euo pipefail

PROJECT="${PROJECT:-radukcapture}"
REGION="${REGION:-us-west1}"
GALLERY="${GALLERY:-radukcapture-gallery}"
ARCHIVE="${ARCHIVE:-radukcapture-ser-archive}"
PUB_NAME="radukcapture-publisher"
PUB="${PUB_NAME}@${PROJECT}.iam.gserviceaccount.com"
FN_NAME="gallery-autoclose"
FN_SA_NAME="gallery-autoclose"
FN_SA="${FN_SA_NAME}@${PROJECT}.iam.gserviceaccount.com"
TOPIC="storage-budget"
BUDGET_NAME="radukcapture Cloud Storage"
BUDGET_USD="${BUDGET_USD:-10}"
STORAGE_SERVICE="services/95FF-2EF5-5EA1"   # Cloud Storage's billing service id
HERE="$(cd "$(dirname "$0")" && pwd)"

gcloud config set project "${PROJECT}" >/dev/null
ME="$(gcloud config get-value account 2>/dev/null)"
if [[ -z "${ME}" ]]; then
  echo "Stopped: no signed-in account. Run: gcloud auth login"
  exit 1
fi

if [[ "${1:-}" == "reopen" ]]; then
  gcloud storage buckets add-iam-policy-binding "gs://${GALLERY}" \
    --member=allUsers --role=roles/storage.legacyObjectReader >/dev/null
  echo "The gallery bucket is public again. If this month's Storage cost is still over the budget, the guard will close it again on the next budget message."
  exit 0
fi

echo "== Project ${PROJECT}, region ${REGION}, as ${ME}"

echo "== APIs"
gcloud services enable storage.googleapis.com iamcredentials.googleapis.com \
  billingbudgets.googleapis.com pubsub.googleapis.com cloudfunctions.googleapis.com \
  run.googleapis.com eventarc.googleapis.com cloudbuild.googleapis.com \
  artifactregistry.googleapis.com >/dev/null

echo "== The organization must allow public (allUsers) read for the gallery"
POLICY="$(gcloud resource-manager org-policies describe iam.allowedPolicyMemberDomains \
          --project "${PROJECT}" --effective --format='value(listPolicy.allValues)' 2>/dev/null || true)"
if [[ -n "${POLICY}" && "${POLICY}" != "ALLOW" ]]; then
  echo "Stopped: the organization restricts sharing (iam.allowedPolicyMemberDomains), so the gallery could not be public."
  exit 1
fi

echo "== Buckets"
if ! gcloud storage buckets describe "gs://${GALLERY}" >/dev/null 2>&1; then
  gcloud storage buckets create "gs://${GALLERY}" --location="${REGION}" \
    --default-storage-class=STANDARD --uniform-bucket-level-access >/dev/null
  echo "   created gs://${GALLERY}"
fi
gcloud storage buckets update "gs://${GALLERY}" --cors-file="${HERE}/cors.json" >/dev/null
if ! gcloud storage buckets describe "gs://${ARCHIVE}" >/dev/null 2>&1; then
  gcloud storage buckets create "gs://${ARCHIVE}" --location="${REGION}" \
    --default-storage-class=ARCHIVE --uniform-bucket-level-access \
    --public-access-prevention >/dev/null
  echo "   created gs://${ARCHIVE}"
fi

echo "== Gallery: anyone may read a named file, nobody may list"
gcloud storage buckets add-iam-policy-binding "gs://${GALLERY}" \
  --member=allUsers --role=roles/storage.legacyObjectReader >/dev/null

echo "== Publisher service account"
gcloud iam service-accounts describe "${PUB}" >/dev/null 2>&1 || \
  gcloud iam service-accounts create "${PUB_NAME}" --display-name="Gallery and SER archive publisher" >/dev/null
gcloud storage buckets add-iam-policy-binding "gs://${GALLERY}" \
  --member="serviceAccount:${PUB}" --role=roles/storage.objectAdmin >/dev/null
for role in roles/storage.objectCreator roles/storage.objectViewer roles/storage.legacyBucketReader; do
  gcloud storage buckets add-iam-policy-binding "gs://${ARCHIVE}" \
    --member="serviceAccount:${PUB}" --role="${role}" >/dev/null
done
gcloud iam service-accounts add-iam-policy-binding "${PUB}" \
  --member="user:${ME}" --role=roles/iam.serviceAccountTokenCreator >/dev/null
echo "   ${ME} may act as ${PUB} (no key file)"

echo "== Your existing budgets (for reference)"
BA="$(gcloud billing projects describe "${PROJECT}" --format='value(billingAccountName)' | sed 's#^billingAccounts/##')"
if [[ -z "${BA}" ]]; then
  echo "Stopped: project ${PROJECT} has no billing account."
  exit 1
fi
gcloud billing budgets list --billing-account="${BA}" \
  --format='table(displayName, amount.specifiedAmount.units:label=USD, budgetFilter.services.list():label=SERVICES, budgetFilter.projects.list():label=PROJECTS)' || true

echo "== Pub/Sub topic for the budget"
gcloud pubsub topics describe "${TOPIC}" >/dev/null 2>&1 || gcloud pubsub topics create "${TOPIC}" >/dev/null

echo "== Budget: \$${BUDGET_USD} a month on Cloud Storage"
if gcloud billing budgets list --billing-account="${BA}" --format='value(displayName)' | grep -Fxq "${BUDGET_NAME}"; then
  echo "   already there"
else
  gcloud billing budgets create --billing-account="${BA}" \
    --display-name="${BUDGET_NAME}" --budget-amount="${BUDGET_USD}USD" \
    --filter-projects="projects/${PROJECT}" --filter-services="${STORAGE_SERVICE}" \
    --threshold-rule=percent=0.5 --threshold-rule=percent=0.9 --threshold-rule=percent=1.0 \
    --notifications-rule-pubsub-topic="projects/${PROJECT}/topics/${TOPIC}" >/dev/null
  echo "   created (emails go to the billing account's admins, which is you)"
fi

echo "== Guard: ${FN_NAME} closes the gallery when the budget is spent"
gcloud iam service-accounts describe "${FN_SA}" >/dev/null 2>&1 || \
  gcloud iam service-accounts create "${FN_SA_NAME}" --display-name="Gallery auto-close on budget" >/dev/null
# storage.admin on the gallery bucket ONLY: it needs to change that bucket's IAM, nothing else.
gcloud storage buckets add-iam-policy-binding "gs://${GALLERY}" \
  --member="serviceAccount:${FN_SA}" --role=roles/storage.admin >/dev/null
gcloud functions deploy "${FN_NAME}" --gen2 --region="${REGION}" --runtime=python312 \
  --source="${HERE}/autoclose" --entry-point=on_budget --trigger-topic="${TOPIC}" \
  --service-account="${FN_SA}" --trigger-service-account="${FN_SA}" \
  --set-env-vars="GALLERY_BUCKET=${GALLERY},BUDGET_NAME=${BUDGET_NAME}" \
  --max-instances=1 --memory=256Mi --quiet >/dev/null
gcloud functions add-invoker-policy-binding "${FN_NAME}" --region="${REGION}" \
  --member="serviceAccount:${FN_SA}" >/dev/null

echo
echo "Done."
echo "  Gallery files:  https://storage.googleapis.com/${GALLERY}/<file>"
echo "  SER archive:    gs://${ARCHIVE} (private, Archive class)"
echo "  Publisher:      ${PUB}"
echo "Next, on Elminster (and StarMachine for SERs):"
echo "  gcloud auth login"
echo "  python -m pip install pillow"
echo "  python tools\\cloud_publish.py gallery ... (see tools/cloud_publish.py)"
