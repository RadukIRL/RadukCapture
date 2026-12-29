#pragma once
// ============================================================
// VCurve.h -- the Focus tab's V-curve: one autofocus run, as a picture
// ============================================================
//
// Phase 237.0. The owner, 2026-12-28: "Add a V-curve graph to the Focus
// tab in the empty space under AUTO FOCUS. Display only: no change to
// autofocus logic. Plot focus score vs measured focuser position
// (positions drift, label them as measured) for sweeps, fine-tune probes
// and HFD points. Show dip depth vs noise, width at half depth, and flag
// in amber any run that isn't one clean dip." And, the same day:
//
//   "HFD (star) sweeps: fit y = sqrt(y0^2 + ((x-x0)/a)^2). Show x0, y0
//    and wing slope. Amber flag when fit residuals show it isn't a clean
//    V. Planetary sharpness/contrast sweeps: fit B + A/(1+((z-z0)/w)^2).
//    Show z0, width w and A/B. Amber flag when A/B is low (peak near the
//    noise floor). Plot each step's aggregate score with the burst spread
//    as an error bar. Flag any step where the ROI clipped. All sweeps:
//    color points by approach direction (IN vs OUT) so backlash shows as
//    two branches. [...] draw the CFZ band (+/-2 lambda N^2, 550 nm)."
//
// This file turns what a run left behind into a View the panel draws
// (gui/VCurvePanel.h). It decides nothing about focus and moves nothing.
// Its fits are the picture's own; autofocus keeps its own.
//
//   - a sweep: the coarse out-and-back pass in HFD px (1000 / the score it
//     logs), each visit its own point (outward = OUT, back = IN), the
//     hyperbola fitted through the visits' mean at each step (AfRun.h's
//     robust fit, whose hyperbolic form is the owner's with a = 1/sqrt(A));
//   - a fine pass, a fine-tune or the button's nudge: the edge score at each
//     step with the frames' spread as the bar, the start's reading as a
//     point, the run's own estimate +/- sigma as a band, and the Lorentzian
//     when there are five points or more;
//   - focus from far: its HFD points and the hyperbola.
//
// Positions are what the focuser reported after each move. Its count
// drifts against the mirror (slack, the knob), so the picture says
// "measured" and never offers a position as a place to return to.
//
// Pure: no Windows. tests/vcurve.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "AfRun.h"
#include "FocusReplay.h"

namespace raduk::core::vcurve {

// A dip this many times the noise deep is a dip; under it, the run could
// be the seeing alone. The mockup's flat Jupiter sweep (2026-11-24) is
// 0.2x; the clean Saturn sweep (2026-12-04) is hundreds.
inline constexpr double kCleanRatio = 3.0;
// A second dip counts when it stands this many noises above the lower of
// its two sides (its prominence).
inline constexpr double kDipNoise = 2.0;
// The hyperbola is a clean V when its points sit, root mean square, within
// this share of the V's depth (its highest kept point less y0).
inline constexpr double kVResidual = 0.08;
// The Lorentzian's peak is near the noise floor under this A/B.
inline constexpr double kMinAB = 0.10;
// The analyzer's peak is 0-255; at this or over, the step clipped.
inline constexpr int kClipPeak = 254;
// Fewest points the Lorentzian's four numbers are fitted to.
inline constexpr int kLorentzMin = 5;
// The owner, 2026-12-28 (planetary sweeps): "Per step, plot the mean of
// frames between the 85th and 95th percentile of the burst (75th-90th if
// the burst has fewer than ~80 frames), with that band's spread as the
// error bar. Fit the Lorentzian to those points. Show burst length in
// seconds per step." Before the band, frames more than kSpikeMad robust
// sigmas over the median are set aside (a glitch is not a lucky frame).
inline constexpr int kLongBurst = 80;
inline constexpr double kSpikeMad = 6.0;

enum class Kind { None, Sweep, FinePass, FineTune, Nudge, Approach };

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Sweep:    return "sweep";
        case Kind::FinePass: return "fine pass";
        case Kind::FineTune: return "fine-tune";
        case Kind::Nudge:    return "nudge";
        case Kind::Approach: return "focus from far";
        default:             return "";
    }
}

struct Point {
    double pos = NAN;        // the focuser's reported position after the move
    double y = NAN;          // HFD px (lower is sharper) or edge score (higher is sharper)
    double err = 0.0;        // half the bar, in y's units (0: none)
    int dir = 0;             // the way the focuser came to it: +1 OUT, -1 IN, 0 not known
    int peak = -1;           // the analyzer's peak, 0-255 (-1: not recorded)
    bool clipped = false;    // peak >= kClipPeak
    bool dropped = false;    // set aside by the fit, or not kept by the run
    bool start = false;      // the reading at the run's start (a fine-tune's reference)
    double seconds = NAN;    // the burst's length (first frame to last), when known
    int frames = 0;          // the burst's frames, when known
    bool band = false;       // y is the band-mean of the burst's frames
};

enum class CurveKind { None, Hyperbola, Lorentz };

// What the picture draws through the points.
struct Curve {
    CurveKind kind = CurveKind::None;
    double x0 = NAN, y0 = NAN, a = NAN;              // y = sqrt(y0^2 + ((x - x0) / a)^2)
    double B = NAN, A = NAN, z0 = NAN, w = NAN;      // y = B + A / (1 + ((z - z0) / w)^2)
    bool wPinned = false;                            // w sat at a limit: the steps do not pin it
    double At(double x) const {
        if (kind == CurveKind::Hyperbola) { const double d = (x - x0) / a; return std::sqrt(y0 * y0 + d * d); }
        if (kind == CurveKind::Lorentz)   { const double u = (x - z0) / w; return B + A / (1.0 + u * u); }
        return NAN;
    }
    double Best() const { return kind == CurveKind::Hyperbola ? x0 : kind == CurveKind::Lorentz ? z0 : NAN; }
};

