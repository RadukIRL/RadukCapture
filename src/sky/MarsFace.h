#pragma once
// ============================================================
//  MarsFace.h -- backlog 1.19: which side of Mars faces us tonight
//
//  Mars reaches opposition on 2027-02-19 at about 13.8" across, the size
//  an 8-inch scope starts to show its markings. What a Mars night is worth
//  depends on which face is turned to us, and which pole: Syrtis Major and
//  Hellas on the central meridian is a different night from Solis Lacus.
//  The object panel could already say how much of the disc is lit (phase
//  221.0); this adds the rest of what a Mars imager plans by.
//
//   CENTRAL MERIDIAN   the areographic longitude of the disc's centre
//                      (west longitude, the convention every Mars map and
//                      WinJUPOS use), and the sub-Earth latitude: how far
//                      a pole is tipped toward us
//   POLE ON THE SKY    the north pole's position angle, north through east
//   FEATURES           the classical albedo markings in view, and which
//                      is nearest the middle
//
//  The pole and the rotation are the IAU Working Group's 2015 model for
//  Mars (Archinal et al. 2018, Celest. Mech. Dyn. Astr. 130:22), recalled
//  here with all its periodic terms; at J2000 it agrees with the 2009
//  model's 317.681, 52.887 and 176.630, which checks the recall. The
//  geometry is the light-time-corrected vector Plan94 already gives for
//  the position (Planet94.h), so the face and the position agree.
//
//  Checked against JPL Horizons (observer quantities 13, 14, 17, 24,
//  geocentre, fetched 2026-12-27): tests/mars_face.cpp holds the figures.
//  The central meridian agrees to a few hundredths of a degree and the
//  latitude to a few hundredths once both are planetodetic; Horizons'
//  latitude is planetodetic, so this gives that one too.
//
//  Plain C++ with no Windows, like the rest of src/sky.
// ============================================================

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "MarsFeatures.h"
#include "Planet94.h"

