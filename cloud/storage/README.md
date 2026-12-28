# Gallery and SER archive storage

The owner, 2026-12-28, choosing a self-hosted gallery and a cold-storage SER
archive: "lets do this myself so I can save more images and even SERs", and
on the SERs: "I would rarely pull them. the point is to have them so that as
software gets better at stacking we can go through older images".

| Piece | What it is |
|---|---|
| `gs://radukcapture-gallery` | Standard class, us-west1. Anyone may read a named file; nobody may list the bucket. Holds `thumb/`, `web/`, `full/`, `poster/` (an MP4's still) and `manifest.json`, which `/gallery` on radukcapture.com reads. |
| `gs://radukcapture-ser-archive` | Archive class, us-west1, public access prevention on. `YYYY/YYYY-MM-DD/<target>/` with each SER and its sidecars, and `index/` with one CSV per upload run. |
| `radukcapture-publisher` | The service account `tools/cloud_publish.py` acts as. Gallery: write and replace. Archive: add and read, **never delete**. You act as it through `gcloud auth login`; there is no key file. |
| Budget "radukcapture Cloud Storage" | $10 a month on Cloud Storage only; emails at 50%, 90% and 100%. |
| `gallery-autoclose` | A function that, when that budget reaches 100%, removes public read from the gallery bucket. It never touches the archive or billing. Budget data runs hours behind, so it is a guard, not a hard cap. |

## Set up (once, in Cloud Shell)

```
cd RadukCapture && git pull && cd cloud/storage && bash setup.sh
```

Safe to run again. It prints your existing budgets first, so you can see
what the $15 one covers. After the guard closes the gallery, open it again
with `bash setup.sh reopen`.

## Use (Elminster, StarMachine)

```
gcloud auth login
python -m pip install pillow
python tools\cloud_publish.py gallery IMAGE --title "..." --target Jupiter --date-ut 2026-12-12T11:07:42Z --astrobin https://app.astrobin.com/i/...
python tools\cloud_publish.py archive E:\captures\2026-12-27 --skip-list noise.txt
python tools\cloud_publish.py archive FILE.ser --golden satellite --golden-file FILE.ser
```

`--dry-run` prints the gcloud commands without uploading. `crop` crops one
SER locally so you can open it in AutoStakkert before trusting the archive.

## What the archive keeps

* Every SER you give it, except names on `--skip-list` (noise-only runs).
* Full-sensor runs are cropped to one fixed window round the planet (every
  frame where the planet was found, plus a margin, even pixels so the Bayer
  pattern holds); the frames, header text and trailer timestamps are the
  original's. A crop record `<name>_crop.txt` goes beside it. Runs where the
  planet is missing from more than a fifth of the frames, or where the window
  would keep most of the frame, go whole.
* Golden runs (`--golden flash|moon-transit|grs-excellent|satellite|airplane|neo|other`)
  are never cropped, because the event can cross the whole frame. Keep their
  copy on S: too: this archive is one region in one Google account.
* The sidecars, including `_observation.txt` with the site's latitude and
  longitude, go only to this private bucket. Nothing in the gallery carries a
  location: every copy is re-encoded with no metadata, captions say
  "Anthem, AZ", and the publish stops if a GPS or site field survives.

## Costs (Google's single-region prices, read 2026-12-27)

Archive storage is $0.0012 per GB a month, about $1.20 per TB. Bringing a file
back costs $0.05 per GB to retrieve plus $0.12 per GB to download past the
free 100 GB a month. Deleting an Archive object before a year still bills the
year, so cull before uploading. The gallery sits inside the free tier (5 GB
stored, 100 GB downloaded a month).
