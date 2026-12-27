#pragma once
// ============================================================
//  MarsSurface.h -- one pixel of the emulator's Mars globe
//
//  2026-11-15: the owner asked for Mars to look like Mars, not a tinted
//  Jupiter: the classical markings as soft dark patches on a turning
//  globe, and the polar caps. That lived inside CameraEmulator.h, with the
//  south pole tipped a fixed 15 degrees toward us and the central meridian
//  started at 0 whenever the emulator opened.
//
//  Backlog 1.19 (Mars readiness): tonight's face instead. main.cpp pushes
//  the central meridian, the sub-Earth latitude and the pole's position
//  angle from sky/MarsFace.h (held to JPL Horizons), so the emulator shows
//  the side of Mars the sky is showing, with the right cap, turning at the
//  right rate. For the 2027 opposition that is the NORTH pole about 20
//  degrees toward us, where the old fixed tilt showed the south cap.
//
//  Two corrections came with it, both found by tests/mars_surface.cpp:
//   - the longitude ran the wrong way across the disc. The frame is drawn
//     north up, east left, and Mars turns so that markings come in at the
//     east limb and leave at the west, so the east (left) side carries the
//     LARGER west longitudes: lonW = CM - atan2(x, ...), not CM + it.
//   - the caps sat at fixed latitudes for a southern summer. They stay
//     fixed (their size follows Mars's season, which is not modelled), but
//     only the cap on the pole tipped toward us is large; the other is the
//     small winter hood near the limb.
//
//  Plain C++ with no Windows, so tests/mars_surface.cpp can draw a disc.
// ============================================================

#include <algorithm>
#include <cmath>

#include "../sky/MarsFeatures.h"

namespace raduk::core {

struct MarsView {
    float cmDeg = 0.0f;        // central meridian, west longitude
    float latDeg = -15.0f;     // sub-Earth latitude (+ north pole toward us); -15 before anything is pushed
    float polePADeg = 0.0f;    // the north pole's position angle on the sky, north through east
};

// The areographic point under a pixel of the unit disc: (x, y) with x right
// (west on the sky), y down (south), z toward the viewer. False off the disc.
inline bool MarsPointAt(float x, float y, float z, const MarsView& v, float& lonW, float& lat) {
    if (z < 0.0f) return false;
    const float RAD = 0.01745329252f;
    // Turn the frame so the north pole is straight up: a direction at
    // position angle p lies toward (-sin p, -cos p) in (x, y).
    const float cp = std::cos(v.polePADeg * RAD), sp = std::sin(v.polePADeg * RAD);
    const float xr = x * cp - y * sp;
    const float yr = x * sp + y * cp;
    const float De = v.latDeg * RAD, cD = std::cos(De), sD = std::sin(De);
    // Up (-yr) is north; tip the pole toward us by De.
    float sl = -yr * cD + z * sD;
    sl = sl < -1.f ? -1.f : (sl > 1.f ? 1.f : sl);
    lat = std::asin(sl) / RAD;
    const float toward = z * cD + yr * sD;                 // the component toward us, in the equator's plane
    lonW = v.cmDeg - std::atan2(xr, toward) / RAD;         // east (left, -x) is the larger west longitude
    lonW = std::fmod(lonW + 720.0f, 360.0f);
    return true;
}

// Scales the colour in place, and whitens it inside the caps.
inline void MarsSurface(float x, float y, float z, const MarsView& v,
                        float& r, float& g, float& b) {
    float lonW = 0.0f, lat = 0.0f;
    if (!MarsPointAt(x, y, z, v, lonW, lat)) return;
    const float RAD = 0.01745329252f;
    const float cl = std::cos(lat * RAD);
    float dark = 0.0f;
    for (const auto& m : raduk::sky::mars::Features()) {
        float dl = std::fmod(lonW - m.lonW + 540.0f, 360.0f) - 180.0f;
        dl *= cl;
        const float dp = lat - m.lat;
        const float d2 = (dl * dl + dp * dp) / (m.radiusDeg * m.radiusDeg);
        if (d2 < 9.0f) dark += m.dark * std::exp(-d2);
    }
    float f = 1.0f - dark;
    f = f < 0.45f ? 0.45f : (f > 1.10f ? 1.10f : f);
    r *= f; g *= f; b *= f;
    // The caps: the one on the pole tipped toward us down to 74 degrees,
    // the other only past 82. A 3-degree edge, not a hard line.
    const float northEdge = v.latDeg >= 0.0f ? 74.0f : 82.0f;
    const float southEdge = v.latDeg >= 0.0f ? 82.0f : 74.0f;
    const float capN = (lat - northEdge) / 3.0f, capS = (-southEdge - lat) / 3.0f;
    const float c = (std::min)(1.0f, (std::max)(0.0f, (std::max)(capN, capS)));
    if (c > 0.0f) {
        const float top = (std::max)(r, (std::max)(g, b)) / f;
        r += (top * 0.98f - r) * c;
        g += (top * 0.96f - g) * c;
        b += (top * 0.94f - b) * c;
    }
}

}  // namespace raduk::core
