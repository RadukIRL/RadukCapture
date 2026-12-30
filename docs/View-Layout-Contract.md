# The view layout contract (phase 207.0c)

The owner, 2026-12-19: "be intent driven with the redesign. We have lots of
other features that overlap into the UI. Clip. Ghost. the Reticle. and
eventually the other tabs too." And earlier the same day: no telemetry
repeated, the view field for the image, and "make sure the changes to the
UI persist."

This is the rule every main-view feature follows, the panel's tabs
(phase 238.0) and the other windows (238.1). The
code is `core/ViewLayout.h` (the regions, pure and bench tested by
`tests/view_layout.cpp`), `PreviewRenderer::DrawViewReadouts` (the tool
row and the info lines) and `PreviewRenderer::DrawSidePanels` (the dock).

## The regions

| Region | Where | Holds |
|---|---|---|
| **Status strip** | its own window across the top | Device and session state: LIVE/EMU, SOLAR SESSION, FLIGHTS, DROPS, the frame format, the mount, `EAF MOVING`, the clock, the profile |
| **Tool row** | the preview's top 36 | Left: the view buttons (COLOR, RETICLE, CLIP, GHOST). Right, right-aligned to the image area: the view-state chips |
| **Image area** | under the tool row, beside the dock | The image and only what is drawn in the image's own space |
| **Dock** | a band along the bottom, or a column at the right | The instruments and every measurement |
| **Notices** | the notification bar under the strip; a toast in the middle of the image | Messages that come and go |

The dock is a band (standard height 294) or a column (standard width 400),
whichever leaves the image larger. It stays through an ROI change, a slew,
a target's profile and a zoom; a band stays a band unless a column would
give the image a quarter more room. When the frame leaves spare room the
dock takes only that and the image is as large as plain FIT. Only `U`
(clear the view) or a preview too small for any dock gives the corners.
The view lays out in the part of the preview the screen shows.

## What goes where (every overlay and readout the main view can show)

| Item | Kind | Home |
|---|---|---|
| The image, NO SIGNAL | image | image area |
| Reticle (`R`) | image-space mark | image area; its on/off is the RETICLE button's lit state |
| Clip highlighting (`C`) | image-space mark | image area (the pixels flash); on/off is the CLIP button |
| `CLIP n%` | view state, a measurement of the view | tool row chip (red/amber flash) |
| Ghost frame (`O`) | image-space mark | image area; on/off is the GHOST button |
| COLOR / RAW | view state with a button | the COLOR button |
| Collimation ring and shadow | image-space mark | image area |
| ADC dispersion arrow | image-space mark | image area (only with an ADC fitted) |
| ADC box | instrument | the dock's lower-right corner; the telemetry gives way |
| Direction rose | image-space mark | the image area's top-left, under the tool row |
| ROI rubber band | image-space mark | image area; never starts in the dock |
| Pixel readout | hover tip at the cursor | at the cursor |
| ZOOM | view state | tool row chip |
| NIGHT VISION (`N`) | view state | tool row chip |
| Channel (`H`) | view state | tool row chip |
| RGB ALIGN (`V`) | view state | tool row chip |
| DISPLAY STRETCHED (`L`) | view state | tool row chip |
| Display FX (`B`) | view state | tool row chip |
| Histogram | instrument | dock, left column |
| Sharpness graph and focus verdict | instrument | dock, left column |
| FRAMES, FPS, WRITE MB/s | measurement | dock, left column (the strip drops its FPS while shown) |
| SEEING | measurement | dock, info lines |
| LIVE/STACK | measurement | dock, info lines |
| DETAIL | measurement | dock, info lines |
| Focus and temperature panel | instrument with history | dock, the rest of it (the strip drops EAF and CAM/FOC while shown) |
| Snapshot saved | notice | toast in the middle |
| Reset to full sensor popup | control | above the FRAMES line |

## The rule for a new feature

1. **Classify it.** Is it drawn in the image's own space (a mark that has to
   sit on the pixels it describes), a view state, a measurement, a device or
   session state, or a notice?
2. **Give it the home its kind has**, from the table above. A mark goes on
   the image; everything with text goes in the tool row, the dock, the strip
   or a notice. Nothing with text floats at an edge of the image.