struct FitLine {                 // what the fit line under the picture says
    bool ok = false;
    bool clean = false;
    std::string text;            // "Fit: x0 167976   y0 93.6 px   wings 2.6 px per 100 steps"
    std::string flag;            // why it is not clean
    double rmsRel = NAN;         // hyperbola: residual RMS over the V's depth
    double ratio = NAN;          // Lorentzian: A/B
};

struct Shape {
    bool ok = false;
    double depth = NAN, noise = NAN, ratio = NAN;
    double width = NAN;          // steps at half depth (NAN: open on a side)
    bool widthOpen = false;
    int dips = 0;
    bool edge = false;
    bool clean = false;
    std::string text, flag;
};

// The critical focus zone, +/-2 lambda N^2, in steps.
struct Cfz {
    bool ok = false;
    double halfSteps = NAN, halfUm = NAN, umPerStep = NAN;
    bool measured = false;
    std::string text;
};

enum class Tone { Normal, Dim, Amber };

struct View {
    bool valid = false;
    Kind kind = Kind::None;
    std::string target;
    int64_t unixSec = 0;
    bool fromHistory = false;
    std::string rig;
    std::string metric;
    bool lowerBetter = true;
    std::vector<Point> pts;       // what is plotted, sorted by position
    std::vector<Point> agg;       // one per step (the visits' mean), what the shape is judged on
    bool joined = false;
    Curve curve;
    afrun::Fit fit;               // the robust fit for a hyperbola (its trend lines, R2)
    FitLine fitLine;
    bool band = false;
    double bandPos = NAN, bandSigma = NAN;
    bool haveEnds = false;
    int start = 0, end = 0;
    std::string decision;
    Shape shape;
    Cfz cfz;
    int clipped = 0;
    bool haveIn = false, haveOut = false;
    int banded = 0;               // points whose y is the burst's band-mean
    std::string bandText;         // "band 75th-90th of each burst (under 80 frames)"
    std::string status;
    Tone statusTone = Tone::Dim;
    std::string why;
};

// ── small things ───────────────────────────────────────────────

inline double Median(std::vector<double> v) { return afrun::MedianOf(std::move(v)); }

inline std::string Times(double r) {
    char b[32];
    if (!std::isfinite(r)) return "?";
    if (r >= 10.0) std::snprintf(b, sizeof b, "%.0fx", r);
    else           std::snprintf(b, sizeof b, "%.1fx", r);
    return b;
}

inline std::vector<Point> Live(const std::vector<Point>& pts) {
    std::vector<Point> v;
    for (const auto& p : pts)
        if (!p.dropped && std::isfinite(p.pos) && std::isfinite(p.y)) v.push_back(p);
    std::stable_sort(v.begin(), v.end(), [](const Point& a, const Point& b) { return a.pos < b.pos; });
    return v;
}

// One point per position: the mean of the live points there, the bar the
// larger of their own and half their spread. A position whose points were
// all set aside stays, set aside, from all of them. The start's reading
// is a step like any other.
inline std::vector<Point> Aggregate(const std::vector<Point>& pts) {
    std::map<long long, std::vector<Point>> live, aside;
    for (const auto& p : pts) {
        if (!std::isfinite(p.pos) || !std::isfinite(p.y)) continue;
        (p.dropped ? aside : live)[std::llround(p.pos)].push_back(p);
    }
    for (const auto& [k, g] : aside) if (!live.count(k)) live[k];
    std::vector<Point> out;
    for (auto& [k, gl] : live) {
        const bool off = gl.empty();
        const std::vector<Point>& g = off ? aside[k] : gl;
        Point a; a.pos = (double)k; a.dropped = off;
        double s = 0, lo = INFINITY, hi = -INFINITY, e = 0;
        for (const auto& p : g) { s += p.y; lo = (std::min)(lo, p.y); hi = (std::max)(hi, p.y); e = (std::max)(e, p.err); }
        a.y = s / (double)g.size();
        a.err = (std::max)(e, g.size() > 1 ? 0.5 * (hi - lo) : 0.0);
        out.push_back(a);
    }
    return out;
}

// ── the shape: depth against noise, width at half depth, dips ──

inline double NoiseOf(const std::vector<Point>& v) {
    std::vector<double> e;
    for (const auto& p : v) if (p.err > 0 && std::isfinite(p.err)) e.push_back(p.err);
    if (e.size() * 2 >= v.size() && !e.empty()) return Median(e);
    std::vector<double> r;
    for (size_t i = 1; i + 1 < v.size(); ++i) {
        const double span = v[i + 1].pos - v[i - 1].pos;
        if (!(std::fabs(span) > 0)) continue;
        const double t = (v[i].pos - v[i - 1].pos) / span;
        r.push_back(std::fabs(v[i].y - (v[i - 1].y + t * (v[i + 1].y - v[i - 1].y))));
    }
    const double m = Median(r);
    return (m > 0) ? m : NAN;
}

