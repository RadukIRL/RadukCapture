#pragma once
// ============================================================
//  DiscWindow.h -- phase 232.1 (backlog 1.19): the frame a disc needs
//
//  Mars at the 2027 opposition is 13.8" across, 68 px at this rig's
//  0.203"/px. The Mars profile shipped at 640x480 (and the profiles
//  folder's mars.ini at 1280x960), sized for Jupiter. A bigger frame costs
//  rows, and on this camera the rows set the fastest frame rate once the
//  exposure is short (inferred: the IMX678 reads 2160 rows in about 21 ms
//  at its quoted 47.6 fps, so about 10 us a row; 960 rows take about 9 ms,
//  360 about 3.5). At Mars's 2-4 ms exposures, 1280x960 is read-limited
//  near 100 fps and 480x360 is exposure-limited, two to three times the
//  frames in the same minutes. Item 193 measures it.
//
//  So: the smallest of the toolbar's frames (gui/ToolbarStrip.h's 480,
//  640 and 1280; FULL is never "small") whose short side holds the disc
//  with room on both sides. The room is the larger of:
//   - kMinRoomArcsec, 20": the ROI follower (RoiFollower.h) moves the
//     window after the planet, so a slow coast is followed (2026-12-05/06:
//     27" at 23"/s, HARDWARE-LIMITS 1.1); the room is for what is faster
//     than the follower, a jolt and the seeing. A judgement, not measured.
//   - half a disc, so a large planet keeps a band of sky around it for the
//     finder and the follower to read.
//  This puts Jupiter (45") at 640x480, Saturn's rings (42") at 640x480 and
//  Mars (14"), Uranus and Neptune at 480x360: for the two big planets, the
//  frame their profiles already use.
//
//  Plain C++, no Windows. tests/disc_window.cpp.
// ============================================================

#include <cmath>

namespace raduk::core {

inline constexpr double kMinRoomArcsec = 20.0;

struct WindowSize { int w, h; };
// The toolbar's frames, smallest first (gui/ToolbarStrip.h kResPresets,
// without FULL and 1920, which is wider than tall by more than the rest).
inline constexpr WindowSize kDiscWindows[] = { { 480, 360 }, { 640, 480 }, { 1280, 960 } };

struct WindowPick {
    bool   valid = false;     // false: no disc or no plate scale
    int    w = 0, h = 0;      // the frame
    double discPx = 0.0;
    double roomPx = 0.0;      // room each side wanted
    double spareArcsec = 0.0; // what the frame leaves each side of the disc, along its short side
    bool   fitsLargest = true;// false: even 1280x960 is too small for the room wanted
};

// UNVERIFIED(item 193): 20 arcsec each side holds Mars in 480x360 through a night's jolts and seeing
inline WindowPick WindowForDisc(double discPx, double plateArcsecPx) {
    WindowPick p;
    if (!(discPx > 0.0) || !(plateArcsecPx > 0.0)) return p;
    p.valid = true;
    p.discPx = discPx;
    p.roomPx = std::fmax(kMinRoomArcsec / plateArcsecPx, 0.5 * discPx);
    const double need = discPx + 2.0 * p.roomPx;
    const int n = (int)(sizeof(kDiscWindows) / sizeof(kDiscWindows[0]));
    int pick = n - 1;
    for (int i = 0; i < n; ++i)
        if (kDiscWindows[i].h >= need) { pick = i; break; }
    p.w = kDiscWindows[pick].w;
    p.h = kDiscWindows[pick].h;
    p.fitsLargest = kDiscWindows[pick].h >= need;
    p.spareArcsec = (p.h - discPx) * 0.5 * plateArcsecPx;
    return p;
}

inline WindowPick WindowForDiscArcsec(double discArcsec, double plateArcsecPx) {
    if (!(plateArcsecPx > 0.0)) return WindowPick{};
    return WindowForDisc(discArcsec / plateArcsecPx, plateArcsecPx);
}

}  // namespace raduk::core
