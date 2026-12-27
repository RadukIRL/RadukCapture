#pragma once
// ============================================================
//  GrsMeasure.h -- phase 215.1: the Great Red Spot's System II
//  longitude, measured from one of the owner's own stacked images
//
//  The owner, 2026-12-27: "we need to get building on that GRS tracker".
//  Phase 225 fits the spot's drift from JUPOS's published measurements;
//  this measures it from his own stacks, so his nights join that table
//  (source "image") and every one is a check on the published fit.
//
//  One stack, its UT midpoint, the central meridian (System II) and the
//  sub-Earth latitude at that moment, in; out: where the spot is.
//
//    FitDisc      the disc: the largest bright blob; its limb found along
//                 720 rays at 30% of the limb's height, sub-pixel; the polar
//                 axis from the belts (the luminance's structure tensor
//                 over the inner disc: the belts run along the equator, so
//                 the brightness changes along the axis); then a circle fit
//                 in the axis frame with the polar direction stretched by
//                 1/(1-f), Jupiter's flattening fixed (0.06487, IAU).
//    FindSpot     the disc sampled onto a latitude-longitude grid around
//                 the central meridian (orthographic, oblate, tilted by the
//                 sub-Earth latitude), redness (R-B)/(R+G+B) on that grid,
//                 and the spot found as the place in the South Tropical
//                 band (planetographic -30 to -14 deg) whose red excess over
//                 the same latitudes either side is largest. Done for both
//                 ends of the axis as north; the better one is south's
//                 answer, because the spot is in the south.
//
//  What one image cannot say: whether it is mirrored. An SCT straight
//  through does not mirror, but the camera's readout and the stacker can,
//  and nothing in the frame shows it, so the answer is two longitudes:
//  CM + d (as the sky looks) and CM - d (mirrored). They differ by twice
//  the spot's distance from the meridian. Resolved, best first, by
//    ParityFromRun   two stacks or more of one session, at least 4 min
//                    apart: in System II the spot stands still (a fraction
//                    of a degree a day), so the right reading holds steady
//                    while the wrong one runs at twice the meridian's rate,
//                    1.21 deg a minute;
//    a setting       rig.ini GrsImageMirrored=yes|no, once it is known;
//    the fit         the reading within 6 deg of the published fit when
//                    the other is not, said so in the row.
//
//  Limits, stated rather than hidden: the spot's latitude band and size
//  are recalled figures (about 22 deg south, about 12 by 9 deg); a stack
//  past its derotation limit smears it; the spot found must stand clear of
//  its surroundings (a contrast and a signal-to-noise floor) or nothing is
//  reported. Pure: tests/grs_measure.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

namespace raduk::sky::grs {

inline constexpr double kJupiterFlattening = 0.06487;   // IAU 2015, 1 - 66854/71492
inline constexpr double kSysIIDegPerMin   = 360.0 / 595.677;

namespace meas {
inline constexpr double kPi = 3.14159265358979323846;
inline double Rad(double d) { return d * kPi / 180.0; }
inline double Deg(double r) { return r * 180.0 / kPi; }
inline double Wrap180m(double a) {
    a = std::fmod(a + 180.0, 360.0);
    if (a < 0) a += 360.0;
    return a - 180.0;
}
inline double Norm360m(double a) { a = std::fmod(a, 360.0); return a < 0 ? a + 360.0 : a; }
inline double MedianOf(std::vector<double> v) {
    if (v.empty()) return 0.0;
    const size_t m = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + m, v.end());
    double x = v[m];
    if (v.size() % 2 == 0) {
        std::nth_element(v.begin(), v.begin() + m - 1, v.end());
        x = 0.5 * (x + v[m - 1]);
    }
    return x;
}
}  // namespace meas

// An image as the measurer wants it: interleaved, any full scale.
struct RgbView {
    int w = 0, h = 0, channels = 0;   // 1 or 3
    const float* px = nullptr;
    float maxValue = 1.0f;
};

struct Disc {
    bool ok = false;
    std::string why;            // when !ok
    double cx = 0, cy = 0;      // centre, pixels (x right, y down)
    double a = 0;               // equatorial radius, pixels
    double axisX = 0, axisY = 0;   // unit vector along the polar axis, pixels (sign open)
    double axisDeg = 0;         // that axis's angle, from +x toward +y, 0..180
    double coherence = 0;       // how strongly the belts set the axis, 0..1
    double limbRms = 0;         // the limb fit's rms, pixels
    int    limbPoints = 0;
    double background = 0, noise = 0;   // luminance, 0..1
};