inline Shape ShapeOf(const std::vector<Point>& aggPts, bool lowerBetter) {
    Shape s;
    std::vector<Point> v = Live(aggPts);
    bool asideOnly = false;
    if (v.size() < 3) {   // the run set its steps aside: judge what was measured, and say so
        std::vector<Point> all = aggPts;
        for (auto& p : all) p.dropped = false;
        if (Live(all).size() >= 3) { v = Live(all); asideOnly = true; }
    }
    const size_t n = v.size();
    if (n < 3) { s.text = "Shape: too few steps to judge"; s.flag = "too few steps to judge"; return s; }
    s.ok = true;
    std::vector<double> b(n);   // "badness": the dip is a minimum either way
    for (size_t i = 0; i < n; ++i) b[i] = lowerBetter ? v[i].y : -v[i].y;
    size_t im = 0;
    for (size_t i = 1; i < n; ++i) if (b[i] < b[im]) im = i;
    const double bottom = b[im];
    s.edge = (im == 0 || im == n - 1);
    double lt = -INFINITY, rt = -INFINITY;
    for (size_t i = 0; i < im; ++i) lt = (std::max)(lt, b[i]);
    for (size_t i = im + 1; i < n; ++i) rt = (std::max)(rt, b[i]);
    s.depth = s.edge ? (std::max)(lt, rt) - bottom : (std::min)(lt, rt) - bottom;
    s.noise = NoiseOf(v);
    s.ratio = (s.noise > 0) ? s.depth / s.noise : NAN;
    if (s.depth > 0) {
        const double level = bottom + 0.5 * s.depth;
        double xl = NAN, xr = NAN;
        for (size_t i = im; i > 0; --i)
            if (b[i - 1] >= level) { const double t = (level - b[i]) / (b[i - 1] - b[i]); xl = v[i].pos + t * (v[i - 1].pos - v[i].pos); break; }
        for (size_t i = im; i + 1 < n; ++i)
            if (b[i + 1] >= level) { const double t = (level - b[i]) / (b[i + 1] - b[i]); xr = v[i].pos + t * (v[i + 1].pos - v[i].pos); break; }
        if (std::isfinite(xl) && std::isfinite(xr)) s.width = xr - xl; else s.widthOpen = true;
    }
    const double need = (s.noise > 0) ? kDipNoise * s.noise : 0.2 * s.depth;
    for (size_t i = 1; i + 1 < n; ++i) {
        if (!(b[i] < b[i - 1] && b[i] <= b[i + 1])) continue;
        double lm = b[i], rm = b[i];
        for (size_t j = i; j-- > 0;) { if (b[j] < b[i]) break; lm = (std::max)(lm, b[j]); }
        for (size_t j = i + 1; j < n; ++j) { if (b[j] < b[i]) break; rm = (std::max)(rm, b[j]); }
        if ((std::min)(lm, rm) - b[i] >= need) ++s.dips;
    }
    if (s.edge) ++s.dips;
    char t[200];
    std::string w;
    if (std::isfinite(s.width)) { std::snprintf(t, sizeof t, "   width at half depth %.0f steps", s.width); w = t; }
    else if (s.widthOpen)       w = "   width at half depth: wider than the run";
    s.text = std::isfinite(s.ratio) ? "Shape: depth " + Times(s.ratio) + " the noise" + w
                                    : "Shape: depth not measured against noise" + w;
    if (std::isfinite(s.ratio) && s.ratio < kCleanRatio) s.flag = "flat: the dip is hardly above the noise";
    else if (s.edge)      s.flag = "no bottom: the sharpest step is at the end of the run";
    else if (s.dips >= 2) { std::snprintf(t, sizeof t, "%d dips: not one clean curve", s.dips); s.flag = t; }
    else if (!(s.depth > 0)) s.flag = "no dip";
    if (asideOnly) s.flag = s.flag.empty() ? std::string("the run set these steps aside") : s.flag + "; the run set these steps aside";
    s.clean = s.flag.empty();
    return s;
}

// ── the hyperbola (HFD) ────────────────────────────────────────

// From AfRun.h's robust hyperbolic fit, y = sqrt(A (x - x0)^2 + y0^2),
// which is the owner's form with a = 1 / sqrt(A); the residuals judged on
// the steps the fit kept.
inline FitLine HyperbolaLine(const afrun::Fit& f, const std::vector<Point>& agg, Curve& c) {
    FitLine L;
    if (!f.ok || f.method != "hyperbolic" || !(f.a > 0)) {
        L.text = "Fit: no V fitted" + (f.why.empty() ? std::string() : " (" + f.why + ")");
        L.flag = "no V";
        return L;
    }
    c.kind = CurveKind::Hyperbola;
    c.x0 = f.vertexPos; c.y0 = f.vertexY; c.a = 1.0 / std::sqrt(f.a);
    L.ok = true;
    double ss = 0, hi = -INFINITY; int n = 0;
    for (const auto& p : Live(agg)) {
        const double r = p.y - c.At(p.pos);
        ss += r * r; ++n; hi = (std::max)(hi, p.y);
    }
    const double depth = hi - c.y0;
    L.rmsRel = (n >= 3 && depth > 0) ? std::sqrt(ss / n) / depth : NAN;
    const double wing = 1.0 / c.a;   // px per step, far from focus
    char b[200];
    std::snprintf(b, sizeof b, "Fit: x0 %.0f   y0 %.1f px   wings %.2f px per 100 steps", c.x0, c.y0, 100.0 * wing);
    L.text = b;
    if (std::isfinite(L.rmsRel) && L.rmsRel > kVResidual) {
        std::snprintf(b, sizeof b, "not a clean V: the steps sit %.0f%% of its depth off the curve", 100.0 * L.rmsRel);
        L.flag = b;
    } else if (f.dropped >= 2) {   // one stray step set aside is the fit doing its job
        std::snprintf(b, sizeof b, "not a clean V: %d steps far off it, set aside", f.dropped);
        L.flag = b;
    }
    L.clean = L.flag.empty();
    return L;
}

