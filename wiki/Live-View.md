# Live View

RadukCapture can put the night on your own website: the picture the viewer
shows, and the Telemetry deck beside it, for anyone who opens the page. At a
star party you can hand people the address.

---

## What it does

- **`Ctrl+Shift+L`** turns the live view on or off. While it is on, the
  finished picture the viewer shows goes once a second to a relay you run on
  Google Cloud (Cloud Run), and the relay passes it to every viewer of the
  live page. StarMachine sends one stream however many people watch.
- **The Telemetry deck** goes with it. Every 5 seconds the app sends the
  deck's feed, only what is new (about 5 KB; the first reading after the
  live view turns on carries the night's history once), and the relay draws
  the same six panels the app's Telemetry deck shows (WEATHER the sixth since
  phase 240.0, with no REFRESH), with the app's own
  deck code, while someone is watching. The live page shows them below the
  picture, in the app's fonts.
- **The viewer's status strip** goes with it too: under the picture, the
  live page shows the strip that runs along the bottom of the viewer, built
  by the same code (`src/core/StatusLine.h`): the planet's name in brackets,
  the frame rate, drops, format, the mount's RA and Dec, the focuser and its
  battery, the temperatures and the clock, in the app's colours.
- **The viewer's badge** tells the people around the scope, and you, whether
  the page is live: a red light and `Live on <your site>` (the Site address
  in PREFS > LIVE STREAMING, `radukcapture.com/live` on StarMachine), with
  how many are watching, while the relay is taking pictures; a grey light and
  `no active live session on <your site>` when it is not (off, or the
  relay refusing or not answering).
- **Who watched.** The relay counts each night's visits, distinct visitors
  and the most watching at once, with the time, and tells the app with every
  picture. The app writes a line to the night's log every minute while the
  live view is on (`[LIVE] viewers 3; this session's peak 5 at 21:14;
  tonight on the relay 12 visits, 9 visitors, peak 5`) and sums the session
  up when it turns off (`[LIVE] session viewers: ...`). A night starts with
  the first picture after ten minutes without one. The relay's
  `/status.json` shows tonight's numbers and the totals since it started;
  Cloud Run stops an idle relay, so the night's log and the relay's log
  lines (`viewer joined`, `night ended`) are the lasting record. Viewers'
  addresses are never kept or logged, only a salted hash to tell visitors
  apart.
- **The status strip's SHARING field** shows the viewer count, or why the
  relay is refusing (`TOKEN REFUSED`, `TOO LARGE`, `NO ANSWER`), and the log
  says more.

## How it stays safe

- **Outbound only.** StarMachine connects out to the relay over HTTPS. No
  port is opened on the home router, and viewers can only watch: a viewer
  that sends anything is disconnected.
- **Off by default**, every start, and **capture comes first**: one frame
  dropped by the camera or the disk while sharing turns it off. The encoding
  and sending run on their own threads, never on the capture thread.
- **The token** that lets StarMachine publish is kept in Windows Credential
  Manager (`RadukCapture/LiveView/relay`), pasted once in PREFS > LIVE
  STREAMING like an OBS stream key, never in a file, a log or the
  repository. The emulator build cannot read it at all.
- **No metadata.** Pictures are plain JPEGs; the relay refuses any with an
  EXIF, XMP or comment segment.
- **No coordinates, no altitude or azimuth.** The site line under the deck
  is only the place name and Bortle class you type in PREFS. No latitude,
  longitude or elevation is sent, and the deck feed leaves the target's
  altitude, azimuth, airmass and sky track out.

## The panels stay the same

The live page has no panels of its own: the relay compiles the app's deck
code (`cloud/live-relay/deck/`, a copy of `src/core`), so a panel changed in
the app changes on the website with the next relay deploy. CI runs
`tools/deck_sync.py --check`, which fails when the relay's copy, the page's
fonts or the feed's fields fall out of step with the app. See
[`CONTRIBUTING.md`](https://github.com/RadukIRL/RadukCapture/blob/master/CONTRIBUTING.md).

## Setting it up

Live streaming is off on a fresh install. Anyone can point it at their own
website and relay; nothing in the app names radukcapture.com.

1. Deploy the relay from Cloud Shell: copy `cloud/live-relay/relay.env.example`
   to `relay.env` (gitignored), set your project and your site's origin, then
   `bash cloud/live-relay/setup.sh` (`cloud/live-relay/README.md`). It prints
   the relay address and the publish token.
2. In RadukCapture, **PREFS > LIVE STREAMING**: On, the relay address, your
   site address, paste the token, your upload limit, a place name and Bortle
   class if you want a site line, then **SAVE** and **TEST CONNECTION**.
   Settings go to `live_streaming.ini` beside `rig.ini` (gitignored); the
   token goes to Windows Credential Manager.
3. Deploy the site: copy `site/site.env.example` to `site.env` (gitignored),
   then `cd site && bash deploy.sh`. The home page's **Live view** link opens
   the live page, and says "live now" while the relay is live.
4. `Ctrl+Shift+L` (SHARE). It is off at every start.

A setup from before phase 236 (`LivePublishUrl` and `LiveSite*` in
`rig.ini`) is carried into `live_streaming.ini` once, at the first start.

Not in the emulator. The relay is in
[`cloud/live-relay`](https://github.com/RadukIRL/RadukCapture/blob/master/cloud/live-relay/README.md),
the site in [`site`](https://github.com/RadukIRL/RadukCapture/blob/master/site/README.md).