namespace meas {

inline float Lum(const RgbView& im, int x, int y) {
    const float* p = im.px + ((size_t)y * im.w + x) * im.channels;
    if (im.channels >= 3) return (p[0] + p[1] + p[2]) / (3.0f * im.maxValue);
    return p[0] / im.maxValue;
}

inline double Bilin(const std::vector<float>& L, int w, int h, double x, double y) {
    if (x < 0 || y < 0 || x > w - 1.001 || y > h - 1.001) return -1.0;
    const int x0 = (int)x, y0 = (int)y;
    const double fx = x - x0, fy = y - y0;
    const float* r0 = &L[(size_t)y0 * w + x0];
    const float* r1 = r0 + w;
    return (r0[0] * (1 - fx) + r0[1] * fx) * (1 - fy) + (r1[0] * (1 - fx) + r1[1] * fx) * fy;
}

// Separable smoothing, a binomial 1-4-6-4-1 kernel (about sigma 1).
inline void Smooth(std::vector<float>& L, int w, int h) {
    std::vector<float> t(L.size());
    const float k[5] = { 1, 4, 6, 4, 1 };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float s = 0, ws = 0;
            for (int i = -2; i <= 2; ++i) {
                const int xx = x + i;
                if (xx < 0 || xx >= w) continue;
                s += k[i + 2] * L[(size_t)y * w + xx]; ws += k[i + 2];
            }
            t[(size_t)y * w + x] = s / ws;
        }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float s = 0, ws = 0;
            for (int i = -2; i <= 2; ++i) {
                const int yy = y + i;
                if (yy < 0 || yy >= h) continue;
                s += k[i + 2] * t[(size_t)yy * w + x]; ws += k[i + 2];
            }
            L[(size_t)y * w + x] = s / ws;
        }
}

// Circle through points by algebraic least squares (Kasa). False when
// the system is degenerate.
inline bool CircleFit(const std::vector<double>& u, const std::vector<double>& v, double& uc, double& vc, double& r) {
    // Minimise sum (u^2 + v^2 + D u + E v + F)^2.
    double S[3][3] = {}, b[3] = {};
    for (size_t i = 0; i < u.size(); ++i) {
        const double row[3] = { u[i], v[i], 1.0 };
        const double z = -(u[i] * u[i] + v[i] * v[i]);
        for (int p = 0; p < 3; ++p) {
            for (int q = 0; q < 3; ++q) S[p][q] += row[p] * row[q];
            b[p] += row[p] * z;
        }
    }
    // Gaussian elimination with partial pivoting.
    double A[3][4];
    for (int p = 0; p < 3; ++p) { for (int q = 0; q < 3; ++q) A[p][q] = S[p][q]; A[p][3] = b[p]; }
    for (int c = 0; c < 3; ++c) {
        int piv = c;
        for (int rr = c + 1; rr < 3; ++rr) if (std::fabs(A[rr][c]) > std::fabs(A[piv][c])) piv = rr;
        if (std::fabs(A[piv][c]) < 1e-12) return false;
        for (int q = 0; q < 4; ++q) std::swap(A[c][q], A[piv][q]);
        for (int rr = 0; rr < 3; ++rr) {
            if (rr == c) continue;
            const double f = A[rr][c] / A[c][c];
            for (int q = c; q < 4; ++q) A[rr][q] -= f * A[c][q];
        }
    }
    const double D = A[0][3] / A[0][0], E = A[1][3] / A[1][1], F = A[2][3] / A[2][2];
    uc = -D / 2.0; vc = -E / 2.0;
    const double r2 = uc * uc + vc * vc - F;
    if (!(r2 > 0)) return false;
    r = std::sqrt(r2);
    return true;
}

}  // namespace meas

