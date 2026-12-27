# radukcapture.com

The site's source (backlog 2.19, `docs/LIVE-VIEW-SPEC.md` 7.5), served by
Firebase Hosting (site `radukcapture`, project `radukcapture`).

The home page shows the live view at the top while it is on and public,
and "No live view at this time" otherwise. It reads the relay's
`/public-status.json` every 20 s and opens the stream only when that says
live. It holds no key or token; the relay's address comes from
`public/live-config.json`, which `deploy.sh` writes from Cloud Run.

Deploy, in Cloud Shell:

```
cd RadukCapture/site && bash deploy.sh
```

This replaces the placeholder page deployed from `~/radukcapture-site`.
