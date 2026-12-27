// grs_measure: the Great Red Spot's System II longitude measured from the
// owner's own stacks (phase 215.1).
//
//   1. The disc: centre, equatorial radius and polar axis found on rendered
//      discs (an independent renderer: each pixel's ray meets the tilted,
//      flattened globe), at two orientations, both ends of the axis north.
//   2. The spot: its distance from the central meridian and latitude, read
//      as the sky; the same disc mirrored reads the opposite distance;
//      north is the end the spot is south of.
//   3. Refusals: no spot, a mono image, a spot too near the limb, a disc
//      too small, no disc.
//   4. Mirrored or not: a run settles it (the right reading holds steady),
//      too short a run or one stack does not; the published fit picks the
//      nearer reading only when the other is far.
//   5. The moment: the UT stamp read from a stacker's path; none, or one
//      run into other digits, is no stamp.
//   6. The geometry: the sub-Earth latitude and the phase angle against
//      Meeus's lower-accuracy method (ch. 43), four dates.
//   7. The tool: folders searched for Jupiter stacks (25% chosen, sharpened
//      and Saturn left out, no stamp said), a run of three mirrored stacks
//      measured, compared with a fit and written; written again in place;
//      one stack with --mirrored.
//   8. The owner's own stack: the gallery's 2026-12-12 11:07.7 UT image.
//   9. The wiring: the app runs the tool and the Red Spot fit reads its file.
#include "core/GrsMeasureTool.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace G = raduk::sky::grs;
namespace T = raduk::core::grstool;
namespace IR = raduk::core::imageread;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static std::string F(const char* fmt, double a, double b = 0, double c = 0) {
    char s[160]; snprintf(s, sizeof s, fmt, a, b, c); return s;
}
static const double kPi = 3.14159265358979323846;
static double Rad(double d) { return d * kPi / 180.0; }
static double Deg(double r) { return r * 180.0 / kPi; }

// ── A rendered Jupiter ────────────────────────────────────────
struct Scene {
    int w = 400, h = 320;
    double cx = 201.3, cy = 158.7, a = 95.0;   // pixels
    double axisDeg = 63.0;                      // the polar axis, from +x toward +y
    int    northSign = -1;                      // which end of it is north
    bool   mirrored = false;
    double de = 2.0;                            // sub-Earth latitude, degrees
    double grsDLon = 20.0;                      // the spot east of the meridian, as the sky
    double grsLat = -22.5;
    bool   grs = true;
    bool   mono = false;
    double noise = 0.008;
    unsigned seed = 7;
};

struct Rgb { double r, g, b; };

static Rgb Colour(double lat, double dLon, const Scene& s) {
    Rgb c{ 0.86, 0.81, 0.71 };                                       // zones
    if (lat > 8 && lat < 18)   c = { 0.56, 0.43, 0.34 };             // NEB
    if (lat < -8 && lat > -19) c = { 0.58, 0.45, 0.35 };             // SEB
    if (lat > 24 && lat < 29)  c = { 0.70, 0.62, 0.55 };             // NTB
    if (lat < -29 && lat > -34) c = { 0.70, 0.63, 0.56 };            // STB
    if (std::fabs(lat) > 45)   c = { 0.62, 0.60, 0.56 };             // polar regions
    if (s.grs) {
        const double u = (dLon - s.grsDLon) / 6.5, v = (lat - s.grsLat) / 5.0;
        if (u * u + v * v <= 1.0) c = { 0.86, 0.46, 0.31 };
    }
    return c;
}