// ── The disc ──────────────────────────────────────────────────
// The limb on the dark side of a gibbous disc is the terminator, not the
// edge (Jupiter's phase angle reaches about 11 deg, which takes up to 2%
// off the radius there). darkX, darkY: the direction, in pixels, away from
// the Sun; limb points within darkHalfDeg of it are left out of the fit.
// Zero leaves every point in.
inline Disc FitDisc(const RgbView& im, double darkX = 0.0, double darkY = 0.0, double darkHalfDeg = 0.0,
                    double flattening = kJupiterFlattening) {
    using namespace meas;
    Disc d;
    const int w = im.w, h = im.h;
    if (!im.px || w < 32 || h < 32 || (im.channels != 1 && im.channels != 3) || !(im.maxValue > 0)) {
        d.why = "no image"; return d;
    }
    std::vector<float> L((size_t)w * h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) L[(size_t)y * w + x] = Lum(im, x, y);

    // Background and noise from the border (5% each side).
    std::vector<double> border;
    const int bx = (std::max)(2, w / 20), by = (std::max)(2, h / 20);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (x < bx || x >= w - bx || y < by || y >= h - by) border.push_back(L[(size_t)y * w + x]);
    d.background = MedianOf(border);
    {
        std::vector<double> dev; dev.reserve(border.size());
        for (double v : border) dev.push_back(std::fabs(v - d.background));
        d.noise = 1.4826 * MedianOf(dev);
    }
    std::vector<double> all(L.begin(), L.end());
    std::nth_element(all.begin(), all.begin() + (size_t)(all.size() * 0.995), all.end());
    const double top = all[(size_t)(all.size() * 0.995)];
    if (!(top - d.background > 10.0 * d.noise + 1e-4)) { d.why = "no disc above the background"; return d; }
    const double thr = d.background + (std::max)(5.0 * d.noise, 0.2 * (top - d.background));

    // The largest 4-connected blob over the threshold.
    std::vector<int> label((size_t)w * h, 0);
    int best = 0, bestArea = 0, next = 0;
    std::vector<int> stack;
    for (int y0 = 0; y0 < h; ++y0)
        for (int x0 = 0; x0 < w; ++x0) {
            const size_t i0 = (size_t)y0 * w + x0;
            if (label[i0] || L[i0] < thr) continue;
            ++next; int area = 0;
            stack.assign(1, (int)i0); label[i0] = next;
            while (!stack.empty()) {
                const int i = stack.back(); stack.pop_back(); ++area;
                const int x = i % w, y = i / w;
                const int nb[4][2] = { {x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1} };
                for (auto& n : nb) {
                    if (n[0] < 0 || n[1] < 0 || n[0] >= w || n[1] >= h) continue;
                    const size_t j = (size_t)n[1] * w + n[0];
                    if (label[j] || L[j] < thr) continue;
                    label[j] = next; stack.push_back((int)j);
                }
            }
            if (area > bestArea) { bestArea = area; best = next; }
        }
    if (bestArea < 300) { d.why = "the disc is too small (fewer than 300 pixels)"; return d; }
    double sx = 0, sy = 0;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
        if (label[(size_t)y * w + x] == best) { sx += x; sy += y; }
    const double c0x = sx / bestArea, c0y = sy / bestArea, r0 = std::sqrt(bestArea / kPi);

    std::vector<float> S = L;
    Smooth(S, w, h);

    // The limb along rays. Limb darkening makes the edge much dimmer than
    // the middle, so the level is set by the edge's own height: first the
    // outermost place the ray falls through 15% of its peak, then the
    // brightest point just inside that, then the crossing of 30% of it.
    // Half of it lands inside the limb (the brightness falls toward zero
    // there): 2% small on a rendered disc, and a small radius stretches
    // every longitude off the meridian. 30% sits within 0.6% on that disc;
    // seeing blur pushes a low level outward, so lower still is not safer.
    std::vector<double> lx, ly;
    const double step = 0.25, rmin = 0.6 * r0, rmax = 1.45 * r0;
    for (int k = 0; k < 720; ++k) {
        const double t = k * kPi / 360.0, ux = std::cos(t), uy = std::sin(t);
        double peak = -1;
        std::vector<double> prof;
        for (double r = rmin; r <= rmax; r += step) {
            const double v = Bilin(S, w, h, c0x + r * ux, c0y + r * uy);
            prof.push_back(v);
            if (r <= 1.1 * r0 && v > peak) peak = v;
        }
        if (peak <= d.background) continue;
        const double low = d.background + 0.15 * (peak - d.background);
        int lowAt = -1;
        for (int i = (int)prof.size() - 2; i >= 0; --i)
            if (prof[i] >= low && prof[i + 1] < low && prof[i + 1] >= 0) { lowAt = i; break; }
        if (lowAt < 0) continue;
        double edgePeak = -1;
        const int back = (int)std::lround(0.15 * r0 / step);
        for (int i = (std::max)(0, lowAt - back); i <= lowAt; ++i) edgePeak = (std::max)(edgePeak, prof[i]);
        const double level = d.background + 0.3 * (edgePeak - d.background);
        // The last crossing from above to below, no farther out than the 15% one.
        int at = -1;
        for (int i = lowAt; i >= 0; --i)
            if (prof[i] >= level && prof[i + 1] < level && prof[i + 1] >= 0) { at = i; break; }
        if (at < 0) continue;
        const double f = (prof[at] - level) / (prof[at] - prof[at + 1]);
        const double r = rmin + (at + f) * step;
        if (darkHalfDeg > 0 && (darkX != 0 || darkY != 0)) {
            const double dn = std::sqrt(darkX * darkX + darkY * darkY);
            if ((ux * darkX + uy * darkY) / dn >= std::cos(Rad(darkHalfDeg))) continue;
        }
        lx.push_back(c0x + r * ux); ly.push_back(c0y + r * uy);
    }
    if (lx.size() < 120) { d.why = "the limb could not be traced"; return d; }

    // The polar axis from the belts: the structure tensor of the smoothed
    // luminance over the inner 0.65 of the disc. The dominant gradient
    // direction is across the belts, which is along the axis.
    double jxx = 0, jxy = 0, jyy = 0;
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            const double dx = x - c0x, dy = y - c0y;
            if (dx * dx + dy * dy > 0.65 * 0.65 * r0 * r0) continue;
            const float* p = &S[(size_t)y * w + x];
            const double gx = (p[1 - w] + 2 * p[1] + p[1 + w] - p[-1 - w] - 2 * p[-1] - p[-1 + w]) / 8.0;
            const double gy = (p[w - 1] + 2 * p[w] + p[w + 1] - p[-w - 1] - 2 * p[-w] - p[-w + 1]) / 8.0;
            jxx += gx * gx; jxy += gx * gy; jyy += gy * gy;
        }
    const double tr = jxx + jyy;
    if (!(tr > 0)) { d.why = "no belts to set the axis"; return d; }
    d.coherence = std::sqrt((jxx - jyy) * (jxx - jyy) + 4 * jxy * jxy) / tr;
    const double th = 0.5 * std::atan2(2 * jxy, jxx - jyy);
    d.axisX = std::cos(th); d.axisY = std::sin(th);
    d.axisDeg = Norm360m(Deg(th));
    if (d.axisDeg >= 180.0) d.axisDeg -= 180.0;

    // The limb in the axis frame, the polar direction stretched, fitted as
    // a circle; twice more without points 3 robust sigmas off.
    const double ex = -d.axisY, ey = d.axisX;   // along the equator
    const double k = 1.0 / (1.0 - flattening);
    std::vector<int> keep(lx.size(), 1);
    double uc = 0, vc = 0, a = r0;
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<double> u, v;
        for (size_t i = 0; i < lx.size(); ++i) {
            if (!keep[i]) continue;
            const double dx = lx[i] - c0x, dy = ly[i] - c0y;
            u.push_back(dx * ex + dy * ey);
            v.push_back((dx * d.axisX + dy * d.axisY) * k);
        }
        if (u.size() < 60 || !CircleFit(u, v, uc, vc, a)) { d.why = "the limb fit failed"; return d; }
        std::vector<double> res(lx.size(), 0.0), absr;
        for (size_t i = 0; i < lx.size(); ++i) {
            const double dx = lx[i] - c0x, dy = ly[i] - c0y;
            const double uu = dx * ex + dy * ey - uc, vv = (dx * d.axisX + dy * d.axisY) * k - vc;
            res[i] = std::sqrt(uu * uu + vv * vv) - a;
            if (keep[i]) absr.push_back(std::fabs(res[i]));
        }
        const double sig = 1.4826 * MedianOf(absr) + 0.1;
        double ss = 0; int n = 0;
        for (size_t i = 0; i < lx.size(); ++i) {
            keep[i] = std::fabs(res[i]) <= 3.0 * sig;
            if (keep[i]) { ss += res[i] * res[i]; ++n; }
        }
        d.limbRms = n ? std::sqrt(ss / n) : 0.0;
        d.limbPoints = n;
    }
    d.cx = c0x + uc * ex + vc / k * d.axisX;
    d.cy = c0y + uc * ey + vc / k * d.axisY;
    d.a = a;
    if (d.a < 15.0) { d.why = "the disc is too small to measure (radius under 15 pixels)"; return d; }
    d.ok = true;
    return d;
}

