// mars_face: which side of Mars faces us (backlog 1.19, Mars readiness).
//
//   1. The central meridian, sub-Earth latitude and the pole's position
//      angle against JPL Horizons, geocentre, for the 2027 apparition
//      (every 15 days January to April, and three times on opposition
//      night) and for the 2025 opposition: a different tilt.
//   2. The meridian turns 14.62 degrees an hour.
//   3. The features in view: Syrtis Major and Hellas when the meridian is
//      near 290, not Solis Lacus; nearest the middle first; nothing on the
//      far side; the following side positive.
//   4. The tilt in words.
//
// Horizons, fetched 2026-12-27 (observer table, target 499, centre 500@399,
// quantities 13 angular diameter, 14 observer sub-longitude and latitude,
// 17 north pole position angle, 24 phase angle). ObsSub-LON is west
// longitude for Mars ("IAU_MARS {West-longitude positive}"), ObsSub-LAT
// planetodetic.
#include "sky/MarsFace.h"
#include "sky/SkyObject.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace M = raduk::sky::mars;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    std::printf("  [%s] %-58s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// Julian date of a Gregorian UT date (Meeus 7.1).
static double Jd(int y, int m, double d) {
    if (m <= 2) { y -= 1; m += 12; }
    const int A = y / 100, B = 2 - A + A / 4;
    return std::floor(365.25 * (y + 4716)) + std::floor(30.6001 * (m + 1)) + d + B - 1524.5;
}
static double AngDiff(double a, double b) { return std::fabs(std::fmod(a - b + 540.0, 360.0) - 180.0); }

struct Hz { int y, m; double d; double diam, lon, lat, npa; };   // npa < 0: not fetched