// Each pixel's ray meets the globe (flattened, tilted by de); the colour
// comes from where it lands. Independent of GrsMeasure's own projection,
// which goes the other way.
static IR::Image Render(const Scene& s) {
    IR::Image im;
    im.w = s.w; im.h = s.h; im.channels = s.mono ? 1 : 3; im.maxValue = 255.0f; im.format = "TEST";
    im.px.assign((size_t)s.w * s.h * im.channels, 0.0f);
    const double q = 1.0 - G::kJupiterFlattening;
    const double t = Rad(s.axisDeg);
    const double nx = s.northSign * std::cos(t), ny = s.northSign * std::sin(t);
    const double ex = s.mirrored ? -ny : ny, ey = s.mirrored ? nx : -nx;
    const double cd = std::cos(Rad(s.de)), sd = std::sin(Rad(s.de));
    std::mt19937 rng(s.seed);
    std::normal_distribution<double> gauss(0.0, s.noise);
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x) {
            Rgb acc{ 0, 0, 0 };
            for (int sy = 0; sy < 3; ++sy)
                for (int sx = 0; sx < 3; ++sx) {
                    const double px = x + (sx - 1) / 3.0, py = y + (sy - 1) / 3.0;
                    const double dx = px - s.cx, dy = py - s.cy;
                    const double X = (dx * ex + dy * ey) / s.a, Y = (dx * nx + dy * ny) / s.a;
                    const double A = sd * sd / (q * q) + cd * cd;
                    const double B = 2 * Y * cd * sd / (q * q) - 2 * Y * sd * cd;
                    const double C = X * X + Y * Y * cd * cd / (q * q) + Y * Y * sd * sd - 1.0;
                    const double disc = B * B - 4 * A * C;
                    Rgb c{ 0.02, 0.02, 0.025 };
                    if (disc >= 0) {
                        const double Z = (-B + std::sqrt(disc)) / (2 * A);
                        const double xb = X, yb = Y * cd + Z * sd, zb = -Y * sd + Z * cd;
                        const double latC = std::atan2(yb, std::hypot(xb, zb));
                        const double latG = Deg(std::atan(std::tan(latC) / (q * q)));
                        const double dLon = Deg(std::atan2(xb, zb));
                        double nX = xb, nY = yb / (q * q), nZ = zb;
                        const double nl = std::sqrt(nX * nX + nY * nY + nZ * nZ);
                        const double mu = (nY * sd + nZ * cd) / nl;
                        const Rgb k = Colour(latG, dLon, s);
                        const double ld = std::pow((std::max)(0.0, mu), 0.6);
                        c = { 0.02 + k.r * ld, 0.02 + k.g * ld, 0.025 + k.b * ld };
                    }
                    acc.r += c.r; acc.g += c.g; acc.b += c.b;
                }
            const double r = acc.r / 9 + gauss(rng), g = acc.g / 9 + gauss(rng), b = acc.b / 9 + gauss(rng);
            float* p = &im.px[((size_t)y * s.w + x) * im.channels];
            if (s.mono) p[0] = (float)(255.0 * (r + g + b) / 3.0);
            else { p[0] = (float)(255.0 * r); p[1] = (float)(255.0 * g); p[2] = (float)(255.0 * b); }
        }
    return im;
}

static G::RgbView View(const IR::Image& im) { return { im.w, im.h, im.channels, im.px.data(), im.maxValue }; }
static double AxisErr(double a, double b) { double d = std::fabs(std::fmod(a - b + 360.0, 180.0)); return (std::min)(d, 180.0 - d); }

static double Jd(int y, int m, int d, double hours) {
    const int a = (14 - m) / 12, yy = y + 4800 - a, mm = m + 12 * a - 3;
    const long jdn = d + (153 * mm + 2) / 5 + 365L * yy + yy / 4 - yy / 100 + yy / 400 - 32045;
    return (double)jdn - 0.5 + hours / 24.0;
}

// Meeus ch. 43, the lower-accuracy method: DE and psi (the phase angle).
static void Meeus(double jdUt, double& de, double& psi) {
    const double d = jdUt + raduk::sky::DELTA_T_SEC / 86400.0 - 2451545.0;
    const double V = 172.74 + 0.00111588 * d, M = 357.529 + 0.9856003 * d;
    const double N = 20.020 + 0.0830853 * d + 0.329 * std::sin(Rad(V));
    const double J = 66.115 + 0.9025179 * d - 0.329 * std::sin(Rad(V));
    const double A = 1.915 * std::sin(Rad(M)) + 0.020 * std::sin(Rad(2 * M));
    const double B = 5.555 * std::sin(Rad(N)) + 0.168 * std::sin(Rad(2 * N));
    const double K = J + A - B;
    const double R = 1.00014 - 0.01671 * std::cos(Rad(M)) - 0.00014 * std::cos(Rad(2 * M));
    const double r = 5.20872 - 0.25208 * std::cos(Rad(N)) - 0.00611 * std::cos(Rad(2 * N));
    const double D = std::sqrt(r * r + R * R - 2 * r * R * std::cos(Rad(K)));
    psi = Deg(std::asin(R / D * std::sin(Rad(K))));
    const double lam = 34.35 + 0.083091 * d + 0.329 * std::sin(Rad(V)) + B;
    const double DS = 3.12 * std::sin(Rad(lam + 42.8));
    de = DS - 2.22 * std::sin(Rad(psi)) * std::cos(Rad(lam + 22)) - 1.30 * (r - D) / D * std::sin(Rad(lam - 100.5));
}