// ── The projection ────────────────────────────────────────────
// Where a point at planetographic latitude latG and longitude dLon east of
// the central meridian (degrees; east is the limb the spot rises at, so
// System II longitude = CM + dLon) falls in the image. north and east are
// unit vectors in pixel space; de is the sub-Earth latitude (degrees,
// planetocentric). mu receives the cosine of the angle to the line of
// sight (0 at the limb); false when the point is on the far side.
inline bool Project(const Disc& d, double nx, double ny, double ex, double ey, double de,
                    double latG, double dLon, double& px, double& py, double& mu,
                    double flattening = kJupiterFlattening) {
    using namespace meas;
    const double q = 1.0 - flattening;
    const double latC = std::atan(q * q * std::tan(Rad(latG)));
    const double b = d.a * q;
    const double c = std::cos(latC), s = std::sin(latC);
    const double r = d.a * b / std::sqrt(b * b * c * c + d.a * d.a * s * s);
    const double xb = r * c * std::sin(Rad(dLon)), yb = r * s, zb = r * c * std::cos(Rad(dLon));
    const double cd = std::cos(Rad(de)), sd = std::sin(Rad(de));
    const double X = xb, Y = yb * cd - zb * sd, Z = yb * sd + zb * cd;
    if (Z <= 0) return false;
    mu = Z / r;
    px = d.cx + X * ex + Y * nx;
    py = d.cy + X * ey + Y * ny;
    return true;
}