// ── the Lorentzian (sharpness) ─────────────────────────────────

// Solves the 4x4 system M d = g by Gaussian elimination; false if singular.
inline bool Solve4(double M[4][4], double g[4], double d[4]) {
    double a[4][5];
    for (int i = 0; i < 4; ++i) { for (int j = 0; j < 4; ++j) a[i][j] = M[i][j]; a[i][4] = g[i]; }
    for (int c = 0; c < 4; ++c) {
        int p = c;
        for (int r = c + 1; r < 4; ++r) if (std::fabs(a[r][c]) > std::fabs(a[p][c])) p = r;
        if (!(std::fabs(a[p][c]) > 1e-300)) return false;
        if (p != c) for (int j = 0; j < 5; ++j) std::swap(a[p][j], a[c][j]);
        for (int r = 0; r < 4; ++r) {
            if (r == c) continue;
            const double f = a[r][c] / a[c][c];
            for (int j = c; j < 5; ++j) a[r][j] -= f * a[c][j];
        }
    }
    for (int i = 0; i < 4; ++i) d[i] = a[i][4] / a[i][i];
    return true;
}

// Levenberg-Marquardt on y = B + A / (1 + ((z - z0) / w)^2), weighted by
// each step's bar (a floor of a quarter of the median bar, so one tiny bar
// cannot own the fit). Positions are centred and scaled for the solve.
inline bool FitLorentz(const std::vector<Point>& agg, Curve& c) {
    const std::vector<Point> v = Live(agg);
    const size_t n = v.size();
    if ((int)n < kLorentzMin) return false;
    double zm = 0; for (const auto& p : v) zm += p.pos; zm /= (double)n;
    const double span = v.back().pos - v.front().pos;
    if (!(span > 0)) return false;
    std::vector<double> z(n), y(n), wt(n), errs;
    for (const auto& p : v) if (p.err > 0) errs.push_back(p.err);
    const double emed = Median(errs), floorE = (emed > 0) ? 0.25 * emed : 0.0;
    for (size_t i = 0; i < n; ++i) {
        z[i] = (v[i].pos - zm) / span; y[i] = v[i].y;
        const double e = (std::max)(v[i].err, floorE);
        wt[i] = (e > 0) ? 1.0 / (e * e) : 1.0;
    }
    // The width is held between the steps' own spacing (a peak narrower
    // than one step is one lucky point, not a curve) and three spans; the
    // peak within half a span of the steps.
    std::vector<double> gaps;
    for (size_t i = 1; i < n; ++i) if (z[i] > z[i - 1]) gaps.push_back(z[i] - z[i - 1]);
    const double wMin = (std::max)(0.02, Median(gaps)), wMax = 3.0;
    const double zMin = z.front() - 0.5, zMax = z.back() + 0.5;
    auto bound = [&](double* q) {
        q[3] = (std::min)(wMax, (std::max)(wMin, q[3]));
        q[2] = (std::min)(zMax, (std::max)(zMin, q[2]));
    };
    // The start: a grid over (z0, w) with B and A solved exactly for each
    // (they enter linearly), so the solve begins in the right valley.
    double p[4] = { 0, 0, 0, 0.25 };   // B, A, z0, w (scaled)
    {
        double bestSse = INFINITY;
        const double zlo = z.front(), zhi = z.back();
        for (int gi = 0; gi <= 60; ++gi) {
            const double zc = zlo + (zhi - zlo) * gi / 60.0;
            for (int wi = 0; wi < 24; ++wi) {
                const double wc = wMin * std::pow(wMax / wMin, wi / 23.0);
                double s0 = 0, s1 = 0, s2 = 0, sy = 0, sfy = 0;
                for (size_t i = 0; i < n; ++i) {
                    const double u = (z[i] - zc) / wc, f = 1.0 / (1 + u * u);
                    s0 += wt[i]; s1 += wt[i] * f; s2 += wt[i] * f * f; sy += wt[i] * y[i]; sfy += wt[i] * f * y[i];
                }
                const double det = s0 * s2 - s1 * s1;
                if (!(std::fabs(det) > 1e-300)) continue;
                const double Bc = (s2 * sy - s1 * sfy) / det, Ac = (s0 * sfy - s1 * sy) / det;
                if (!(Ac > 0)) continue;
                double sse = 0;
                for (size_t i = 0; i < n; ++i) { const double u = (z[i] - zc) / wc, r = y[i] - (Bc + Ac / (1 + u * u)); sse += wt[i] * r * r; }
                if (sse < bestSse) { bestSse = sse; p[0] = Bc; p[1] = Ac; p[2] = zc; p[3] = wc; }
            }
        }
        if (!std::isfinite(bestSse)) return false;
    }
    auto cost = [&](const double* q) {
        double s = 0;
        for (size_t i = 0; i < n; ++i) { const double u = (z[i] - q[2]) / q[3]; const double r = y[i] - (q[0] + q[1] / (1 + u * u)); s += wt[i] * r * r; }
        return s;
    };
    double lambda = 1e-3, cur = cost(p);
    for (int it = 0; it < 200; ++it) {
        double JtJ[4][4] = {}, Jtr[4] = {};
        for (size_t i = 0; i < n; ++i) {
            const double u = (z[i] - p[2]) / p[3], den = 1 + u * u;
            const double J[4] = { 1.0, 1.0 / den, p[1] * 2 * u / (p[3] * den * den), p[1] * 2 * u * u / (p[3] * den * den) };
            const double r = y[i] - (p[0] + p[1] / den);
            for (int a = 0; a < 4; ++a) { Jtr[a] += wt[i] * J[a] * r; for (int b = 0; b < 4; ++b) JtJ[a][b] += wt[i] * J[a] * J[b]; }
        }
        bool moved = false;
        for (int tries = 0; tries < 12 && !moved; ++tries) {
            double M[4][4];
            for (int a = 0; a < 4; ++a) for (int b = 0; b < 4; ++b) M[a][b] = JtJ[a][b] + (a == b ? lambda * (JtJ[a][a] + 1e-12) : 0.0);
            double d[4];
            if (!Solve4(M, Jtr, d)) { lambda *= 10; continue; }
            double q[4] = { p[0] + d[0], p[1] + d[1], p[2] + d[2], p[3] + d[3] };
            bound(q);
            const double nc = cost(q);
            if (nc < cur) {
                const double gain = cur - nc;
                for (int a = 0; a < 4; ++a) p[a] = q[a];
                cur = nc; lambda = (std::max)(1e-9, lambda / 10); moved = true;
                if (gain < 1e-12 * (cur + 1e-30)) it = 1000;
            } else {
                lambda *= 10;
            }
        }
        if (!moved) break;
    }
    if (!(p[1] > 0) || !(p[3] > 0) || !std::isfinite(p[0]) || !std::isfinite(p[2])) return false;
    c.kind = CurveKind::Lorentz;
    c.B = p[0]; c.A = p[1]; c.z0 = zm + p[2] * span; c.w = p[3] * span;
    c.wPinned = p[3] <= wMin * 1.001 || p[3] >= wMax * 0.999;
    return true;
}

