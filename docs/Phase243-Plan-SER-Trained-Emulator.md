# Phase 243 plan: the emulator trained on the owner's own SERs, starting with Jupiter

Planned 2026-12-29. Not built. Proposed, not queued (backlog 1.31).

The owner, 2026-12-29:

> Plan a phase to improve the Emulator with real SER files. Start with Jupiter. The idea is for the Emulator to change what it is emulating to something more realistic. When you launch in Emulator mode, add an additional button called "SER training" where we could continue and train that emulator on more SERs. Eventually this will lead to being able to test better.

Claim labels in this plan: **measured** (worked out from the tree, a test or a REPORT in the repository), **recalled** (from memory or published figures, not checked tonight), **inferred** (reasoning, not yet measured).

## Bottom line

"Training" here means **measuring** what a real Jupiter recording shows and keeping those measurements in a small profile the emulator draws from, not fitting a neural network. A SER gives four things the analytic emulator invents today: how Jupiter actually looks through this rig (a reference image stacked from the recording's best frames), how the sensor's noise grows with gain and signal, how the seeing moves and blurs the planet from frame to frame and over seconds, and how the camera's frames are timed. The emulator then renders from those instead of from its hand-tuned constants, while staying closed-loop: the mount, the focuser, gain and exposure, the region and the fault injection all still change what the next frame looks like, which is what autofocus, auto exposure, tracking and CHASE need to be tested against. A second mode replays a real SER's own frames for the parts of the app that only read frames. The SER files stay on StarMachine; only kilobytes of profile are kept, and the SER can be deleted after training.

The SER TRAINING button sits on the rail of the emulator build only, opens a window that lists every SER trained on (when it was captured, when it was trained, what it gave), and is where more SERs are added and where the emulator's mode is chosen.

## What "trained" means, and the alternatives steelmanned

| Approach | For it | Against it | Here |
|---|---|---|---|
| **Replay only**: play the SER's frames through the emulated camera | The most realistic pixels possible, cheap to build | Open loop: the frames cannot respond to a focus move, a guide pulse or an exposure change, so it cannot test autofocus, AE or tracking, the three things that most need it | 243.2, for what only reads frames, with the mount, focus and exposure laid over it where that is honest |
| **A generative model** (a network that learns to produce Jupiter frames) | Could produce endless variety | Needs far more recordings than one rig makes in a season, cannot be checked by a round trip, and fails in ways nobody can see; a test rig that invents detail is worse than one that is plainly simple | Not planned |
| **A measured profile** (this plan): reference image, sensor noise model, seeing statistics, frame timing | Every number can be checked by training on a synthetic SER with known values and getting them back; each recording's contribution is listed and can be removed | Seeing is reduced to statistics, so a frame from TRAINED mode is never a frame the sky made; Jupiter's rotation needs several recordings (243.4) | 243.0 and 243.1 |

## The trap: a recording is the app's output, not only the sky

A SER is what the sky did **after** the app's own guiding, auto exposure and focus acted on it. Trained naively, the emulator would learn the app's own behaviour as if it were the sky, and then grade the app against itself. Each measurement below is chosen to separate the two:

- **Noise is never copied.** On 2026-12-05 AE walked a Saturn run's gain from 296 to 570 (REPORT 20261205_234022, **measured**), the fault phase 234 addresses (gated on the bench, not yet on the sky). A recording made that way is noisy because of the app, not the sky. The trainer fits the sensor's noise against gain and signal, and TRAINED mode makes fresh noise for the gain and exposure the app sets now.
- **Motion in a SER is the residual after guiding.** It is kept as seeing wander and jolts. A drift rate is only learned where telemetry's `track_sample` and `mount_cmd` rows for the same run let the guide corrections be added back; otherwise the profile says "no open-loop drift learned" and the emulator keeps today's drift setting rather than inventing one.
- **A recording slightly out of focus is not bad seeing.** Blur is measured relative to the recording's own sharpest frames, so a constant defocus sits in the reference image and not in the seeing spread. The reference used for rendering is the sharpest one across all trained SERs **(inferred** that this is enough; 243.0's synthetic round trip with a defocused SER checks it).
- **Exposure and gain are inputs, not features.** They come from the run's own `run` row (via `ser_record`) or its `_quality.txt`, and the light is stored as a rate (signal per millisecond at a gain), so AE in TRAINED mode clips where the sky would clip.

## What is already here (audit, master `f0253c4`)

