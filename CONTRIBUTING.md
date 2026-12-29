# Contributing to RadukCapture

RadukCapture is a personal project, but a few rules hold for every change.

## The Telemetry panels are the same in the app and on the website

The owner, 2026-12-27: "from here forward I want those maintained as the
same. This way when I am at a star party I can just give people my website."

The live page (radukcapture.com/live) does not have panels of its own. While
the live view is on, the app sends the Telemetry deck's feed, only what is
new each time (`src/core/DeckJson.h`), and the relay on Google Cloud keeps
the history and draws it with the
app's own deck code: `cloud/live-relay/deck/render.cpp` compiles
`src/core/TelemetryScene.h`, `Raster3D.h`, `DeckLayout.h` and what they
include. The page only puts the words over the picture, the way
`gui/TelemetryDeck.h` does, in the app's fonts.

So when you change a Telemetry panel in the app:

1. Change it in `src/core` as usual (the scene, the layout, the data).
2. If you add a field to the deck's feed (`deckscene::Data`, `Capture`,
   `HistRow`, `PoseSample`, `Drive`, or `focusenv::Sample`, `Marker`, or
   `focushud::Line`), write and read it in `src/core/DeckJson.h`; if it is
   history, give it the same cap in the relay (`server.js` `FEED_CAPS`).
3. Run `python tools/deck_sync.py` and commit what it copies into
   `cloud/live-relay/deck/core` and `site/public/fonts`.
4. If the window's own drawing changes (titles, header, how labels sit),
   change `site/public/deck.js` to match.
5. Redeploy the relay (`cloud/live-relay/setup.sh`) so the website draws
   the new panel.

CI runs `python tools/deck_sync.py --check`, which fails when the relay's
copy of the deck code, the page's fonts, or the JSON's fields are out of
step with the app.

The same holds for the viewer's status strip (the planet's name and the
capture's numbers along the bottom): its fields come from
`src/core/StatusLine.h`, which both `gui/StatusBar.h` and the live page's
strip (`site/public/deck.js`) draw from, in the app's Theme colours sent
with each reading. Change a field there and both change. If you change how
the strip is drawn (its light, separators, sizes), change `deck.js` to
match.

## Other rules

- Never commit a token, password or key. The repository is public.
- Nothing public may show the observing site's coordinates, or the
  target's altitude and azimuth. The live page's site line is only the place
  name and Bortle class typed in PREFS > LIVE STREAMING, and the live deck
  feed is built without the pose (`FeedJson(..., withPose=false)`).
- Live streaming settings live in `live_streaming.ini` and the token in
  Windows Credential Manager; both, and `relay.env`/`site.env`, stay out of
  the repository.
- Capture comes first: nothing new on the capture thread, and the live view
  turns itself off on a dropped frame.