inline FitLine LorentzLine(const std::vector<Point>& agg, Curve& c) {
    FitLine L;
    const int live = (int)Live(agg).size();
    if (live < kLorentzMin) {
        char b[120];
        std::snprintf(b, sizeof b, "Fit: not fitted: %d kept step%s, the curve needs %d", live, live == 1 ? "" : "s", kLorentzMin);
        L.text = b;
        return L;
    }
    if (!FitLorentz(agg, c)) { L.text = "Fit: the curve would not fit these steps"; L.flag = "no fit"; return L; }
    L.ok = true;
    L.ratio = (c.B > 0) ? c.A / c.B : NAN;
    char b[200];
    std::snprintf(b, sizeof b, "Fit: z0 %.0f   w %.0f steps   A/B %.2f", c.z0, c.w, L.ratio);
    L.text = b;
    const std::vector<Point> v = Live(agg);
    if (!std::isfinite(L.ratio) || L.ratio < kMinAB)
        L.flag = "low A/B: the peak is near the noise floor";
    else if (!(c.z0 >= v.front().pos && c.z0 <= v.back().pos))
        L.flag = "the peak lies outside the steps";
    else if (c.wPinned)
        L.flag = "the steps do not pin the width: the curve is a guess";
    L.clean = L.flag.empty();
    return L;
}

// ── the critical focus zone ────────────────────────────────────

// +/-2 lambda N^2 at 550 nm. umPerStep: a measured figure when given
// (measured true), else the derived one (core/FocusOptics.h, 4.06).
inline Cfz CfzFor(double focalRatio, double umPerStep, bool measured) {
    Cfz z;
    if (!(focalRatio > 0) || !(umPerStep > 0)) return z;
    z.ok = true;
    z.halfUm = 2.0 * 0.55 * focalRatio * focalRatio;
    z.umPerStep = umPerStep;
    z.measured = measured;
    z.halfSteps = z.halfUm / umPerStep;
    char b[200];
    std::snprintf(b, sizeof b, "CFZ ±%.0f steps   from ±2·λ·N² at 550 nm, f/%.1f: ±%.0f µm   at %.2f µm a step, %s",
                  z.halfSteps, focalRatio, z.halfUm, umPerStep, measured ? "measured" : "derived, not measured");
    z.text = b;
    return z;
}

inline void Finish(View& v);

// ── a burst's band-mean ────────────────────────────────────────

struct Burst { int pos = 0; std::vector<float> scores; double seconds = 0; int peakMax = -1; };

struct BandMean {
    bool ok = false;
    double mean = NAN, spread = NAN;   // the band's mean, and its standard deviation
    int lo = 0, hi = 0;                // the percentiles used
    int used = 0, frames = 0, spikes = 0;
};

inline double PercentileOf(const std::vector<double>& sorted, double pct) {
    if (sorted.empty()) return NAN;
    const double at = pct / 100.0 * (double)(sorted.size() - 1);
    const size_t i = (size_t)std::floor(at);
    const size_t j = (std::min)(sorted.size() - 1, i + 1);
    return sorted[i] + (at - (double)i) * (sorted[j] - sorted[i]);
}

inline BandMean BandMeanOf(const std::vector<float>& scores) {
    BandMean b;
    std::vector<double> v;
    for (float f : scores) if (std::isfinite(f) && f > 0) v.push_back(f);
    b.frames = (int)v.size();
    if (v.size() < 4) return b;
    const double med = Median(v);
    std::vector<double> dev;
    for (double x : v) dev.push_back(std::fabs(x - med));
    const double mad = 1.4826 * Median(dev);
    if (mad > 0) {
        std::vector<double> k;
        for (double x : v) if (x <= med + kSpikeMad * mad) k.push_back(x);
        b.spikes = (int)(v.size() - k.size());
        v.swap(k);
    }
    std::sort(v.begin(), v.end());
    const bool longB = b.frames >= kLongBurst;
    b.lo = longB ? 85 : 75; b.hi = longB ? 95 : 90;
    const double pl = PercentileOf(v, b.lo), ph = PercentileOf(v, b.hi);
    std::vector<double> in;
    for (double x : v) if (x >= pl && x <= ph) in.push_back(x);
    if (in.empty()) in.push_back(0.5 * (pl + ph));   // a short burst: the band between two frames
    double s = 0; for (double x : in) s += x;
    b.mean = s / (double)in.size();
    double ss = 0; for (double x : in) ss += (x - b.mean) * (x - b.mean);
    b.spread = in.size() > 1 ? std::sqrt(ss / (double)(in.size() - 1)) : 0.0;
    b.used = (int)in.size();
    b.ok = true;
    return b;
}