// ── The spot ──────────────────────────────────────────────────
struct Spot {
    bool ok = false;
    std::string why;
    double dLonSky = 0;     // east of the central meridian, as the sky looks (not mirrored)
    double latG = 0;        // planetographic, negative south
    double contrast = 0;    // red excess over the same latitudes either side
    double snr = 0;         // that excess over the band's spread
    bool   northIsAxisPlus = true;   // which end of Disc::axis is north
    double northX = 0, northY = 0;   // north in pixels (unmirrored reading)
};

struct SpotParams {
    double latMin = -30.0, latMax = -14.0;   // where the spot's centre may be
    double halfLon = 6.0, halfLat = 4.5;     // the spot's half size (recalled, about 12 x 9 deg)
    double ringFrom = 9.0, ringTo = 18.0;    // the comparison either side, longitude from centre
    double maxDLon = 60.0;                   // farther from the meridian is too foreshortened
    double minMu = 0.35;
    double step = 0.5;                       // grid, degrees
    double minContrast = 0.012;              // in (R-B)/(R+G+B)
    double minSnr = 5.0;
};

namespace meas {

struct Grid {
    int nLon = 0, nLat = 0;
    double lon0 = 0, lat0 = 0, step = 0.5;
    std::vector<float> red;     // NaN where not usable
    float At(int i, int j) const { return red[(size_t)j * nLon + i]; }
};

inline Grid SampleGrid(const RgbView& im, const Disc& d, double nx, double ny, double ex, double ey,
                       double de, const SpotParams& sp, const std::vector<float>& redImg) {
    Grid g;
    g.step = sp.step;
    g.lon0 = -(sp.maxDLon + sp.ringTo + sp.halfLon);
    g.lat0 = sp.latMin - sp.halfLat - 1.0;
    g.nLon = (int)std::lround(-2 * g.lon0 / g.step) + 1;
    g.nLat = (int)std::lround(((sp.latMax + sp.halfLat + 1.0) - g.lat0) / g.step) + 1;
    g.red.assign((size_t)g.nLon * g.nLat, std::nanf(""));
    for (int j = 0; j < g.nLat; ++j)
        for (int i = 0; i < g.nLon; ++i) {
            double px, py, mu;
            if (!Project(d, nx, ny, ex, ey, de, g.lat0 + j * g.step, g.lon0 + i * g.step, px, py, mu)) continue;
            if (mu < sp.minMu) continue;
            const double v = Bilin(redImg, im.w, im.h, px, py);
            if (v < -0.9) continue;
            g.red[(size_t)j * g.nLon + i] = (float)v;
        }
    return g;
}

struct Pick { double score = -1e9, dLon = 0, lat = 0, core = 0, ring = 0; bool ok = false; std::vector<double> scores; };

inline Pick Search(const Grid& g, const SpotParams& sp) {
    Pick p;
    const int hl = (int)std::lround(sp.halfLon / g.step), ht = (int)std::lround(sp.halfLat / g.step);
    const int r0 = (int)std::lround(sp.ringFrom / g.step), r1 = (int)std::lround(sp.ringTo / g.step);
    for (int j = 0; j < g.nLat; ++j) {
        const double lat = g.lat0 + j * g.step;
        if (lat < sp.latMin || lat > sp.latMax) continue;
        for (int i = 0; i < g.nLon; ++i) {
            const double lon = g.lon0 + i * g.step;
            if (std::fabs(lon) > sp.maxDLon) continue;
            double cs = 0, rs = 0; int cn = 0, rn = 0, cneed = 0, rLeft = 0, rRight = 0, rNeed = 0;
            for (int dj = -ht; dj <= ht; ++dj) {
                const int jj = j + dj;
                if (jj < 0 || jj >= g.nLat) continue;
                for (int di = -r1; di <= r1; ++di) {
                    const int ii = i + di;
                    if (ii < 0 || ii >= g.nLon) continue;
                    const int adi = di < 0 ? -di : di;
                    const bool inCore = adi <= hl &&
                        (double)(di * di) / (hl * hl + 1e-9) + (double)(dj * dj) / (ht * ht + 1e-9) <= 1.0;
                    if (inCore) ++cneed;
                    else if (adi >= r0 && di < 0) ++rNeed;
                    const float v = g.At(ii, jj);
                    if (std::isnan(v)) continue;
                    if (inCore) { cs += v; ++cn; }
                    else if (adi >= r0) { rs += v; ++rn; (di < 0 ? rLeft : rRight)++; }
                }
            }
            // The comparison on both sides, or a band's own change toward
            // the limb reads as a spot.
            if (cn < 0.9 * cneed || rLeft < 0.6 * rNeed || rRight < 0.6 * rNeed) continue;
            const double score = cs / cn - rs / rn;
            p.scores.push_back(score);
            if (score > p.score) { p.score = score; p.dLon = lon; p.lat = lat; p.core = cs / cn; p.ring = rs / rn; p.ok = true; }
        }
    }
    return p;
}

}  // namespace meas