3. **One home per reading.** If a button shows a state, no text repeats it.
   If the dock shows a reading, the strip leaves it out while it does, and
   carries it again whenever the dock does not.
4. **Give it a short form.** A chip has a full and a short form; a line in
   the dock flows to the next line. Measure, never guess, a width.
5. **Prove it.** Add it to `view-roi.scn` (turned on at the owner's preview
   size, 1262x1000, with a 640x480 ROI, and at a 1280x720 screen's preview,
   760x650, each set with `VIEW:SIZE`; `[VIEW] readouts ... fits` must hold)
   and, for a new region, to `tests/view_layout.cpp`.

The `[VIEW]` log lines are the evidence: `[VIEW] layout dock-bottom
1262x1000 inside` when the layout changes, and `[VIEW] readouts 6 chips, 3
readouts, fits` when what the view shows changes ("DOES NOT FIT" names a
chip or readout left out).

## The Telemetry deck (phase 212.0)

The spare screen's four telemetry windows are one, `gui/TelemetryDeck.h`,
built on this contract's data and rule: its focus and temperature panel is
the dock's panel (the same lanes, keys, readings and clock), every reading
has one home in it (the header carries only the clock and REC; FPS and
WRITE live in its capture panel), and its text is measured, never guessed.
It is a window of its own, so the main view's regions above are unchanged.

**WEATHER (phase 240.0).** The weather window became the deck's sixth
panel (`Shift+W` opens it alone). Rule 3 holds inside the deck: the air,
dew point, humidity, cloud, wind with its gust and pressure have their home
on the FOCUS AND TEMPERATURE ribbons, so beside them WEATHER leaves them out
and shows only the verdict and score, the dew risk and margin, 7Timer's
seeing and the source and age; shown alone, with the ribbons out of view,
it carries them again, as the strip carries a reading the dock stops
showing. Each line has a short form for a narrow panel (rule 4), chosen by
the deck's measure of Space Mono, and `tests/telemetry_deck.cpp` holds
every label inside the panel at 1280x720, 1600x900 (the live page),
1920x1080, 2560x1440, 3840x2160 and a stacked 900x700, beside the others
and alone. Its REFRESH, the deck's one control, sits at the right of the
panel's title row.

## The panel's tabs (phase 238.0, roadmap 207.1, backlog 1.12)

The owner, 2026-12-19: "Tabs after release". Every control and readout on
CAMERA, FOCUS, MOUNT, OUTPUT and DEW is classified and has one home. The
code is `core/TabLayout.h` (the table below and the check, pure and bench
tested by `tests/tab_layout.cpp`) and `ControlPanel::TabFitLines` (the
measure).

**The rule for the tabs**, the main view's rule carried over:

1. **A tab never repeats a reading the view shows.** Where one did, the tab
   now leaves it out: RGB ALIGN's shift (the tool row's chip), the
   focuser's temperature (the dock's TEMP lane), the ADC figure while the
   view's ADC box shows it (an ADC fitted).
2. **Dock first, then the open tab, then the strip.** A reading only an
   open tab shows has the strip leave it out while that tab is open:
   RA, Dec and the tracking rate on MOUNT (`[VIEW] strip leaves RA and DEC
   to the MOUNT tab`, and `carries` again when another tab opens).
3. **A control's own value stays beside it.** The gain box, the stretch
   line, the focuser's large position number on FOCUS (the step buttons'
   readout, kept at the owner's 2026-11-24 request; the dock's FOCUS key is
   its history).
4. **A tab's state line may restate a device's state** (READY, MOVING,
   TRK), because a tab is not always open; the strip keeps the state.
5. **Measured, never guessed.** When a tab opens, the scenario step `tab
   NAME` logs `[VIEW] tab NAME fits, N controls`, or `DOES NOT FIT` and a
   line for each control outside the panel's width, on another control's
   pixels (both with something to show, more than 2 px each way) or with
   clipped text (gui/TextFitCheck's measure). `tests/scenarios/tabs.scn`,
   a CI gate, opens every tab at 1280x720 screen's preview (760x650) and at the owner's (1262x1000).

Reading the tabs for this found one overlap: SKYMAP LOCKED was drawn on
the acquisition line's pixels (both at the TRK row's middle), so with
PLANET LOCK active and the sky map locked the two were drawn over each
other. It has its own row beside the sky map's target now.