// Puts each burst's band-mean in place of the point the run scored there:
// the bursts in the order taken, each to the first point at its position
// (within `tol` steps) not yet given one. Points without a burst keep the
// run's own score, and the foot says how many were banded.
inline void ApplyBursts(View& v, const std::vector<Burst>& bursts, int tol = 2) {
    if (v.lowerBetter || bursts.empty()) return;
    std::vector<bool> taken(v.pts.size(), false);
    int lo = 100, hi = 0, nShort = 0, nLong = 0;
    for (const auto& br : bursts) {
        size_t best = v.pts.size();
        for (size_t i = 0; i < v.pts.size(); ++i) {
            if (taken[i] || std::fabs(v.pts[i].pos - br.pos) > tol) continue;
            best = i; break;
        }
        if (best == v.pts.size()) continue;
        const BandMean b = BandMeanOf(br.scores);
        if (!b.ok) continue;
        taken[best] = true;
        Point& p = v.pts[best];
        p.y = b.mean; p.err = b.spread; p.band = true;
        p.frames = b.frames; p.seconds = br.seconds;
        if (br.peakMax >= 0) p.peak = (std::max)(p.peak, br.peakMax);
        lo = (std::min)(lo, b.lo); hi = (std::max)(hi, b.hi);
        (b.frames >= kLongBurst ? nLong : nShort)++;
    }
    v.banded = 0;
    for (const auto& p : v.pts) if (p.band) ++v.banded;
    if (v.banded) {
        if (nLong && nShort) v.bandText = "band 85th-95th of each burst, 75th-90th under 80 frames";
        else if (nLong)      v.bandText = "band 85th-95th of each burst";
        else                 v.bandText = "band 75th-90th of each burst (under 80 frames)";
        v.agg.clear();   // judged again on the band-means
        Finish(v);
    }
}

// ── views ──────────────────────────────────────────────────────

inline void Finish(View& v) {
    v.curve = Curve{};
    v.haveIn = v.haveOut = false;
    std::stable_sort(v.pts.begin(), v.pts.end(), [](const Point& a, const Point& b) { return a.pos < b.pos; });
    if (v.agg.empty()) v.agg = Aggregate(v.pts);
    v.shape = ShapeOf(v.agg, v.lowerBetter);
    if (v.lowerBetter) v.fitLine = HyperbolaLine(v.fit, v.agg, v.curve);
    else               v.fitLine = LorentzLine(v.agg, v.curve);
    v.clipped = 0;
    for (auto& p : v.pts) {
        p.clipped = p.peak >= kClipPeak;
        if (p.clipped) ++v.clipped;
        if (p.dir > 0) v.haveOut = true;
        if (p.dir < 0) v.haveIn = true;
    }
    if (v.fitLine.ok && v.fitLine.clean) { v.status = "GOOD FIT";   v.statusTone = Tone::Normal; }
    else if (v.fitLine.ok)               { v.status = "POOR FIT";   v.statusTone = Tone::Amber; }
    else                                 { v.status = "NOT FITTED"; v.statusTone = Tone::Dim; }
    if (v.lowerBetter && !v.fit.Good() && !v.fit.why.empty()) v.why = v.fit.why;
    v.joined = v.curve.kind == CurveKind::None;
    v.valid = !v.pts.empty();
}

inline void SetCfz(View& v, const Cfz& z) { v.cfz = z; }

// A sweep line of focus_history.jsonl (FocusHistory.h writes it).
inline View FromSweepLine(const replay::J& s, bool fromHistory) {
    View v;
    const afrun::Run r = afrun::RunFrom(s);
    if (r.curve.empty()) return v;
    v.target = r.target; v.unixSec = r.unixSec; v.fromHistory = fromHistory;
    v.rig = r.rig.empty() ? "hardware" : r.rig;
    v.metric = r.metric;
    v.haveEnds = true; v.start = r.start; v.end = r.result;
    const auto& c = s["coarse"];
    if (!c["pos"].a.empty()) {
        v.kind = Kind::Sweep;
        v.lowerBetter = true;
        v.fit = r.fit;
        const auto& pos = c["pos"].a;
        const auto& out = c["out"].a; const auto& back = c["back"].a;
        const auto& po = c["peak_out"].a; const auto& pb = c["peak_back"].a;
        // The fit's own verdict on each step (the visits' mean).
        std::map<long long, bool> droppedAt;
        for (const auto& smp : r.curve) droppedAt[std::llround(smp.pos)] = smp.dropped;
        for (size_t i = 0; i < pos.size(); ++i) {
            const double x = pos[i].num();
            const bool off = droppedAt.count(std::llround(x)) ? droppedAt[std::llround(x)] : false;
            auto visit = [&](const replay::J& sc, const std::vector<replay::J>& pk, int dir) {
                const double score = (sc.t == replay::J::Num) ? sc.n : 0.0;
                if (!(score > 0)) return;
                Point p; p.pos = x; p.y = 1000.0 / score; p.dir = dir; p.dropped = off;
                if (i < pk.size() && pk[i].t == replay::J::Num) p.peak = (int)std::lround(pk[i].n);
                v.pts.push_back(p);
            };
            if (i < out.size())  visit(out[i], po, +1);
            if (i < back.size()) visit(back[i], pb, -1);
        }
        for (const auto& smp : r.curve) {
            if (smp.dropped || !std::isfinite(smp.y)) continue;
            Point a; a.pos = smp.pos; a.y = smp.y; a.err = smp.err;
            v.agg.push_back(a);
        }
    } else {
        v.kind = Kind::FinePass;
        v.lowerBetter = false;
        const int fd = s["settings"]["final_dir"].integer(0);
        const auto& f = s["fine"];
        const auto& fp = f["pos"].a; const auto& fs = f["score"].a; const auto& fsp = f["spread"].a;
        for (size_t i = 0; i < fp.size(); ++i) {
            Point p; p.pos = fp[i].num(); p.y = i < fs.size() ? fs[i].num() : NAN;
            // The fine pass logs the spread relative to the score.
            if (i < fsp.size() && fsp[i].t == replay::J::Num && std::isfinite(p.y)) p.err = std::fabs(fsp[i].n * p.y);
            p.dir = fd > 0 ? +1 : fd < 0 ? -1 : 0;
            v.pts.push_back(p);
        }
    }
    Finish(v);
    return v;
}