// The spot on a fitted disc. de: the sub-Earth latitude, degrees.
inline Spot FindSpot(const RgbView& im, const Disc& d, double de, const SpotParams& sp = SpotParams()) {
    using namespace meas;
    Spot s;
    if (!d.ok) { s.why = "no disc"; return s; }
    if (im.channels < 3) { s.why = "a colour image is needed to find the spot"; return s; }
    std::vector<float> red((size_t)im.w * im.h);
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            const float* p = im.px + ((size_t)y * im.w + x) * 3;
            const double sum = (double)p[0] + p[1] + p[2];
            red[(size_t)y * im.w + x] = sum > 0 ? (float)((p[0] - p[2]) / sum) : 0.0f;
        }
    Smooth(red, im.w, im.h);
    Pick best; bool bestPlus = true; double bnx = 0, bny = 0;
    for (int sign = 1; sign >= -1; sign -= 2) {
        const double nx = sign * d.axisX, ny = sign * d.axisY;
        // As the sky looks: east is north turned a quarter toward -x when
        // north is up (-y), so east = (n.y, -n.x) in pixels.
        const double ex = ny, ey = -nx;
        const Grid g = SampleGrid(im, d, nx, ny, ex, ey, de, sp, red);
        Pick p = Search(g, sp);
        if (p.ok && p.score > best.score) { best = p; bestPlus = sign > 0; bnx = nx; bny = ny; }
    }
    if (!best.ok) { s.why = "no part of the south tropical band is near enough the meridian"; return s; }
    // Spread of the scores away from the best, robustly.
    std::vector<double> sc = best.scores;
    const double med = MedianOf(sc);
    for (auto& v : sc) v = std::fabs(v - med);
    const double mad = 1.4826 * MedianOf(sc) + 1e-6;
    s.contrast = best.score;
    s.snr = (best.score - med) / mad;
    s.northIsAxisPlus = bestPlus; s.northX = bnx; s.northY = bny;
    // Refine: the red excess's centroid in a window 1.5 times the spot.
    {
        const double nx = bnx, ny = bny, ex = ny, ey = -nx;
        SpotParams fine = sp;
        const Grid g = SampleGrid(im, d, nx, ny, ex, ey, de, fine, red);
        double sw = 0, slo = 0, sla = 0;
        for (int j = 0; j < g.nLat; ++j)
            for (int i = 0; i < g.nLon; ++i) {
                const double lon = g.lon0 + i * g.step, lat = g.lat0 + j * g.step;
                const double u = (lon - best.dLon) / (1.5 * sp.halfLon), v = (lat - best.lat) / (1.5 * sp.halfLat);
                if (u * u + v * v > 1.0) continue;
                const float r = g.At(i, j);
                if (std::isnan(r)) continue;
                const double wgt = r - best.ring;
                if (wgt <= 0) continue;
                sw += wgt; slo += wgt * lon; sla += wgt * lat;
            }
        s.dLonSky = sw > 0 ? slo / sw : best.dLon;
        s.latG = sw > 0 ? sla / sw : best.lat;
    }
    if (s.contrast < sp.minContrast) { s.why = "nothing in the band stands out red enough to be the spot"; return s; }
    if (s.snr < sp.minSnr) { s.why = "the reddest place in the band is not clear of the rest"; return s; }
    if (std::fabs(s.dLonSky) > sp.maxDLon) { s.why = "the spot is too near the limb to measure"; return s; }
    s.ok = true;
    return s;
}

// ── Mirrored or not ───────────────────────────────────────────
enum class Parity { Unknown, Sky, Mirrored };
inline const char* ParityName(Parity p) {
    return p == Parity::Sky ? "as the sky" : p == Parity::Mirrored ? "mirrored" : "unknown";
}

// The spot's System II longitude for a reading.
inline double LongitudeFor(double cmII, double dLonSky, Parity p) {
    return meas::Norm360m(cmII + (p == Parity::Mirrored ? -dLonSky : dLonSky));
}

struct RunReading { double jd = 0, lonSky = 0, lonMirrored = 0; };