| Tab | Item | Kind | Home | Why |
|---|---|---|---|---|
| every tab | The five tab buttons | control | this tab |  |
| every tab | RECORD | control | the panel's foot | the fixed foot (phase 120), found in one place with any tab open |
| CAMERA | FULL, 1920, 1280, 640, 480 | control | this tab | the lit button is the frame size; the strip names it |
| CAMERA | 8b, 16b | control | this tab |  |
| CAMERA | FRAME | control | this tab |  |
| CAMERA | ZOOM, FULLSCR | control | this tab | the button names the zoom it is on; the tool row's ZOOM chip is the view state |
| CAMERA | RGB ALIGN, and its Manual slider | control | this tab | one row since 238.0 |
| CAMERA | RGB ALIGN's shift ("ALIGN +2 px") | view state | left out: the tool row | the tool row's RGB ALIGN chip shows the same shift; the button lights while it is on |
| CAMERA | FX, NIGHT, CH | control | this tab | each names its choice; the tool row's chips are the view states |
| CAMERA | DARK, FLAT, CLEAR | control | this tab |  |
| CAMERA | The calibration line | value | this tab | what DARK and FLAT hold; nowhere else |
| CAMERA | Black, White | control | this tab |  |
| CAMERA | The stretch line ("Stretch: auto 12-240") | value | this tab | the sliders' numbers; the chip says only that the view is stretched |
| CAMERA | Gain, Exposure, Gamma, WB Red, WB Blue, USB % | control | this tab | each with its box (its value) |
| CAMERA | The auto-exposure line | value | this tab |  |
| CAMERA | AE | control | this tab |  |
| CAMERA | The USB picture | measurement | this tab | no instrument on the main view shows it |
| FOCUS | The focuser's position (the large number) | value | this tab | the step buttons' own readout, kept at the owner's 2026-11-24 request; the dock's FOCUS key is its history |
| FOCUS | The focuser's state line (READY, MOVING, the link) | device state | this tab | the tab's state; the strip keeps EAF MOVING |
| FOCUS | The nine step buttons with STOP | control | this tab |  |
| FOCUS | MOVE TO and GO TO | control | this tab |  |
| FOCUS | The Last line | value | this tab | what the last press did |
| FOCUS | The focuser's temperature (TEMP) | measurement | left out: the dock | the dock's TEMP lane carries FOC, the strip when the dock does not |
| FOCUS | AUTO FOCUS | control | this tab |  |
| FOCUS | The autofocus line | value | this tab |  |
| FOCUS | The ADC figure | measurement | this tab | left out while the view's ADC box shows it (an ADC fitted) |
| FOCUS | The filter the ADC figure assumes | value | this tab |  |
| MOUNT | CENTROID, LOCK, ROI, FOLLOW, DEROT WARN | control | this tab |  |
| MOUNT | The mount's name and connection | device state | this tab |  |
| MOUNT | Az, Alt, Drift | measurement | this tab |  |
| MOUNT | RA, Dec | measurement | this tab | the strip leaves its RA and DEC out while this tab is open |
| MOUNT | MOUNT CTRL, CABLES OK, SETUP, READY | control | this tab |  |
| MOUNT | TRK (the tracking rate) | device state | this tab | the strip leaves its tracking word out with RA and DEC |
| MOUNT | The acquisition line, or PLANET LOCK ACTIVE | device state | this tab |  |
| MOUNT | PLANET LOCK | control | this tab |  |
| MOUNT | SKYMAP LOCKED and its target | device state | this tab | its own row since 238.0 (it was drawn on the acquisition line) |
| MOUNT | TGT and GOTO | control | this tab |  |
| MOUNT | POINT SOLVE -> SYNC | control | this tab |  |
| MOUNT | The GoTo line | notice | this tab |  |
| OUTPUT | Target, LOAD, SAVE, EDIT | control | this tab |  |
| OUTPUT | Prefix and the folder button | control | this tab |  |
| OUTPUT | Type, and the format (SER, FITS, AVI) | control | this tab |  |
| OUTPUT | The output folder, PLAY, TO SER | control | this tab |  |
| OUTPUT | Frames or Sec, and the limit | control | this tab |  |
| OUTPUT | RUNS and RUN | control | this tab |  |
| OUTPUT | MIN SEEING and GATE | control | this tab |  |
| OUTPUT | The recording line (REC, time left) | device state | this tab | the recording against its limit; nowhere else |
| OUTPUT | The recording's frames and drops | measurement | this tab | against the limit; the dock's FRAMES counts the camera's |
| OUTPUT | Data, TAKE TIFF | control | this tab |  |
| OUTPUT | The last TIFF | value | this tab |  |
| OUTPUT | NOTES | control | this tab |  |
| OUTPUT | The storage picture (disk, RAM) | measurement | this tab |  |
| DEW | The dew picture | measurement | this tab |  |
| DEW | OFF, MANUAL, AUTO for each heater | control | this tab |  |
| DEW | POWER and AUTO LEVEL for each heater | control | this tab |  |
| DEW | 12 V OUTPUT | control | this tab |  |

