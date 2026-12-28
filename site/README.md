# radukcapture.com

The site's source (backlog 2.19, `docs/LIVE-VIEW-SPEC.md` 7.5), served by
Firebase Hosting (site `radukcapture`, project `radukcapture`).

The home page is the owner's landing page. Its last link, "Live view",
opens `/live` in a separate window, and says "live now" beside it while the
relay's public status says so. `/live` (live.html) shows the stream while
the relay is public and live, and "No live view at this time" otherwise.
Neither page holds a key or token; the relay's address comes from
`public/live-config.json`, which `deploy.sh` writes from Cloud Run.

Deploy, in Cloud Shell:

```
cd RadukCapture/site && bash deploy.sh
```

`deploy.sh` copies the two gallery images (`jupiter.png`, `saturn.png`)
from `~/radukcapture-site`; they are not kept in the repository.

## The Telemetry deck on /live (2026-12-27)

Below the picture, `/live` shows RadukCapture's own Telemetry deck: the
relay draws it in the cloud with the app's deck code and sends the picture
with its words; `public/deck.js` puts the words over it in the app's fonts
(`public/fonts`, copies of `assets/fonts` kept identical by
`tools/deck_sync.py --check`, under the SIL Open Font License in the same
folder). Under it, the site line: the place name and Bortle class from
PREFS > LIVE STREAMING, never coordinates. See
`CONTRIBUTING.md`: the panels on the site and in the app stay the same.

## The gallery on /gallery (2026-12-28)

`/gallery` (gallery.html, gallery.js) draws the list in
`https://storage.googleapis.com/radukcapture-gallery/manifest.json`, which
`tools/cloud_publish.py gallery` writes from Elminster; a new image needs no
redeploy. The bucket's address is in `public/gallery-config.json`. Thumbnails
open a web-size copy with its caption, a full-size link and the image's
AstroBin page. When the Cloud Storage budget guard closes the bucket, the page
says the gallery is paused.

An entry of kind `video` (an MP4 animation published from Elminster) shows its
still `files.thumb` in the grid like any other; opened, it plays
`files.web` muted on a loop over `files.poster`, with its length from
`duration_s` and a "Download the MP4" link to `files.full`. The page's
Content-Security-Policy allows media from `storage.googleapis.com` for this
(`media-src` in `firebase.json`). Buckets, access and the guard: `cloud/storage/`.

`/gallery?planet=Jupiter` opens one planet's gallery (any `target` in the
manifest works); the home page's planet photos link there, and its last link
opens the whole gallery. A new planet needs only a photo on the home page
linking to `/gallery?planet=<Name>`, and images published with `--target <Name>`.
