# Rig model (phase 205.0, read-only)

From telemetry.db: 7 night(s) of hardware sessions; 0 row(s) left out (emulator, or values missing or out of range). Nothing in the app acts on this yet.

## 1. Tracking by sky region

Locked error by 10 degree altitude band and side of the meridian. Lock losses: 199 lost, 65 abandoned. The error includes the seeing, so a low band is worse for that reason alone.

| Side | Altitude | Median | 90% | Locked h | Losses/h | Az rate deg/h | Alt rate deg/h | Nights | Confidence |
|---|---|---|---|---|---|---|---|---|---|
| East | 10-20 | 2.42" | 7.26" | 0.26 | 7.7 | 11 | 12 | 2 | confident, needs help |
| East | 20-30 | 1.89" | 3.92" | 1.24 | 0.0 | 9 | 12 | 5 | confident |
| East | 30-40 | 1.81" | 3.99" | 4.59 | 3.9 | 10 | 12 | 6 | confident |
| East | 40-50 | 1.65" | 3.75" | 4.97 | 7.6 | 13 | 12 | 6 | confident |
| East | 50-60 | 1.72" | 4.32" | 7.23 | 7.1 | 20 | 10 | 7 | confident |
| East | 60-70 | 1.77" | 4.44" | 9.06 | 1.1 | 31 | 8 | 6 | confident |
| East | 70-80 | 2.70" | 11.34" | 1.39 | 0.7 | 36 | 8 | 1 | one night only, needs help |
| West | 20-30 | 2.15" | 5.34" | 0.44 | 18.0 | 10 | -12 | 3 | confident |
| West | 30-40 | 1.45" | 3.07" | 2.50 | 11.2 | 12 | -11 | 5 | confident |
| West | 40-50 | 1.38" | 3.01" | 4.06 | 4.7 | 16 | -10 | 5 | confident |
| West | 50-60 | 2.13" | 6.78" | 2.39 | 7.1 | 25 | -4 | 7 | confident, needs help |
| West | 60-70 | 2.47" | 8.79" | 2.88 | 9.4 | 37 | -4 | 4 | confident, needs help |
| West | 70-80 | 13.56" | 24.37" | 0.00 | 214.6 | - | - | 1 | not enough data |

## 2. Error against azimuth rate

1.42" at zero azimuth rate, plus 0.14" for each 10 deg/h (scatter 0.52"), from 2484 locked minute(s) on 7 night(s); azimuth rate 10 to 38 deg/h. confident

## 3. Focus per degree (FocusTempModel's rules)

- Jupiter|UV/IR cut: -2001 steps per C from 12 point(s), 3 night(s) with a pair, widest span in a night 3 C, scatter 2088 steps. Not confident: -2001 steps/C is past the 200 a degree this tube can walk
- Moon|UV/IR cut: no slope (1 point(s), no night with 1 C between two of them).
- Saturn|UV/IR cut: 894 steps per C from 22 point(s), 4 night(s) with a pair, widest span in a night 9 C, scatter 6545 steps. Not confident: +894 steps/C is past the 200 a degree this tube can walk
- Sirius|UV/IR cut: no slope (1 point(s), no night with 1 C between two of them).
- Uranus|UV/IR cut: no slope (1 point(s), no night with 1 C between two of them).

The targets disagree: Jupiter says -2001 and Saturn says 894 steps per C: one tube cannot do both, so neither is usable.

## 4. Focuser probe temperature

Measured by the EAF's own probe in the focuser housing (the temperature table's focuser sensor), one of the rig's three real temperature sensors with the PC and the camera. It is not the tube, the mirror or the air: nothing reads those. That it falls because the night air does is inferred.

- Night of 2026-12-05: the EAF probe fell -0.9 C per hour over 12.7 h (695 readings); the camera sensor (measured) ran 3.6 C above it.
- Night of 2026-12-11: the EAF probe fell -0.8 C per hour over 11.9 h (627 readings); the camera sensor (measured) ran 5.3 C above it.
- Night of 2026-12-17: the EAF probe fell -0.5 C per hour over 11.4 h (684 readings); the camera sensor (measured) ran 5.0 C above it.
- Night of 2026-12-19: the EAF probe fell -0.8 C per hour over 11.1 h (662 readings); the camera sensor (measured) ran 5.1 C above it.
- Night of 2026-12-21: the EAF probe fell -1.3 C per hour over 2.3 h (132 readings); the camera sensor (measured) ran 5.3 C above it.
- Night of 2026-12-26: the EAF probe fell -0.8 C per hour over 14.3 h (829 readings); the camera sensor (measured) ran 4.1 C above it.
- Night of 2026-12-31: the EAF probe fell -1.0 C per hour over 7.4 h (447 readings); the camera sensor (measured) ran 5.5 C above it.
Median -0.8 C per hour at the probe: confident.
Focus walk per hour: needs a confident focus slope the targets agree on, and a confident probe trend.

## 5. GoTo arrival

113 arrival(s) on 7 night(s): median miss 0.007 deg, 90% 1.299 deg (confident). Alignment points recorded: 79.