struct Probe {
    int pos = 0;
    double score = NAN, spread = NAN;
    int dir = 0, peak = -1;
    bool kept = true;
};

inline View FromProbes(const std::vector<Probe>& probes, int startPos, double startScore, double startSpread,
                       int endPos, double fitPos, double fitSigma, const std::string& decision, bool nudge,
                       const std::string& target, int64_t unixSec, bool fromHistory, const std::string& rig = "") {
    View v;
    if (probes.empty()) return v;
    v.kind = nudge ? Kind::Nudge : Kind::FineTune;
    v.lowerBetter = false;
    v.metric = "edge score";
    v.target = target; v.unixSec = unixSec; v.fromHistory = fromHistory; v.rig = rig;
    if (std::isfinite(startScore) && startScore > 0) {
        Point p; p.pos = startPos; p.y = startScore; p.start = true;
        p.err = (std::isfinite(startSpread) && startSpread > 0) ? startSpread : 0.0;
        v.pts.push_back(p);
    }
    for (const auto& q : probes) {
        Point p; p.pos = q.pos; p.y = q.score;
        p.err = (std::isfinite(q.spread) && q.spread > 0) ? q.spread : 0.0;
        p.dir = q.dir > 0 ? +1 : q.dir < 0 ? -1 : 0;
        p.peak = q.peak;
        p.dropped = !q.kept;
        v.pts.push_back(p);
    }
    if (std::isfinite(fitPos) && std::isfinite(fitSigma) && fitSigma > 0) { v.band = true; v.bandPos = fitPos; v.bandSigma = fitSigma; }
    v.haveEnds = true; v.start = startPos; v.end = endPos;
    v.decision = decision;
    Finish(v);
    return v;
}

struct HfdPoint {
    int pos = 0, dir = 0, peak = -1;
    double hfd = NAN, sigma = NAN;
    bool ok = true;
};

inline View FromApproach(const std::vector<HfdPoint>& pts, int startPos, int handover, double fitPos,
                         double fitSigma, const std::string& decision, const std::string& target,
                         int64_t unixSec, bool fromHistory, const std::string& rig = "") {
    View v;
    if (pts.empty()) return v;
    v.kind = Kind::Approach;
    v.lowerBetter = true;
    v.metric = "HFD px";
    v.target = target; v.unixSec = unixSec; v.fromHistory = fromHistory; v.rig = rig;
    for (const auto& q : pts) {
        Point p; p.pos = q.pos; p.y = q.hfd; p.dir = q.dir > 0 ? +1 : q.dir < 0 ? -1 : 0; p.peak = q.peak;
        p.err = (std::isfinite(q.sigma) && q.sigma > 0) ? q.sigma : 0.0;
        p.dropped = !q.ok || !(q.hfd > 0);
        v.pts.push_back(p);
    }
    v.agg = Aggregate(v.pts);
    std::vector<afrun::Sample> s;
    for (const auto& a : v.agg) { afrun::Sample x; x.pos = a.pos; x.y = a.y; x.err = a.err; s.push_back(x); }
    if ((int)s.size() >= afrun::kMinKept) v.fit = afrun::FitCurve(s, true);
    if (std::isfinite(fitPos) && std::isfinite(fitSigma) && fitSigma > 0) { v.band = true; v.bandPos = fitPos; v.bandSigma = fitSigma; }
    v.haveEnds = true; v.start = startPos; v.end = handover;
    v.decision = decision;
    Finish(v);
    return v;
}

// ── telemetry.db rows ──────────────────────────────────────────

inline double Num(const std::string& s) {
    if (s.empty()) return NAN;
    char* e = nullptr;
    const double d = std::strtod(s.c_str(), &e);
    return (e && e != s.c_str()) ? d : NAN;
}

// "score 0.21646 against the start's 0.21841 (allowed ...)": the start's
// reading, which has no row of its own.
inline double StartScoreFromWhy(const std::string& why) {
    const std::string key = "the start's ";
    const size_t at = why.find(key);
    return at == std::string::npos ? NAN : Num(why.substr(at + key.size()));
}

