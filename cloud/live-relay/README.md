# Live view relay (LV1a)

One picture stream in from StarMachine, copies out to viewers, on Google
Cloud Run. The design is `docs/LIVE-VIEW-SPEC.md` (section 4); this is its
first phase.

```
StarMachine ──HTTPS POST /publish (token, one JPEG a second)──▶ relay ──WS /watch──▶ viewers
```

StarMachine only ever sends; it reads back a status code and a viewer
count. No port is opened at home. The relay keeps only the newest picture,
refuses any JPEG with a metadata segment (EXIF/XMP can carry a location),
caps viewers (25, and 3 per address), and closes any viewer that sends it
anything.

## Deploy (Cloud Shell)

```
git clone https://github.com/RadukIRL/RadukCapture.git
cd RadukCapture/cloud/live-relay
cp relay.env.example relay.env   # once: your project, region and site origins
bash setup.sh
```

`relay.env` is gitignored: it names your project and your site, and nothing in
the repository does (phase 236). The relay has no built-in site:
`SITE_ORIGINS` lists the pages that may show it. It prints the relay's address
and how to read the publish token, and ends by checking the token with
`POST /check`, which publishes nothing.

The page starts **private**: it needs `?key=` (the `live-viewer-key`
secret). `bash setup.sh --public` redeploys without the key. `bash
teardown.sh` removes everything it made.

If the deploy stops on a Cloud Build permission error, the project's build
service account lacks a role Google now asks for; the error names it.

## StarMachine

Set up in the app, **PREFS > LIVE STREAMING** (phase 236), off on a fresh
install:

- **Relay address**: the URL setup.sh printed (or your own domain in front
  of the relay). Saved in `live_streaming.ini` beside the exe, gitignored.
- **Site address**: the page your viewers open (`example.com/live`); the
  viewer's badge reads "Live on <site>".
- **Publish token**: pasted once, masked; SAVE puts it in Windows Credential
  Manager (`RadukCapture/LiveView/relay`, this machine only), never in a file.
- **TEST CONNECTION** checks the token with `POST /check` and publishes nothing.

SHARE (Ctrl+Shift+L) stays off at every start and cannot turn on until this is
set. An older setup (`rig.ini LivePublishUrl` and a `cmdkey` token) is
carried over once, the first time the app starts with this version.

## Test

```
npm ci && npm test
```

## The Telemetry deck on the live page (2026-12-27)

While the live view is on, StarMachine also posts the Telemetry deck's feed
to `/telemetry` every 5 seconds (same token): only what is new, about 5 KB,
the first reading after the live view turns on the whole night (a few
hundred KB, once). The relay keeps the history with the app's caps
(`FEED_CAPS`); a reading that builds on one it does not hold (after a
restart) is answered 409 and the app sends the whole night again. While
someone is watching, the relay draws it with the app's own deck code (`deck/render.cpp`,
compiled in the Docker build from `deck/core`, which is `src/core` file for
file) and sends viewers the picture with its words; the live page puts the
words over it. Nothing is drawn while nobody watches.

- `deck/core` is a copy: refresh it with `python tools/deck_sync.py` from the
  repository root, never by hand. CI fails when it differs from `src/core`.
- The site line under the deck is a place name and a Bortle class from PREFS >
  LIVE STREAMING. No coordinates, altitude, azimuth or airmass are sent
  (phase 236); the relay drops any coordinates an older app sends.
- Settings (environment, all optional): `TELEMETRY_MAX_BYTES` (1 MB, for the first reading),
  `MIN_TELEMETRY_MS` (2000), `DECK_FRESH_MS` (60000: an older reading is not
  shown), `DECK_WIDTH`/`DECK_HEIGHT` (1600x900), `DECK_QUALITY` (80).
- Tests: `npm test` here; the last test builds the renderer with `g++` when
  one is installed and draws the sample night whole and in two readings
  (`test/fixtures/full.json`, `a.json`, `b.json`, written by
  `tests/telemetry_deck.cpp --feed`), and checks both draw the same deck.

## Who watched (2026-12-27)

The relay counts each night's visits (sockets taken), distinct visitors and
peak (most watching at once, with the time). A night starts with the first
picture after `CAPTURED_FOR_MS` (10 minutes) without one. Every picture's
answer carries them to StarMachine (`X-Viewers`, `X-Viewer-Visits`,
`X-Viewer-Visitors`, `X-Viewer-Peak`), which logs them every minute and sums
the session up when the live view turns off. `/status.json` shows
`tonight` and `sinceStart`. They are kept in memory only, and Cloud Run
stops an idle relay (`--min-instances 0`), so the record that lasts is the
app's log and the relay's own log lines: `viewer joined`, `viewer left`,
`night started`, `night ended` (Cloud Run, live-relay, Logs). Addresses are
kept only as a salted hash, never logged, never shown. `/public-status.json`
still says only whether the view is live.