| Piece | Where | What it gives this phase |
|---|---|---|
| The analytic emulator: angular sizes (phase 91), closed loop on the mount's pointing error (52), defocus from `FocusOptics` (73, 0.223"/px), skewed per-frame seeing blur, hash noise, peak target, faults (157.0) | `core/CameraEmulator.h` (2,181 lines), `GenerateFrames` | The pipeline TRAINED mode slots into. Everything that is closed loop stays; only what the pixels look like changes |
| Any SER read back: unclosed files, 8 to 16 bit, both byte orders, the timestamp trailer | `core/SerReader.h`, `tests/ser_reader.cpp` | The trainer's reader and REPLAY's source, unchanged |
| A score for every frame: target found, planet HFD | `core/SerScan.h`, `core/TargetFinder.h`, `core/FocusMetric.h` | Which frames are the best, which have no target |
| Registration and a global best-frames stack | `core/StackReplay.h`, `core/QuickLookStacker.h` (183.0, 183.2) | The reference image |
| One sharpness definition, Bayer-safe | `core/Sharpness.h` (76) | The blur measurement, in the units the live app uses |
| The seeing figure and the shake detector (named frequencies) | `core/SeeingFeed.h`, `core/SeeingRun.h` (188) | Tip-tilt in arcseconds; shake peaks to keep |
| Each run's settings and each frame's sharpness and centroid, kept after the file | telemetry.db `run` (gain, exposure_ms, width, height, bit_depth), `frame` (sharpness, cx, cy), `ser_record`, `track_sample`, `mount_cmd` | Gain and exposure for each SER; open-loop drift where it exists. Read with SELECT only |
| The camera's frame-rate ceiling | `core/FrameRateFloor.h` (234.0) | Checked against what the SER's timestamps show |
| Jupiter's central meridians at any moment | `sky/JupiterEvents.h` `CentralMeridians` (137) | The longitude facing us in each reference image |
| 78 emulator scenarios and the runner | `tests/run-scenarios.ps1`, `tests/scenarios/*.scn` (125) | Where TRAINED mode gets tested |
| The rail and the TOOLS window | `gui/ToolbarLayout.h` `kRailItems`, `gui/ToolsWindow.h` | The button's home and a second way in |

**Nothing replays a SER into the emulator today** (searched docs and `src/`): the replays that exist (`StackReplay`, `FocusReplay`, `SerScan`) feed analysis code, not the camera.

## What the trainer measures from a Jupiter SER

Read from the header, the timestamp trailer and four blocks of 500 contiguous frames spread through the file (D6), so a 20 GB recording costs about 2,000 frame reads, not all of them. Contiguous blocks, because the time statistics need neighbouring frames.