static std::string Slurp(const std::vector<std::string>& paths) {
    for (const auto& p : paths) {
        std::ifstream in(p, std::ios::binary);
        if (!in) continue;
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    return "";
}
static std::string Here() {
    std::string here = __FILE__;
    const size_t slash = here.find_last_of("/\\");
    return slash == std::string::npos ? std::string(".") : here.substr(0, slash);
}

int main() {
    printf("1. The disc\n");
    {
        Scene s;
        const IR::Image im = Render(s);
        const G::Disc d = G::FitDisc(View(im));
        Check(d.ok, "a disc found", d.why);
        Check(std::fabs(d.cx - s.cx) < 0.4 && std::fabs(d.cy - s.cy) < 0.4, "its centre within 0.4 px",
              F("(%.2f, %.2f)", d.cx, d.cy));
        Check(std::fabs(d.a - s.a) < 0.8, "its equatorial radius within 0.8 px", F("%.2f px", d.a));
        Check(AxisErr(d.axisDeg, s.axisDeg) < 1.5, "its polar axis from the belts within 1.5 deg", F("%.2f deg", d.axisDeg));
        Check(d.limbRms < 0.5, "the limb fits", F("rms %.2f px", d.limbRms));
        Scene s2 = s; s2.axisDeg = 150.0; s2.northSign = 1; s2.cx = 190.6; s2.cy = 170.2; s2.a = 80.0; s2.de = -3.0;
        const G::Disc d2 = G::FitDisc(View(Render(s2)));
        Check(d2.ok && AxisErr(d2.axisDeg, 150.0) < 1.5 && std::fabs(d2.a - 80.0) < 0.8 &&
              std::fabs(d2.cx - s2.cx) < 0.4 && std::fabs(d2.cy - s2.cy) < 0.4,
              "another orientation and size", F("axis %.2f, a %.2f", d2.axisDeg, d2.a));
    }

    printf("2. The spot\n");
    {
        Scene s;
        const IR::Image im = Render(s);
        const G::Disc d = G::FitDisc(View(im));
        const G::Spot sp = G::FindSpot(View(im), d, s.de);
        Check(sp.ok, "found", sp.why);
        Check(std::fabs(sp.dLonSky - 20.0) < 0.8, "20 deg east of the meridian, within 0.8", F("%.2f deg", sp.dLonSky));
        Check(std::fabs(sp.latG - s.grsLat) < 1.0, "at 22.5 deg south, within 1.0", F("%.2f deg", sp.latG));
        const double t = Rad(s.axisDeg);
        Check(sp.northX * s.northSign * std::cos(t) + sp.northY * s.northSign * std::sin(t) > 0.99,
              "north is the end the spot is south of");
        Check(sp.snr > 8.0 && sp.contrast > 0.05, "it stands clear", F("s/n %.1f, contrast %.3f", sp.snr, sp.contrast));

        Scene m = s; m.mirrored = true;
        const IR::Image mi = Render(m);
        const G::Spot ms = G::FindSpot(View(mi), G::FitDisc(View(mi)), m.de);
        Check(ms.ok && std::fabs(ms.dLonSky + 20.0) < 0.8, "the same disc mirrored reads 20 deg west, as the sky",
              F("%.2f deg", ms.dLonSky));

        Scene o = s; o.axisDeg = 150.0; o.northSign = 1; o.de = -3.0; o.grsDLon = -35.0; o.a = 80; o.cx = 190.6; o.cy = 170.2;
        const IR::Image oi = Render(o);
        const G::Spot os = G::FindSpot(View(oi), G::FitDisc(View(oi)), o.de);
        Check(os.ok && std::fabs(os.dLonSky + 35.0) < 1.0 && std::fabs(os.latG + 22.5) < 1.0,
              "35 deg west, another orientation, the sub-Earth point south", F("%.2f, %.2f", os.dLonSky, os.latG));
        const double to = Rad(o.axisDeg);
        Check(os.ok && os.northX * std::cos(to) + os.northY * std::sin(to) > 0.99, "north the other way there");
    }

    printf("3. Refusals\n");
    {
        Scene s; s.grs = false;
        IR::Image im = Render(s);
        G::Spot sp = G::FindSpot(View(im), G::FitDisc(View(im)), s.de);
        Check(!sp.ok, "no spot: none reported", sp.why);
        Scene mono; mono.mono = true;
        im = Render(mono);
        G::Disc dm = G::FitDisc(View(im));
        sp = G::FindSpot(View(im), dm, mono.de);
        Check(dm.ok && !sp.ok && sp.why.find("colour") != std::string::npos, "a mono image: the disc, but no spot", sp.why);
        Scene limb; limb.grsDLon = 72.0;
        im = Render(limb);
        sp = G::FindSpot(View(im), G::FitDisc(View(im)), limb.de);
        Check(!sp.ok, "a spot 72 deg from the meridian: not measured", sp.why);
        Scene tiny; tiny.a = 10.0; tiny.w = 80; tiny.h = 64; tiny.cx = 40; tiny.cy = 32;
        G::Disc dt = G::FitDisc(View(Render(tiny)));
        Check(!dt.ok, "a disc 10 px across: refused", dt.why);
        IR::Image dark; dark.w = 100; dark.h = 80; dark.channels = 3; dark.maxValue = 255; dark.px.assign(100 * 80 * 3, 5.0f);
        G::Disc dd = G::FitDisc(View(dark));
        Check(!dd.ok, "no disc: refused", dd.why);
    }

    printf("4. Mirrored or not\n");
    {
        const double t0 = Jd(2026, 12, 27, 8.5), lon = 99.4;
        auto readings = [&](bool mirrored, double spanMin, int n) {
            std::vector<G::RunReading> v;
            for (int i = 0; i < n; ++i) {
                const double jd = t0 + (n > 1 ? spanMin * i / (n - 1) : 0.0) / 1440.0;
                const double cm = raduk::sky::jupiter::CentralMeridians(jd).sysII;
                const double dSky = G::Wrap180(lon - cm) * (mirrored ? -1.0 : 1.0) + 0.3 * std::sin(i * 2.1);
                v.push_back({ jd, G::Norm360d(cm + dSky), G::Norm360d(cm - dSky) });
            }
            return v;
        };
        G::ParityVerdict v = G::ParityFromRun(readings(false, 7.0, 3));
        Check(v.parity == G::Parity::Sky, "a 7 min run as the sky: as the sky", F("%+.2f / %+.2f deg/min", v.slopeSky, v.slopeMirrored));
        v = G::ParityFromRun(readings(true, 7.0, 3));
        Check(v.parity == G::Parity::Mirrored, "the same run mirrored: mirrored", F("%+.2f / %+.2f deg/min", v.slopeSky, v.slopeMirrored));
        Check(std::fabs(std::fabs(v.slopeSky) - 2 * G::kSysIIDegPerMin) < 0.2, "the wrong reading runs at twice the meridian's rate",
              F("%.2f deg/min", v.slopeSky));
        v = G::ParityFromRun(readings(false, 2.0, 3));
        Check(v.parity == G::Parity::Unknown, "a 2 min run: open", v.why);
        v = G::ParityFromRun(readings(false, 0.0, 1));
        Check(v.parity == G::Parity::Unknown, "one stack: open", v.why);
        Check(G::ParityFromFit(99.0, 85.0, 98.4) == G::Parity::Sky, "the fit picks the near reading (99 of 99 and 85)");
        Check(G::ParityFromFit(97.5, 98.9, 98.4) == G::Parity::Unknown, "both near the fit: open");
        Check(G::ParityFromFit(60.0, 140.0, 98.4) == G::Parity::Unknown, "neither near: open");
    }

    printf("5. The moment\n");
    {
        const double jd = G::JdFromWinJuposStamp(
            "D:\\Cap\\2026-12-27-0835_2-Jupiter_20261227_013511_Light_640x480_16bit_0001_AS\\AS_P25\\2026-12-27-0835_2-Jupiter_x.tif");
        Check(std::fabs(jd - Jd(2026, 12, 27, 8 + 35.2 / 60.0)) < 1e-7, "08:35.2 UT on 2026-12-27, from the stacker's path", F("%.6f", jd));
        Check(G::JdFromWinJuposStamp("D:\\Cap\\Jupiter_20261227_013511_Light.tif") == 0.0, "no stamp: none");
        Check(G::JdFromWinJuposStamp("x12026-12-27-0835_2-Jupiter.tif") == 0.0, "a stamp run into other digits: none");
    }

    printf("6. The geometry\n");
    {
        const double dates[4][4] = { {2026, 12, 12, 11.128}, {2027, 2, 10, 0}, {2026, 6, 1, 0}, {2027, 8, 1, 0} };
        double worstDe = 0, worstPsi = 0;
        for (const auto& dt : dates) {
            const double jd = Jd((int)dt[0], (int)dt[1], (int)dt[2], dt[3]);
            double de = 0, psi = 0;
            Meeus(jd, de, psi);
            const auto m = T::MomentAt(jd);
            worstDe = (std::max)(worstDe, std::fabs(m.deDeg - de));
            worstPsi = (std::max)(worstPsi, std::fabs(m.phaseDeg - std::fabs(psi)));
        }
        Check(worstDe < 0.2, "the sub-Earth latitude within 0.2 deg of Meeus, four dates", F("worst %.3f deg", worstDe));
        Check(worstPsi < 0.3, "the phase angle within 0.3 deg of Meeus", F("worst %.3f deg", worstPsi));
        const auto m = T::MomentAt(Jd(2026, 12, 12, 11.128));
        Check(m.sunPaDeg > 60 && m.sunPaDeg < 140, "before opposition the Sun is east of Jupiter on the sky", F("PA %.1f deg", m.sunPaDeg));
    }

    printf("7. The tool\n");
    {
        namespace fs = std::filesystem;
        const fs::path root = fs::temp_directory_path() / ("grs_measure_test_" + std::to_string((long)std::rand()));
        fs::remove_all(root);
        auto touch = [](const fs::path& p) { fs::create_directories(p.parent_path()); std::ofstream(p) << "x"; };
        const double times[3] = { 8 + 31.0 / 60, 8 + 34.5 / 60, 8 + 38.0 / 60 };
        const char* stamps[3] = { "2026-12-27-0831_0", "2026-12-27-0834_5", "2026-12-27-0838_0" };
        std::map<std::string, IR::Image> images;
        const double truth = 99.4;
        for (int i = 0; i < 3; ++i) {
            const std::string rec = std::string(stamps[i]) + "-Jupiter_20261227_0130" + std::to_string(10 + i) + "_Light_640x480_16bit_0001";
            const fs::path p25 = root / "caps" / (rec + "_AS") / "AS_P25" / (rec + ".tif");
            touch(p25);
            touch(root / "caps" / (rec + "_AS") / "AS_P50" / (rec + ".tif"));
            touch(root / "caps" / (rec + "_AS") / "AS_P25" / (rec + "_conv.tif"));
            const double jd = Jd(2026, 12, 27, times[i]);
            const auto mo = T::MomentAt(jd);
            Scene s; s.mirrored = true; s.de = mo.deDeg; s.grsDLon = G::Wrap180(truth - mo.cmII); s.seed = 11 + i;
            s.axisDeg = 63.0 + i * 1.5;   // the field turns on an alt-az mount
            images[p25.string()] = Render(s);
        }
        touch(root / "caps" / "2026-12-27-0840_0-Saturn_x_AS" / "AS_P25" / "2026-12-27-0840_0-Saturn_x.tif");
        touch(root / "caps" / "Jupiter_nostamp_AS" / "AS_P25" / "Jupiter_nostamp.tif");
        // A published table: a steady drift through the spot's place.
        fs::create_directories(root / "data");
        {
            std::ofstream t(T::TableFile((root / "data").string()));
            t << G::CsvHeader();
            for (int k = 0; k < 60; ++k) {
                G::Measure m;
                m.jd = Jd(2026, 12, 20, 12) - 2.0 * k;
                m.lon2 = G::Norm360d(truth - 0.053 * (Jd(2026, 12, 27, 8.6) - m.jd));
                m.kind = "centre"; m.source = "JUPOS"; m.who = "test";
                t << G::CsvLine(m) << "\n";
            }
        }
        auto read = [&](const std::string& p, IR::Image& im, std::string& err) {
            auto f = images.find(p);
            if (f == images.end()) { err = "not a test image: " + p; return false; }
            im = f->second; return true;
        };
        T::Out o;
        int rc = T::Run({ (root / "caps").string(), "--data", (root / "data").string(), "--write" }, o, read);
        printf("%s", o.text.c_str());
        Check(rc == 0, "three stacks measured");
        Check(o.text.find("3 Jupiter stacks") != std::string::npos, "25% taken, the 50% stack, the sharpened copy and Saturn left out");
        Check(o.text.find("no UT stamp") != std::string::npos, "a stack without a stamp said so");
        Check(o.text.find("the run, 3 stacks") != std::string::npos && o.text.find("mirrored, from the run") != std::string::npos,
              "the run says mirrored");
        const auto rows = T::ReadCsv(T::OwnImagesFile((root / "data").string()));
        double worst = 0;
        for (const auto& r : rows) worst = (std::max)(worst, std::fabs(G::Wrap180(r.lon2 - truth)));
        Check(rows.size() == 3 && worst < 1.0, "written: three rows within 1 deg of the spot", F("%.0f rows, worst %.2f deg", (double)rows.size(), worst));
        Check(!rows.empty() && rows[0].source == "image" && rows[0].who.find(".tif") != std::string::npos, "source image, named by the stack");
        Check(o.text.find("the published fit says") != std::string::npos, "each compared with the published fit");
        T::Out o2;
        T::Run({ (root / "caps").string(), "--data", (root / "data").string(), "--write" }, o2, read);
        Check(T::ReadCsv(T::OwnImagesFile((root / "data").string())).size() == 3, "written again: the same three rows, replaced");

        // One stack, mirrored set by hand.
        T::Out o3;
        const std::string one = images.begin()->first;
        rc = T::Run({ one, "--mirrored", "yes" }, o3, read);
        printf("%s", o3.text.c_str());
        Check(rc == 0 && o3.text.find("from --mirrored yes") != std::string::npos, "one stack, --mirrored yes: measured");
        Check(o3.text.find("not written") != std::string::npos, "without --write, nothing is written");
        T::Out o4;
        rc = T::Run({ one }, o4, read);
        Check(rc == 1 && o4.text.find("open") != std::string::npos, "one stack, nothing to say mirrored or not: not kept", "");
        T::Out o5;
        Check(T::Run({}, o5) == 2 && T::Run({ one, "--mirrored", "maybe" }, o5) == 2, "bad arguments refused");
        fs::remove_all(root);
    }

    printf("8. The owner's own stack (gallery, 2026-12-12 11:07.7 UT)\n");
    {
        IR::Image im; std::string err; bool read = false;
        for (const std::string& p : { Here() + "/../gallery/images/2026-12-12_jupiter_great-red-spot.png",
                                      std::string("gallery/images/2026-12-12_jupiter_great-red-spot.png"),
                                      std::string("../gallery/images/2026-12-12_jupiter_great-red-spot.png") })
            if (IR::Read(p, im, err)) { read = true; break; }
        if (!read) {
            printf("  [SKIP] the gallery image is not reachable from here (%s)\n", err.c_str());
        } else {
            const auto m = T::MomentAt(Jd(2026, 12, 12, 11 + 7.7 / 60.0));
            const G::Reading r = G::MeasureStack(View(im), m);
            Check(r.ok, "measured", r.why);
            Check(r.disc.limbRms < 1.5, "its limb fits", F("rms %.2f px", r.disc.limbRms));
            Check(r.latG < -20.0 && r.latG > -25.5, "the spot between 20 and 25.5 deg south", F("%.2f deg", r.latG));
            Check(r.spot.snr > 8.0, "clear of its surroundings", F("s/n %.1f", r.spot.snr));
            // A consistency check, not a truth: the app's JUPOS fit put the
            // transit of 2026-12-27 at 01:34 MST (System II about 99.4), and
            // the drift is about 1.6 deg a month, so about 98.6 on Dec 12.
            const double mid = G::Norm360d(r.lonSky + G::Wrap180(r.lonMirrored - r.lonSky) / 2.0);
            Check(std::fabs(G::Wrap180(mid - 98.6)) < 4.0, "both readings near the published longitude for the date",
                  F("as the sky %.1f, mirrored %.1f", r.lonSky, r.lonMirrored));
        }
    }

    printf("9. The wiring\n");
    {
        const std::string mainCpp = Slurp({ Here() + "/../src/main.cpp", "src/main.cpp", "../src/main.cpp" });
        const std::string desk = Slurp({ Here() + "/../src/core/GrsDesk.h", "src/core/GrsDesk.h", "../src/core/GrsDesk.h" });
        Check(!mainCpp.empty() && mainCpp.find("name == \"grs_measure\"") != std::string::npos &&
              mainCpp.find("grstool::AppDefaults().dataFolder = raduk::core::GrsDesk::Folder()") != std::string::npos,
              "the app runs grs_measure on the Red Spot table's folder");
        Check(!desk.empty() && desk.find("grs_own_images.csv") != std::string::npos && desk.find("m.source = \"image\"") != std::string::npos,
              "the Red Spot fit reads the tool's file, source image");
    }

    printf("\n%s (%d failure%s)\n", g_fail ? "FAILED" : "PASSED", g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