## The other windows (phase 238.1)

The UI spec's 4.7: the same five kinds in every studio window, and one rule
added per window (the first note on its rows). `core/TabLayout.h`'s
`WindowTable()` holds this table. Each window with controls is measured as
a tab is: the scenario press `VIEW:WINDOWS` logs `[VIEW] window TITLE fits,
N controls` (or DOES NOT FIT with a line per problem) for every open
window, and `[VIEW] windows: N checked, all fit` after them.
`tests/scenarios/windows.scn`, a CI gate, opens GoTo, the sky map, the Moon
map, Help, AI, Tools, Databases and Mount Control together. A window that
draws itself and holds no controls (the sky map, the Moon map) says so; its
regions are held by its own tests (`sky_scene`, the moon-map scenarios).

Two readings show in two windows on purpose, each with its reason in the
table: Mount Control's RA, Dec, TRK and ALT/AZ (the jog's own readout, on
another screen while you jog), and the Red Spot's next transit on the
object panel and the main view (the owner's 215.0: "always telling the
viewer").

| Window | Region | Holds | Kind | Note |
|---|---|---|---|---|
| Sky map | The map | Every object, the horizon, the scope's marker, labels on the objects | measurement | a label on the map is a mark: a name beside its object, nothing longer |
| Sky map | The selected object's card | Its name, altitude, SLEW (FOLLOW for a satellite or NEO), CANCEL | control | a paragraph is the card's, never the map's |
| Sky map | The legend | What each mark is, with the layer boxes (237.0) | control |  |
| Sky map | The foot | The time, the counts on the map, each source's age | device state | the data ages are FD-6's and shown only here |
| Sky map | NEXT LAUNCH and the site boxes | The next launch; the site | notice | off the sky disc since 1.14c |
| GoTo | The tab header | TONIGHT, PASSES and the other tabs | control | the action bar never moves between tabs |
| GoTo | The list | Each target's altitude, events, seeing | measurement | a target's figures, shown nowhere else |
| GoTo | The action bar | GO TO, ADD TO PLAN, the tab's own actions | control |  |
| Moon map | The map | The Moon, the frame's footprint, feature names | measurement | as the sky map: a name is a mark |
| Moon map | The header and the feature card | The run's state; the selected feature | device state |  |
| Telemetry deck | Its panels | As built (212.0): one home per reading; WEATHER the sixth since 240.0, with its REFRESH | measurement | a window of its own on the spare screen; the main view's regions are unchanged; the weather window is no longer a window of its own (240.0) |
| Mount Control | The readout | RA, Dec, TRK, ALT and AZ | value | the jog's own readout, as the focuser's number is the step buttons' (rule 3); it floats on another screen while you jog, where the MOUNT tab and the strip are not in view |
| Mount Control | The pad and its rows | The rates, the arrows, STOP, LOCATE, PARK, HOME, SET HOME | control |  |
| Object panel | The profile | Size, altitude, central meridian, the Red Spot's next transit, moons | measurement | the Red Spot's line is also on the main view, from the same calculation, at the owner's request (215.0: "always telling the viewer") |
| Help, AI chat, Tools, Databases, Settings | Header and body | Reference: words, choices, tools | control | no reading is shown here that the studio does not show first |

## Not yet under the contract

The tabs' folded SETTINGS and ADVANCED sections and each tab header's one
state (the UI spec's 4.4) are not built.