| # | Quantity | How | Used for |
|---|---|---|---|
| T1 | Frame timing | Intervals from the trailer: median per frame format, gaps over 1.5x the median (`DropLedger`'s rule) | The emulator's frame period per format; checked against `FrameRateFloor` |
| T2 | Disc size and plate scale | Disc radius in pixels against the ephemeris radius at the capture time | Reported beside the 0.223"/px the emulator and `FocusOptics` assume. A mismatch is shown, not applied (D9) |
| T3 | Reference image | The best 5% of frames by `SerScan` score, debayered, registered to a tenth of a pixel, averaged, not sharpened; cropped to the disc plus a margin, 16-bit, at most 512 px; with its central meridian (System II) and capture time | What Jupiter looks like: belts, limb darkening and colour balance all come with it |
| T4 | Sensor noise | Bias and temporal sigma of the background outside the disc; the signal dependence from consecutive registered frames' differences in the disc's smoothest zones, giving read noise and the signal per electron at the run's gain | One sensor model, pooled across every SER by gain and bit depth (the sensor does not change between nights) |
| T5 | Light | The disc's mean per channel per millisecond of exposure at the run's gain | AE: the frame fills and clips where the sky's would |
| T6 | Tip-tilt | The disc centroid per frame minus a 2 s running median: RMS in arcseconds, autocorrelation time, the shake detector's peaks | The wander the emulator applies on top of the mount's error |
| T7 | Slow motion and jolts | The running median itself: steps over 5 px within 100 ms are jolts (frame and size kept); drift only from `track_sample` and `mount_cmd` (see the trap) | Jolts for the CHASE and lock-loss scenarios; drift only when honest |
| T8 | Blur | For each frame, the Gaussian width that brings the reference's sharpness down to the frame's (a lookup built once by blurring the reference); its percentiles, autocorrelation time and the share of lucky frames | The per-frame seeing blur, replacing today's fixed skew |
| T9 | Local distortion | Each frame's shift on a 4x4 tile grid against the reference after the global registration: RMS and correlation time | The boiling: a smooth warp that changes from frame to frame |
| T10 | Transparency | The disc's total light per frame: spread and correlation time | Thin cloud and haze flicker |

A SER with no target in it (the 50 noise-only Jupiter SERs found in the SER scan are the example) trains T1 and T4 only, and the window says so.

## The profile and the ledger

Kept in `Paths::Data()\emu_training\` (gitignored, local to the machine that trained; D2):

- `ledger.jsonl`: one line per SER trained: file name, folder, size, a fingerprint (size, header, and a hash of the first and last frame), capture start and end from the header, frames read, gain and exposure and where they came from (`run` row, sidecar, or unknown), the target, the trainer's version, when it was trained, and T1 to T10 for that recording.
- `refs\<fingerprint>.png`: that recording's reference image (T3), a few hundred kilobytes at most.
- `jupiter.profile.json`: what the emulator reads. **Always rebuilt from the ledger**, never edited, so the same ledger gives the same profile byte for byte.

How the profile is built from the ledger (D3): the sensor model (T4, T5) is pooled across recordings; the sky is kept **as a library of conditions, one per recording** (T6 to T10), named by date and seeing ("2026-12-12, 1.4\" median"), with BEST, MEDIAN and WORST picked from them; the reference (T3) is the sharpest. Averaging seeing across nights would make a night that never happened.

Invariants, each with a bench check:

1. A SER is opened read-only and nothing is written beside it. telemetry.db is read with SELECT only. The emulator still never writes telemetry (`main.cpp`'s rule).
2. The profile is a pure function of the ledger. Removing a SER from training is deleting its line and rebuilding; the SER file need not exist any more.
3. The same SER trained twice is one entry (the fingerprint), reported as "already trained".
4. Nothing about where the rig is goes into a profile: no coordinates, no altitude or azimuth, no observer or telescope strings from the SER header. Paths stay in the local ledger only.
5. A profile from a newer trainer is read by an older build without crashing (unknown fields kept, a version field checked).

## How the emulator uses it

Three modes, chosen in the window and remembered in a gitignored `emu.ini`; scenarios set theirs explicitly so CI never depends on what a machine has trained:

- **ANALYTIC**: today's renderer, unchanged, and the default for any target with no profile.
- **TRAINED**: for each frame: the reference image scaled to the apparent size the ephemeris gives now (94.2's push) and the plate scale; defocus from the focuser position as now, combined with this frame's seeing blur drawn from the condition's T8 statistics (an autocorrelated draw, so lucky moments last as long as they did); the T9 warp; the T6 wander plus the mount's pointing error (the closed loop of phase 52) plus any T7 jolt; light from T5 at the gain and exposure the app has set; shot and read noise from T4; bias, quantisation to 8 or 16 bit, clipping; re-mosaiced RGGB; paced at T1's period or the exposure, whichever is longer. Region, faults (157.0) and collimation keep working.
- **REPLAY** (243.2): a chosen SER's own frames, paced by its timestamps and looped (each loop logged, so a scenario can ignore the seam), shifted by the emulated mount's error, blurred further for defocus, and scaled for gain and exposure against the recorded settings with clipping. It cannot sharpen, recover clipped light or remove noise, and the window says so beside the mode.

Jupiter turns about 36 degrees an hour **(recalled)**. With one reference the surface is fixed at that recording's meridian, as `SetFreezeSurface` already freezes it during autofocus. A turning globe built from several recordings is 243.4 and shares phase 215's map work.

Speed: TRAINED adds a separable blur, a bilinear warp and noise per frame. Proposed budget 2 ms for a 640x480 frame on StarMachine, read from the emulator's existing `RenderMs` **(inferred** from the operation count, not measured). At the full sensor it runs below the camera's rate, as ANALYTIC already does, and logs it.

## The SER TRAINING button and window

- **On the rail, emulator build only**, under HW OFF, opening the window. The hardware build has no such button (a bench check, so it can never appear on the rig). Also in TOOLS as SER TRAINING..., so there are two ways in. The rail is 64 px and "SER TRAINING" needs about 96 (D1).
- **The window** (title SER TRAINING):
  - EMULATING: the mode, target and condition now, e.g. "TRAINED: Jupiter from 3 SERs, condition 2026-12-12 (1.4\")". The same words follow `[EMULATOR]` in the main window's title.
  - The trained SERs, newest first: name, captured, frames read, gain and exposure (or "unknown"), median seeing, trained at, and what it gave (reference, noise, seeing, timing, or noise only).
  - ADD SERS... (several at once, starting in the last folder used) and ADD FOLDER... (every SER under it, Jupiter by the header's or the run's target), with progress, the time left and CANCEL. Training runs on a worker thread, never the window thread, and does not stop the camera. When it finishes the profile is rebuilt and the generator restarts on it.
  - REMOVE (from training, never the file).
  - MODE: ANALYTIC, TRAINED, REPLAY; CONDITION: BEST, MEDIAN, WORST or one recording; for REPLAY, which SER.
  - One line of what the mode cannot do, and the plate scale check (T2).
- **Log lines** `[EMUTRAIN] trained NAME: 2000 frames, seeing 1.4" median, gain 250 from run`, `[EMUTRAIN] NAME has no target: noise only`, `[EMU] emulating Jupiter TRAINED, condition ...`.
- **Scenario presses**: `EMU:MODE`, `EMU:CONDITION`, `EMU:PROFILE path` (CI points at the committed fixture), `EMU:TRAIN path`.
- **Command line**, for scripts and for StarMachine: `RadukCapture.exe --tool ser_train <file.ser>` (trains into the same folder) and `--tool emu_ser <profile> <out.ser> <frames>` (writes a synthetic SER from a profile, for the tests).

## Stages

| Stage | What it builds | Size |
|---|---|---|
| **243.0** | The trainer (T1 to T10, pure: `core/SerTrainer.h`), the ledger and profile (`core/EmuProfile.h`), the window with ADD, REMOVE and the list, the rail and TOOLS entries, `--tool ser_train` and `--tool emu_ser`. The emulator still renders ANALYTIC; the window shows what each SER taught | M |
| **243.1** | TRAINED mode for Jupiter (`core/EmuSynth.h`, pure; `CameraEmulator` picks the source per mode), conditions, the title line, the scenario presses | M |
| **243.2** | REPLAY mode (`core/SerReplaySource.h`): pacing, looping, the mount, focus and exposure laid over | S |
| **243.3** | The existing autofocus, AE, tracking, CHASE, seeing and recording scenarios run again in TRAINED mode against the fixture; their figures recorded as baselines; the CI gate added once baselines exist (D8) | S |
| 243.4 *(later, its own yes)* | Saturn, Mars and the Moon; a turning Jupiter from several SERs with phase 215's map; the defocus response learned from V-curve records once backlog 1.28 records them | M |

## Tests

Bench, pure, in `tests/` and `run-tests.ps1`:

- `tests/emu_profile.cpp`: the ledger and profile round trip; the rebuild is byte-for-byte; remove and re-add; dedupe; unknown fields; no coordinate, altitude or header string survives into a profile (a planted one is caught).
- `tests/ser_trainer.cpp`, **the round trip**: a synthetic SER written with known values (noise and signal per electron, tip-tilt RMS and correlation time, blur percentiles, warp RMS, a jolt at a known frame, channel balance, a frame period with two gaps) is trained, and every value comes back inside a stated tolerance (proposed: noise 10%, tip-tilt 15%, correlation times 25%, the jolt on its frame, the gaps exactly). Also: a target-less SER trains noise only; a constant defocus lands in the reference, not the seeing (the trap); unknown gain leaves T4 and T5 out; an unclosed SER (header count 0) trains from its size, as `SerReader` reads it.
- `tests/emu_synth.cpp`, **the consistency invariant**: frames synthesised from a profile and trained again give back that profile inside the same tolerances. Light doubles with exposure until it clips at 255 or 65535; noise rises with gain as T4 says; the mount error moves the disc by the same pixels as ANALYTIC; defocus at the true focus position adds nothing. And the render budget, measured and logged (gated loosely on CI, where runners vary).
- `tests/ser_replay.cpp`: pacing from timestamps, the loop and its log line, region crop and pad, 8-bit to 16-bit, the mount shift, the added defocus.

Fixtures: **no real SER in the repository**. The synthetic SERs are written by the tests at run time. One profile trained from a real Jupiter SER (its JSON and reference PNG, about 100 KB, stripped as invariant 4 says) is committed under `tests/data/emu_training/` so the scenarios run against real-looking input (D4).

Emulator scenarios: `ser-training.scn` (writes a synthetic SER with `--tool emu_ser`, trains on it through the window, checks the ledger line and the EMULATING line, switches to TRAINED and back); 243.3's runs of `autofocus.scn`, `autofocus-finetune.scn`, `vcurve.scn`, `chase-*.scn`, `guide-*.scn`, `seeing-arcsec.scn`, `recording.scn` and `retro-record.scn` with `EMU:PROFILE` pointed at the fixture. CI already runs 150 to 180 minutes (**measured**, `build.yml`'s job limit notes), so only `ser-training` joins the gate in 243.0; the trained reruns join one at a time once each is under a few minutes.

