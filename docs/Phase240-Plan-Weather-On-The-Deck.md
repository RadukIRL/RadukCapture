# Phase 240 plan: the weather window on the Telemetry deck

The owner, 2026-12-29: "plan a phase to add the Weather Window to the
Telemetry deck", then "begin work on 536" and "phase 240". Status: 240.0
`GATED (bench)` 2026-12-29 (backlog 1.30): built with this plan's picks on
D1 to D6, each his to overrule; the emulator scenarios and the indoor
clear-night item 206 are owed on StarMachine. 240.1 not started.

His earlier words that this builds on, 2026-12-27: "The weather window should
be part of the telemetry panel", "It should fold into the panel with the
majority of the telemetry", and "The idea is to show how these different
items all impact focus and the focus needing to change."

## What is there today (master 8ff3779)

- **The weather window** (`Shift+W`, phase 166.1): `app/WeatherView.h`
  builds the lines from one `core/SiteWeather.h` reading; `gui/LinesWindow.h`
  draws them; REFRESH asks the app's own source for a new reading (off with
  `WeatherSource=leoben` or `off`, or `Offline=1`). It shows cloud,
  temperature, humidity, wind, gusts, dew point, dew risk, sea-level
  pressure, 7Timer's seeing class, Leoben's verdict and imaging score, the
  source and the reading's age (223.0), and why when there is no fresh
  reading. Browser mode's weather card mirrors it. Gated by `weather_view`,
  `data_age` and `tests/scenarios/weather-window.scn`, `offline-night.scn`.
- **The Telemetry deck** (`Shift+H`, `Q`, `T`, `D`, phase 212.0):
  `gui/TelemetryDeck.h` draws five scenes from `core/TelemetryScene.h`,
  laid out by `core/DeckLayout.h`, fed one `deckscene::Data`. Keys `1` to
  `5` show one alone, `0` or `Esc` all five; no buttons.
- **Part of the weather is already on the deck** (2026-12-27,
  `docs/phase-history/telemetry-weather-as-focus-causes.md`): the focus
  history (`core/FocusEnv.h` `Sample`) keeps AIR, DEW, RH, CLOUD, WIND (with
  the gust beside its reading) and PRESS, and the FOCUS AND TEMPERATURE
  ribbons draw them as lines with their readings and their half-hour
  steadiness word. What is **not** on the deck: dew risk, 7Timer's seeing,
  the verdict and score, the source and age, why there is no reading, and
  REFRESH.
- **The website draws the same deck** (2026-12-27): the relay on Cloud Run
  compiles the deck's own headers (`cloud/live-relay/deck/render.cpp`,
  copies kept identical by `tools/deck_sync.py --check` in CI) and draws
  the deck at 1600x900 from the feed `core/DeckJson.h` writes. `deck_sync`
  also fails CI if a member of the deck's data structs is not carried by
  `DeckJson.h`. Phase 236.0's public feed carries no altitude, azimuth or
  airmass.

## Where each value comes from

The owner, 2026-12-19: "The only real providers of temperature are the
Computer, the EAF, and the Camera. Nothing else has a real sensor." and
"leave the sensor data there and do not label it as inferred ... We do that
in the database." So this table is for the record; the screen keeps the
weather window's one source-and-age line and puts no "inferred" or
"forecast" word on a reading.

| Reading | Kind | From |
|---|---|---|
| Cloud % | forecast (model) | Open-Meteo current, or Leoben |
| Air temperature | forecast (model) | Open-Meteo current, or Leoben. Not a sensor at the scope |
| Humidity % | forecast (model) | Open-Meteo current, or Leoben |
| Wind, gusts | forecast (model) | Open-Meteo current, or Leoben |
| Dew point | forecast (model) | Open-Meteo current, or Leoben |
| Sea-level pressure | forecast (model) | Open-Meteo current, or Leoben |
| Seeing class 1 to 8 | forecast | 7Timer ASTRO, the 3-hour point covering now |
| Dew margin (air minus dew point) | derived | two forecast values |
| Dew risk (safe, elevated, warning) | derived | Leoben's dew table from forecast values |
| Verdict, imaging score | derived | Leoben's; RadukCapture's own waits on 165.3 |
| Source and age | record | `SiteWeather::source`, `fetchedUnix` |
| FOC, CAM (and the computer) | real sensor | EAF, camera, PC. Already on the ribbons' TEMP lane; not repeated here |