int main() {
    std::printf("mars_face\n");

    // 1. Against Horizons.
    const Hz k[] = {
        {2027, 1,  1.0,   10.24850, 239.998418, 22.930748, -1},
        {2027, 1, 16.0,   11.64474, 103.147043, 22.446616, -1},
        {2027, 1, 31.0,   12.97051, 329.352827, 21.684296, -1},
        {2027, 2, 15.0,   13.75728, 198.146483, 20.703411, -1},
        {2027, 3,  2.0,   13.59078,  67.612909, 19.740866, -1},
        {2027, 3, 17.0,   12.57829, 295.430364, 19.218683, -1},
        {2027, 4,  1.0,   11.21359, 160.362854, 19.422123, -1},
        {2027, 2, 19.125, 13.81300, 207.288196, 20.420920, 10.6864},
        {2027, 2, 19.25,  13.81347, 251.201832, 20.412448, 10.6557},
        {2027, 2, 19.375, 13.81387, 295.115466, 20.403983, 10.6250},
        {2025, 1, 16.0,   14.55173, 316.444487, 10.357539, 348.6878},
        {2025, 1, 17.0,   14.53197, 307.703977, 10.192570, 348.4403},
    };
    double worstCm = 0, worstLat = 0, worstPa = 0, worstDiam = 0;
    for (const Hz& h : k) {
        const double jd = Jd(h.y, h.m, h.d);
        const M::Face f = M::FaceAt(jd);
        const auto sz = raduk::sky::PlanetApparentSizeAt("Mars", jd);
        char what[64], det[160];
        std::snprintf(what, sizeof what, "%04d-%02d-%05.2f: meridian and latitude", h.y, h.m, h.d);
        const double dc = AngDiff(f.cmDeg, h.lon), dl = std::fabs(f.latDeg - h.lat);
        std::snprintf(det, sizeof det, "CM %.3f vs %.3f (%.3f), lat %.3f vs %.3f (%.3f)", f.cmDeg, h.lon, dc, f.latDeg, h.lat, dl);
        // 0.02 degree is 5 seconds of Mars's turning; the model agrees to 0.005.
        Check(f.valid && dc < 0.02 && dl < 0.02, what, det);
        worstCm = std::fmax(worstCm, dc); worstLat = std::fmax(worstLat, dl);
        worstDiam = std::fmax(worstDiam, std::fabs(sz.discArcsec - h.diam));
        if (h.npa >= 0) {
            // Horizons gives the angle in the frame of date; this is J2000,
            // which precession turns by a few tenths of a degree in 27 years.
            const double dp = AngDiff(f.polePADeg, h.npa);
            std::snprintf(det, sizeof det, "%.2f vs %.2f", f.polePADeg, h.npa);
            Check(dp < 0.6, "  the north pole's position angle", det);
            worstPa = std::fmax(worstPa, dp);
        }
    }
    {
        char det[160];
        std::snprintf(det, sizeof det, "worst: CM %.3f, lat %.3f, pole %.2f deg, diameter %.3f\"", worstCm, worstLat, worstPa, worstDiam);
        // The apparent size path (phase 94.2) is what sizes the ROI for
        // 1.19's small window, so it is held to Horizons here too.
        Check(worstDiam < 0.02, "the disc's diameter agrees with Horizons", det);
    }
    {
        // Latitude sign: the 2027 apparition shows the north pole.
        const M::Face f = M::FaceAt(Jd(2027, 2, 19.25));
        Check(f.latDeg > 15 && f.latCentricDeg < f.latDeg, "north pole toward us; planetocentric below planetodetic");
    }

    // 2. The rotation rate.
    {
        const double jd = Jd(2027, 2, 19.25);
        const double a = M::FaceAt(jd).cmDeg, b = M::FaceAt(jd + 1.0 / 24.0).cmDeg;
        const double rate = std::fmod(b - a + 360.0, 360.0);
        char det[64]; std::snprintf(det, sizeof det, "%.3f deg in an hour", rate);
        Check(std::fabs(rate - M::kCmDegPerHour) < 0.02, "the meridian turns about 14.6 degrees an hour", det);
    }

    // 3. Features in view. CM 295 on opposition night, 09:00 UT.
    {
        const M::Face f = M::FaceAt(Jd(2027, 2, 19.375));
        const auto v = M::FeaturesInView(f);
        bool syrtis = false, hellas = false, solis = false;
        for (const auto& iv : v) {
            const std::string n = iv.feature->name;
            if (n == "Syrtis Major") syrtis = true;
            if (n == "Hellas") hellas = true;
            if (n == "Solis Lacus") solis = true;
            Check(iv.fromCentreDeg <= 65.0, "  " + n + " is on the near side");
        }
        Check(!v.empty() && std::string(v.front().feature->name) == "Syrtis Major", "Syrtis Major is nearest the middle at CM 295");
        Check(syrtis && hellas && !solis, "Syrtis Major and Hellas in view, Solis Lacus not");
        for (size_t i = 1; i < v.size(); ++i)
            Check(v[i].fromCentreDeg >= v[i - 1].fromCentreDeg, "  nearest the middle first");
        // Utopia (250 W) is past the meridian (CM 295): on the preceding side.
        for (const auto& iv : v)
            if (std::string(iv.feature->name) == "Utopia")
                Check(iv.lonFromCmDeg < 0, "Utopia, west of the meridian, is on the preceding side");
        // Hellas is far south and the north pole tips toward us: further
        // from the middle than its longitude alone would say.
        for (const auto& iv : v)
            if (std::string(iv.feature->name) == "Hellas")
                Check(iv.fromCentreDeg > 55, "Hellas is foreshortened with the north pole toward us");
    }
    {
        const M::Face f = M::FaceAt(Jd(2027, 2, 15.0));   // CM 198
        bool cimmerium = false, syrtis = false;
        for (const auto& iv : M::FeaturesInView(f)) {
            if (std::string(iv.feature->name) == "Mare Cimmerium") cimmerium = true;
            if (std::string(iv.feature->name) == "Syrtis Major") syrtis = true;
        }
        Check(cimmerium && !syrtis, "at CM 198: Mare Cimmerium in view, Syrtis Major round the back");
    }

    // 4. Words.
    {
        M::Face f; f.valid = true; f.latDeg = 20.4;
        Check(M::TiltWords(f).find("north pole tipped 20") != std::string::npos &&
              M::TiltWords(f).find("north cap is in view") != std::string::npos, "the tilt in words", M::TiltWords(f));
        f.latDeg = -12.0;
        Check(M::TiltWords(f).find("south cap") != std::string::npos, "a southern tilt names the south cap");
        f.latDeg = 1.0;
        Check(M::TiltWords(f).find("both poles") != std::string::npos, "an equator-on Mars says so");
    }

    std::printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