## Acceptance: the phase is done when

1. The emulator build shows SER TRAINING on the rail and in TOOLS; the hardware build shows neither (bench check).
2. On StarMachine the owner trains on three real Jupiter SERs from D:, E: or S: through the window, and each is listed with what it gave; one recording of 10 GB or more trains in under 5 minutes *(proposed)*.
3. With TRAINED chosen, the emulator's Jupiter is the owner's Jupiter: the owner compares it with the same SER in PLAY and says whether it looks like the sky did. This is the check nobody else can do.
4. The round trip and consistency tests pass on CI.
5. Autofocus, AE, tracking and CHASE scenarios run in TRAINED mode with their figures recorded (243.3).
6. Removing a SER from training, or deleting the file, changes the profile as the ledger says and nothing else.
7. Nothing in the hardware build's capture path changed (the layer check, 229.0, holds; the trainer is pure and its UI is emulator-only).

## Open decisions, each with my pick

| # | Decision | Options | My pick and why |
|---|---|---|---|
| D1 | The button's label on the 64 px rail | (a) "SER" over "TRAIN" on two lines, tooltip and window "SER TRAINING"; (b) "TRAIN"; (c) only in TOOLS | **(a)**: it keeps your name for it; the window and tooltip carry the full words. If the rail cannot take two lines, (b) with the same tooltip |
| D2 | Where the profile and ledger live | (a) `Paths::Data()\emu_training\`, local and gitignored; (b) in the repository | **(a)**: training is per machine and the paths are local. Elminster and StarMachine each train their own unless you copy the folder |
| D3 | Seeing: a library of conditions or one average | (a) library, BEST, MEDIAN, WORST and each night; (b) averaged | **(a)**: an average night never happened; testing autofocus on your worst night is the point |
| D4 | Commit one profile trained from a real SER for CI | (a) yes, JSON and a 512 px reference, stripped of paths, header strings, altitude and azimuth; (b) synthetic only | **(a)**: CI's scenarios then see your Jupiter. It is your own image, at a size smaller than what you post to AstroBin |
| D5 | Order of TRAINED and REPLAY | (a) TRAINED first (243.1), REPLAY after (243.2); (b) REPLAY first | **(a)**: REPLAY is cheaper but cannot test autofocus, AE or tracking, which is what "test better" needs most |
| D6 | How much of each SER to read | (a) four blocks of 500 contiguous frames; (b) the whole file | **(a)** by default, with a DEEP option that reads all of it; whether 2,000 frames give stable statistics is checked in 243.0 against a whole-file run **(inferred)** |
| D7 | Whether TRAINED becomes the default once a target has a profile | (a) yes, with ANALYTIC one click away; (b) stay ANALYTIC until chosen | **(a)**: that is "change what it is emulating to something more realistic". Scenarios pin their mode, so CI is unaffected |
| D8 | When trained scenarios gate a merge | (a) record figures first, gate after ten runs at the baseline minus a margin, on your yes; (b) gate at once on proposed thresholds | **(a)**: a threshold set before any run would be a guess |
| D9 | If the measured plate scale differs from 0.223"/px | (a) show it in the window and file a backlog note; (b) change `FocusOptics` and the emulator to the measured figure | **(a)**: the step-to-blur figure behind autofocus depends on it (`FocusOptics.h`), so a change goes through its own review, not a side effect of training |

## Not here

- Saturn, Mars and the Moon (243.4).
- Any neural network or generated detail.
- Uploading SERs anywhere. Training is local; the SER management interface with cost visibility (the owner, 2026-12-28) is a separate item.
- SERs from FireCapture or SharpCap with their settings: accepted for the reference, seeing and timing, with gain and exposure "unknown" (no hand entry in 243.0).
- The defocus response learned from real sweeps: it needs backlog 1.28's per-step records first.

## What I could not check

- None of the owner's SERs: they are on StarMachine. Every figure about his recordings here is from REPORTs and logs already in the repository.
- Whether the rail can draw a two-line label (D1).
- The render budget, the 2,000-frame sufficiency and the training time are **inferred**; 243.0 and 243.1 measure them.

## Items this phase will owe (indoors, numbered when built)

- Train on three Jupiter SERs on StarMachine through SER TRAINING; each listed with what it gave; the training time of the largest.
- TRAINED Jupiter beside the same SER in PLAY: does it look like the sky did.
- AUTO FOCUS and AE in TRAINED mode at the WORST condition: what they do, logged for 243.3's baselines.