struct ParityVerdict {
    Parity parity = Parity::Unknown;
    double slopeSky = 0, slopeMirrored = 0;   // degrees a minute
    double spanMin = 0;
    std::string why;
};

// From stacks of one session (one camera orientation). In System II the
// spot is still, so the right reading's longitude holds steady and the
// wrong one moves at twice the meridian's rate.
inline ParityVerdict ParityFromRun(const std::vector<RunReading>& rs) {
    ParityVerdict v;
    if (rs.size() < 2) { v.why = "one stack: a run of two or more, 4 min apart, settles it"; return v; }
    double t0 = rs[0].jd, t1 = rs[0].jd;
    for (const auto& r : rs) { t0 = (std::min)(t0, r.jd); t1 = (std::max)(t1, r.jd); }
    v.spanMin = (t1 - t0) * 1440.0;
    if (v.spanMin < 4.0) { v.why = "the stacks span under 4 min"; return v; }
    auto slope = [&](bool mirrored) {   // least squares, unwrapped about the first
        const double ref = mirrored ? rs[0].lonMirrored : rs[0].lonSky;
        double sx = 0, sy = 0, sxx = 0, sxy = 0; const double n = (double)rs.size();
        for (const auto& r : rs) {
            const double x = (r.jd - t0) * 1440.0;
            const double y = meas::Wrap180m((mirrored ? r.lonMirrored : r.lonSky) - ref);
            sx += x; sy += y; sxx += x * x; sxy += x * y;
        }
        const double den = n * sxx - sx * sx;
        return den > 0 ? (n * sxy - sx * sy) / den : 0.0;
    };
    v.slopeSky = slope(false);
    v.slopeMirrored = slope(true);
    const double as = std::fabs(v.slopeSky), am = std::fabs(v.slopeMirrored);
    if (as < 0.45 && am > 0.75) v.parity = Parity::Sky;
    else if (am < 0.45 && as > 0.75) v.parity = Parity::Mirrored;
    else v.why = "the run's readings do not settle it (both, or neither, hold steady)";
    return v;
}

// From the published fit: the reading within tol of it, when the other is
// not. Unknown when both or neither agree.
inline Parity ParityFromFit(double lonSky, double lonMirrored, double fitLon, double tol = 6.0) {
    const double es = std::fabs(meas::Wrap180m(lonSky - fitLon));
    const double em = std::fabs(meas::Wrap180m(lonMirrored - fitLon));
    if (es <= tol && em > tol) return Parity::Sky;
    if (em <= tol && es > tol) return Parity::Mirrored;
    return Parity::Unknown;
}

// ── One stack, both readings ──────────────────────────────────
// The moment's geometry, from the ephemeris: the central meridian
// (System II), the sub-Earth latitude, and the Sun as seen from Jupiter:
// its position angle on the sky (east of north) and the phase angle.
struct Moment {
    double cmII = 0, deDeg = 0;
    double sunPaDeg = 0, phaseDeg = 0;
};

struct Reading {
    bool ok = false;
    std::string why;
    Disc disc;                  // fitted with every limb point
    Spot spot;                  // found on that disc (its north is the answer for both readings)
    double lonSky = 0, lonMirrored = 0;   // System II, each with the dark limb left out for that reading
    double latG = 0;
    double rmsSky = 0, rmsMirrored = 0;   // the limb fit for each reading, pixels
};

inline Reading MeasureStack(const RgbView& im, const Moment& m, const SpotParams& sp = SpotParams()) {
    using namespace meas;
    Reading r;
    r.disc = FitDisc(im);
    if (!r.disc.ok) { r.why = r.disc.why; return r; }
    r.spot = FindSpot(im, r.disc, m.deDeg, sp);
    if (!r.spot.ok) { r.why = r.spot.why; return r; }
    r.latG = r.spot.latG;
    const double nx = r.spot.northX, ny = r.spot.northY;
    for (int mir = 0; mir < 2; ++mir) {
        const double ex = mir ? -ny : ny, ey = mir ? nx : -nx;
        Disc d = r.disc;
        double dLon = r.spot.dLonSky;
        if (std::fabs(m.phaseDeg) >= 2.0) {
            // Away from the Sun, in pixels, for this reading.
            const double sx = std::cos(Rad(m.sunPaDeg)) * nx + std::sin(Rad(m.sunPaDeg)) * ex;
            const double sy = std::cos(Rad(m.sunPaDeg)) * ny + std::sin(Rad(m.sunPaDeg)) * ey;
            const Disc dd = FitDisc(im, -sx, -sy, 75.0);
            if (dd.ok) {
                d = dd;
                // The spot again on this disc, with this reading's north.
                Disc dn = dd;
                Spot s2 = FindSpot(im, dn, m.deDeg, sp);
                if (s2.ok && (s2.northX * nx + s2.northY * ny) > 0) dLon = s2.dLonSky;
            }
        }
        // FindSpot reads "as the sky": a mirrored image has its east the
        // other way, so the same pixel offset is the opposite longitude.
        const double lon = Norm360m(m.cmII + (mir ? -dLon : dLon));
        if (mir) { r.lonMirrored = lon; r.rmsMirrored = d.limbRms; }
        else     { r.lonSky = lon;      r.rmsSky = d.limbRms; }
    }
    r.ok = true;
    return r;
}