// decision: refine_id, kind, pos_before, pos_after, fit_pos, fit_sigma,
//           decision, target, t_utc_ms (focus_decision)
// points:   pos, score, spread, kept, why, direction, peak (focus_point, by id)
inline View FromRows(const std::vector<std::string>& decision, const std::vector<std::vector<std::string>>& points,
                     bool fromHistory, const std::string& rig = "") {
    if (decision.size() < 9 || points.empty()) return View{};
    std::vector<Probe> probes;
    double startScore = NAN;
    for (const auto& r : points) {
        if (r.size() < 5) continue;
        Probe q;
        q.pos = (int)std::lround(Num(r[0]));
        q.score = Num(r[1]); q.spread = Num(r[2]);
        q.kept = r[3] != "0";
        if (r.size() > 5) { const double d = Num(r[5]); q.dir = d > 0 ? 1 : d < 0 ? -1 : 0; }
        if (r.size() > 6) { const double pk = Num(r[6]); q.peak = std::isfinite(pk) ? (int)std::lround(pk) : -1; }
        probes.push_back(q);
        if (!std::isfinite(startScore)) startScore = StartScoreFromWhy(r[4]);
    }
    const double t = Num(decision[8]);
    return FromProbes(probes, (int)std::lround(Num(decision[2])), startScore, NAN, (int)std::lround(Num(decision[3])),
                      Num(decision[4]), Num(decision[5]), decision[6], decision[1] == "nudge", decision[7],
                      std::isfinite(t) ? (int64_t)(t / 1000.0) : 0, fromHistory, rig);
}

inline const View& Newer(const View& a, const View& b) {
    if (!a.valid) return b;
    if (!b.valid) return a;
    return b.unixSec > a.unixSec ? b : a;
}

// The newest run in the history text, on this rig and train, with points.
inline View LastFromHistory(const std::string& text, const std::string& rig, const std::string& train) {
    View best;
    size_t p = 0;
    while (p < text.size()) {
        size_t nl = text.find('\n', p);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = text.substr(p, nl - p);
        p = nl + 1;
        if (line.find("\"kind\":\"sweep\"") == std::string::npos) continue;
        if (line.find("\"pos\":[]") != std::string::npos && line.find("\"pos\":[]", line.find("\"pos\":[]") + 1) != std::string::npos)
            continue;   // neither pass has points: nothing to draw
        replay::J j;
        if (!replay::Reader(line).Parse(j) || j.t != replay::J::Obj || j["kind"].s != "sweep") continue;
        if (!afrun::SameRig(j, rig, train)) continue;
        View v = FromSweepLine(j, true);
        if (v.valid && v.unixSec >= best.unixSec) best = std::move(v);
    }
    return best;
}

// ── the words under the picture ────────────────────────────────

inline std::string CountLine(const View& v) {
    int n = 0, off = 0;
    for (const auto& p : v.pts) { if (p.start) continue; ++n; if (p.dropped) ++off; }
    char b[160];
    const char* what = v.kind == Kind::Sweep ? "readings" : "points";
    if (off) std::snprintf(b, sizeof b, "%d %s, %d set aside", n, what, off);
    else     std::snprintf(b, sizeof b, "%d %s", n, what);
    std::string s = b;
    if (v.kind == Kind::Sweep && !v.agg.empty()) { std::snprintf(b, sizeof b, " at %d steps", (int)v.agg.size()); s += b; }
    if (v.lowerBetter && v.fit.ok && std::isfinite(v.fit.r2)) { std::snprintf(b, sizeof b, "   R² %.2f", v.fit.r2); s += b; }
    if (v.band) { std::snprintf(b, sizeof b, "   band: the run's estimate ±%.0f", v.bandSigma); s += b; }
    return s;
}

inline std::string ClipLine(const View& v) {
    if (v.clipped <= 0) return "";
    char b[120];
    std::snprintf(b, sizeof b, "%d reading%s clipped (peak %d+ of 255), marked ×", v.clipped,
                  v.clipped == 1 ? "" : "s", kClipPeak);
    return b;
}

// The bursts behind a planetary run's points, when it kept their frames.
inline std::string BurstLine(const View& v) {
    if (v.lowerBetter) return "";
    if (!v.banded) return "Each step: the run's own score and spread   (it kept no frames for a band-mean)";
    double slo = INFINITY, shi = -INFINITY; int flo = 1 << 30, fhi = 0;
    for (const auto& p : v.pts) {
        if (!p.band) continue;
        if (std::isfinite(p.seconds) && p.seconds > 0) { slo = (std::min)(slo, p.seconds); shi = (std::max)(shi, p.seconds); }
        flo = (std::min)(flo, p.frames); fhi = (std::max)(fhi, p.frames);
    }
    char b[200], fr[48], sec[64];
    if (flo == fhi) std::snprintf(fr, sizeof fr, "%d frames", flo); else std::snprintf(fr, sizeof fr, "%d-%d frames", flo, fhi);
    if (!std::isfinite(slo)) std::snprintf(sec, sizeof sec, "length not timed");
    else if (shi - slo < 0.05) std::snprintf(sec, sizeof sec, "%.1f s", slo);
    else std::snprintf(sec, sizeof sec, "%.1f-%.1f s", slo, shi);
    std::snprintf(b, sizeof b, "Bursts %s a step, %s   each point the mean of the %s, the bar its spread", sec, fr, v.bandText.c_str());
    return b;
}

inline std::string MetricLabel(const View& v) {
    return v.lowerBetter ? "HFD px, lower is sharper" : "edge score, higher is sharper";
}

inline constexpr const char* kMeasuredNote =
    "Positions as measured.   The focuser's count drifts: not a place to return to.";

} // namespace raduk::core::vcurve
