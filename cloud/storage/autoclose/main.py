"""gallery-autoclose: close the public gallery when the Cloud Storage budget is spent.

The Cloud Storage budget (cloud/storage/setup.sh) publishes to the Pub/Sub
topic storage-budget. When a message says the month's cost has reached the
budget, this removes public read (allUsers) from the gallery bucket, so the
page shows "Gallery paused" and downloads stop. It never touches the SER
archive, never turns billing off, and never deletes anything. Reopen with
`bash setup.sh reopen` in Cloud Shell.

Budget data arrives hours behind real spending, so this is a guard, not a
hard cap.
"""
import base64
import json
import os

import functions_framework
from google.cloud import storage

BUCKET = os.environ.get("GALLERY_BUCKET", "radukcapture-gallery")
BUDGET_NAME = os.environ.get("BUDGET_NAME", "radukcapture Cloud Storage")


def should_close(msg):
    """True when the budget message is ours and cost has reached the budget."""
    if msg.get("budgetDisplayName") != BUDGET_NAME:
        return False
    try:
        cost, budget = float(msg.get("costAmount", 0)), float(msg.get("budgetAmount", 0))
    except (TypeError, ValueError):
        return False
    return budget > 0 and cost >= budget


def close_gallery(bucket_name):
    bucket = storage.Client().bucket(bucket_name)
    policy = bucket.get_iam_policy(requested_policy_version=3)
    changed = False
    keep = []
    for b in policy.bindings:
        members = set(b.get("members", ()))
        if "allUsers" in members or "allAuthenticatedUsers" in members:
            members -= {"allUsers", "allAuthenticatedUsers"}
            changed = True
        if members:
            b["members"] = members
            keep.append(b)
    if changed:
        policy.bindings = keep
        bucket.set_iam_policy(policy)
    return changed


@functions_framework.cloud_event
def on_budget(event):
    raw = event.data.get("message", {}).get("data", "")
    try:
        msg = json.loads(base64.b64decode(raw).decode("utf-8"))
    except Exception:
        print("Not a budget message; ignored")
        return
    print("Budget %r: cost %s of %s" % (msg.get("budgetDisplayName"), msg.get("costAmount"), msg.get("budgetAmount")))
    if should_close(msg):
        if close_gallery(BUCKET):
            print("Gallery bucket %s closed to the public" % BUCKET)
        else:
            print("Gallery bucket %s was already closed" % BUCKET)