// ── The sub-Earth latitude ────────────────────────────────────
// From Jupiter's geocentric J2000 RA and Dec and the IAU pole (Archinal et
// al. 2018: 268.056595 - 0.006499 T, 64.495303 + 0.002413 T, T in Julian
// centuries from J2000): planetocentric, degrees. Also the pole's position
// angle on the sky, east of north, degrees.
inline void SubEarth(double raHours, double decDeg, double jdTt, double& deDeg, double& polePaDeg) {
    using namespace meas;
    const double T = (jdTt - 2451545.0) / 36525.0;
    const double a0 = Rad(268.056595 - 0.006499 * T), d0 = Rad(64.495303 + 0.002413 * T);
    const double a = Rad(raHours * 15.0), dd = Rad(decDeg);
    deDeg = Deg(std::asin(-std::sin(d0) * std::sin(dd) - std::cos(d0) * std::cos(dd) * std::cos(a0 - a)));
    polePaDeg = Norm360m(Deg(std::atan2(std::cos(d0) * std::sin(a0 - a),
                                         std::sin(d0) * std::cos(dd) - std::cos(d0) * std::sin(dd) * std::cos(a0 - a))));
}

// The Sun as seen on Jupiter's disc: the position angle of the bright limb
// (the direction to the Sun on the sky, east of north) from both bodies'
// geocentric RA and Dec, and the phase angle from the three distances
// (Earth-Jupiter, Sun-Jupiter, Earth-Sun, AU). Degrees.
inline void SunOnSky(double jupRaH, double jupDecDeg, double sunRaH, double sunDecDeg,
                     double earthJupAu, double sunJupAu, double earthSunAu,
                     double& sunPaDeg, double& phaseDeg) {
    using namespace meas;
    const double a = Rad(jupRaH * 15.0), d = Rad(jupDecDeg), as = Rad(sunRaH * 15.0), ds = Rad(sunDecDeg);
    sunPaDeg = Norm360m(Deg(std::atan2(std::cos(ds) * std::sin(as - a),
                                        std::sin(ds) * std::cos(d) - std::cos(ds) * std::sin(d) * std::cos(as - a))));
    const double c = (sunJupAu * sunJupAu + earthJupAu * earthJupAu - earthSunAu * earthSunAu) /
                     (2.0 * sunJupAu * earthJupAu);
    phaseDeg = Deg(std::acos((std::max)(-1.0, (std::min)(1.0, c))));
}

// ── A capture's moment from its name ──────────────────────────
// Phase 108 puts the run's UT midpoint in front of every recording's name,
// WinJUPOS style: "2026-11-24-0946_6-Jupiter_..." (hh mm and tenths of a
// minute). The stacker's output keeps the recording's name, so the stamp
// is found anywhere in the path's last two parts. 0 when there is none.
inline double JdFromWinJuposStamp(const std::string& path) {
    for (size_t i = 0; i + 17 <= path.size(); ++i) {
        const char* p = path.c_str() + i;
        auto dig = [&](int k) { return p[k] >= '0' && p[k] <= '9'; };
        bool shape = true;
        for (int k : {0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 13, 14, 16}) shape = shape && dig(k);
        if (!shape || p[4] != '-' || p[7] != '-' || p[10] != '-' || p[15] != '_') continue;
        if (i > 0 && path[i - 1] >= '0' && path[i - 1] <= '9') continue;
        int y = 0, mo = 0, d = 0, hh = 0, mm = 0, t = 0;
        if (std::sscanf(p, "%4d-%2d-%2d-%2d%2d_%1d", &y, &mo, &d, &hh, &mm, &t) != 6) continue;
        if (mo < 1 || mo > 12 || d < 1 || d > 31 || hh > 23 || mm > 59) continue;
        const int a = (14 - mo) / 12, yy = y + 4800 - a, mmo = mo + 12 * a - 3;
        const long jdn = d + (153 * mmo + 2) / 5 + 365L * yy + yy / 4 - yy / 100 + yy / 400 - 32045;
        return (double)jdn - 0.5 + (hh + (mm + t / 10.0) / 60.0) / 24.0;
    }
    return 0.0;
}

}  // namespace raduk::sky::grs
