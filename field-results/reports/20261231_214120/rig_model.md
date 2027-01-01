# Rig model (phase 205.0, read-only)

From telemetry.db: 7 night(s) of hardware sessions; 0 row(s) left out (emulator, or values missing or out of range). Nothing in the app acts on this yet.

## 1. Tracking by sky region

Locked error by 10 degree altitude band and side of the meridian. Lock losses: 175 lost, 65 abandoned. The error includes the seeing, so a low band is worse for that reason alone.

| Side | Altitude | Median | 90% | Locked h | Losses/h | Az rate deg/h | Alt rate deg/h | Nights | Confidence |
|---|---|---|---|---|---|---|---|---|---|
| East | 10-20 | 2.42" | 7.26" | 0.26 | 7.7 | 11 | 12 | 2 | confident, needs help |
| East | 20-30 | 1.83" | 3.71" | 1.07 | 0.0 | 9 | 12 | 4 | confident |
| East | 30-40 | 1.76" | 3.79" | 3.78 | 4.2 | 10 | 12 | 5 | confident |
| East | 40-50 | 1.60" | 3.55" | 4.17 | 8.9 | 13 | 12 | 5 | confident |
| East | 50-60 | 1.70" | 4.25" | 6.55 | 7.6 | 21 | 10 | 6 | confident |
| East | 60-70 | 1.76" | 4.39" | 8.13 | 1.1 | 31 | 7 | 5 | confident |
| East | 70-80 | 2.70" | 11.34" | 1.39 | 0.7 | 36 | 8 | 1 | one night only, needs help |
| West | 20-30 | 1.81" | 4.43" | 0.11 | 26.6 | 11 | -12 | 2 | not enough data |
| West | 30-40 | 1.45" | 3.07" | 2.50 | 11.2 | 12 | -11 | 5 | confident |
| West | 40-50 | 1.38" | 3.01" | 4.06 | 4.7 | 16 | -10 | 5 | confident |
| West | 50-60 | 2.13" | 6.78" | 2.39 | 7.1 | 25 | -4 | 7 | confident, needs help |
| West | 60-70 | 2.47" | 8.79" | 2.88 | 9.4 | 37 | -4 | 4 | confident, needs help |
| West | 70-80 | 13.56" | 24.37" | 0.00 | 214.6 | - | - | 1 | not enough data |

## 2. Error against azimuth rate

1.34" at zero azimuth rate, plus 0.17" for each 10 deg/h (scatter 0.50"), from 2260 locked minute(s) on 7 night(s); azimuth rate 11 to 38 deg/h. confident

## 3. Focus per degree (FocusTempModel's rules)

- Jupiter|UV/IR cut: -1994 steps per C from 10 point(s), 2 night(s) with a pair, widest span in a night 3 C, scatter 4242 steps. Not confident: -1994 steps/C is past the 200 a degree this tube can walk
- Moon|UV/IR cut: no slope (1 point(s), no night with 1 C between two of them).
- Saturn|UV/IR cut: -928 steps per C from 16 point(s), 4 night(s) with a pair, widest span in a night 9 C, scatter 3185 steps. Not confident: -928 steps/C is past the 200 a degree this tube can walk
- Sirius|UV/IR cut: no slope (1 point(s), no night with 1 C between two of them).
- Uranus|UV/IR cut: no slope (1 point(s), no night with 1 C between two of them).

## 4. Focuser probe temperature

Measured by the EAF's own probe in the focuser housing (the temperature table's focuser sensor), one of the rig's three real temperature sensors with the PC and the camera. It is not the tube, the mirror or the air: nothing reads those. That it falls because the night air does is inferred.

- Night of 2026-12-05: the EAF probe fell -0.9 C per hour over 12.7 h (695 readings); the camera sensor (measured) ran 3.6 C above it.
- Night of 2026-12-11: the EAF probe fell -0.8 C per hour over 11.9 h (627 readings); the camera sensor (measured) ran 5.3 C above it.
- Night of 2026-12-17: the EAF probe fell -0.5 C per hour over 11.4 h (684 readings); the camera sensor (measured) ran 5.0 C above it.
- Night of 2026-12-19: the EAF probe fell -0.8 C per hour over 11.1 h (662 readings); the camera sensor (measured) ran 5.1 C above it.
- Night of 2026-12-21: the EAF probe fell -1.3 C per hour over 2.3 h (132 readings); the camera sensor (measured) ran 5.3 C above it.
- Night of 2026-12-26: the EAF probe fell -0.8 C per hour over 14.3 h (829 readings); the camera sensor (measured) ran 4.1 C above it.
- Night of 2026-12-31: the EAF probe fell -2.1 C per hour over 2.1 h (129 readings); the camera sensor (measured) ran 3.9 C above it.
Median -0.8 C per hour at the probe: confident.
Focus walk per hour: needs a confident focus slope the targets agree on, and a confident probe trend.

## 5. GoTo arrival

111 arrival(s) on 7 night(s): median miss 0.007 deg, 90% 1.302 deg (confident). Alignment points recorded: 70.
