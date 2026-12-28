# Phase 234: auto-exposure aims for the frame rate

The owner at the scope, 2026-12-27 3:39 AM: "Auto exposure still needs work. It tends to lower exposure setting and then push gain instead of finding a balance and going for high FPS as a goal." Queued after autofocus ("Queue it after autofocus"), started 2026-12-28 on his "Auto exposure first". Status: 234.0 `GATED (bench)`.

## What the logs show
- **Exposure first cost the frames.** REPORT 20261205_234022, Saturn at 640x480: 141.6 fps at 7 ms before AE AUTO; AE lengthened the exposure to the band's 25 ms ceiling (39.9 fps) and then raised gain 296 to 570. REPORT 20261205_224303 and 20261211_191603 show the same walk: exposure to the ceiling, then gain.
- **A clip loop.** In the same report the disc clipped past gain about 555 while its highlight read under the band, so every few seconds AE raised gain 539 to 570 and the clip cut took it back.
- **The camera's ceiling is not 1000/exposure at short exposures.** REPORT 20261220_001934: Jupiter at 2 ms, 480x360 8-bit, ran at 276.8 fps (a 3.6 ms frame). 640x480 16-bit ran 215 fps on 2026-12-11. Below that frame time a shorter exposure adds no frames.
- The Dec 26/27 night left no REPORT bundle after 18:16, so the 3:39 AM behaviour itself is not in the repository; the mechanism above is.

## Why the trade is nearly free
While the exposure sets the frame rate, the light collected per second is the same at any exposure: a shorter frame is more frames of the same total light, each one freezing more seeing. HCG read noise (0.8 e) is paid per frame, so many short frames cost a little more noise, which is item 199's question. Below the read-out time the frame rate stops rising, and every millisecond cut is light thrown away that gain has to make up.

## 234.0 (built)
- **The ladder on a planet** (`TargetProfile::AERail`): knee at the shortest exposure allowed (band floor, else range floor), gain knee at the type's 350 held to the range. Path: gain to the HCG floor, gain to 350 at the floor, exposure to the ceiling, gain to the range's top. Moon, stars and deep sky keep 140.2's exposure-first ladder.
- **The frame-rate ceiling** (`core/FrameRateFloor.h`): learned from the capture thread's live rate and the exposure, keyed by frame size, bit depth, binning, USB and high-speed mode. Same exposure for four looks; a period over 1.15x the exposure plus 0.05 ms is read-out limited and is the ceiling; an exposure-limited look bounds it; a new format forgets. AE raises the knee to it (`AutoExposureAssistant::EffectiveKneeMs`), logged as `[AE] frames top out at ... fps`.
- **Rebalance waits** for anything to be seen on the frame format once the rate is fed, so the knee does not move under it.
- **Clip memory**: after a clip cut, upward corrections stop a quarter stop under the light that clipped, for `clipMemoryTicks` (240, about two minutes); `AE: holding under the light that clipped`.
- Tests: `ae_frame_rate` (new), `exposure_band` (sections 1 to 3 rewritten for planets, 5 for the Moon). No telemetry panel or website change.

## Not here
- Exposure from the night's seeing (phase 164) waits on item 199.
- A lower gain knee than 350, if item 199 says long and clean wins.
- The Moon at its frame rate: same physics, but its ladder is left alone until a planet night proves this one.
