# Phase 243 plan: the emulator trained on the owner's own SERs, focus first, Jupiter first

Planned 2026-12-29, revised the same day with the owner's answers. Not built. Proposed, not queued (backlog 1.31).

The owner, 2026-12-29, the request:

> Plan a phase to improve the Emulator with real SER files. Start with Jupiter. The idea is for the Emulator to change what it is emulating to something more realistic. When you launch in Emulator mode, add an additional button called "SER training" where we could continue and train that emulator on more SERs. Eventually this will lead to being able to test better.

And his correction to the first draft, with his answers to three questions put to him (how a SER gets its focus label, what "perfect focus" means, how seeing is handled):

> SER is examples of what imaging looks like depending on the focus setting. It should be VERY useful and not a trap at all. It takes from Emulation to reality of what the image truly looks like depending on the focus condition. From there.... the emulator can build a "perfect focus" emulation.

> 1 - lets use the SERs. We will even take SERs of an out of scope to in focus so we can use it to train.
> 2. Yes and its linked to the machine learning model. so the emulator and the machine learning model for the focuser start to work together. I can then take specific SERs for training where I start entirely out of focus, and then go to focus, and use autofocus.
> 3. the emulator will allow the user to pick from the main screen the type of focus they want to emulate. We can then use the data logged in the database to determine the night type. We start with perfect viewing while we set this up and then later phases add in view modulation.

Claim labels in this plan: **measured** (worked out from the tree, a test or a REPORT in the repository), **recalled** (from memory or published figures, not checked tonight), **inferred** (reasoning, not yet measured).

## Bottom line

