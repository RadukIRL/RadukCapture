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
