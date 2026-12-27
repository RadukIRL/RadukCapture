#pragma once
// ============================================================
//  MarsFeatures.h -- backlog 1.19: Mars's classical markings, one table
//
//  Used by sky/MarsFace.h (which markings are in view, for the object
//  panel) and core/MarsSurface.h (the emulator's globe), so the two always
//  agree. Nothing here but <vector>, so the emulator can include it
//  without the ephemeris.
// ============================================================

#include <vector>

namespace raduk::sky::mars {

// ── The classical markings ──────────────────────────────────────
//
// The dark and bright features an 8-inch shows near a 14" opposition,
// placed from the classical albedo maps (west longitude, latitude, a rough
// radius in degrees), not surveyed: the point is to say which are in view
// and where, which a degree or two does not change. `dark` is how much the
// emulator's globe takes off at the centre (negative: a bright basin).
struct Feature { const char* name; float lonW, lat, radiusDeg, dark; };

inline const std::vector<Feature>& Features() {
    static const std::vector<Feature> k = {
        { "Syrtis Major",     290.0f,  10.0f, 14.0f,  0.55f },
        { "Sinus Meridiani",    0.0f,  -5.0f, 12.0f,  0.45f },
        { "Mare Acidalium",    30.0f,  45.0f, 14.0f,  0.45f },
        { "Mare Erythraeum",   40.0f, -25.0f, 16.0f,  0.40f },
        { "Solis Lacus",       85.0f, -27.0f,  6.0f,  0.30f },
        { "Mare Sirenum",     155.0f, -30.0f, 12.0f,  0.30f },
        { "Mare Cimmerium",   215.0f, -20.0f, 15.0f,  0.35f },
        { "Mare Tyrrhenum",   255.0f, -20.0f, 12.0f,  0.35f },
        { "Utopia",           250.0f,  45.0f, 14.0f,  0.30f },
        { "Hellas",           290.0f, -42.0f, 10.0f, -0.20f },
        { "Elysium",          210.0f,  25.0f,  9.0f, -0.12f },
    };
    return k;
}

}  // namespace raduk::sky::mars
