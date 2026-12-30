# RadukCapture: prioritized development backlog

Written 2026-12-24 against `master` `9fcb6cd`, and brought up to `14b4748`
on 2026-12-25 (#468, #469 and #472 merged in between). Deliverable 3 of the four the
owner asked for on 2026-12-23:

> "Prioritized Development Backlog: Individual features, dependencies,
> acceptance criteria, and development phases."

It turns [`PRD.md`](PRD.md) (what RadukCapture becomes) and
[`ARCHITECTURE-PLAN.md`](ARCHITECTURE-PLAN.md) (how the code gets there)
into ranked work: every PRD requirement that is not finished, every
architecture step, and the roadmap items that serve them, each with what it
waits on, how it is proven, and the phase it belongs to. The UI/UX design
specification (deliverable 4) comes after this one and lays out the screens
these items build.

## How this document relates to the others

| Document | Says | Does not say |
|---|---|---|
| [`PRD.md`](PRD.md) | What RadukCapture becomes; the requirement IDs (`PL-3`, `PO-12`) | Order or state |
| [`ARCHITECTURE-PLAN.md`](ARCHITECTURE-PLAN.md) | The capture engine's contract (`CE-1` to `CE-12`) and the migration steps (`A0.1` onward) | What the steps are for in product terms |
| **This backlog** | The proposed order of the PRD's work, its dependencies, acceptance criteria and phases | Status, or what is queued |
| [`ROADMAP-Next.md`](ROADMAP-Next.md) | What is queued ([Next, in order](ROADMAP-Next.md#next-in-order)) and the review mapping (`RC1` to `RC20`) | Product scope |
| [`PHASE-STATUS.md`](PHASE-STATUS.md) | The state of each phase, with evidence | Intent or order |
| [`CLEAR-NIGHT-CHECKLIST.md`](CLEAR-NIGHT-CHECKLIST.md) | Each sky check, numbered | Which ones close a requirement (this backlog says) |

**This backlog proposes; the roadmap queues.** The roadmap's rule stands: an
item is work once it has a row in [Next, in order](ROADMAP-Next.md#next-in-order).
The order below is a proposal for those rows. The owner adopting a phase
(or its top items) is what moves them there ([BD-3](#decisions-this-backlog-asks-for)).

**No new numbering.** Every item is keyed by an ID that already exists: a
PRD requirement (`OS-10`), an architecture step (`A2.1`), a roadmap entry
(`B5`, `RC7`, a phase number such as `207.1`) or a clear-night item
(`item 175`). Where a requirement has no roadmap home yet, it is marked
**Candidate**, the same word the roadmap uses for `RC1` to `RC20`: proposed,
not queued.

**Claim labels.** Unlabelled statements about the code are checked against
`master` `14b4748` and its docs.
*(inferred)* marks this document's reasoning; *(proposed)* marks a size, an
order or a figure the owner has not set. State is never asserted here: an
item says what the PRD said and what has merged since, and
[`PHASE-STATUS.md`](PHASE-STATUS.md) stays the only place a phase's state is
claimed.

---

## 1. How the order is decided

Highest first. A lower rule breaks ties in a higher one.

1. **Safety and the capture engine.** Nothing that moves hardware unsafely
   or costs a frame waits behind a feature (PRD D4; the engine's contract,
   `CE-1` to `CE-12`).
2. **Close what is open.** Open pull requests, and sky checks owed by merged
   code, before new code that piles more checks onto the same night.
3. **Planetary first** (PRD D1, D2). Release 3.5's acceptance outranks every
   other pillar.
4. **P0 before P1 before P2**, within a phase.
5. **What unblocks the most.** An item that several others wait on ranks
   above its peers (for example `A1.1` before every stage-2 step).
6. **Season-bound work jumps the queue when its window is open**: Jupiter's
   opposition is about 2027-02-10 and the PHEMU mutual-event season runs to
   August 2027 (roadmap, Next in order item 7, and 141).
7. **Indoor work fills cloudy nights.** Each phase says which items need the
   sky and which do not, so a run of cloud never stops development (the
   owner, 2026-12-24: "lets move on with development since we are not going
   outside until Saturday").
8. **One thing at a time.** Items are ranked as a single queue, not as
   parallel tracks (the owner, 2026-12-20: "focus on completing tasks
   instead of running them all at once").

## 2. How to read an item

Each phase has a ranked table and then the acceptance criteria for each item.

| Column | Means |
|---|---|
| **Rank** | Order inside the phase, top first |
| **ID** | The PRD requirement or architecture step |
| **Roadmap** | The existing phase, candidate, pull request or clear-night item that carries it |
| **Pri** | The PRD's P0, P1 or P2 |
| **Depends on** | IDs that must land first. `AD-n` means it waits on an open architecture decision ([section 11](#11-what-waits-on-the-open-architecture-decisions)) |
| **Gate** | The PRD's hardware gate (section 5 there): `—` deliverable on the reference rig, a code (`AZ`) deliverable but limited, `Needs: …` a gated goal |
| **Venue** | Where acceptance is proven: `bench`, `emu`, `rig` (real hardware indoors) or `sky`, as in [`PHASE-STATUS.md`](PHASE-STATUS.md) |
| **Size** | *(proposed)* `S` one pull request; `M` two to four; `L` five or more |

**Acceptance criteria** are written so each can be checked by someone who
did not build the item: a named bench test, an emulator scenario, a number
taken on the rig, or a clear-night item filed through REPORT. A criterion
marked *(proposed)* sets a figure the owner has not.

### Done means, for every item

These hold for every code item below, in addition to its own criteria. They
are the project's standing conventions, collected here so no item repeats
them.

- **Windows CI green on the final commit**, fresh for any code change; a
  docs-only change renumbered after another merge may merge without a fresh
  run (the owner, 2026-12-05).
- **A named bench test** for the logic, counted in `tests/run-tests.ps1`.
- **An emulator scenario** for anything on screen or anything that moves the
  mount (phase 125), run on StarMachine where CI cannot run it.
- **A clear-night item** for anything only the sky can settle, and the
  feature marked "not yet sky tested" until it passes.
- **The record kept**: a `PHASE-STATUS.md` row, a `docs/phase-history/`
  file, the Help, and the wiki pages it touches (`wiki_check.py --check`).
- **The app first, Dash second**: every control and reading lives in the
  app (`tools/app_first_check.py`).
- **The engine's contract kept**: nothing new joins the frame sink, the hot
  path names no vendor type, both builds compile (`CE-1`, `CE-11`, `CE-12`).
- **Offline works**: anything fetched has a cache and says its age (D7).

---

## 3. The phases at a glance

| Phase | Milestone | Outcome | Architecture stage | Needs the sky? |
|---|---|---|---|---|
| **0. Now** | Close release 3.4 and what is in flight | The owed sky checks run on the next clear night; 3.4's last acceptance item (one unattended sky run) | — | Yes, one or two nights |
| **1. Planetary excellence** | Release 3.5 | Autofocus repeatable across sessions and seeing checked against the eye (3.5's acceptance); Gate G1 for stacking; the contract gated; `RunApp` taken apart, behaviour unchanged | Stage 0, stage 1 | Partly |
| **2. Public Observatory 1** | Its own milestone, after 3.5 and before 4.0 (OD-1) | A public night run honestly from the wall and phones, with the operator in charge and nothing lost from the capture | Stage 2 | Once, for the rehearsal night |
| **3. Science** | Release 3.7 | Predictions checked against reference data; a saved record reproduces its observation | — | Event-bound |
| **4. The platform** | Release 4.0 | Discipline modes in one Operator Studio; one target model; the network decided | Stage 3 | No |
| **5. NEO Observatory** | NEO milestone | Tonight's list says what this rig can really observe; detection and astrometry as the rig allows | — | Yes, for NE-6 onward |
| **6. Deep Sky A** | Deep Sky A | Short-sub deep sky on the alt-az 8SE, honest about field rotation | Stage 4 | Yes |
| **7. Deep Sky B** | Gated goals | Long exposures, guiding, flips and mono sequences, each on its hardware | — | Held: no hardware is added until there is a need (OD-7) |
| **Held** | Release 3.6 and other hardware work | New camera makes, the filter wheel, a second camera | — | Held under OD-7 ([BD-1](#decisions-this-backlog-asks-for)) |

**Dependencies between phases** *(inferred from the architecture plan)*:
Phase 2 needs `A1.1` and the stage-1 blocks it touches, not all of stage 1.
Phase 4 needs most of stage 1. Phase 6's framing assistant (DS-3) needs the
one target model (`A3.2`, phase 4). Phase 3 can run beside phase 2, because
most of 3.7's remaining work is checks against outside sources rather than
code.

### The February 2027 order (the owner, 2026-12-26)

**This order leads the phases below until the oppositions.** The owner
approved it in the main channel on 2026-12-26 ("Send it", relayed from
there), then moved the side-by-side comparison last: "side by side
comparison is last and really something that I need a tester to do". It is
driven by February 2027: Jupiter at opposition on February 11 and Mars on
February 19, both in Leo, Mars just under 14 arcseconds across (13.8 at
opposition by ALPO's apparition page; dates and constellation from an
apparition summary, *checked 2026-12-26*). Mars's next opposition is in
2029 *(recalled)*.

Each step is folded into the items that already carry it; new rows are
added only where nothing fits, and are marked **new**.

| Order | What | Items |
|---|---|---|
| 1 | **Owed test debt** | **0.7 (new)**: scenario parity on StarMachine for 1.10 and 1.11; the `focuser_safety` race check ("moves sent, some dropped" read 0 dropped on the owner's run); the self-test's park wording; **0.14 (new)**: a bug, the dew heater's AUTO LEVEL slider switching a MANUAL heater into AUTO and raising the current |
| 2 | **Capture and recovery proven on the rig** | 0.4 (FD-2) and 0.6 (FD-1), plus **0.8 (new)**: full-sensor throughput (146.2), long runs, disk saturation, power loss, a crash mid-recording and a USB pull, from phase 157's fault table, with the results in [`QUALIFICATION.md`](QUALIFICATION.md) as the reliability report; **0.9 (new)**: a jolt that knocks the planet out of the frame is caught at once and searched for nearby, before the slow recovery; **0.10 (new)**: the altitude drive slipping when its rate is slow and the planet high, confirmed or ruled out on a second night ([hardware limit 1.7](HARDWARE-LIMITS.md#17-the-altitude-drive-slips-when-slow-and-high)), and **0.11 (new)** beside it: an "Altitude gear settling" state detected and shown; **0.12 (new)**: after a lock loss, keep or restore the last good calibration and retry a failed calibration by itself; **0.13 (new)**: CHASE steps in the moment guiding gives up near the edge, before the planet leaves the frame |
| 3 | **Mars readiness** | **1.19 (new)**: a Mars target profile (221.0's `TargetProfile.h`), small-ROI high-rate capture, and tracking and autofocus tuned for a disc about 14 arcseconds across |
| 4 | **Autofocus by confidence, and night metrics** | 1.1 and 1.3 (PL-3) gain the confidence steps below; **1.20 (new)**: tracking and autofocus metrics every clear night; **1.14e (new)**: each aircraft in the flight log, so a lock loss can be matched to one; **1.30 (new, 2026-12-29; built as 240.0)**: the weather window on the Telemetry deck, beside the focus causes the deck already draws |
| 5 | **Architecture as queued** | 1.10 to 1.12, then reconcile the architecture plan's module map (its 4.1) with what the split produced, adding Hosting and network, Telemetry and data, a Platform layer (for a later Linux build), and Settings and roles under Core *(a docs change to the plan when 1.12 lands)* |
| 6 | **Timestamps against an independent clock** | **1.21 (new)**: PL-1's exposure-midpoint stamps measured against an outside clock, as phase 191 plans with a GPS pulse |
| 7 | **One generated status source for the docs** | **1.22 (new)**: FD-7 carried to every doc that states status, generated from one source as the feature table already is (180, `tools/feature_table.py`) |
| 8 | **Side-by-side against SharpCap or FireCapture** | Gated on testers (below): usable detail per observing hour on the owner's rig, run by a tester |

**The confidence steps for 1.1 and 1.3** *(proposed acceptance)*: take a
baseline, sweep, fit the V-curve and compare; then accept, retry once and
warn, or restore the best position, approaching it from the side the
backlash measurement says; and compare bursts before and after with a noise
threshold, so a change smaller than the noise is not called better.

**The night metrics (1.20)** *(235.0 built 2026-12-28)*: every clear night records how
long the ROI held the planet, each lock loss and reacquire, and focus
repeatability and the gain each autofocus gave, into `telemetry.db`, so the
February nights can be compared with December's. Every one of those events
was already written to `telemetry.db` as it happened (`lock_event`,
`track_sample`, `focus_sweep`, `run`), so 235.0 records nothing new: it
reads them per night (`core/NightMetrics.h`) and shows them in TOOLS >
NIGHT METRICS, with every REPORT carrying `night_metrics.md`. The ROI
follower is not logged on its own, so the ROI's hold is PLANET LOCK's hold.

**The jolt recovery (0.9)** *(proposed)*. The case, from the owner's log of
2026-12-27 (`D:\RadukCapture\logs\known_good_20261227_0243.txt` on
StarMachine): at 02:08:55 a sudden shake took the camera's measured motion
from 2.1 to 27.6 arcseconds a second within half a second, and sharpness from
74% to 0.74%, with the mount moving at its normal rate. It knocked Jupiter out
of the 480x360 box during Autorun's 15-second gap between runs. The lock took
about 9 minutes to come back (02:17:53), and one run was cut short at 101
seconds. The cause is *likely* a passing helicopter, *not confirmed* (1.14e is
what would confirm one next time). Today a chase waits for LOCATE and LOCATE
searches up to `ChaseMaxDeg` with a settle at every point (208.0). The item:
tell a jolt (motion and sharpness jumping together while the mount's own rate
is normal) from a slow drift or a runaway; when PLANET LOCK or Autorun loses
the planet that way, search the nearest few frame-widths round the last seen
position at once, unattended and without waiting for LOCATE, and fall back to
the existing chase only if that fails. Done when a bench test replays this
log's motion and sharpness and calls it a jolt (and calls a drift and a
runaway not one), an emulator scenario knocks the planet out mid-Autorun and
the lock is back within 60 seconds *(proposed)* with the cut run logged as
such, and a clear-night item files a real jolt recovered.

**The flight log (1.14e)** *(proposed)*. On the same night the adsb.fi log
recorded only how many aircraft were up, so the shake could not be tied to
one. The feed already carries each aircraft's callsign and type code
(`Aircraft` in `src/net/FlightFeed.h`), but not its emitter category. The
item: parse the category (rotorcraft against fixed wing) and log each
aircraft near the line of sight with its callsign, type, category, and its
bearing and elevation from the site against the telescope's, with the
separation, at each poll; a lock loss or transit then names the nearest
aircraft. Done when a bench test parses the category from a recorded reply
and works out the separation, and the log of a clear night shows one aircraft
by name beside a lock loss or transit, or shows none near.

**The altitude slip and "Altitude gear settling" (0.10 and 0.11)**
*(proposed; figures as reported from StarMachine's analysis,
`alt_limit_20261227.txt`, not read here)*. The early sign that night: with
the altitude rate under about 5 "/s near the meridian, the "motor behind"
notice fired 24 times between 03:21 and 03:42, the motor 20 to 76% short.
0.11 detects three things, each threshold to be confirmed on another night:

- **A predicted zone**: the altitude rate under about 5 "/s **and** the
  altitude above about 60°, both together (from StarMachine's Saturn and
  Jupiter comparison: Saturn at 30 to 50° and 8 to 13 "/s tracked clean).
  This replaces the first draft's "rate under 5 "/s or the meridian near",
  which on 2026-12-27 would have flagged about 47 minutes before the first
  loss; the combined zone's lead time is not yet worked out.
- **An early warning**: two or more "motor behind" notices a minute at
  more than 30% short, sustained for 3 minutes.
- **A jump**: the altitude error growing faster than 5 "/s for about 4
  seconds with azimuth steady, counted only inside the zone or above 50".

In that state it holds the run, keeps the frame wide, and shows "Altitude
gear settling" on the HUD, the status window, the log and telemetry. It
changes nothing in the guiding loop and is off by default until proven.
Done when a bench test replays the 2026-12-27 figures and flags the zone
before the first loss without flagging the clean climb or the Saturn run, an emulator
scenario shows the state and the held run, and a second night confirms or
moves the thresholds. 0.10 is done when the next meridian test (a baseline track through 60
to 70°, a reseat slew, and a GoTo with a downward approach, Saturn as the
reference; the balance stays as it is) and that night's `[LIMITS]` lines
confirm or rule out the cause.

**Lock recovery in the frame (0.12)** *(proposed; the night's figures as
reported from StarMachine's log, not read here)*. Today a lock lost with the
altitude motor behind keeps its calibration and resumes (218.0), but any
other failure clears the kept calibration, so the next lock calibrates in
full (phase 172, finding 11), and a calibration that fails on azimuth lag
waits for the owner, with the bar saying a retry will not fix it (219.1).
The item: after a loss with the planet still in the frame, restore the last
good calibration (the quick re-measure 172 already does) before falling back
to a full one; after a failed calibration, retry by itself on a backoff,
naming the reason each time, and stop and say so after a set count
*(proposed: three tries over 5 minutes)*. An azimuth-lag failure still says
what to check at the mount; the retry is for the case that it clears, as it
did that night once the tube moved. Done when an emulator scenario repeats
the night's sequence (two losses, one azimuth-lag failure) and the lock comes
back with no hand jog and no full calibration lost, and a clear night files
one such recovery.

**CHASE at the edge (0.13)** *(proposed)*. Today CHASE is offered only once
the planet has left the frame, and nothing moves until LOCATE is pressed
(208.0). On 2026-12-27 between 05:12 and 05:20 Jupiter stayed in the full
frame, so CHASE never ran while the lock sat lost (0.12). The item: when
PLANET LOCK abandons, for the centroid too near the edge or any other
give-up, CHASE takes over at once with what the lock knew (the last frames,
the calibration, the drift), re-centres, and hands back to the lock, without
waiting for the planet to leave the frame or for a press. Two more give-ups from the same night (05:22 to 05:26, as reported from
StarMachine's log, not read here) are folded in. The automatic re-lock's
hard limit fired ("lost 3 times in 20 minutes: left to PLANET LOCK"); after
it nothing kept Jupiter on the sensor, it drifted off the top of the full
frame in about 3 minutes, and CHASE appeared only as a log label. And the
"altitude motor fell behind" rule gave up at 05:23:43 while the error was
already shrinking, 170" to 78".

Done when:

- after **any** give-up, the re-lock limit included, CHASE actually runs
  (not only a label in the log) and keeps the planet on the sensor until the
  lock takes it back or the owner stops it;
- the "altitude motor fell behind" give-up looks at the error's trend and
  does not fire while the error is shrinking *(proposed: over the last few
  seconds)*;
- the CHASE emulator scenarios gain one where the lock gives up at the edge
  and CHASE re-centres before the planet leaves the frame, one for the
  re-lock limit, and one replaying the shrinking error, each passing;
- a clear night files one such hand-off on the mount.

**The dew heater bug (0.14).** The owner turned the heater down and the
current went up. In `ControlPanel::HandleDewScroll` (`src/gui/ControlPanel.cpp`,
checked on `master` at 13fa443), the end of every drag or key step on the
AUTO LEVEL slider sends `AUTO` for that heater, whatever mode it was in, so a
MANUAL heater pulled down on that slider is switched to AUTO; `Command::Auto`
clamps the level to 1 to 10, so even the bottom position sends AUTO 1.
`DewHeaterAux.h` notes that AUTO at aggression 0 keeps heating at about 18 W
(seen on hardware by AlpacaBridge). StarMachine's reading of the night's log
(`dew_overcurrent_20261227.txt`, as reported, not read here): every
over-current warning between 05:45 and 05:46 fell in AUTO stretches, AUTO's
lowest level draws more than MANUAL 50%, and MANUAL's scaling (percent x
255 / 100) is right. A separate over-current at 05:33:11 came 4 seconds after
a GoTo started, which may be a power supply the mount and heater share
*(not confirmed)*; it is noted here, not part of the fix. Done when the
bench test passes, the real controller's AUTO scale and draw are written
into item 173's record, and the telemetry rows and the website's readout
show volts, amps, the over-current flag and the reported mode.
*Built 2026-12-29 (the slider, the bench test, the telemetry rows and the
log line); the real controller's AUTO scale and draw are clear-night item
205, and the website's readout comes with 2.23, which carries telemetry to
the web. No app telemetry panel changed, so the live site's deck is
unchanged.*

**Gated on people outside actually using RadukCapture** (not before):

- the decision engine as Autorun's long-term direction;
- outside testers, then the side-by-side comparison (step 8), which the
  owner wants a tester to run;
- signed binaries and an installer (the installer is
  [parked](Plan-Installer-And-Release-PARKED.md));
- Premium hosting (section 6, after 2.23).

Contributor terms are settled: code comes only from the owner and the AI
helpers working for him, and outside people help as testers (the owner,
2026-12-26; section 6, "Premium hosting").

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| 0.7 | — | Owed test debt: 1.10 and 1.11 scenario parity on StarMachine; `focuser_safety`'s race check; the self-test's park wording | the owner's order, 2026-12-26 | P0 | 1.10 and 1.11 merged | — | rig, emu | S |
| 0.8 | FD-1, FD-2 | Capture and recovery proven on the rig: full-sensor throughput, long runs, disk saturation, power loss, crash mid-recording, USB pull; reported in `QUALIFICATION.md` | 146.2, 157 | P0 | — | — | rig | M |
| 0.9 | PL-2, FD-2 | Jolt recovery: a sudden shake that knocks the planet out of the frame is caught at once and searched for nearby, before the slow recovery (the owner's log of 2026-12-27, 02:08:55) | 208.0 (CHASE); the owner, 2026-12-27 | P0 before February 11, 2027 *(proposed)* | — | AZ | bench, emu, sky | S |
| 0.10 | PL-2, FD-2 | The altitude drive slips when its rate is slow and the planet high ([hardware limit 1.7](HARDWARE-LIMITS.md#17-the-altitude-drive-slips-when-slow-and-high)): on 2026-12-27 the lock was clean for 3 hours climbing, then lost every 10 to 17 minutes after Jupiter crossed at 69°, with six runaways and four slips, azimuth steady. Saturn the same evening, 30 to 50° up at a steady 8 to 13"/s, tracked clean, so the zone is a slow altitude rate (under about 5"/s) above about 60°, not the meridian or the descent alone. StarMachine's readings (the drive failing to hold the tube back; near vertical the gears floating in their slack, *inferred*) and the owner's theory (the mount at its limit lifting) are both kept, neither confirmed. **Balance is fixed, not a variable:** middle to back heavy by necessity (the owner, 2026-12-27: "We don't need a balance test; I don't have any other option besides what is setup now. If I move the dew controller forward on the mount then the motor will not have the strength for moving it. So we have to live with it being middle to back heavy"). **The next meridian test**, and only this: at the next meridian crossing on a clear night, a baseline track through 60 to 70° altitude as set up, then a reseat slew, then a GoTo that finishes with a downward approach, with `[LIMITS]` logged and Saturn that night as the good-tracking reference. No guiding change until a second night confirms; full-sensor recording lets CHASE recover meanwhile | the owner, 2026-12-27 ("Add to backlog") | P1 | — | AZ: the altitude drive at its load limit *(not confirmed)* | rig, sky | — |
| 0.11 | PL-2, FD-2 | "Altitude gear settling": detect the 0.10 limit and show it as a state, with a predicted zone, an early warning and a jump detector (thresholds below, *proposed*); in that state hold the run, keep the frame wide, and show "Altitude gear settling". No change to the guiding loop; off by default until proven | the owner, 2026-12-27: "We need to understand the limit. And if we can detect it. 'Altitude gear settling' could be a code that we have" | P1 | 0.10; thresholds confirmed on a second night from `alt_limit_20261227.txt`'s figures | AZ ([hardware limit 1.7](HARDWARE-LIMITS.md#17-the-altitude-drive-slips-when-slow-and-high)) | bench, emu, sky | S |
| 0.12 | PL-2, FD-2 | Lock recovery while the planet stays in the frame: after a lock loss, keep or restore the last good calibration instead of discarding it, and retry a failed calibration by itself rather than sitting in searching. On 2026-12-27 (05:12 to 05:20) two losses in a row discarded the calibration, the next one failed on azimuth lag, the app waited 2 min 20 s with no retry, and the lock came back 8 minutes after the first loss only after the owner jogged by hand; CHASE never ran because Jupiter stayed in the full frame. Linked to 0.11 (the same zone) and 0.9 (which covers the planet leaving the frame) | the owner's night of 2026-12-27, from StarMachine's log | P1 | 0.11 for the zone it runs in | AZ ([hardware limit 1.7](HARDWARE-LIMITS.md#17-the-altitude-drive-slips-when-slow-and-high), [1.5](HARDWARE-LIMITS.md#15-azimuth-lags-its-motor)) | bench, emu, sky | S |
| 0.13 | PL-2, FD-2 | CHASE starts when guiding gives up, not when the planet has left the frame: the moment PLANET LOCK abandons (the centroid too near the edge, or guiding gives up), hand off to CHASE at once to re-centre, unattended. That covers every give-up, including the automatic re-lock's limit ("lost 3 times in 20 minutes"), after which CHASE actually runs and keeps the planet on the sensor; and the "altitude motor fell behind" give-up checks the error's trend first, so it does not fire while the error is shrinking. Linked to 0.11 (the zone where it happens), 0.12 (calibration kept and retried) and 0.9 (a jolt); goes into the next release, after the 2026-12-27 sky-proven build | the owner, 2026-12-27: "Chase should begin before Jupiter leaves the frame. Basically at the point the application gives up trying to track because the centoid is to near the edge is where Chase should step in" | P1 | 208.0 (CHASE) | AZ | emu, sky | S |
| 0.14 | FD-2 | **Bug:** releasing the dew heater's AUTO LEVEL slider always sends AUTO, so pulling it down switches a MANUAL heater into AUTO, which draws more (`HandleDewScroll` in `src/gui/ControlPanel.cpp`; checked on `master`). Fix: the slider only stores its value unless that heater is already in AUTO; verify AUTO's scale direction and draw on the real controller (the protocol is UNVERIFIED, item 173); log the controller's volts, amps, over-current flag and reported state to telemetry and show them on the website (2.23); a test that releasing the AUTO slider on a MANUAL heater sends no AUTO | the owner, 2026-12-27: "When I turned down the settings it turned up the amps" *(built 2026-12-29: AUTO LEVEL sends only to a heater the controller reports in AUTO, `core/DewView.h` `SliderRelease`; supply, over-current, modes and AUTO level to telemetry.db and a `[DEW] state:` log line on each change, `core/DewTelemetry.h`; bench `dew_heater` sections 9 and 10, emulator `dew-slider.scn`, a CI gate. Owed: the real controller's AUTO scale and draw, clear-night item 205; the website readout waits on 2.23)* | P0, next release | — | — | bench, rig | S |
| 1.19 | PL-6, PL-2, PL-3 | Mars readiness: target profile, small-ROI high-rate capture, tracking and autofocus for a disc about 14 arcseconds across | Phase 232; the owner's order, 2026-12-26, started 2026-12-27 *(232.0 built: Mars's face on the object panel and in the emulator; 232.1 built: the frame, exposure and gain for a 14" disc; 232.2: focus, finding and following measured on the bench)* | P0 before February 19, 2027 | 0.2 (`TargetProfile.h`) | AZ, EAF | emu, sky | M |
| 1.19a | PL-3, PL-6 | Auto exposure aims for the frame rate: the shortest exposure the band and the camera's read-out allow, gain filling the frame to 350, then exposure; no clip loop (the owner at the scope, 2026-12-27 3:39 AM: "going for high FPS as a goal") *(234.0 built 2026-12-28: sky checks 198 and 199)* | Phase 234 (after 170.0; 164 waits on item 199) | P0 before February | — | — | bench, sky | S |
| 1.20 | PL-2, PL-3, FD-8 | Tracking and autofocus metrics every clear night: ROI hold time, lock loss, reacquire, focus repeatability and gain | Phase 235; the owner's order, 2026-12-26 *(235.0 built 2026-12-28: TOOLS > NIGHT METRICS and `night_metrics.md` in every REPORT, read from what `telemetry.db` already records; clear-night item 201, indoors)* | P1 | — | — | bench, sky | S |
| 1.21 | PL-1 | Exposure-midpoint timestamps checked against an independent clock | 191 | P1 | 191's hardware, chosen with the owner | — | rig | S |
| 1.22 | FD-7 | One generated status source for every doc that states status | 180 | P2 | — | — | bench | S |
| 1.23 | PL-3 | **The V-curve on the Focus tab** *(built 2026-12-28, phase 239.0; display only)*: the last autofocus run drawn under AUTO FOCUS, by measured position (the count drifts). HFD sweeps fitted y = √(y0² + ((x − x0)/a)²) with x0, y0 and the wing slope, amber when the steps sit off it; planetary steps fitted B + A/(1 + ((z − z0)/w)²) with z0, w and A/B, amber under A/B 0.10; each planetary step the band-mean of its burst (85th–95th, 75th–90th under 80 frames) with that band's spread as the bar and its burst length in seconds; OUT and IN in two colours; clipped steps marked; depth against noise, width at half depth, and amber for anything not one clean dip; the CFZ (±2·λ·N², 550 nm) from the derived 4.06 µm a step until CALIBRATE FOCUS measures one. Checked against every run on StarMachine (`tools/vcurve_check.cpp`: 33 runs with points, Nov 23 to Dec 27) | the owner, 2026-12-28 | P1 | — | — | bench, emu, sky | M |
| 1.24 | PL-3 | **Autofocus logic: the vertex of a flat bottom in poor seeing.** When the seeing flattens the bottom of the curve, take the vertex from the two walls (the trend lines' crossing, or the midpoint of the width at a set depth), not the lowest step, which the seeing moves about. No change until a sky night shows the difference | the owner, 2026-12-28 (from the V-curve) | P1 *(proposed)* | 1.23 | — | bench, sky | S |
| 1.25 | PL-3 | **Autofocus logic: each step scored by its trimmed band-mean.** The mean of the frames between the 85th and 95th percentile of the step's burst (default), 75th–90th for short bursts or poor seeing, the band chosen from the seeing figure; frames far above the median (a glitch) set aside first. Today a step is one percentile of its frames. The V-curve draws this already (1.23) | the owner, 2026-12-28 | P1 *(proposed)* | 1.23; 1.2 for the seeing figure | — | bench, sky | S |
| 1.26 | PL-3 | **Autofocus logic: a flux-normalized metric.** The edge score as the Laplacian's energy over the mean brightness squared, mean((∇²I)²) / mean(I)², so a change of transparency or exposure during a run does not tilt the curve | the owner, 2026-12-28 | P1 *(proposed)* | — | — | bench, sky | S |
| 1.27 | PL-3 | **Autofocus logic: each step's burst set in seconds, not frames.** A step's burst lasts a set time (say 1 s), so it spans the same stretch of seeing at any frame rate; the frames it holds follow from the rate. Today it is a count of frames (`AutofocusFineFrames`), which is 0.1 s at 200 fps and 2 s at 10 fps | the owner, 2026-12-28 | P1 *(proposed)* | — | — | bench, sky | S |
| 1.28 | PL-3, FD-8 | **Telemetry: record what the V-curve needs.** Per step, for every kind of run: the position as reported, the way it came (IN or OUT), every frame's score or at least the burst's percentiles, its band-mean and spread, its length in seconds and frames, its peak and clipped fraction, the exposure and gain, the ROI, and the focuser and air temperature and the altitude (NULL when not known, never 0). Per run: the start's reading as a row of its own, each restart, and any exposure or gain change with why. Into telemetry.db's `focus_point` and `focus_sweep` (new columns, not a second schema), written with a busy timeout and a bounded retry as the store does now. Today the coarse pass keeps one score a visit and no spread, and the history keeps no frames | the owner, 2026-12-28 | P1 *(proposed)* | 1.23 | — | bench, sky | S |
| 1.29 | PL-3 | **Autofocus logic, from the owner's reference designs of 2026-12-28:** the planet's box found from the burst's median and locked for the whole run; frames with too many clipped pixels set aside and counted per step; if a step clips, gain lowered first and then exposure, and the run started again so every step shares one exposure; the Lorentzian started from a grid over (z0, w) with B and A solved exactly, and its result used only with R² and z0 inside the steps; a start position predicted from temperature and altitude (FocusTempModel's line with an altitude term) | the owner, 2026-12-28 | P2 *(proposed)* | 1.25 and 1.28 | — | bench, sky | M |
| 1.30 | OS-4, PO-27 | **The weather window on the Telemetry deck** *(built 2026-12-29, phase 240.0, on the owner's "phase 240", with the plan's picks; clear-night item 206, indoors)*: a sixth panel, 6 WEATHER, holding what the focus and temperature ribbons do not (the verdict and score, dew risk with the margin, 7Timer's seeing, the source and age, why there is no reading) and REFRESH (a button in its title row and `R`); shown alone (`6`, or `Shift+W`) it carries the whole reading. The bottom left holds histogram, sharpness and weather three across. The live page draws the same panel from the deck's feed with no REFRESH and no coordinates (no latitude, longitude, elevation or station pressure; a failed fetch's reason never carries its URL). Plan in [`Phase240-Plan-Weather-On-The-Deck.md`](Phase240-Plan-Weather-On-The-Deck.md), with six open decisions (D1 to D6), among them retiring the separate weather window | the owner, 2026-12-29: "plan a phase to add the Weather Window to the Telemetry deck" | P2 *(proposed)* | 1.12 (built) | — | bench, emu, rig | M |
| 1.31 | PL-3, FD-8 | **The emulator trained on real SERs, focus first, Jupiter first** *(planned 2026-12-29, phase 243; not queued)*: each SER is a labelled example of what Jupiter looks like at one focus condition, so the emulator learns the real focus response (fully out of focus to the sharpest the rig has captured) and renders a "perfect focus" Jupiter blurred the way the optics showed it as the emulated focuser moves. Training SERs recorded out of focus, in to focus, then AUTO FOCUS (TOOLS > FOCUS TRAINING RUN on the hardware build) teach the emulator and the rig model (1.1a) together. A SER TRAINING button on the emulator build's rail (and in TOOLS) lists every SER trained on; the focus condition (PERFECT, SOFT, OUT, DONUT, a training run) is picked on the main screen. Seeing perfect first; night types from telemetry.db in a later stage. Plan in [`Phase243-Plan-SER-Trained-Emulator.md`](Phase243-Plan-SER-Trained-Emulator.md), with eight open decisions (D1 to D8) | the owner, 2026-12-29: "Plan a phase to improve the Emulator with real SER files. Start with Jupiter", and his answers the same day | P2 *(proposed)* | 1.23 (the V-curve fit) | EAF | bench, emu, sky | M |

---

## 4. Phase 0: now

Close release 3.4's last acceptance item and resolve what is in flight. The
code is written; nearly everything here is a check.

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| 0.1 | OS-7 | One checklist before REC: the sky check | 220.0 (#468, merged), clear-night item 181 | P1 | — | — | sky | — |
| 0.2 | PL-6 | The target's profile on the object panel: the sky check | 221.0 (#469, merged), clear-night item 182 | P1 | — | — | sky | — |
| 0.3 | PL-2 | The planet kept on the crop: the owed sky checks | items 145, 146 (CHASE), 166 to 170 (218.0), 174 (208.2), 175 (219.0), 176 (219.1), 178 (219.3) | P0 | — | AZ | sky | — |
| 0.4 | FD-2 | Device faults recovered: the owed checks | items 172 (199.3, startup watchdog and alignment), 177 (219.2, mount reopen), 183 (222.0, the EAF over Bluetooth with its cable out), 104 (writers survive close and crash, indoors) | P0 | — | EAF | rig, sky | — |
| 0.5 | FD-3 | The Sun guard on the sky | items 99 to 101 (#354) | P0 | — | — | sky | — |
| 0.6 | FD-1 | Release 3.4's last acceptance: one unattended sky run | 156 (SKY RUN), [Release-3.4-Readiness](Release-3.4-Readiness.md) | P0 | 0.3, 0.4 | — | sky | — |

**Why this order.** 220.0 and 221.0 merged on 2026-12-24, so what is left
of them is their sky checks. All the sky checks go on one night with one
build (the owner's rule of 2026-12-13); 0.6 goes last on that night because an unattended run depends on lock, recovery
and the Sun guard behaving.

### Acceptance criteria

- **OS-7 (0.1).** Merged as #468 with `rec_checklist` on the bench. The
  `rec-check` scenario passes on StarMachine; clear-night item 181 is filed:
  a hand-pressed run with a soft focus or a clipped peak shows the right line
  as CHECK or FIX, and RECORD is never blocked.
- **PL-6 (0.2).** Merged as #469 with `target_profile` on the bench and the
  `target-profile` scenario run on StarMachine. Clear-night item 182 is filed with Jupiter up: the Red Spot's next transit
  on the panel agrees with an outside prediction to within 10 minutes
  *(proposed tolerance)*.
- **PL-2 (0.3).** Each listed clear-night item filed through REPORT as
  passed, or as failed with its evidence. The PRD's PL-2 is met on the sky
  when PLANET LOCK holds a planet on the crop through a meridian crossing
  and CHASE recovers one that left the frame, both on the same night.
- **FD-2 (0.4).** Items 172 and 177 filed: a start with the mount connected
  gives no false watchdog stop and keeps the alignment; the mount's USB
  adapter pulled and put back is found again within a minute with moves
  locked until STOP. Item 183 filed: with the EAF's cable out, focus moves
  carry on over Bluetooth. Item 104 filed indoors.
- **FD-3 (0.5).** Items 99 to 101 filed: a satellite pass that would cross
  the Sun is refused, a solar session ends when asked, and a pulled mount
  cable locks moves.
- **FD-1 (0.6).** One SKY RUN under a clear sky completes unattended, parks
  itself, and hands its bundle to Claude Code on StarMachine; its drop ledger
  shows no unexplained frame. That closes release 3.4's acceptance as
  [Release-3.4-Readiness](Release-3.4-Readiness.md) defines it.

**Indoors while it is cloudy:** the `rec-check` scenario, item 104 and item
109 (phase 1's 1.4) need no sky.

---

## 5. Phase 1: planetary excellence (release 3.5)

Release 3.5's acceptance, from the roadmap: autofocus repeatable across
sessions, and the seeing figure checked against the eye (clear-night items
1, 37, 55, 57 and 58). Beside it, behaviour-neutral architecture work that
helps 3.5 rather than competing with it (architecture plan, section 8).

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| 1.1 | PL-3 | Autofocus repeatable across sessions, with an error bar | 161.3 (item 59, CALIBRATE FOCUS), item 78 (focuser slack), item 82 (REFINE), 198.5 (item 108), then 161.4b, 161.5a, 161.6; the confidence steps (section 3) are phase 233, started 2026-12-27 *(233.0 built: the button never says good without a worse probe behind it; one retry at two zones; confidence on screen and in telemetry; the sweep's accept, retry or restore rules written; 233.1 built: the sweep's same-sky check decides by them)* | P0 | item 59 before 161.4b | EAF | sky, then bench | M |
| 1.1a | PL-3 | The rig model (TOOLS > RIG MODEL, 205.0) learns from the AUTO FOCUS button's verdicts *(the data is logged from 2026-12-27)*: each press writes a `focus_decision` row of kind `nudge` with its verdict (good, improved, unsteady, refused, undone, failed), its inputs (score and look-to-look drift, the change a probe must show, tube minus air, altitude, live stack, planet lock, the planet's distance from the edge, the focus readout) and the knob's measured slack; the hand move after it is the existing followup. The model uses them to (a) calibrate the 14% a zone of defocus is assumed to cost, (b) learn when "good" was wrong (a hand correction after it), (c) carry the measured slack into `FocuserOvershootSteps`, and (d) say which "what may mislead you" finding (live stack, planet lock off, the edge, the readout, tube currents, a focuser number on another scale) misled the owner, and recommend the change itself | the owner, 2026-12-27 02:56 and 02:58 | P1 | 1.1 | EAF | bench, sky | M |
| 1.2 | PL-5 | Seeing in arcseconds checked against the eye | items 1, 37, 55, 57, 58; 188 | P0 | — | UC | sky | — |
| 1.3 | PL-3 | Focus kept through the night | 158; phase 233.2 (2026-12-28) *(built: focus never moves during a recording; the keeper judges drift by the bursts' noise rule)* | P0 | 1.1 | EAF | bench, sky | M |
| 1.4 | PL-8 | Gate G1: RadukCapture's stack scored against AutoStakkert | 183.3's harness, item 109 (indoors) | P1 | — | — | rig | — |
| 1.4a | PL-8 | Turbulent SERs sent to AutoStakkert: the app stacks steady recordings itself; a recording whose logged seeing (188.1b's median `seeing_arcsec` in the run's observation record) is past a cutoff shows "Turbulent SER detected, recommend processing with AutoStakkert" and is refused by QUICK STACK. The refusal is written to that recording's `run` row, the night history lists every recording still owed to AutoStakkert, and a recording's flag clears when AutoStakkert's output for it appears. The cutoff is set from item 109's scores (Gate G1), at the seeing where RadukCapture's stack starts losing to AutoStakkert, not guessed. This narrows G1 to steady recordings: multi-point work on bad nights stays with AutoStakkert | the owner, 2026-12-27 22:21 and 22:22 ("Add it to the backlog") | P1 *(proposed)* | 1.4 | — | bench, rig | S |
| 1.5 | PL-13 | The Red Spot's next event, always on screen *(built 2026-12-26: the next transit by 225.0, each pass's other moments by 215.0; sky check item 187)* | 215.0 | P2, season-bound | 0.2 (reuses `TargetProfile.h`) | — | bench, emu | S |
| 1.6 | FD-6 | Every cache's age shown; offline proven | 151.1 | P0 | — | — | bench, emu | S |
| 1.7 | NE-10 | Element sets current through OMM: the live check | 136's owed live CelesTrak fetch | P0 | — | — | rig | — |
| 1.8 | A0.1 to A0.3 | The capture engine's contract written and gated | Architecture stage 0 | P0 | — | — | bench | S each |
| 1.9 | A0.4 | The layer check as a CI ratchet *(built 2026-12-25 as 229.0; AD-7 decided 2026-12-26)* | Architecture stage 0 | P1 | AD-7 | — | bench | S |
| 1.10 | A1.1 | `AppShell`: `RunApp`'s locals as members, same order | Architecture stage 1 | P0 for phase 2 | AD-1 | — | bench, emu | M |
| 1.11 | A1.2 onward | The first feature blocks out of `RunApp`: share view, WebSocket wiring, preview streamer, object panel | Architecture stage 1 | P0 for phase 2 | 1.10 | — | emu | S each |
| 1.12 | OS-4 | The panel's tabs and the other windows under the layout contract *(built: the tabs 2026-12-28 as 238.0, classified, one home each, repeats dropped, `tabs.scn`; the other windows 2026-12-29 as 238.1, `windows.scn`)* | 207.1 | P1 | — | — | emu | M |
| 1.13 | B5 | Dash renamed Browser, for Browser mode | B5 (written 2026-12-25; the Playwright run is owed on StarMachine) | P1 *(proposed)* | — | — | bench, emu | S |
| 1.14 | NE-5 | Flights overhead, continued *(built 2026-12-26: 204.1 to 204.4, the map and look angles by 213.0; the optional auto-recording not built; sky checks items 188 to 191)* | 204.1 to 204.4 | P1 | 204.0 (merged) | — | bench, emu | M |
| 1.14a | — | The AI panel pulses red while it waits for the model's answer, and Send reads "Thinking..." | the owner's REPORT 2026-12-25 19:43 | P1 | 1.14 | — | bench, emu | S |
| 1.14b | — | The USB panel names what is plugged in: one line per device (a combined keyboard and mouse receiver, the mouse named), the PC's built-in Bluetooth not shown as plugged in, and no "Stand-ins only" over a real scan in the emulator | the owner's REPORT 2026-12-25 19:40 | P1 | 1.14a | — | bench, emu | S |
| 1.14c | — | The sky map's NEXT LAUNCH box and the observing-site box moved off the sky disc, so the disc, its compass labels and altitude rings are never covered (1080p, 4K, night vision) | the owner, 2026-12-25 | P1 | 1.14b | — | emu | S |
| 1.14d | — | The README and every wiki page brought up to date with `master`, then the wiki published (no site coordinates in any screenshot) | the owner, 2026-12-25 | P1 | 1.14c | — | bench | M |
| 1.14e | NE-5 | The flight log names each aircraft: callsign, type, category (rotorcraft or fixed wing), and bearing and elevation against the line of sight, not only the count | 204.3; the owner, 2026-12-27 | P1 | 1.14 | — | bench, sky | S |
| 1.15 | PL-10 | Lunar explorer: tonight's suggestion and the journal; the sky map and the Moon map tied together | 162f, 162g | P1 | — | — | emu, sky | M |
| 1.16 | A1.t | Frame taps replace the sink lambda | Architecture stage 1 | P1 | A0.3, AD-1 | — | rig | S |
| 1.17 | A1.k | The tick list replaces the render-loop lambda | Architecture stage 1 | P1 | 1.10, AD-1 | — | emu | S |
| 1.18 | A1.2 onward | The remaining feature blocks out of `RunApp` | Architecture stage 1 | P1 | 1.10, AD-1 | — | emu | L |

**Why this order.** 1.1 to 1.3 are the release's acceptance and need the
sky, so they lead whenever a night is clear. 1.4 needs only StarMachine and
AutoStakkert, and its result decides when multi-point stacking (183.4)
starts. 1.5 is small and season-bound: Jupiter's opposition is about
2027-02-10, and #469 already computes the next transit, so 215.0 can reuse
it rather than repeat it *(inferred)*. 1.6 and 1.7 are cheap P0 items. Stage
0 (1.8, 1.9) is docs and tests and blocks nothing. Stage 1's first steps
(1.10 and 1.11) rank above the remaining features because phase 2 cannot start
without them, but they wait on the owner's answer to AD-1.

**The owner's order, 2026-12-25.** "Yes, lets fix the architecture before we
make any other changes": items 1.9 to 1.12, then 1.14, next in that order,
then four items the owner raised that day, 1.14a to 1.14d ("I want the new
work included in the backlog and to start after number 5"). AD-1's answer
is (a), 1.10 (`AppShell`) next, this plan's own pick (the owner,
2026-12-25: "AD-1 is fine"). Sky items 1.1 to
1.4 still lead on a clear night. The February 2027 order of 2026-12-26 (section 3) now leads
both until the oppositions.

### Acceptance criteria

- **PL-3 (1.1).** Clear-night item 59 gives the focuser's microns per step,
  slack and repeatability on the sky; items 78, 82 and 108 filed. Then, on
  three nights *(proposed count)*, autofocus on the same planet lands within
  its own stated 95% error bar of the previous night's position, corrected
  by the temperature model. 161.4b, 161.5a and 161.6 each pass their bench
  tests (`af_monte_carlo` among them) before the second of those nights.
- **PL-5 (1.2).** Items 1, 37, 55, 57 and 58 filed. On at least three
  nights *(proposed)*, the owner's eye rating of the seeing and the app's
  arcsecond figure rank the same nights in the same order, with the
  comparison written into `PHASE-STATUS.md` row 188.
- **PL-3, through the night (1.3).** 158's plan's bench tests pass; on the
  sky, a refocus triggered by measured drift during a run of two hours or
  more ends within the error bar of a fresh autofocus run straight after it.
- **PL-8 (1.4).** Item 109 run on StarMachine: `--tool stack_harness
  --samples` on the fixed test set, with its score against AutoStakkert on
  the same recordings written to `QUALIFICATION.md`. Gate G1 is then stated
  as met or not met, and 183.4's start follows the plan's rule.
- **PL-8, turbulent recordings (1.4a).** The cutoff in arcseconds is
  written to `QUALIFICATION.md` beside G1's result, taken from item 109's
  scores: the seeing past which QUICK STACK loses visibly to AutoStakkert
  (183.3's rule). A bench test feeds recordings either side of the cutoff:
  the steady one stacks, the turbulent one is refused with the message
  "Turbulent SER detected, recommend processing with AutoStakkert", its
  `run` row records the refusal, and it appears in the night history's list
  of recordings owed to AutoStakkert. When AutoStakkert's output for that
  recording is present, the flag clears and the list drops it. A recording
  with no seeing figure is not refused, and says why *(proposed)*.
- **PL-13 (1.5).** With Jupiter the target, the main view always shows the
  Red Spot's next transit the site can see, from the same calculation as the
  object panel (one source, checked by a bench test that both read it); the
  line says when its longitude is more than 60 days old.
- **FD-6 (1.6).** Every screen that shows fetched data shows its age; with
  `Offline=1`, the emulator scenario runs a whole night plan with no fetch
  error shown anywhere and no feature refusing to start.
- **NE-10 (1.7).** One live CelesTrak OMM fetch on StarMachine parses into
  the satellite list with a six-digit catalog number present, and a pass
  predicted from it matches CelesTrak's own pass time to within 30 seconds
  *(proposed)*.
- **A0.1 to A0.3 (1.8).** As the architecture plan's stage-0 table: stale
  figures refreshed and `wiki_check.py --check` green; the schema checklist
  beside `Telemetry.h`; a bench test that runs the frame sink's consumers on
  full-sensor RAW16 and RAW8 frames and records the worst time, and
  `RetroRing::Commit` retired or its copy moved outside the lock.
- **A0.4 (1.9).** `tools/layer_check.py` runs in CI with a self-test and
  fails a new upward include, while today's includes pass.
- **A1.1 (1.10).** Scenario parity on StarMachine (`tests\run-scenarios.ps1`
  before and after, same results); a headless construct-and-destroy test of
  the shell on the emulators.
- **A1.2 onward (1.11 and 1.18).** One block per pull request; scenario parity
  for that feature's scenarios; the move check shows no change beyond `s.`;
  `RunApp`'s line count recorded in `PHASE-STATUS.md` at each step.
- **OS-4 (1.12).** Every control and readout on the CAMERA, FOCUS, MOUNT and
  OUTPUT tabs and in the other windows classified, given one home, repeats
  dropped, and each covered by `view-roi.scn` or its own scenario.
- **B5 (1.13).** The user-facing name is Browser everywhere: the app's
  labels and messages, the served page's title, `docs/TESTING.md`,
  `tests/web`, the README, the Help and the wiki; the Playwright suite
  passes under the new name. Code identifiers may follow later.
  *As written (2026-12-25):* the rail button reads `BRWSR`, the UI spec's
  short form, because `BROWSER` fails `toolbar_layout`'s fit check (64 px
  needed, 60 px of button); prose says "Browser mode", so it is not read as
  any web browser; the page's title is "RadukCapture Browser"; the Help's
  section is "Browser mode (remote monitoring)". No setting or saved key had
  the old name (`DashboardAppWindow` and `WsToken` are unchanged), and
  `RADUK_DASH` still works for the Playwright specs beside `RADUK_BROWSER`.
- **NE-5 (1.14).** As 204's plan: each aircraft's altitude and azimuth from
  the site (204.1), on the map and labelled on the field (204.2), tagged in
  the recording's record (204.3), and a warning before a predicted crossing
  (204.4), each with its bench test; one real aircraft seen and named
  (clear-night item 137 or its successor).
- **PL-10 (1.15).** As 162's plan for 162f and 162g, with the suggestion's
  target lit tonight and inside the rig's altitude limits.
- **A1.t (1.16).** Its own pull request, nothing else in it; A0.3's budget
  test passes; 146.4's throughput test and the drop ledger at full sensor on
  the real camera show no unexplained drop, before merge.
- **A1.k (1.17).** Scenario parity; the loop pulse unchanged within noise.
- **The SER-trained emulator (1.31)** *(proposed)*: as phase 243's plan: the round-trip test (`tests/ser_trainer.cpp`, a synthetic training SER's known focus curve trained back inside the stated tolerances) and the consistency test (`tests/emu_synth.cpp`) pass; the `ser-training` scenario gates; the owner records one FOCUS TRAINING RUN on Jupiter, trains on it and two earlier SERs, compares TRAINED Jupiter at PERFECT with the sharpest SER in PLAY, and compares the emulator's AUTO FOCUS from OUT with the training run's; the rig model shows where AUTO FOCUS landed against each training run's best; the hardware build shows no SER TRAINING button or FOCUS picker.

**Release 3.5's exit.** 1.1 to 1.3 accepted; the clear-night items of the
release's acceptance filed as passed; the regression run the milestone rule
asks for, or the owner's word to skip it, as he did for 3.4.

---

## 6. Phase 2: Public Observatory 1

The PRD's milestone: PO-1 to PO-3, PO-6, PO-7, PO-10, PO-12, PO-14 and
PO-17, "a public night run honestly, from the wall and phones". Nothing
here is gated by hardware. Section 11.5 of the PRD names what would ruin
it: an error on the wall, a frame lost to the audience, and an image that
is not live. The order below builds the protections for those three first.

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| 2.1 | PO-2, PO-3 | The presented-image bus, with provenance in the type; the share view moves onto it | `A2.1` | P0 | 1.10 and 1.11 (share view block) | — | bench, rig | M |
| 2.2 | PO-6 (feed), PO-12 (feed) | The night-state snapshot; `APEXTelemetry` serializes it | `A2.2` | P0 | 1.10 | — | bench, emu | M |
| 2.3 | PO-1, PO-14 | Audience wall windows by role; the audience `IUiSink`; the caption table; the clouds and fault fallback | `A2.3`, 104, 42 | P0 | 2.1, 2.2, AD-4 | — | emu | M |
| 2.4 | FD-10 | One command table; the tokenless list derived from it | `A1.c` | P0 for PO | 1.10, AD-3 | — | bench | S |
| 2.5 | OS-10, PO-10 | Roles in the command table; the presenter strip | `A2.4`, RC6 | P0 | 2.4 | — | bench, emu | M |
| 2.6 | PO-12 | The motion warning, set before every slew | `A2.5` | P0 | 2.2, 2.5 | AZ | emu, rig | S |
| 2.7 | PO-6 | Explanations at child, beginner and enthusiast level | RC10, 92, 214 | P0 | 2.2 | — | bench, emu | M |
| 2.8 | NF-3 | Fuzzing the server's framing | 154.1 | P0 for 2.9 | — | — | bench | M |
| 2.9 | PO-7, PO-17 | The guest listener: read-only page on the LAN, joined by QR code, no command path, nothing about guests kept | `A2.6` | P0 | 2.1, 2.2, 2.8, AD-2, AD-3, AD-6 | — | bench, rig | M |
| 2.10 | — | Public Observatory 1 rehearsal: a public night in the emulator, then under the sky | PRD 11.6 | P0 | 2.1 to 2.9 | — | emu, sky | — |
| 2.11 | PO-4 | The live image's evolution for an audience: frames, best kept, stack improving | 183.0 | P1 | 2.1 | — | emu | S |
| 2.12 | PO-5 | Labels on the live image: moons, Red Spot, shadows, lunar names, satellites | 137, 162d | P1 | 2.1, 2.2 | — | emu, sky | M |
| 2.13 | PO-8 | A public image every 10 to 30 s, decoupled from acquisition | RC7 | P1 | 2.1, 2.9 | — | bench | S |
| 2.14 | PO-11 | Tour mode: the order, and per stop announce, map, slew, explain, live, save | RC9, 163, 213, 182 | P1 | 2.5, 2.6, 2.7 | AZ | emu, sky | M |
| 2.15 | PO-15 | End-of-night report | 124, 143, 171 | P1 | 2.2 | — | emu | S |
| 2.16 | PO-16 | Daytime solar sessions for the public: the wall states the filter is fitted first | 184 | P0 when solar is offered | 2.3 | — | emu | S |
| 2.17 | PL-9 | Raw frame, live stack and final image side by side | RC3 | P2 | 2.1 | — | emu | S |
| 2.18 | PO-13 | Visitor questions routed to the presenter; assistant drafts only after approval | RC11 | P2 | 2.5, 2.9 | — | bench, emu | M |
| 2.19 | PO-19, PO-24 | **Design the site `radukcapture.com`**: the owner's landing page, with software details, the gallery and the live view as sub pages ([`LIVE-VIEW-SPEC.md`](LIVE-VIEW-SPEC.md) 7.5, LV-14, LV-15). A design item; building it is the spec's phase LV5 | **Candidate**; the owner, 2026-12-26: "add this to the Backlog as something that we need to design" | P1 *(proposed)* | — | — | written | S |
| 2.24 | PO-27, LV-10 | **Live streaming setup in PREFS** *(built 2026-12-28, phase 236.0)*: a LIVE STREAMING section in PREFS, off on a fresh install; the relay and site addresses typed there, so anyone can point it at their own site and relay (radukcapture.com and the Cloud Run relay are no longer wired in); the token pasted once like an OBS stream key and kept only in Windows Credential Manager; settings in a gitignored `live_streaming.ini`; SAVE and TEST CONNECTION (the relay's new `/check`, which publishes nothing); the relay's allowed site origins and the site's relay address from gitignored `relay.env`/`site.env`. SHARE stays off at every start; the site line is a place name and Bortle class only, and the deck feed leaves out altitude, azimuth and the sky track | the owner, 2026-12-28 | P1 | 2.19 | — | bench, emu, rig | M |
| 2.25 | PO-24, PX6 | **Signed-in comments on gallery pictures, and being found** *(planned 2026-12-29, phase 244; proposed, normal order, no date gate)*: text-only comments on `/gallery` pictures by visitors signed in with Google (Firebase Auth), kept in Firestore (us-west1) under security rules: anyone reads approved comments, only signed-in users write, every comment starts waiting, length and rate limits in the rules; the owner approves from `/admin`, reached from a **Comments (n waiting)** link on the site; no load balancer, no upload bucket, no Cloud Run; a `/privacy` note; the CSP opened only for Auth and Firestore. With it, a page per picture with link-preview tags, a sitemap, and links from AstroBin and YouTube. Expected cost $0 ([`Phase244-Plan-Gallery-Comments.md`](Phase244-Plan-Gallery-Comments.md)) | **Proposed**; the owner, 2026-12-29: "I want to bring more visitors and allow more engagement on my website", then "Plan the simpler design" | P2 *(proposed)* | PX6 amended (C-1) | — | bench, site | M |

**Why this order.** 2.1 and 2.2 are the two seams every audience surface
reads, so they come first. The wall (2.3) follows, with its fallback built
in, because a wall that can show an error must never ship. The command
table and roles (2.4, 2.5) come before any guest code, so the guest listener
is built against a table where a guest has no command to send. The guest
listener (2.9) is last of the P0s because it is the only new way in from the
network and waits on the fuzzing (2.8). The P1 and P2 items after the
rehearsal improve a public night; they do not make it honest.

### Acceptance criteria

- **PO-2, PO-3 (2.1).** A bench test that no `PresentedImage` can be
  constructed without a provenance; 146.4's throughput test with the share
  view open shows no unexplained drop and the GUI pass time within budget
  against the same test closed (budget set from a StarMachine measurement
  first, *proposed* under 2 ms at 1080p); with the Public Observatory off,
  nothing is published.
- **Snapshot (2.2).** Dash's Playwright specs pass unchanged; a bench test
  covers every `NightState` field the wall, strip and guests read.
- **PO-1, PO-14 (2.3).** A wall opens on a chosen screen with no chrome and
  is placed again after a restart (`workspace_state` extended to the wall
  role). The fault-injection scenario opens a wall and injects each fault in
  phase 157's table; the wall's text is checked against the caption table,
  and no fault's message text ever reaches it. With no fresh image for 5 s
  *(proposed)*, the wall shows the last good image labelled CAPTURED with
  its time.
- **FD-10 (2.4).** `ws_protocol`, `ws_server_loopback` and the Dash specs
  pass; the tokenless list is derived from the table (a bench test fails if
  they could disagree); `wiki_check.py` reads the remote command list from
  the table.
- **OS-10, PO-10 (2.5).** A bench test that no Presenter-role command can
  reach a handler with `movesHardware` set; every presenter action in PO-10
  (next stop, hold, level, still, map, answer, blank) is reachable from the
  strip without leaving Operator Studio, in an emulator scenario.
- **PO-12 (2.6).** A scenario: the motion warning appears on the wall and
  the strip before every slew, by at least the lead time (*proposed* 3 s for
  a tour slew), and says the mount is moving until it stops.
- **PO-6 (2.7).** Every object with facts in the object panel has text at
  all three levels (a bench test fails on a missing level); the wall and a
  guest show the level chosen for each.
- **NF-3 (2.8).** Fuzz targets for the WebSocket framing and the request
  parser run in CI with no crash, hang or sanitizer report over their set
  time.
- **PO-7, PO-17 (2.9).** The listener binds only while the Public
  Observatory is on, on its own port, LAN only; a test shows it answers
  `GET` for its compiled-in files only and has no command path; it is in
  2.8's fuzzing from its first commit; nothing about a guest is written
  anywhere but counts; the owner's phone joins from the QR code on the wall
  and sees the wall's image and explanation.
- **Rehearsal (2.10), the milestone's exit, from PRD 11.6.** Across a full
  public night (first in the emulator with two walls and a phone attached,
  then once under the sky): no frame the drop ledger attributes to an
  audience surface; the operator runs the night without leaving Operator
  Studio; fault injection puts no error text on the wall or a guest viewer;
  every wall image carries a provenance label (checked by a scenario).
- **PO-4 (2.11).** The wall shows the live stack's frame count and "best
  frames kept", updating as the stack grows, labelled LIVE STACK (n).
- **PO-5 (2.12).** On Jupiter, the moons and the Red Spot are labelled where
  they are on the live image; on the sky, labels sit within 10 pixels of the
  feature at the wall's scale *(proposed)*.
- **PO-8 (2.13).** The guest image refreshes at its set interval with the
  capture running at full rate and no added drop; its JPEG is encoded off
  the GUI thread.
- **PO-11 (2.14).** A tour of three stops runs in the emulator: each stop
  announces, shows the map, waits for the operator's slew confirmation,
  explains, goes live and offers a save, in that order.
- **PO-15 (2.15).** At the end of a night the operator gets one report:
  targets, best images, frame counts, quality, weather and events, built
  from records that already exist.
- **PO-16 (2.16).** With a solar session confirmed, the wall shows a filter
  statement before any solar image; without one, no solar target is offered
  on the strip.
- **PL-9 (2.17).** The three images are shown together, each labelled by
  provenance, at no added capture cost (2.1's test).
- **PO-13 (2.18).** A guest's question is size-capped and rate-limited,
  lands only in the strip's queue, and an assistant draft appears on the
  wall only after the presenter approves it (bench test on the route).
- **Site design (2.19).** A written design the owner approves: the page map
  (`radukcapture.com`, `/live`, `/gallery`, `/software`, and the
  `live.radukcapture.com` redirect; paths, as the owner decided 2026-12-26),
  what each page holds, where it is hosted (LV-14), where past nights come
  from (LV-15), and the live view's privacy rule applied to every page (no
  site coordinates, no image metadata). It decides nothing about the app;
  the remote viewer's requirements stay in the PRD (PO-19 to PO-27).
  Starting point: a placeholder landing page is live at `radukcapture.com`
  (Firebase Hosting, site ID `radukcapture`, deployed from Cloud Shell on
  2026-12-26). Its source is committed to this repository as 2.19's first
  step, as the owner agreed, so the site has one source from then on. The
  site stays on Firebase Hosting however the imaging and hosting roles fall
  (live view spec 4.7); no home machine serves it.

- **Gallery comments (2.25)** *(proposed)*: as phase 244's plan: the
  rules tests (`cloud/comments/test/rules.test.js`, Firestore emulator), the
  Playwright spec with zero CSP violations and no email in the page,
  `tools/site_check.py` and the page generator's self-test pass in CI; on
  radukcapture.com the owner comments from a second Google account, approves
  it from `/admin` reached from the header link, sees it signed out, and
  deletes it with **Delete my comments and sign-in**; `/live` still streams;
  a signed-out gallery visit sets no cookie or storage; the first month's
  bill shows Firestore and Auth at $0.

### Web telemetry views (Candidate, after the current architecture work)

The owner, 2026-12-26 12:31 PM (relayed from the main channel): "For future
phases let's add additional telemetry views to be available on the web. We
will have to be careful to not negatively impact imaging or my home network
so let me know what the risks are", and at 12:33 PM, after seeing the risks,
"Add to the backlog". Proposed, not queued: it waits on backlog items 1.10
and 1.11, so the web code lands in its own files rather than in `RunApp`.

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| 2.23 | Candidate | **Telemetry views on the web**: StarMachine pushes small summarized telemetry to Elminster, which hosts the web views and the history queries; LAN only, and remote viewing only through the live view's relay ([`LIVE-VIEW-SPEC.md`](LIVE-VIEW-SPEC.md)) | **Candidate**; the owner, 2026-12-26 | P2 *(proposed)* | 1.10 and 1.11; the live view's publish token (PO-27) | — | bench, emu, rig | M |

**The design, as the main channel set it out with the owner:**

- **StarMachine publishes, Elminster serves.** StarMachine pushes small,
  summarized telemetry updates to Elminster on the LAN. Elminster hosts the
  web views and answers history queries, so no browser ever talks to
  StarMachine for them.
- **Live views read memory, not the database.** The live numbers come from
  an in-memory buffer. Nothing queries `telemetry.db` while a recording
  runs, because a 4K capture already outran the S: cache on 2026-12-20.
- **History reads never block the writer.** History comes from a read-only
  WAL connection or from a copy of the database, never from a connection
  that can take the writer's lock.
- **Its own part of the split.** The web code sits in its own files from
  the 1.10 and 1.11 split, so it can be throttled or switched off without
  touching capture.
- **Summarized and rate-capped.** Telemetry goes out summarized, at a capped
  rate. The preview image is a separate stream and opt-in.
- **LAN only, the live view's way.** It binds to the LAN only and
  authenticates with a publish token kept like the live view's (PO-27). No
  port forwarding. Any viewing from outside goes through the planned relay.
- **No site coordinates**, ever, on any view, the live view's rule (its
  section 8).
- **An imaging-mode switch** pauses non-essential web traffic while
  recording.
- **Two roles, imaging and hosting and processing** (the owner,
  2026-12-26, relayed from the main channel: "Concept is imaging machine.
  Hosting/peocessing machine. A single machine can play one or both roles.
  This will help so later we can build a Linux imaging machine that uses
  RadukCapture native", after "Today we push with the two machine setup
  because im the only user. I want preferences set so that we can
  eventually change things"). Any machine can hold either role or both. A
  ROLES setting in PREFS picks this machine's roles and names the machine
  holding the other, so no host is hard-coded. Built for StarMachine
  imaging and Elminster hosting first. One machine holding both keeps the
  isolation another way: the hosting runs as a separate process at lower
  priority, capture and `telemetry.db` sit on different drives, and the
  imaging-mode switch stays. The nearer next step, after the two-machine
  build, is one more capable Windows PC replacing StarMachine and holding
  both roles (the owner: "It's more likely I'll have a more robust windows
  PC replace Star machine that can handle all roles"). A mini computer and
  a native Linux imaging machine are years out; the Linux one depends on Windows code
  staying behind the layer boundaries (1.9, and the 1.10 and 1.11 split)
  and would amend the PRD's NF-7. The live view spec's section 4.7 has the
  detail.

**The risks it answers** *(the main channel's, as relayed)*: capture
frames lost to database or disk contention (the in-memory buffer and the
read-only history path); the home network loaded during gaming, video and
work calls (summaries, rate caps, the preview opt-in, the imaging-mode
switch); a new way in from the network (LAN only, the token, no port
forwarding, the relay for remote access); and the site's position leaking
(the live view's privacy rule).

**Acceptance criteria (2.23)** *(proposed)*: 146.4's throughput test and
the drop ledger with the web views open on Elminster show no unexplained
drop against the same run with them closed; a test shows no `telemetry.db`
query while recording; StarMachine opens no listening port for it; the
imaging-mode switch stops the non-essential traffic within one update;
no view shows a site coordinate. With both roles on one
machine, the same throughput test passes with the hosting process running
beside capture, and that process runs below the capture process's priority with
`telemetry.db` on a different drive from the recordings. Where each
role runs comes from the PREFS ROLES setting; a test fails if any code
names a host itself.

### Premium hosting (Candidate, far future)

The owner, 2026-12-26 (relayed from the main channel): "And one machine mode
I can test with Star Machine. And one machine mode is easier to enlist
others to test. And one machine mode makes "sign up for Premium" which could
be a service that I offer through RadukCapture that lets you host viewing
sessions, and even gives you a gallery", then "Add it to the roadmap".

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| — | Candidate | **Premium**: an optional service from the owner that hosts viewing sessions and a gallery for other RadukCapture users, layered on the self-hosted setup | **Candidate, far future**; the owner, 2026-12-26 | **Lowest on the roadmap** | 2.23 and the live view phases (self-hosting first, with one machine and with two) | **People outside actually using RadukCapture** | — | L |

- **Lowest priority, gated by real users.** The owner, the same minute:
  "Lowest priority gated by people actually using my software". Nothing
  here is planned until people other than the owner use RadukCapture.
- **Domains.** The owner, 2026-12-26: "Right, so for now the prefernces
  allow you to only configure via your own web domain. Future we will add
  premium that will let you use my domain (and we willl have workflows
  setup to automate all of it )". Until Premium, the hosting settings in
  PREFS accept only the user's own domain and relay. Premium adds the
  option to use the owner's domain, with automated setup.
- **Order.** Self-hosting comes first: one machine holding both roles, and
  two machines (live view spec 4.7). Premium comes after, as an optional
  relay and gallery on top, so a free user never depends on the owner's
  servers.
- **One machine first helps here.** One-machine mode can be tested on
  StarMachine now, and it is the easier setup for outside testers.
- **What Premium brings that self-hosting does not** *(inferred)*: accounts
  and payments; storage and bandwidth cost per user; uptime and support for
  other people's nights; and protecting other users' site coordinates and
  images with the same care as the owner's (live view spec section 8).
- **Licence: settled.** The repository is under the PolyForm
  Noncommercial License 1.0.0, and the README says code contributions are
  not accepted. The owner, 2026-12-26: "I have no intention of accepting
  outside code except other AI helpers like you. Any outside human help
  will be testers". So code comes only from the owner and the AI helpers
  working for him, outside people help only as testers, and no contributor
  agreement is needed for him, as the licensor, to offer a paid service. If
  a tester ever sends a patch, it is declined or the change is written
  fresh, never merged as sent *(proposed)*.
- **Only the owner sells it.** The owner, 2026-12-26: "I don't want anyone
  else to be able to sell this service using my software". The PolyForm
  Noncommercial licence stays, and it is what does this: it permits only
  noncommercial purposes (its "Noncommercial Purposes" section), so no one
  else may sell a hosted service built on RadukCapture's code. The relay
  and the site live in this repository under the same licence when they
  are built. What the licence does not cover *(inferred; not legal
  advice)*: someone running a free, noncommercial service on it, which the
  licence permits; a rewrite that copies none of the code; and the
  RadukCapture name, which the licence text does not address and which
  only trademark law would protect.
- **Open before it is planned:**
  - **PRD D3.** "Adoption is not a goal." A service offered to other users
    is the first item that serves users other than the owner, so D3 would
    need the owner's word when Premium is planned.

---

## 7. Phase 3: science (release 3.7)

Release 3.7's acceptance, from the roadmap: predictions checked against
reference data, and a saved record reproduces its observation. Most of what
is left is checks against outside sources, so this phase can run beside
phase 2 ([BD-2](#decisions-this-backlog-asks-for)).

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| 3.1 | PL-11 | One Galilean mutual event recorded and reduced | 141.1, 141.2 | P1, season-bound | a clear night with an event | — | sky | — |
| 3.2 | PL-11 | DeTeCt run over a night's folder | 142.0 | P1 | — | — | rig | — |
| 3.3 | PL-6 | The Red Spot's longitude set from a recent measurement | 137's owed item | P1 | — | — | rig | — |
| 3.4 | FD-4 | A cross-session export of every observation record, CSV and JSON | Roadmap row 31, release 3.7 | P0 | — | — | bench | S |
| 3.5 | FD-4 | Processing settings in the record, once stacking writes them | 183, `R5` | P0 | 1.4 | — | bench | S |
| 3.6 | PL-11 | The nightly PVOL submission sheet, checked against PVOL's field list | 143 | P1 | — | — | bench | S |
| 3.7 | — | The apparition ledger in use | 193 | P2 | — | — | bench | S |

### Acceptance criteria

- **3.1.** One event recorded with `Shift+J`, the PC clock checked by SNTP
  before and after, reduced by `phemu_lightcurve` to IMCCE's `.dat`, and the
  reduced event's timing compared with IMCCE's prediction. Season-bound: it
  jumps any queue on a clear night with an event in reach (most eclipses fall
  from October to January, per the roadmap).
- **3.2.** DeTeCt reads a night's Jupiter recordings from RadukCapture's
  folder without conversion, and the nightly list's covered minutes match
  DeTeCt's.
- **3.3.** rig.ini's Red Spot longitude updated from a measurement under 30
  days old, and the predicted transit compared with an observed one.
- **3.4.** One command exports every observation record across sessions;
  a bench test round-trips a record through both formats, and unknown keys
  survive (CE-8).
- **3.5.** A stacked run's record names the stacker, its version and its
  settings, so the stack can be rebuilt from the record (bench test).
- **3.6.** A night's submission sheet carries every field PVOL asks for
  that the records hold, and says which are missing.
- **3.7.** As 193's plan.

**Release 3.6 is held**, not scheduled: see [section 13](#13-held-deferred-and-not-planned).

---

## 8. Phase 4: the platform (release 4.0)

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| 4.1 | OS-1 | Discipline modes inside one Operator Studio: `ModeHost`, `ModeSpec`, tools by `ToolSet` | `A3.1`, OD-2 | P0 | most of stage 1 (1.18), AD-5 | — | emu | L |
| 4.2 | FD-5 | One target model: satellites and Horizons targets become `SkyObject` kinds | `A3.2` | P1 | 1.10 | — | bench | M |
| 4.3 | NF-3, FD-10 | The server's future decided and applied to both listeners | `A3.3`, 154.2 | P0 | 2.8, AD-2 | — | bench | M |
| 4.4 | FD-4 | The remaining controllers out of `main.cpp`: Jupiter services, tracking | `A3.4`, 153.4, 153.5 | P1 | 1.10 | — | emu | M |
| 4.5 | OS-5 | The night's lifecycle shown: prepare, check, align, acquire, capture, review, wrap up | 163, 189, 200, 199, 124, 143 | P1 | 4.1 | — | emu | M |
| 4.6 | FD-11 | The assistant, measured against predicted, never moving hardware | 152 | P2 | last before 4.0 (the owner's word) | — | bench | M |
| 4.7 | FD-11 | **RadukCaptureAI: the model you choose** *(planned 2026-12-29, phase 241; not queued)*: the rename from RadukScope; one provider layer (Ollama, any OpenAI-compatible endpoint, Claude's Messages API) with every answer ending in a typed outcome, so an empty answer is no longer silent; the model as a setting; PREFS > RADUKCAPTUREAI with keys in Windows Credential Manager; the Claude setup in the Help. Plan in [`Phase241-242-Plan-RadukCaptureAI-Models-And-Escalation.md`](Phase241-242-Plan-RadukCaptureAI-Models-And-Escalation.md) | the owner, 2026-12-29 | P2 *(proposed)* | — | — | bench, emu | M |
| 4.8 | FD-11 | **RadukCaptureAI: escalation** *(planned 2026-12-29, phase 242; not queued)*: opt-in in PREFS; when the local model fails out, a scrubbed request (no coordinates, keys, paths or addresses), previewed, goes to the chosen model, which answers only and never acts on the rig; a monthly limit and the cost of each answer; the model then judges how the local model could have answered, and that becomes a GitHub issue (opened with a token, a local draft without one); with escalation off, the panel says it can't help and that escalation can be set up | the owner, 2026-12-29 | P2 *(proposed)* | 4.7 | — | bench, emu, rig | L |

### Acceptance criteria

- **OS-1 (4.1).** Switching discipline in the emulator keeps devices
  connected, the target, the records and the window placement (a scenario
  switches through all three with a recording in between and checks each);
  scenario parity for every existing scenario.
- **FD-5 (4.2).** The map, GoTo, the object panel and the audience describe
  a satellite and a Horizons target through `SkyObject`; `Sgp4.h` and the
  Horizons code keep their own maths behind adapters, and their bench tests
  pass unchanged.
- **NF-3, FD-10 (4.3).** The decision written into the architecture plan;
  both listeners on the chosen path; 2.8's fuzzing passes against it.
- **4.4.** Each controller's bench test passes and `app_headless` runs its
  group; scenario parity for Jupiter and tracking scenarios.
- **OS-5 (4.5).** The studio shows which step of the night is current and
  what is next, from state that already exists, in every discipline.
- **FD-11 (4.6).** As phase 152's plan; a bench test that no assistant path
  reaches a hardware command without the operator's confirmation (D8).
- **4.7 and 4.8, RadukCaptureAI** *(order decided 2026-12-29, AI-5 in the
  plan)*: in the backlog in its normal order, with no date gate (the
  owner: "it really just should be in the backlog"). Accepted as the plan's 242.6 says: the bench tests and emulator
  scenarios with a fake provider, one real escalation and one real issue from
  StarMachine, and a week of use with nothing sent that the scrub should have
  removed. 4.6's hardware-path test covers the escalated path too.

---

## 9. Phase 5: NEO Observatory

Mostly built (116 to 118, 121, 122, 127 to 131, 204). Two P0 items remain
and need no sky, so either can be pulled forward on a cloudy week
*(inferred)*.

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| 5.1 | NE-1 | Tonight's list: size, distance, speed, magnitude, motion rate, closest approach, window, difficulty | 116, 128, 130 | P0 | — | — | bench, emu | M |
| 5.2 | NE-2 | Every approach marked observable with this rig or not, and why | 128's count line | P0 | 5.1 | AP, SF | bench | S |
| 5.3 | NE-9 | Orbit view with a time slider, usable on the audience wall | RC16 | P2 | 2.3, 4.2 | — | emu | M |
| 5.4 | NE-6 | Moving-object detection against the registered star field | RC13 | P2 | 4.2 | SF | sky | M |
| 5.5 | NE-7 | Astrometry: WCS centroids, mid-exposure UTC, residuals | RC14, 47b, 110, P5.1, 191 | P2 | 5.4 | SF, AZ | sky | M |
| 5.6 | NE-8 | MPC-format export | RC15 | P2 | 5.5, an MPC observatory code (OD-6) | inherits NE-7 | bench | S |

### Acceptance criteria

- **NE-1 (5.1).** The list shows every field the PRD names for each object
  JPL and CelesTrak list tonight; values checked against Horizons for three
  objects *(proposed)* in a bench test with a recorded reply.
- **NE-2 (5.2).** Each entry says observable or not, and the reason (too
  faint for 203 mm, too fast for the mount's top rate, too low, in
  daylight), from the rig's limits in `rig.ini`, not constants; a bench test
  covers each reason.
- **NE-9 (5.3).** The orbit view runs on the audience wall at the wall's
  rate, and the slider moves the bodies to positions Horizons agrees with.
- **NE-6 (5.4).** In a recording of a known asteroid, the detector finds it
  and no false detection outnumbers it; few reference stars (SF) is stated
  when the field holds too few to register.
- **NE-7 (5.5).** Residuals against Horizons for a known asteroid stated in
  arcseconds, with mid-exposure UTC checked by 191's timing analysis.
- **NE-8 (5.6).** Waits for the owner to get an observatory code, after
  NE-7 measures positions (OD-6); then an export the MPC's format checker
  accepts.

---

## 10. Phases 6 and 7: deep sky

After release 4.0, by the owner's word (2026-11-13). Tier A is what the
alt-az 8SE can do; tier B is specified and not promised.

### Phase 6: Deep Sky A, the reference rig

| Rank | ID | Item | Roadmap | Pri | Depends on | Gate | Venue | Size |
|---|---|---|---|---|---|---|---|---|
| 6.1 | DS-6 | Field-rotation budget: the longest sub the alt-az mount allows for a target and time, shown before a sequence starts | Candidate (PRD *proposed*) | P0 | — | AZ | bench | S |
| 6.2 | DS-1 | Light sequences in FITS with the headers deep-sky tools read | 150, `A4.1` | P0 | 6.1 | AZ | bench, emu | M |
| 6.3 | DS-8 | Hand-off to Siril and PixInsight | Candidate, `A4.4` | P0 | 6.2 | — | rig | S |
| 6.4 | DS-5 | Calibration capture and a library keyed by exposure, gain and temperature | 173, `A4.2` | P1 | 6.2 | UC | bench, rig | M |
| 6.5 | DS-4 | Focus on stars: multi-star HFD and FWHM | 31/32, 94.5's catalog | P1 | a catalog to about mag 14 | SF | emu, sky | M |
| 6.6 | DS-3 | Framing assistant: the sensor's field on the map with its rotation; mosaic panels | 213, 97 | P1 | 4.2 | AZ, SF | emu | M |
| 6.7 | DS-7 | Multi-night projects: settings, integration, the field angle each night | 162's model | P1 | 6.2 | AZ | bench | M |
| 6.8 | FD-9 | Device capabilities: `ICamera::Caps()`, `IMount::Caps()` | `A4.3` | P1 | — | — | bench | S |

#### Acceptance criteria

- **DS-6 (6.1).** For a target, a time and the site, the budget gives the
  sub length at which field rotation smears the corner of the sensor by one
  pixel *(proposed criterion)*; a bench test checks it against the standard
  field-rotation formula at several altitudes and azimuths; a sequence longer
  than the budget is refused with the reason.
- **DS-1 (6.2).** N subs at fixed exposure, gain, offset and binning, saved
  as FITS; Siril opens them and reads exposure, gain, temperature, date and
  target from the headers; the sequence runner is a pure function returning
  actions, with its bench test.
- **DS-8 (6.3).** One action hands a sequence to Siril (and, where
  installed, PixInsight) as `AutoStakkertRunner` does for planets; measured
  once on StarMachine.
- **DS-5 (6.4).** Darks, flats and bias captured and filed by exposure, gain
  and sensor temperature; a sequence is matched to its calibration frames
  within a stated temperature band, and says when none match (UC).
- **DS-4 (6.5).** With the catalog on the rig, the focus measure uses every
  star found in the field and states how many it used.
- **DS-3 (6.6).** The sensor's footprint is drawn on the sky map at its true
  angle for the time, turning through the night as the alt-az field does.
- **DS-7 (6.7).** A project keeps its target, settings and integration
  across nights, and shows each night's field angle.
- **FD-9 (6.8).** A requirement marked `Needs: …` checks a capability, not a
  model name; the ASI678MC and the 8SE report today's answers in a bench test.

### Phase 7: Deep Sky B, the gated goals

Specified, built to fit through 6.8's capabilities, and **not promised**:
the owner holds hardware additions until a need arises (OD-7). Each item
starts only when its hardware is on the rig, and then gets a new
hardware-limit column in the roadmap ("add a column; don't edit this one").

| ID | Item | Roadmap | Pri | Gate |
|---|---|---|---|---|
| DS-10 | Long single exposures with set-point cooling | 149.2, 149.3 | P1 | Needs: cooled camera |
| DS-11 | Guiding on a star, with dithering | 149.4, 51, 133 | P1 | Needs: guide camera; full benefit needs an equatorial mount |
| DS-12 | Meridian flip and polar alignment | RC17 | P2 | Needs: equatorial mount |
| DS-13 | Filter wheel sequences for a mono camera | 149.5, 149.6 | P2 | Needs: mono camera and filter wheel |
| DS-9 | Native deep-sky processing | RC18 | P2 | Needs: enough long-exposure data (the tier above) |

Acceptance for each is written when its hardware arrives, against that
hardware's own limits.

---

## 11. What waits on the open architecture decisions

The architecture plan's eight decisions are in its section 9; AD-7 was answered 2026-12-26 (a CI ratchet), and the rest are unanswered. This
backlog does not pick for them. Each item that depends on one is marked
above; nothing in phase 0 waits on any of them, and nothing in phase 1 above
rank 1.10 does.

| Decision | What it decides | Items waiting |
|---|---|---|
| AD-1 | How `RunApp` is taken apart | 1.10 and 1.11, and 1.16 to 1.18, and so all of phase 2 and 4.1 |
| AD-2 | Where guests connect | 2.9, 4.3 |
| AD-3 | Whether a tokenless client keeps STOP | 2.4, 2.9 |
| AD-4 | Where the audience wall renders | 2.3 |
| AD-5 | When `ModeHost` lands | 4.1 |
| AD-6 | The QR encoder for the guest link | 2.9 |
| AD-7 | The layer check as a ratchet or advisory | None: answered 2026-12-26 (a), and 1.9 is built |
| AD-8 | The existing architecture file kept beside the plan | None in this backlog (a documentation choice; A0.1 follows it) |

**AD-1 is the one that matters most for the order.** Phase 2 cannot start
until it is answered, because every stage-2 step lands in the files stage 1
creates. If the owner answers it differently from the plan's pick, phase 2's
dependencies change and this backlog is revised.

---

## 12. Debt carried alongside

Not ranked into a phase. Each is taken when it blocks a ranked item, or as
indoor filler, from the roadmap's [Tech debt](ROADMAP-Next.md#tech-debt)
section.

| Item | Why it waits | What would bring it forward |
|---|---|---|
| The flaky `focus_refine_routine` test | The owner chose not to fix it yet | A refactor pull request that fails only there twice (the architecture plan's rule: re-run once, stop on a second failure) |
| `autofocus_saturn`'s timing on StarMachine | Owes one timing | 1.1's bench work touching it |
| The data race in `EAFEmulator.h` (`m_isOpen`) | Found by #353; left for a separate change | Any change to the EAF emulator |
| Slow memory growth over a long session (about 7 MB an hour) | Moved to debt by the owner, 2026-11-29 | The soak's memory check judging the baseline, or a public night's longer sessions |
| Pruning `telemetry.db` after archive | "it could be years" (the owner, 2026-12-19) | 206.0's warning past `WarnGb` (25 GB by default) |

---

## 13. Held, deferred and not planned

| Item | Status | Why, and what would change it |
|---|---|---|
| Release 3.6: QHY and Player One cameras (159, 160), capabilities and more than one camera (149.1, 149.4) | **Held** *(proposed, [BD-1](#decisions-this-backlog-asks-for))* | Its acceptance needs cameras of those makes connected and recording; the owner holds hardware additions until a need arises (OD-7). 6.8 builds the capability queries the work would use |
| The ZWO filter wheel and RGB sequencing on a mono camera (149.5, 149.6) | **Held** *(proposed, BD-1)* | Listed in release 3.5's roadmap rows, but they need a mono camera and a filter wheel; they are DS-13's gate. Release 3.5's acceptance does not include them |
| PO-9's take-home route (visitor images saved to phones) | **Deferred** (OD-5) | "we are nowhere close" (the owner, 2026-12-24). The gallery keeps stills on StarMachine; the guest listener serves no downloads until the owner decides |
| A second presenter on a tablet | **Deferred** (OD-8) | The Presenter role exists in the command table with no network client |
| An MPC observatory code | **Deferred** (OD-6) | Waits until RadukCapture measures positions (NE-7) |
| Any hardware addition | **Held** (OD-7) | The gates stay as the PRD's section 5 names them |
| OS-12's game controller (P4.1) | **Backlogged** | No controller or receiver on StarMachine; returns with the hardware |
| PO-18 visitor achievements (RC12) | **Not planned** | Low value for one operator (the PRD) |
| PL-12 native multi-video derotation (RC5) | **Unphased** | WinJUPOS does it today, fed by 192; revisit after Gate G1 |
| RC4 comparison against a reference image, RC19 plugins, RC20 community gallery | **Unphased** | Review candidates with no PRD requirement behind them |
| The installer and adoption work | **Parked** | The owner's call ([parked plan](Plan-Installer-And-Release-PARKED.md)) |
| Stacking past Gate G1 (183.4 to 183.6) | **The long project** | Not tied to a phase; 183.4's start follows Gate G1 (1.4) |

---

## Decisions this backlog asks for

Each with this document's pick, in the style of the PRD's section 15.

| # | Decision | Options | Pick |
|---|---|---|---|
| BD-1 | Release 3.6 and the mono-camera items (149.5, 149.6) need hardware the owner does not have | (a) hold them under OD-7, out of every release's acceptance, until the hardware exists; (b) keep them scheduled and build them `BUILT, NOT VALIDATED` | **(a).** Building backends nobody can run adds code that cannot be validated, and OD-7 already says no hardware until a need |
| BD-2 | Where release 3.7's science sits against Public Observatory 1 | (a) beside phase 2, taken as its checks become possible; (b) as its own phase after Public Observatory 1; (c) before it | **(a).** What is left of 3.7 is mostly checks against outside sources and a season-bound event, not code that competes with phase 2 for a build |
| BD-3 | Which items move into [Next, in order](ROADMAP-Next.md#next-in-order) now | (a) phase 0 and phase 1's ranks 1.1 to 1.9; (b) phase 0 only; (c) none until the UI spec | **(a).** None of them waits on an open decision, and together they fill both clear and cloudy nights until AD-1 is answered |

---

## Glossary

- **Candidate**: a requirement or idea with no roadmap row yet; proposed,
  not queued (the roadmap's word for `RC1` to `RC20`, used here for PRD
  requirements too).
- **Gate G1**: the point where RadukCapture's own stack matches AutoStakkert
  on the owner's recordings (phase 183).
- **Phase** (in this document): a group of backlog items with one outcome,
  numbered 0 to 7. Not a roadmap phase number such as 207 or 215.
- **Scenario parity**: `tests\run-scenarios.ps1` run on StarMachine before
  and after a change, with the same results.
- **Venue**: `bench`, `emu`, `rig` or `sky`, as in `PHASE-STATUS.md`.