namespace raduk::sky::mars {

struct Face {
    bool   valid = false;
    double cmDeg = 0.0;          // central meridian, areographic WEST longitude, 0..360
    double latCentricDeg = 0.0;  // sub-Earth latitude, planetocentric (+ = north pole toward us)
    double latDeg = 0.0;         // sub-Earth latitude, planetodetic (what Horizons and maps quote)
    double polePADeg = 0.0;      // the north pole's position angle on the sky, north through east (J2000)
    double lightTimeDays = 0.0;
};

namespace detail {
constexpr double kPi = 3.14159265358979323846;
inline double Rad_(double d) { return d * kPi / 180.0; }
inline double Deg_(double r) { return r * 180.0 / kPi; }
inline double Norm(double d) { d = std::fmod(d, 360.0); return d < 0.0 ? d + 360.0 : d; }

// IAU 2015 (Archinal et al. 2018), Mars: pole and prime meridian at a TDB
// date `d` days from J2000 (T in Julian centuries).
inline void PoleAndW(double d, double& a0, double& d0, double& W) {
    const double T = d / 36525.0;
    a0 = 317.269202 - 0.10927547 * T
       + 0.000068 * std::sin(Rad_(198.991226 + 19139.4819985 * T))
       + 0.000238 * std::sin(Rad_(226.292679 + 38280.8511281 * T))
       + 0.000052 * std::sin(Rad_(249.663391 + 57420.7251593 * T))
       + 0.000009 * std::sin(Rad_(266.183510 + 76560.6367950 * T))
       + 0.419057 * std::sin(Rad_( 79.398797 +     0.5042615 * T));
    d0 = 54.432516 - 0.05827105 * T
       + 0.000051 * std::cos(Rad_(122.433576 + 19139.9407476 * T))
       + 0.000141 * std::cos(Rad_( 43.058401 + 38280.8753272 * T))
       + 0.000031 * std::cos(Rad_( 57.663379 + 57420.7517205 * T))
       + 0.000005 * std::cos(Rad_( 79.476401 + 76560.6495004 * T))
       + 1.591274 * std::cos(Rad_(166.325722 +     0.5042615 * T));
    W  = 176.049863 + 350.891982443297 * d
       + 0.000145 * std::sin(Rad_(129.071773 + 19140.0328244 * T))
       + 0.000157 * std::sin(Rad_( 36.352167 + 38281.0473591 * T))
       + 0.000040 * std::sin(Rad_( 56.668646 + 57420.9295360 * T))
       + 0.000001 * std::sin(Rad_( 67.364003 + 76560.2552215 * T))
       + 0.000001 * std::sin(Rad_(104.792680 + 95700.4387578 * T))
       + 0.584542 * std::sin(Rad_( 95.391654 +     0.5042615 * T));
}

// Mars's IAU 2015 radii, km: the flattening turns a planetocentric
// latitude into the planetodetic one maps use.
constexpr double kEqKm = 3396.19, kPolarKm = 3376.20;
}  // namespace detail

// The face Mars turns to the centre of the Earth at jdUt. A topocentric
// observer sees it shifted by at most Mars's parallax, under 0.01 degree.
inline Face FaceAt(double jdUt) {
    using namespace detail;
    constexpr double C_AU_PER_DAY = 173.1446326846693;
    Face f;
    const int np = Plan94Index("Mars");
    if (np == 0) return f;
    const double td = JdTdFromUt(jdUt);
    const LVec earth = EarthHelioJ2000(td);
    double p[3];
    double tau = 0.0;
    LVec g;
    for (int i = 0; i < 3; i++) {
        Plan94(td - tau, np, p);
        g = LVec{p[0], p[1], p[2]} - earth;
        tau = g.Len() / C_AU_PER_DAY;
    }
    if (!(g.Len() > 0.0)) return f;

    // Mars's axes when the light left it.
    double a0, d0, W;
    PoleAndW(td - tau - 2451545.0, a0, d0, W);
    const LVec P{ std::cos(Rad_(d0)) * std::cos(Rad_(a0)), std::cos(Rad_(d0)) * std::sin(Rad_(a0)), std::sin(Rad_(d0)) };
    const LVec N{ -std::sin(Rad_(a0)), std::cos(Rad_(a0)), 0.0 };    // the equator's ascending node on the ICRF equator
    const LVec M = P.Cross(N);
    const LVec X = N * std::cos(Rad_(W)) + M * std::sin(Rad_(W));     // the prime meridian
    const LVec Y = P.Cross(X);                                  // 90 degrees east of it

    const LVec v = (g * -1.0).Unit();                           // Mars toward the Earth
    const double east = Deg_(std::atan2(v.Dot(Y), v.Dot(X)));
    f.cmDeg = Norm(-east);
    const double zc = v.Dot(P);
    f.latCentricDeg = Deg_(std::asin(zc < -1.0 ? -1.0 : zc > 1.0 ? 1.0 : zc));
    const double k = (kEqKm / kPolarKm) * (kEqKm / kPolarKm);
    f.latDeg = Deg_(std::atan(k * std::tan(Rad_(f.latCentricDeg))));

    // The pole's position angle at Mars's place on the sky (Meeus 42).
    const LVec u = g.Unit();
    const double a = std::atan2(u.y, u.x), dd = std::asin(u.z);
    f.polePADeg = Norm(Deg_(std::atan2(std::cos(Rad_(d0)) * std::sin(Rad_(a0) - a),
                                    std::sin(Rad_(d0)) * std::cos(dd) - std::cos(Rad_(d0)) * std::sin(dd) * std::cos(Rad_(a0) - a))));
    f.lightTimeDays = tau;
    f.valid = true;
    return f;
}

// The classical markings: sky/MarsFeatures.h, shared with the emulator
// (core/MarsSurface.h), so the panel and the emulator's globe agree.

// How far a point on the globe is from the disc's centre, degrees: under
// 90 it is on the near side.
inline double FromCentreDeg(const Face& f, double lonW, double lat) {
    using namespace detail;
    const double c = std::sin(Rad_(f.latCentricDeg)) * std::sin(Rad_(lat)) +
                     std::cos(Rad_(f.latCentricDeg)) * std::cos(Rad_(lat)) * std::cos(Rad_(lonW - f.cmDeg));
    return Deg_(std::acos(c < -1.0 ? -1.0 : c > 1.0 ? 1.0 : c));
}

struct InView {
    const Feature* feature = nullptr;
    double fromCentreDeg = 0.0;
    // Where on the disc, as an imager says it: positive is the following
    // (east, the morning) side, where a feature is coming into view; negative
    // the preceding (west, evening) side, where it is leaving.
    double lonFromCmDeg = 0.0;
};

// The features well enough in view to name, nearest the middle first.
// Beyond `limbDeg` from the centre a feature is too foreshortened to show
// in an 8-inch; 65 is a judgement, not a measurement.
inline std::vector<InView> FeaturesInView(const Face& f, double limbDeg = 65.0) {
    std::vector<InView> out;
    if (!f.valid) return out;
    for (const Feature& ft : Features()) {
        const double c = FromCentreDeg(f, ft.lonW, ft.lat);
        if (c > limbDeg) continue;
        double dl = std::fmod(ft.lonW - f.cmDeg + 540.0, 360.0) - 180.0;
        out.push_back({ &ft, c, dl });
    }
    for (size_t i = 1; i < out.size(); ++i)
        for (size_t j = i; j > 0 && out[j].fromCentreDeg < out[j - 1].fromCentreDeg; --j)
            std::swap(out[j], out[j - 1]);
    return out;
}

// "the north pole tipped 21 degrees toward us: the north cap is in view".
inline std::string TiltWords(const Face& f) {
    char b[160];
    const double a = std::fabs(f.latDeg);
    if (a < 3.0) std::snprintf(b, sizeof b, "both poles on the limb (tilt %.0f\xC2\xB0)", f.latDeg);
    else std::snprintf(b, sizeof b, "the %s pole tipped %.0f\xC2\xB0 toward us: the %s cap is in view",
                       f.latDeg > 0 ? "north" : "south", a, f.latDeg > 0 ? "north" : "south");
    return b;
}

// Mars turns once in 24 h 37 min 22.7 s: the central meridian moves this
// many degrees an hour. A feature a run should catch on the meridian
// is this far away in time.
inline constexpr double kCmDegPerHour = 350.891982443297 / 24.0;

}  // namespace raduk::sky::mars
