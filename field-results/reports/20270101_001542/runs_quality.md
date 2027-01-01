# RUNS quality


## Sequence 1: 20:33:18 start: 10 runs of 410 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 20:33:19 | 410.2 | 100000 | 0 | 214 |  | 1.8 / 3.9 | 9 | 2.80 | +0 | 104% |  |
| 2 | 20:40:36 | 410.2 | 100000 | 0 | 263 | 27 | 1.7 / 3.7 | 6 | 2.17 | +0 | 102% | seeing 177.5 against tonight's best 225.3: waiting; run 2 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits) |
| 3 | 20:47:41 | 410.2 | 100000 | 0 | 286 | 15 | 1.9 / 3.9 |  | 2.20 | +0 | 91% |  |
| 4 | 20:54:49 | 410.2 | 100000 | 0 | 283 | 17 | 1.9 / 5.6 |  | 1.96 | +0 | 95% | refocus: the sweep ended +0 steps from the baseline: kept |

## Sequence 2: 21:07:56 start: 10 runs of 410 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 21:07:56 | 410.2 | 100000 | 0 | 278 |  |  |  | 1.67 | +0 | 107% |  |
| 2 | 21:15:03 | 410.2 | 100000 | 0 | 288 | 16 |  |  | 4.03 | +0 | 105% | seeing 183.0 against tonight's best 230.3: waiting; run 2 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits) |
| 3 | 21:22:08 | 410.2 | 100000 | 0 | 287 | 15 |  |  | 3.80 | +0 | 108% |  |
| 4 | 21:29:16 |  |  |  |  | 17 |  |  | 3.82 | +0 | 105% | refocus: the sweep ended +0 steps from the baseline: kept |

## Sequence 4: 23:33:28 start: 50 runs of 181 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 23:33:30 | 181.0 | 40020 | 0 | 280 |  | 1.8 / 3.8 | 1 | 3.21 | +0 | 100% |  |
| 2 | 23:36:47 |  |  |  |  | 15 | 2.1 / 4.5 | 2 | 3.53 | +0 | 75% |  |

## Sequence 5: 23:54:02 start: 50 runs of 181 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 23:54:02 | 181.1 | 50127 | 0 | 210 |  | 1.9 / 4.1 | 1 | 3.88 | +0 | 100% |  |

## Sequence 6: 23:59:09 start: 50 runs of 181 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 23:59:09 | 181.1 | 50122 | 0 | 600 |  | 2.2 / 4.7 |  | 3.95 | +0 | 100% |  |

## Sequence 7: 00:06:15 start: 50 runs of 181 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 00:06:16 | 181.1 | 50127 | 0 | 2437 |  | 2.2 / 4.1 | 1 | 3.25 | +0 | 100% |  |
| 2 | 00:11:25 | 181.0 | 50113 | 0 | 2421 | 128 | 1.9 / 3.6 | 3 | 3.09 | +0 | 100% | seeing 177.8 against tonight's best 260.1: waiting; run 2 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits); refocus: the trim did not finish: focus stays where it was |

## What stands out

- 14 run(s) in 7 sequence(s), 940509 frames, 0 dropped.
- Slow start: run 2 started 128 s after the last (seeing 177.8 against tonight's best 260.1: waiting; run 2 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits); refocus: the trim did not finish: focus stays where it was).
- Lock: the worst run was 4 (sequence 1), 90% of its guide errors under 5.6".
- run 1: 9 guide line(s) not LOCKED while recording.
- run 2: 6 guide line(s) not LOCKED while recording.
- run 1: 1 guide line(s) not LOCKED while recording.
- run 2: 2 guide line(s) not LOCKED while recording.
- run 1: 1 guide line(s) not LOCKED while recording.
- run 1: 1 guide line(s) not LOCKED while recording.
- run 2: 3 guide line(s) not LOCKED while recording.
- Focus: no trims in the log (AutorunRefocusEvery=0, or none fell due).
- End: 21:01:49 end: 4 of 10 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped by the operator
- End: 21:31:34 end: 3 of 10 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped by the operator
- End: 21:55:59 end: 0 of 10 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped by the operator
- End: 23:37:10 end: 1 of 50 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped by the operator
- End: 23:58:45 end: 1 of 50 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped by the operator
- End: 00:02:51 end: 1 of 50 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped with RECORD