Each SER is a labelled example of what Jupiter really looks like through this rig at one focus condition. The emulator learns from those examples how the image changes as focus moves, from fully out of focus to the sharpest the rig has captured, and replaces the formula it uses today (`FocusOptics`' derived blur per step) with that measured response. From the sharpest examples it builds a "perfect focus" Jupiter, and as the emulated focuser moves it renders the image the way the real optics showed it at that distance from focus.

The owner records dedicated training SERs that start entirely out of focus, come in to focus, and then run AUTO FOCUS. Those runs teach the emulator and the focuser's learning model (the rig model, TOOLS > RIG MODEL, backlog 1.1a) from the same recordings, so the two work together: the emulator becomes the place the focus model is tried before a sky night, against focus behaviour learned from the sky.

The focus condition to emulate is picked on the main screen of the emulator build. Seeing is held perfect while this is set up; later stages add seeing by night type, from what telemetry.db logged on real nights.

The SER TRAINING button sits on the emulator build's rail and in TOOLS. Its window lists every SER trained on (when captured, when trained, what it gave) and is where more are added. Only kilobytes of profile are kept; the SER can be deleted after training.

## What a SER teaches the emulator

| # | Lesson | How it is read | Used for |
|---|---|---|---|
| F1 | **The image at each focus condition** | Every frame scored with the app's own planet sharpness (`SerScan`, `FocusMetric`). Within each stretch of steady focus, the band-mean of the best frames (85th to 95th percentile, 239.0's rule for a burst) is that condition's score, and its best frames stacked are that condition's image | The emulator's appearance at each distance from focus |
| F2 | **The focus label** | From the SER itself: each condition's score against the recording's sharpest (the owner's answer 1). Where the focuser's position was logged for the frames (`eaf_move` and `focus_point` rows, or a training run's own record), the position relative to the run's best is kept as a second label. Never an absolute EAF count, which drifts (the owner, 2026-12-27) | Placing each example on the focus curve |
| F3 | **The focus response** | Score against relative position, fitted with 239.0's planetary curve (B + A/(1 + ((z - z0)/w)^2)): the width, depth and shape of the real dip, the steps from best to each condition, and the critical focus zone measured instead of derived | The blur per step that `FocusOptics` derives today (0.223"/px, 4.06 µm a step), replaced in TRAINED mode by the measured one |
| F4 | **Perfect focus** | The sharpest stack across every trained SER, at its central meridian and capture time: the sharpest Jupiter this rig has captured (the owner's answer 2, the pick put to him) | The image at the true focus position |
| F5 | **Far out of focus** | The training runs' first frames: the out-of-focus disc, its size and its secondary shadow (the donut) as this C8 shows it | The image when the focuser is far off, where AUTO FOCUS starts its search |
| S1 | Frame timing | The trailer's intervals per frame format, gaps over 1.5x the median | Frame period; checked against `FrameRateFloor` (234.0) |
| S2 | Sensor noise and light | Background bias and sigma, the signal dependence from consecutive registered frames, light per millisecond at the run's gain (from its `run` row or `_quality.txt`) | Fresh noise and exposure for the gain and exposure the app sets now, so AE clips where the sky would |
| S3 | Plate scale | The disc's radius in pixels against the ephemeris radius | Shown beside the assumed 0.223"/px |
| N1 to N5 *(later stages)* | Tip-tilt, jolts, per-frame blur, local warping, transparency | As in the stages for night types below | Seeing by night type (243.5) |

A SER recorded at one focus position teaches F1, F4, S1 to S3 for that condition. A training SER teaches the whole curve. A SER with no target in it trains S1 and S2 only.

Two engineering rules keep each lesson to what it shows. Noise is never copied from a recording, because it belongs to the gain and exposure used that night, so S2 fits the sensor and TRAINED mode makes noise for the current settings. And within a recording, focus is read from the best frames of each steady stretch, so seeing's moment-to-moment blur does not move the focus curve; with seeing held perfect in the first stages, the remaining seeing shows only as how far the best frames fall short of F4 **(inferred** that the best-frames band is enough on an average night; 243.0's synthetic test checks it with known seeing added).

## Training SERs: out of focus, to focus, then AUTO FOCUS

The owner's answer 2: "I can then take specific SERs for training where I start entirely out of focus, and then go to focus, and use autofocus."

One training run is one recording in three parts, each logged with the focuser's position per frame (from `eaf_move`'s timestamps against the frames' own), tagged in telemetry as a focus training run (`run_tag` kind `focus-training`):

1. **Out of focus.** The focuser starts far enough out that the disc is a donut.
2. **In to focus and past.** Stepped through focus and a little beyond, a short burst at each step so each step has a best-frames band (243.1's assisted run), or by hand, which is labelled by sharpness alone.
3. **AUTO FOCUS.** The app's own autofocus runs from where step 2 left it, and its run is kept as usual (`focus_sweep`, `focus_point`, the V-curve). The same recording then holds the real focus curve and what AUTO FOCUS did with it.

The emulator learns F1 to F5 from parts 1 and 2. The focus model learns from part 3 against parts 1 and 2: where AUTO FOCUS landed against where the recording shows best focus was. That pairing is what links the two.

On the hardware build this is a FOCUS TRAINING RUN... entry in TOOLS (243.1): it asks for the start offset and step size (defaults from the focus calibration, 161.3), moves the focuser through `FocuserGuard`'s limits as every move does, records, then starts AUTO FOCUS. It changes nothing in tracking, AE, or autofocus itself.

## The emulator and the focus model working together

- **The emulator learns the focus response from the sky** (F3). In TRAINED mode, AUTO FOCUS, REFINE, the keeper and the V-curve meet the real dip's width and depth, not a derived one.
- **The focus model reads the same training runs** (243.3). The rig model's focus terms (1.1a) gain a second input beside the AUTO FOCUS button's verdicts: each training run's measured best against where AUTO FOCUS landed, and the measured critical focus zone in place of the derived one. Read with SELECT only; labelled "from training runs" so it is weighed apart from sky verdicts.
- **The emulator is where a focus model change is tried first.** A new autofocus rule runs the emulator's AF scenarios against each trained focus response before it reaches the sky, as `FocusReplay` (174.2) already does against recorded sweeps. A rule that lands farther from the learned best on any of them is a regression.
- **The SER TRAINING window shows the comparison**: for each training run, where AUTO FOCUS landed against the recording's best, in steps and in focus zones.

## The focus condition, picked on the main screen

The owner's answer 3: "the emulator will allow the user to pick from the main screen the type of focus they want to emulate."

In the emulator build, a FOCUS picker sits on the main view's emulator strip beside `[EMULATOR]`, always visible, never in a menu, with the same choice in the SER TRAINING window. The choices proposed (D2):

- **PERFECT**: the emulated focuser starts at the learned best, showing F4.
- **SOFT**: starts just outside the measured critical focus zone, where the keeper's drift judgement works.
- **OUT**: starts where a training run's search began; AUTO FOCUS has to find the dip.
- **DONUT**: starts at the far-out condition, F5.
- **A TRAINING RUN**: one recorded run's own focus curve, to test against that night's optics exactly.

The choice sets where focus starts and which focus response is used; the emulated focuser still moves the image from there, closed loop, as today. It is remembered in a gitignored `emu.ini`, and scenarios set it with `EMU:FOCUS` so CI never depends on a machine's choice.

**Night type** joins the picker in 243.5. Seeing stays perfect until then ("We start with perfect viewing while we set this up").

## What is already here (audit, master `f0253c4`)

| Piece | Where | What it gives this phase |
|---|---|---|
| The analytic emulator, closed loop on the mount (52), defocus from the focuser position (73), faults (157.0) | `core/CameraEmulator.h`, `GenerateFrames` | The pipeline TRAINED mode slots into; only the pixels and the focus response change |
| The derived focus figures: 0.223"/px, blur per step, the CFZ | `core/FocusOptics.h` | What F3 replaces in TRAINED mode, and what it is compared with |
| Any SER read back | `core/SerReader.h` | The trainer's reader, unchanged |
| A score for every frame | `core/SerScan.h`, `core/FocusMetric.h`, `core/Sharpness.h` | F1 and F2 in the units the live app uses |
| The V-curve fit and its burst band-mean | `core/VCurve.h` (239.0), `tools/vcurve_check.cpp` | F3's fit, shared, not repeated |
| Registration and best-frames stacking | `core/StackReplay.h`, `core/QuickLookStacker.h` | F1, F4 and F5's images |
| Focuser moves and autofocus runs, timed | telemetry.db `eaf_move`, `focus_sweep`, `focus_point`, `focus_decision`, `run`, `run_tag` | F2's second label; the training run's record |
| The rig model and the focus history replay | `core/RigModel.h` (205.0), `core/FocusReplay.h` (174.2) | Where the training runs feed the focus model, and the regression pattern |
| Focuser limits | `core/FocuserGuard.h` | The assisted training run moves inside them |
| 78 emulator scenarios | `tests/run-scenarios.ps1` | Where TRAINED mode is tested |
| The rail and TOOLS | `gui/ToolbarLayout.h`, `gui/ToolsWindow.h` | The button's home and a second way in |

Nothing replays or learns from a SER into the emulator today (searched docs and `src/`).

## The profile and the ledger

Kept in `Paths::Data()\emu_training\` (gitignored, local to the machine that trained):

- `ledger.jsonl`: one line per SER: name, folder, size, a fingerprint (size, header, a hash of the first and last frame), capture times, frames read, gain and exposure and where they came from, whether it is a training run, the trainer's version, when trained, and what it gave (F1 to F5, S1 to S3).
- `conditions\<fingerprint>\`: each focus condition's stacked image (16-bit PNG, the disc plus a margin, at most 512 px) and score.
- `jupiter.profile.json`: what the emulator reads, always rebuilt from the ledger.

Invariants, each with a bench check: SERs opened read-only, nothing written beside them; telemetry.db read with SELECT only, and the emulator still never writes it; the profile is a pure function of the ledger, so removing a SER rebuilds it and the file need not exist any more; the same SER twice is one entry; no coordinates, altitude, azimuth or SER header strings in a profile; an older build reads a newer profile without crashing.

## The SER TRAINING button and window

- **On the rail, emulator build only**, under HW OFF; the hardware build has none (a bench check). Also TOOLS > SER TRAINING.... The rail is 64 px and "SER TRAINING" needs about 96 (D1).
- **The window**: what is emulated now ("TRAINED Jupiter, FOCUS OUT, seeing perfect, from 4 SERs"); the trained SERs with captured, trained, gain and exposure, and what each gave (focus curve, conditions, perfect focus, noise); for training runs, where AUTO FOCUS landed against the recording's best; the learned focus response drawn against `FocusOptics`' derived one; ADD SERS..., ADD FOLDER..., REMOVE (from training, never the file), with progress and CANCEL on a worker thread; MODE (ANALYTIC, TRAINED, later REPLAY); the FOCUS choice; the plate scale check.
- **Log lines**: `[EMUTRAIN] trained NAME: training run, 14 conditions, best at +0 steps, CFZ 38 steps`; `[EMU] emulating Jupiter TRAINED, focus OUT, seeing perfect`.
- **Scenario presses**: `EMU:MODE`, `EMU:FOCUS`, `EMU:PROFILE path`, `EMU:TRAIN path`. **Command line**: `--tool ser_train <file.ser>`, `--tool emu_ser <profile> <out.ser> <frames>` (a synthetic SER, for tests).

## Stages

| Stage | What it builds | Build | Size |
|---|---|---|---|
| **243.0** | The trainer (F1 to F5, S1 to S3; `core/SerTrainer.h`, pure), the ledger and profile (`core/EmuProfile.h`), the SER TRAINING window, rail and TOOLS entries, the two tools. Works on the SERs already recorded; the emulator still renders ANALYTIC | emulator | M |
| **243.1** | FOCUS TRAINING RUN on the hardware build: out of focus, stepped in and past, then AUTO FOCUS, one recording, positions per frame, tagged | hardware | S |
| **243.2** | TRAINED Jupiter with seeing perfect: the perfect-focus image blurred by the learned focus response as the emulated focuser moves; the FOCUS picker on the main screen; noise, light and timing from S1 and S2 | emulator | M |
| **243.3** | The emulator and the focus model together: the rig model reads training runs; AF scenarios in TRAINED mode at each focus condition, figures recorded as baselines; a focus rule change tried against every trained response | both | M |
| **243.4** | REPLAY of a SER's own frames, with the mount and focus laid over | emulator | S |
| **243.5** *(later)* | Night types: the seeing logged on real nights (telemetry `seeing`, the observation records) sorted into types; tip-tilt, jolts, per-frame blur, warping and transparency (N1 to N5) learned per night; a NIGHT choice beside FOCUS on the main screen; PERFECT stays the default | emulator | M |
| 243.6 *(later, its own yes)* | Saturn, Mars and the Moon; a turning Jupiter from several SERs with phase 215's map | emulator | M |

## Tests

- `tests/ser_trainer.cpp`, **the round trip**: a synthetic training SER written with a known focus curve (width, depth, best position), known noise, and known seeing added, is trained, and the curve comes back inside stated tolerances (proposed: best position within a quarter of the CFZ, width within 15%, noise within 10%). Also: a SER at one focus gives one condition; manual runs with no positions are labelled by sharpness alone; a target-less SER trains noise only; an unclosed SER trains from its size.
- `tests/emu_synth.cpp`, **consistency**: a synthetic sweep rendered from a profile and trained again gives back that profile's focus response; at the true position the image is F4; light doubles with exposure until it clips; the mount moves the disc as in ANALYTIC.
- `tests/emu_profile.cpp`: the ledger rebuild byte for byte, remove and re-add, dedupe, unknown fields, no coordinate or header string reaches a profile.
- `tests/focus_training_run.cpp` (243.1): the run's sequence and its limits against `FocuserGuard`, positions matched to frames by time, the tag.
- Scenarios: `ser-training.scn` (trains a synthetic SER through the window, picks each FOCUS choice from the main screen); 243.3's `autofocus.scn`, `autofocus-finetune.scn` and `vcurve.scn` in TRAINED mode at OUT and DONUT. No real SER goes in the repository; one profile trained from a real training run (about 100 KB, stripped) is committed under `tests/data/emu_training/` for CI (D4). CI already runs 150 to 180 minutes (**measured**, `build.yml`), so only `ser-training` joins the gate in 243.0.

## Acceptance: the phase is done when

1. The emulator build shows SER TRAINING on the rail and in TOOLS, and the FOCUS picker on the main screen; the hardware build shows neither (bench check).
2. On StarMachine the owner records one FOCUS TRAINING RUN on Jupiter, trains on it and on two earlier Jupiter SERs, and each is listed with what it gave.
3. With TRAINED and PERFECT chosen, the owner compares the emulator's Jupiter with the sharpest of those SERs in PLAY; with OUT chosen, he runs AUTO FOCUS in the emulator and compares its walk with the training run's. Only he can judge either.
4. The round trip and consistency tests pass on CI.
5. The rig model shows the training run's AUTO FOCUS landing against the recording's best (243.3).
6. Nothing in the hardware build's tracking, AE or autofocus changed; 243.1 only sequences existing moves and AUTO FOCUS.

## Open decisions, each with my pick

Settled by the owner 2026-12-29: focus labels come from the SERs, with dedicated training SERs (answer 1); perfect focus is the sharpest the rig has captured, and it is linked to the focuser's learning model (answer 2); the focus type is picked on the main screen, seeing is perfect first, and night types come later from the database (answer 3).

| # | Decision | Options | My pick and why |
|---|---|---|---|
| D1 | The button's label on the 64 px rail | (a) "SER" over "TRAIN" on two lines, with "SER TRAINING" on the tooltip and window; (b) "TRAIN" | **(a)**: it keeps your name for it. (b) only if the rail cannot draw two lines |
| D2 | The FOCUS choices on the main screen | (a) PERFECT, SOFT, OUT, DONUT, and any training run; (b) PERFECT and OUT only at first | **(a)**: each matches a moment autofocus has to handle, from the keeper's drift (SOFT) to the first search (DONUT) |
| D3 | The training run on the hardware build | (a) assisted: TOOLS > FOCUS TRAINING RUN... steps the focuser and starts AUTO FOCUS; (b) by hand only, labelled by sharpness | **(a)** with (b) also accepted: assisted runs log every step's position against its frames and repeat the same way each night |
| D4 | Commit one profile trained from a real training run for CI | (a) yes, about 100 KB, no paths, header strings, altitude or azimuth; (b) synthetic only | **(a)**: CI's autofocus scenarios then meet your real focus curve |
| D5 | The learned focus response against `FocusOptics` | (a) TRAINED mode uses the learned one; the window shows both; `FocusOptics` itself changes only through its own review; (b) replace `FocusOptics` everywhere | **(a)**: the live autofocus depends on `FocusOptics` today, and a change there should be its own decision |
| D6 | How much of each SER to read | (a) all frames of a training run, four blocks of 500 of any other; (b) all of every file | **(a)**: a training run is short and every step matters; a long recording at one focus needs only a sample |
| D7 | TRAINED as the default once a profile exists | (a) yes, ANALYTIC a click away; (b) stay ANALYTIC until chosen | **(a)**: that is "change what it is emulating to something more realistic"; scenarios pin their mode |
| D8 | When the trained AF scenarios gate a merge | (a) record figures first, gate after ten runs, on your yes; (b) gate at once | **(a)**: a threshold before any run would be a guess |

## Not here

- Seeing variation before 243.5.
- Any neural network or generated detail: the emulator only shows what the rig recorded.
- Uploading SERs anywhere; the SER management interface with cost visibility (the owner, 2026-12-28) is a separate item.
- Changing autofocus, tracking or AE themselves.

## What I could not check

- None of the owner's SERs: they are on StarMachine. Whether an existing SER already holds a focus sweep with logged positions is checked when 243.0 runs.
- Whether the rail can draw a two-line label (D1), and room on the emulator strip for the picker.
- Training time and render speed are **inferred**; 243.0 and 243.2 measure them.

## Items this phase will owe (numbered when built)

- On a clear night: one FOCUS TRAINING RUN on Jupiter.
- Indoors on StarMachine: train on it and two earlier SERs; TRAINED Jupiter at PERFECT beside the sharpest SER in PLAY; AUTO FOCUS in the emulator from OUT, compared with the training run's.