The station pressure (`SiteWeather::StationHpa`) needs the site's
elevation, so it stays off the panel and out of the feed. The dew
controller's strap thermistors and its SCOPE air reading stay where they
are (the TEMP lane's aux lines) and are not used here; see decision D6.

## The panel

A sixth scene, **6 WEATHER**, in the deck's style: the scene's number and
title in its title row, text measured with DirectWrite, a short form for
every line (layout contract rule 4).

**In the six-panel deck** it holds what the ribbons do not (D2):

1. The verdict and score, `GO  score 82` (`--` with no Leoben verdict).
2. Dew risk with the margin, `DEW RISK elevated  margin 3 F`.
3. Seeing forecast, `SEEING 3 of 8 (7Timer)`; short `SEEING 3/8`.
4. The source and age, `this PC, 4 min old` or `Leoben, 12 min old`;
   offline and stale say so in the same words as 223.0 (`core/DataAge.h`).
5. With no fresh reading: why, in place of 1 to 3 (the window's lines).

**Shown alone** (`6`, or `Shift+W`), the ribbons are not in view, so it
carries the whole reading, as the weather window does today: every line of
`BuildWeatherView`, in the deck's large type.

**REFRESH** sits at the right of the panel's title row, a click target
measured like any label, and `R` presses it while the deck has focus. It is
dim when the window's REFRESH would be off. It is the deck's first button
(D5).

**Tones and night vision.** GO, CAUTION and NO-GO and the dew risk keep the
window's tones in colour. Night vision turns the deck green
(`Theme::kNightGreenFraction`), so every toned line also carries its word;
nothing is told by colour alone.

## Layout (D3)

`DeckLayout::Decide` gains a sixth scene. The top row is unchanged (the
ribbons 64%, the sky 36%) and Capture keeps its width under the sky. The
bottom left, which held HISTOGRAM and SHARPNESS, holds three:
HISTOGRAM 36%, SHARPNESS 30%, WEATHER 34%. Under 1000 wide (stacked) the
last row holds HISTOGRAM, SHARPNESS and WEATHER three across.

Worked from `Decide`'s own formulas *(computed, not yet drawn)*:

| Deck | Text px | Bottom row high | Weather wide | Lines that fit | Histogram wide (was) |
|---|---|---|---|---|---|
| 1280x720 | 14 | 248 | 267 | 11 | 283 (416) |
| 1600x900 (the website) | 14 | 317 | 337 | 15 | 357 (521) |
| 1920x1080 | 17 | 384 | 407 | 15 | 431 (627) |
| 3840x2160 | 34 | 769 | 813 | 15 | 861 (1254) |

The cost is the histogram and sharpness ribbons, about a third narrower.
At 1280x720 the panel holds about 31 characters a line, so the short forms
above are the ones drawn there.

## The layout contract (1.12)

- The deck's row in `View-Layout-Contract.md` and `core/TabLayout.h`
  `WindowTable()` gains WEATHER: kind measurement; the six-panel deck leaves
  out what the ribbons show (rule 3, one home per reading), and the panel
  shown alone carries it again (as the strip carries a reading the dock
  stops showing).
- If D1 retires the window, the weather window's row comes out of the
  windows table and `Shift+W` joins `Shift+H`, `Q`, `T` and `D`: it opens
  the deck with WEATHER alone.
- `VIEW:WINDOWS` measures the deck's REFRESH, its only control, as it
  measures the other windows' controls.

## The website (the owner's standing rule)

The owner, 2026-12-26: "Recreate the same telemetry panels ... from here
forward I want those maintained as the same." The deck's design makes this
one pull request, not two: `deck_sync --check` fails CI until the cloud's
copy of the headers is refreshed, and its field check fails until
`DeckJson.h` carries the new weather struct.

- `deckscene::Data` gains `Weather` (the reading's numbers, the strings,
  the source and age, `fresh`, `state`, `refreshable`). `DeckJson.h` writes
  and reads it in every reading (it is small; no history).
- The live page draws the same six panels at 1600x900. **No REFRESH** there:
  the renderer is told it has no controls, so the title row draws no
  button; the page has no command path, as today.
- **No site coordinates.** The feed carries no latitude, longitude or
  elevation, no station pressure, and no upper-air wind (not shown). A
  reason string from a failed fetch can carry the request's path, which
  holds the site's latitude and longitude, so `DeckJson.h` writes `state`
  only from a fixed list of reasons (offline, not configured, stale, could
  not reach the source, the source's error) and never a URL or a number
  with a decimal point. The page's place line stays PREFS's place name and
  Bortle (Anthem, AZ).
- The relay picks it up on its next deploy, the owner's step in Cloud Shell
  (`cloud/live-relay`, `bash setup.sh`, or `--public` as now), given with
  the merge report.

## Stages

- **240.0, the panel, in the app and on the website** (one pull request, M):
  the formatting moves from `app/WeatherView.h` into a pure
  `core/WeatherLines.h`, which the window or Browser mode and the deck both
  use (the deck is core, and core may not include app: the layer check,
  1.9); the WEATHER scene; six-scene `DeckLayout`; REFRESH and `R`;
  `Shift+W` per D1; the feed and the cloud copy; the Help, the contract
  table, `PHASE-STATUS.md` and a phase-history file.
- **240.1, the night ahead** (S, only if D4 says yes): a strip under the
  panel's lines of 7Timer's next eight 3-hour points, cloud and seeing as
  two rows of bars in the deck's 3D, now marked. It needs the app's own
  source (`internal` or `both`), because `SiteWeather` keeps no forecast
  from Leoben; with `leoben` the strip is left out with one line saying
  why. It also goes to the website.

## Tests

- **`telemetry_deck`** (bench): six scenes inside and not overlapping at
  1280x720, 1600x900, 1920x1080, 2560x1440, 3840x2160 and a 900x700
  stacked deck, and WEATHER alone; every weather label's measured width
  inside its scene at each size (short forms at 1280x720); the scene drawn
  fresh, stale, offline, off and with Leoben; night vision draws the words;
  a deck drawn from the feed equals the app's (the existing check, now with
  weather); the feed carries no URL, no decimal number in `state`, no
  elevation and no station pressure; the cloud renderer draws no REFRESH.
- **`weather_view`**: the window's lines are unchanged after the move to
  `core/WeatherLines.h` (the same strings, both units).
- **`data_age`**: item 6's words come out the same on the deck.
- **`tools/deck_sync.py --self-test` and `--check`**: the new header copied;
  `Weather`'s members all carried.
- **The relay's tests** (`cloud/live-relay/test`): a fixture with a weather
  reading renders six panels; a fixture whose `state` holds a URL is
  refused.
- **Emulator** (on StarMachine; CI cannot run it): `weather-window.scn`
  rewritten: `WEATHER:SHOW` opens the deck with WEATHER alone,
  `WEATHER:REFRESH` logs `[WX] refresh from the app`, a shot at 1280x720
  and at 1920x1080, and `VIEW:WINDOWS` fits. `offline-night.scn` looks at
  the deck's WEATHER and never sees "could not reach". The UI tour gains
  `deck-weather` and `deck-weather-night`.
- **`tools/app_first_check.py`**: `weather_refresh`'s parity row names the
  deck's REFRESH.

## Acceptance

- Windows CI green on the final commit, with `deck_sync --check` and the
  relay tests; the bench tests above counted in `tests/run-tests.ps1`.
- Both emulator scenarios pass on StarMachine.
- On StarMachine, indoors (a clear-night item, the next free number when
  240.0 merges): the deck on the spare screen and at `F11` shows WEATHER
  with every line readable from across the room, `Shift+W` and `6` show it
  alone, REFRESH and `R` fetch, night vision reads by words, and with
  `Offline=1` it says how old the reading is.
- After the relay's deploy, the live page shows the same WEATHER panel as
  the app from the same reading, with no REFRESH and no coordinates.
- Not yet tried on the rig until that item passes.

## 240.0 as built (2026-12-29)

- `core/WeatherLines.h`: the window's words, moved word for word, each line
  with a short form and a flag for whether the ribbons show that reading;
  one new line, the dew margin. `app/WeatherView.h` now turns
  `SiteWeather` into its `Reading` (`ReadingOf`) and builds the old lines
  from it (`weather_view` passes unchanged).
- `core/TelemetryScene.h` `DrawWeather`, scene 6: the verdict large, the
  lines, and a glass at the right filled by the dew margin (full at 10 C),
  in the dew risk's tone. Shown alone, the whole reading in large type
  when it fits. `core/DeckLayout.h`: six scenes as planned.
- `gui/TelemetryDeck.h`: `SetWeather`, keys `1` to `6`, REFRESH in the
  title row and on `R` (`[DECK] REFRESH: off ...` in the log when it can
  do nothing). `main.cpp`: the weather window removed (its layout slots
  too); `Shift+W` opens the deck on WEATHER; `WEATHER:SHOW` and
  `WEATHER:REFRESH` drive the deck.
- The feed carries `wx` through `wxlines::PublicReading` both ways;
  `deck_sync` copies `WeatherLines.h` and `DataAge.h` and checks every
  `Reading` member travels. The relay needs no change: `wx` is a number of
  the moment, replaced each reading.
- Tests run here: `telemetry_deck` (the checks above, the feed scrub with a
  fetch address and a LAN address in it), `weather_view`, `data_age`,
  `tab_layout`, `command_palette`, the relay's 24 tests with the real
  renderer (`node --test`), `deck_sync --check` and `--self-test`. The
  window code and `main.cpp` compile only on Windows CI.

## Open decisions (each with this plan's pick; 240.0 went with every pick)

- **D1. The weather window itself.** Retire it, with `Shift+W` opening the
  deck on WEATHER (as the deck replaced the four spare-screen windows), or
  keep both. *Pick: retire it*, one home per reading; Browser mode keeps
  its card.
- **D2. What the panel shows in the six-panel deck.** Only what the ribbons
  do not (verdict, dew risk, seeing forecast, source and age), with the
  whole reading when shown alone; or the whole reading always, repeating
  AIR, DEW, RH, CLOUD, WIND and PRESS. *Pick: the first*, the contract's
  rule 3.
- **D3. Where it sits.** The bottom left three across (histogram and
  sharpness a third narrower), or under the sky in the right column (the
  dome about half as tall). *Pick: the bottom left.*
- **D4. The night ahead (240.1).** A 7Timer strip for the next 24 hours, or
  the panel stops at the window's reading. *Pick: build it after 240.0*;
  it is the one thing a history cannot show.
- **D5. REFRESH on the deck.** A click target in the title row plus `R`, or
  `R` alone. *Pick: both*, so it can be found without remembering a key.
- **D6. The dew controller's readings.** The Help calls its strap
  thermistors and SCOPE air reading sensors; the owner's 2026-12-19 rule
  names only the computer, EAF and camera. *Pick: leave them out of the
  weather panel* and as they are on the TEMP lane, until he says which.

## Not in this phase

- RadukCapture's own verdict and imaging score (165.3).
- Upper-air (jet stream) winds on the panel.
- The weather in `telemetry.db` beyond what the focus history keeps.
- Any change to the ribbons' AIR lane.
