#pragma once
// ============================================================
// FocusRefine.h -- phase 198.0: focus and exposure as one feature (pure)
//
// The owner, 2026-12-06: autofocus "is not written in a robust way to
// achieve the 3 part focus (Focuser, Gain, Exposure)", and the redesign
// "means collapsing AE and Autofocus. MVP1 is for autofocus to refine an
// already focused object." Plan: docs/Phase198-Plan-Focus-And-Exposure.md.
//
// The arithmetic, all pure, no Windows, no threads:
//
//   ResolveZone       the critical focus zone in focuser steps, and where
//                     the figure came from (calibration, rig.ini, the
//                     mechanical estimate).
//   ScorePoint        one position's score from its frames: spike frames
//                     dropped (median + MAD), the best few percent kept,
//                     with a spread, an SNR and a weight for the fit.
//   PeakInBand        the validity band: is the light at this probe the
//                     light the exposure was chosen for?
//   FitPeakRobust     a weighted parabola with Huber reweighting, its
//                     vertex and the vertex's error bar; refuses a fit
//                     with no support on both sides.
//   DecideMove        no move inside half a zone; one capped correction
//                     outside it; refusal reasons in words.
//   RefineProbes      -2z..+2z, in the order that approaches each the
//                     final way.
//   ReproducesBaseline the take-up check: did the 0 probe find the
//                     picture the refine started from?
//   DropSpikePoints / CoarseAgree   198.4: guards on the old wide sweep.
//   Keeper*           198.2: the in-run focus keeper, a one-state Kalman
//                     filter on the best-focus offset from the RUNS
//                     baseline, predicted from temperature, corrected by
//                     image measurements; it moves only past half a zone.
//
// The scores here are brightness-invariant edge scores (FocusMetric.h,
// divided by the mean squared), so exposure may differ between two
// readings without corrupting the comparison. That is what lets exposure
// and focus be one feature: exposure is set for the focused planet first
// and the band then checks that every probe is still lit as it was.
//
// UNVERIFIED(item 82): REFINE's probes one zone apart rise and fall on a real planet; the zone figure matches CALIBRATE FOCUS
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "FocusOptics.h"

namespace raduk::core::refine {
namespace optics = raduk::core::optics;

// ── The critical focus zone ─────────────────────────────────────
// Full depth 4.88 lambda N^2 (+/-2.44 lambda N^2), lambda 0.55 um, as
// FocusCalibration.h's CriticalZoneUm. In steps it needs um per step. The
// mechanical estimate: 5,760 steps a turn, a 0.9 mm thread, a moving
// primary's ~26x: about 4 um of focal-plane travel a step. It is an
// estimate (FocusCalibration.h: the thread is 0.75-1.06 mm); CALIBRATE
// FOCUS measures it.
inline constexpr double kMechUmPerStep = optics::kUmPerStep;   // 4.06 (FocusOptics.h)
inline constexpr double kWavelengthUm  = optics::kWavelengthUm;

struct Zone {
    double fullUm = 0.0;      // the whole depth, 4.88 lambda N^2
    double umPerStep = 0.0;
    int    steps = 0;         // the whole depth in steps
    std::string source;       // "calibration" | "rig.ini FocusZoneSteps" | "mechanical estimate"
    int Half() const { return (std::max)(1, steps / 2); }
};

// calibZoneSteps: the newest critical_zone_steps from focus_calibration.ini
// (<= 0: none). rigZoneSteps: rig.ini FocusZoneSteps (<= 0: unset).
inline Zone ResolveZone(double focalRatio, double calibZoneSteps, double rigZoneSteps) {
    Zone z;
    const double N = focalRatio > 0 ? focalRatio : 10.0;
    z.fullUm = 4.88 * kWavelengthUm * N * N;
    if (calibZoneSteps >= 4) {
        z.steps = (int)std::lround(calibZoneSteps);
        z.source = "calibration";
    } else if (rigZoneSteps >= 4) {
        z.steps = (int)std::lround(rigZoneSteps);
        z.source = "rig.ini FocusZoneSteps";
    } else {
        z.steps = (int)std::lround(z.fullUm / kMechUmPerStep);
        z.source = "mechanical estimate";
    }
    z.steps = (std::max)(4, z.steps);
    z.umPerStep = z.fullUm / z.steps;
    return z;
}

// The newest measured zone in focus_calibration.ini's text (blocks
// appended by CALIBRATE FOCUS, phase 161.3): the last block with ok=1 and
// a critical_zone_steps line. 0 when there is none.
inline double NewestCalibratedZone(const std::string& text) {
    double found = 0.0, cur = 0.0;
    bool ok = false, inBlock = false;
    size_t p = 0;
    auto close = [&]() { if (inBlock && ok && cur > 0) found = cur; };
    while (p <= text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(p, e - p);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.rfind("[calibration", 0) == 0) { close(); inBlock = true; ok = false; cur = 0.0; }
        else if (line == "ok=1") ok = true;
        else if (line.rfind("critical_zone_steps=", 0) == 0) cur = std::atof(line.c_str() + 20);
        p = e + 1;
    }
    close();
    return found;
}

// ── Robust statistics ───────────────────────────────────────────
inline double Median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}
// MAD scaled to a Gaussian sigma.
inline double MadSigma(const std::vector<double>& v, double med) {
    std::vector<double> d;
    d.reserve(v.size());
    for (double x : v) d.push_back(std::fabs(x - med));
    return 1.4826 * Median(d);
}

// One position, from its frames' scores.
struct PointScore {
    bool   ok = false;
    double score = 0.0;    // median of the kept best frames
    double spread = 0.0;   // robust sigma of the frames kept after spikes went
    double snr = 0.0;      // score over its standard error
    double weight = 0.0;   // for the fit: 1 / standard error^2
    int    used = 0, dropped = 0;
};

inline constexpr double kSpikeSigmas  = 5.0;   // a frame this far above the median is a spike
inline constexpr double kBestFraction = 0.25;  // the best quarter of the frames sets the score
inline constexpr int    kMinFrames    = 3;

inline PointScore ScorePoint(const std::vector<double>& frames, double bestFrac = kBestFraction) {
    PointScore p;
    std::vector<double> v;
    for (double x : frames) if (std::isfinite(x) && x > 0.0) v.push_back(x);
    if ((int)v.size() < kMinFrames) { p.dropped = (int)frames.size() - (int)v.size(); return p; }
    const double med = Median(v);
    double sig = MadSigma(v, med);
    // Spikes: far above the median. With a zero MAD (identical frames) a
    // frame over three times the median is still a spike.
    std::vector<double> kept;
    for (double x : v) {
        const bool spike = sig > 0 ? (x > med + kSpikeSigmas * sig) : (x > 3.0 * med);
        if (!spike) kept.push_back(x);
    }
    p.dropped = (int)frames.size() - (int)kept.size();
    if ((int)kept.size() < kMinFrames) return p;
    std::sort(kept.begin(), kept.end());
    const int nBest = (std::max)(kMinFrames, (int)std::lround(bestFrac * kept.size()));
    std::vector<double> best(kept.end() - (std::min)((int)kept.size(), nBest), kept.end());
    p.score = Median(best);
    const double kmed = Median(kept);
    sig = MadSigma(kept, kmed);
    if (!(sig > 0)) sig = 0.01 * (std::max)(p.score, 1e-9);   // a floor: no point is perfect
    p.spread = sig;
    p.used = (int)best.size();
    const double se = sig / std::sqrt((double)kept.size());
    p.snr = p.score / se;
    p.weight = 1.0 / (se * se);
    p.ok = p.score > 0;
    return p;
}

// 2026-12-13: ScorePoint with the frames taken in batches spread over time
// (batchOf: each frame's batch, 0, 1, ...). The score is ScorePoint's, over
// all the frames. Its standard error is the larger of ScorePoint's (which
// treats every frame as independent) and the scatter of the batches' own
// scores over the square root of their number: frames a few tens of
// milliseconds apart share their seeing, so the first alone overstates
// what 20 frames know (the batch-means estimator for a correlated series).
// With fewer than two usable batches it is ScorePoint unchanged.
inline PointScore ScorePointBatched(const std::vector<double>& frames, const std::vector<int>& batchOf,
                                    double bestFrac = kBestFraction) {
    PointScore p = ScorePoint(frames, bestFrac);
    if (!p.ok || batchOf.size() != frames.size()) return p;
    int nb = 0;
    for (int b : batchOf) nb = (std::max)(nb, b + 1);
    if (nb < 2) return p;
    std::vector<std::vector<double>> g((size_t)nb);
    for (size_t i = 0; i < frames.size(); ++i) if (batchOf[i] >= 0) g[(size_t)batchOf[i]].push_back(frames[i]);
    std::vector<double> bs;
    for (auto& v : g) {
        const PointScore q = ScorePoint(v, bestFrac);
        if (q.ok) bs.push_back(q.score);
    }
    if (bs.size() < 2) return p;
    double m = 0;
    for (double v : bs) m += v;
    m /= (double)bs.size();
    double s2 = 0;
    for (double v : bs) s2 += (v - m) * (v - m);
    s2 /= (double)(bs.size() - 1);
    const double seBatch = std::sqrt(s2 / (double)bs.size());
    const double seIid = 1.0 / std::sqrt(p.weight);
    const double se = (std::max)(seBatch, seIid);
    p.snr = p.score / se;
    p.weight = 1.0 / (se * se);
    return p;
}

// ── The validity band ───────────────────────────────────────────
// The light at a probe against the light the exposure was chosen for.
inline constexpr double kBandLow = 0.75, kBandHigh = 1.33;

inline bool PeakInBand(double peak, double openingPeak, std::string* why = nullptr) {
    if (!(peak > 0) || !(openingPeak > 0)) { if (why) *why = "no peak brightness measured"; return false; }
    const double r = peak / openingPeak;
    if (r >= kBandLow && r <= kBandHigh) return true;
    if (why) {
        char b[160];
        std::snprintf(b, sizeof b, "the light changed: peak %.0f against %.0f when exposure was set (%.2fx, allowed %.2f-%.2f)",
                      peak, openingPeak, r, kBandLow, kBandHigh);
        *why = b;
    }
    return false;
}

// ── Weighted Huber parabola ─────────────────────────────────────
struct PeakFit {
    bool   ok = false;
    double vertex = 0.0;   // steps
    double sigma = 0.0;    // the vertex's 1-sigma error, steps
    double a = 0, b = 0, c = 0;   // 1/score = a (x-x0)^2 + b (x-x0) + c
    double x0 = 0;
    int    n = 0;
    std::string why;
};

namespace detail {
// Solve the 3x3 system M p = r; false if singular. Also returns M^-1.
inline bool Solve3(const double M[3][3], const double r[3], double p[3], double inv[3][3]) {
    const double det =
        M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) -
        M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0]) +
        M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0]);
    if (!(std::fabs(det) > 1e-300)) return false;
    inv[0][0] =  (M[1][1] * M[2][2] - M[1][2] * M[2][1]) / det;
    inv[0][1] = -(M[0][1] * M[2][2] - M[0][2] * M[2][1]) / det;
    inv[0][2] =  (M[0][1] * M[1][2] - M[0][2] * M[1][1]) / det;
    inv[1][0] = -(M[1][0] * M[2][2] - M[1][2] * M[2][0]) / det;
    inv[1][1] =  (M[0][0] * M[2][2] - M[0][2] * M[2][0]) / det;
    inv[1][2] = -(M[0][0] * M[1][2] - M[0][2] * M[1][0]) / det;
    inv[2][0] =  (M[1][0] * M[2][1] - M[1][1] * M[2][0]) / det;
    inv[2][1] = -(M[0][0] * M[2][1] - M[0][1] * M[2][0]) / det;
    inv[2][2] =  (M[0][0] * M[1][1] - M[0][1] * M[1][0]) / det;
    for (int i = 0; i < 3; ++i) p[i] = inv[i][0] * r[0] + inv[i][1] * r[1] + inv[i][2] * r[2];
    return true;
}
}  // namespace detail

inline constexpr double kHuberK = 1.345;

// xs: positions; ys: scores; ws: weights (1/se^2). Points with weight <= 0
// are left out.
//
// The parabola is fitted to 1/score, not to the score. An edge's gradient
// energy goes as 1/w^2 with the blur width w, and w^2 = w0^2 + (k d)^2 at
// defocus d, so the score is a Lorentzian in d and its inverse is exactly
// a parabola: a fit over +/-2 zones then has no shape bias. (A parabola
// through the score itself pulled the vertex toward the probes' centre by
// up to 58 steps on a 66-step zone in tests/focus_refine.cpp.) The weights
// carry over as w * score^4 (the variance of 1/s is var(s) / s^4). The
// inverse opens upward: its vertex is the score's peak.
inline PeakFit FitPeakRobust(const std::vector<double>& xs, const std::vector<double>& ys,
                             const std::vector<double>& ws) {
    PeakFit f;
    std::vector<double> x, y, w;
    for (size_t i = 0; i < xs.size() && i < ys.size() && i < ws.size(); ++i)
        if (ws[i] > 0 && std::isfinite(ys[i]) && ys[i] > 0) {
            x.push_back(xs[i]);
            y.push_back(1.0 / ys[i]);
            w.push_back(ws[i] * ys[i] * ys[i] * ys[i] * ys[i]);
        }
    f.n = (int)x.size();
    if (f.n < 3) { f.why = "fewer than three measured positions"; return f; }
    double xmin = x[0], xmax = x[0];
    for (double v : x) { xmin = (std::min)(xmin, v); xmax = (std::max)(xmax, v); }
    f.x0 = 0.5 * (xmin + xmax);
    const double scale = (std::max)(1.0, 0.5 * (xmax - xmin));   // u in about [-1, 1]
    std::vector<double> u(x.size());
    for (size_t i = 0; i < x.size(); ++i) u[i] = (x[i] - f.x0) / scale;

    std::vector<double> rw(x.size(), 1.0);   // Huber's robustness weights
    double p[3] = {0, 0, 0}, inv[3][3] = {};
    double s2 = 1.0;
    for (int it = 0; it < 12; ++it) {
        double M[3][3] = {}, r[3] = {};
        for (size_t i = 0; i < u.size(); ++i) {
            const double ww = w[i] * rw[i];
            const double phi[3] = {u[i] * u[i], u[i], 1.0};
            for (int a = 0; a < 3; ++a) {
                r[a] += ww * phi[a] * y[i];
                for (int b = 0; b < 3; ++b) M[a][b] += ww * phi[a] * phi[b];
            }
        }
        if (!detail::Solve3(M, r, p, inv)) { f.why = "the positions do not determine a parabola"; return f; }
        // Standardised residuals, scaled by their MAD.
        std::vector<double> res(u.size());
        for (size_t i = 0; i < u.size(); ++i)
            res[i] = (y[i] - (p[0] * u[i] * u[i] + p[1] * u[i] + p[2])) * std::sqrt(w[i]);
        const double sres = (std::max)(1e-12, MadSigma(res, Median(res)));
        bool changed = false;
        for (size_t i = 0; i < u.size(); ++i) {
            const double t = std::fabs(res[i]) / sres;
            const double nw = t <= kHuberK ? 1.0 : kHuberK / t;
            if (std::fabs(nw - rw[i]) > 1e-6) changed = true;
            rw[i] = nw;
        }
        // Residual variance (reduced chi-square), at least 1: the weights
        // already carry each point's own noise.
        double chi = 0, sw = 0;
        for (size_t i = 0; i < u.size(); ++i) { chi += rw[i] * res[i] * res[i]; sw += rw[i]; }
        s2 = (u.size() > 3) ? (std::max)(1.0, chi / (double)(u.size() - 3)) : 1.0;
        if (!changed) break;
    }
    f.a = p[0] / (scale * scale);   // of 1/score
    f.b = p[1] / scale;
    f.c = p[2];
    if (!(p[0] > 0)) { f.why = "the scores do not rise to a peak (flat, or lowest in the middle)"; return f; }
    const double vu = -p[1] / (2.0 * p[0]);
    f.vertex = f.x0 + vu * scale;
    // Error propagation: v = -b / (2a) in u.
    const double dva = p[1] / (2.0 * p[0] * p[0]);
    const double dvb = -1.0 / (2.0 * p[0]);
    const double var = s2 * (dva * dva * inv[0][0] + 2 * dva * dvb * inv[0][1] + dvb * dvb * inv[1][1]);
    f.sigma = std::sqrt((std::max)(0.0, var)) * scale;
    if (f.vertex < xmin || f.vertex > xmax) {
        char b[160];
        std::snprintf(b, sizeof b, "the peak (%.0f) lies outside the probed span %.0f to %.0f", f.vertex, xmin, xmax);
        f.why = b;
        return f;
    }
    int left = 0, right = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        if (rw[i] < 0.5) continue;
        if (x[i] < f.vertex) ++left; else if (x[i] > f.vertex) ++right;
    }
    if (left == 0 || right == 0) { f.why = "no trusted point on one side of the peak"; return f; }
    f.ok = true;
    return f;
}

// ── The move gate ───────────────────────────────────────────────
struct MoveDecision {
    bool move = false;
    int  target = 0;
    bool capped = false;
    std::string why;
};

// One correction, or none. capSteps: the most one correction may move.
inline MoveDecision DecideMove(int current, const PeakFit& fit, const Zone& z, int capSteps,
                               int minBound, int maxBound) {
    MoveDecision d;
    d.target = current;
    char b[240];
    if (!fit.ok) { d.why = "not moving: " + fit.why; return d; }
    const double off = fit.vertex - current;
    if (fit.sigma > z.steps) {
        std::snprintf(b, sizeof b, "not moving: the fit is too uncertain (%+.0f steps +/- %.0f, the zone is %d)",
                      off, fit.sigma, z.steps);
        d.why = b;
        return d;
    }
    if (std::fabs(off) < z.Half()) {
        std::snprintf(b, sizeof b, "not moving: focus is %+.0f steps +/- %.0f away, inside half a zone (%d of %d steps, %s)",
                      off, fit.sigma, z.Half(), z.steps, z.source.c_str());
        d.why = b;
        return d;
    }
    int step = (int)std::lround(off);
    if (std::abs(step) > capSteps) { step = step > 0 ? capSteps : -capSteps; d.capped = true; }
    d.target = (std::max)(minBound, (std::min)(maxBound, current + step));
    d.move = d.target != current;
    std::snprintf(b, sizeof b, "moving %+d steps to %d: focus is %+.0f +/- %.0f steps away, past half a zone (%d)%s",
                  d.target - current, d.target, off, fit.sigma, z.Half(), d.capped ? ", capped" : "");
    d.why = b;
    return d;
}

// ── REFINE's probes ─────────────────────────────────────────────
// -each..+each zones round the current position, ordered so that walking
// them in order travels the final way (finalDir +1: ascending).
inline std::vector<int> RefineProbes(int current, int zoneSteps, int finalDir, int each = 2,
                                     int minBound = 0, int maxBound = 1 << 30) {
    std::vector<int> p;
    for (int k = -each; k <= each; ++k) {
        const int pos = current + k * zoneSteps;
        if (pos >= minBound && pos <= maxBound) p.push_back(pos);
    }
    if (finalDir < 0) std::reverse(p.begin(), p.end());
    return p;
}

// The take-up check. The refine starts by scoring where the focuser is
// (the baseline); the 0 probe returns there after the take-up. If the
// two differ beyond their noise, the take-up did not take the slack up
// and the probes did not land where the log says.
inline constexpr double kReproduceSigmas = 3.0;
inline constexpr double kReproduceFloor  = 0.08;   // and 8% of the score: seeing alone moves it

inline bool ReproducesBaseline(const PointScore& base, const PointScore& zero, std::string* why = nullptr) {
    if (!base.ok || !zero.ok) { if (why) *why = "a score is missing"; return false; }
    const double seb = base.spread / std::sqrt((double)(std::max)(1, base.used));
    const double sez = zero.spread / std::sqrt((double)(std::max)(1, zero.used));
    const double tol = (std::max)(kReproduceSigmas * std::sqrt(seb * seb + sez * sez), kReproduceFloor * base.score);
    const double d = zero.score - base.score;
    if (std::fabs(d) <= tol) return true;
    if (why) {
        char b[220];
        std::snprintf(b, sizeof b, "back at the start the score was %.4f against %.4f when the refine began (allowed +/-%.4f): "
                      "the take-up did not take up the focuser's slack, so the probes did not land where they were sent",
                      zero.score, base.score, tol);
        *why = b;
    }
    return false;
}

// ── 198.4: guards on the old wide sweep ─────────────────────────
// A point is a spike when it scores over `ratio` times BOTH neighbours
// and the sweep's median. 2026-12-05 23:36: 98% among 3.5-7%.
inline std::vector<bool> DropSpikePoints(const std::vector<double>& scores, double ratio = 3.0) {
    std::vector<bool> keep(scores.size(), true);
    if (scores.size() < 3) return keep;
    const double med = Median(scores);
    for (size_t i = 0; i < scores.size(); ++i) {
        const double s = scores[i];
        if (!(s > 0)) continue;
        const double l = i > 0 ? scores[i - 1] : -1.0;
        const double r = i + 1 < scores.size() ? scores[i + 1] : -1.0;
        const bool overL = l < 0 || s > ratio * l;
        const bool overR = r < 0 || s > ratio * r;
        if (overL && overR && s > ratio * med) keep[i] = false;
    }
    return keep;
}

// The fit and the HFD^2 cross-check must agree to within three sample
// spacings (and at least 1,200 steps), or the sweep does not move focus.
// Three, not two: on the emulator good sweeps disagree by up to ~2.1
// spacings (the coarse result only seeds the fine pass); 2026-12-05 23:37
// disagreed by 5.6 (3,354 steps at 600).
inline bool CoarseAgree(int fitPos, double crossPos, int spacing, std::string* why = nullptr) {
    if (!std::isfinite(crossPos)) return true;   // no cross-check: nothing to disagree with
    const double tol = (std::max)(3.0 * spacing, 1200.0);
    const double d = fitPos - crossPos;
    if (std::fabs(d) <= tol) return true;
    if (why) {
        char b[200];
        std::snprintf(b, sizeof b, "the fit (%d) and the HFD^2 cross-check (%.0f) disagree by %+.0f steps (allowed %.0f)",
                      fitPos, crossPos, d, tol);
        *why = b;
    }
    return false;
}

// ── 198.2: the in-run keeper ────────────────────────────────────
// State: x, the best-focus offset from the RUNS baseline in steps, and P,
// its variance. Prediction from the focuser's temperature (a slope in
// steps per degree C, FocusTempModel.h, used only when that model says it
// is confident); observation from a micro-refine's fitted position.
//
// UNVERIFIED(item 83): focus on this tube follows the focuser's temperature closely enough for the keeper's prediction to help
struct KeeperConfig {
    int    maxMove = 30;            // one micro move, steps
    int    maxFromBaseline = 100;   // net, per sequence (the owner's own moves on 12-06 were under 100)
    double dropFrac = 0.10;         // sharpness must fall this far below the baseline to count
    double slopeStepsPerC = 0.0;    // FocusTempModel's slope
    bool   slopeConfident = false;  // FocusTempModel's verdict
    double slopeSigma = 0.0;        // its uncertainty, steps per C
    double processVarPerHour = 400.0;  // steps^2 an hour of unexplained drift (20 steps an hour, 1 sigma)
};

struct KeeperState {
    double x = 0.0;            // predicted offset of best focus from the baseline, steps
    double P = 0.0;            // its variance
    int    applied = 0;        // net steps moved this sequence
    int    dirLock = 0;        // +1/-1 once a move was made; never reversed in a sequence
    double lastTempC = NAN;
    double lastTSec = NAN;
    bool   stopped = false;
    std::string stopWhy;
};

inline void KeeperStart(KeeperState& s, double tempC, double tSec) {
    s = KeeperState{};
    s.lastTempC = tempC;
    s.lastTSec = tSec;
}

inline void KeeperPredict(KeeperState& s, const KeeperConfig& c, double tempC, double tSec) {
    const double dt = std::isfinite(s.lastTSec) ? (std::max)(0.0, tSec - s.lastTSec) : 0.0;
    if (c.slopeConfident && std::isfinite(tempC) && std::isfinite(s.lastTempC)) {
        const double dT = tempC - s.lastTempC;
        s.x += c.slopeStepsPerC * dT;
        s.P += c.slopeSigma * c.slopeSigma * dT * dT;
    }
    s.P += c.processVarPerHour * dt / 3600.0;
    if (std::isfinite(tempC)) s.lastTempC = tempC;
    s.lastTSec = tSec;
}

// A measured offset of best focus from the baseline (a micro-refine's
// vertex minus the baseline), with its variance.
inline void KeeperObserve(KeeperState& s, double measured, double measVar) {
    if (!(measVar > 0)) measVar = 1.0;
    const double K = s.P / (s.P + measVar);
    s.x += K * (measured - s.x);
    s.P = (1.0 - K) * s.P;
}

struct KeeperObs {
    bool   valid = false;
    double scoreRatio = 1.0;   // the edge score now over the baseline's
    double scoreNoise = 0.0;   // the ratio's relative noise (1 sigma)
    double peakRatio = 1.0;    // the planet's peak now over the baseline's
};

enum class KeeperKind { None, Micro, Refine, Stop };

struct KeeperAction {
    KeeperKind kind = KeeperKind::None;
    int steps = 0;
    std::string why;
};

inline const char* KeeperKindName(KeeperKind k) {
    switch (k) {
        case KeeperKind::None:   return "none";
        case KeeperKind::Micro:  return "micro";
        case KeeperKind::Refine: return "refine";
        case KeeperKind::Stop:   return "stop";
    }
    return "?";
}

inline KeeperAction KeeperDecide(const KeeperState& s, const KeeperObs& o, const Zone& z, const KeeperConfig& c) {
    KeeperAction a;
    char b[260];
    if (s.stopped) { a.why = "keeper stopped for this sequence: " + s.stopWhy; return a; }
    if (!o.valid) { a.why = "no measurement of the picture: not moving"; return a; }
    std::string band;
    if (!PeakInBand(o.peakRatio, 1.0, &band)) {
        std::snprintf(b, sizeof b, "not moving: the planet's light is %.2fx the baseline's (cloud, altitude or haze), "
                      "not a focus change", o.peakRatio);
        a.why = b;
        return a;
    }
    // Backlog 1.3 (2026-12-28): the same noise rule as the button's bursts
    // (three standard errors, never under the floor): a softening smaller
    // than the seeing's noise is not a focus change. Was two.
    const double drop = (std::max)(c.dropFrac, kReproduceSigmas * o.scoreNoise);
    const bool softened = o.scoreRatio < 1.0 - drop;
    const double pending = s.x - s.applied;
    if (!softened) {
        if (c.slopeConfident && std::fabs(pending) >= z.Half())
            std::snprintf(b, sizeof b, "not moving: temperature predicts %+.0f steps, but sharpness holds at %.0f%% of the baseline",
                          pending, 100.0 * o.scoreRatio);
        else
            std::snprintf(b, sizeof b, "not moving: sharpness holds at %.0f%% of the baseline (a drop below %.0f%% counts)",
                          100.0 * o.scoreRatio, 100.0 * (1.0 - drop));
        a.why = b;
        return a;
    }
    if (std::abs(s.applied) >= c.maxFromBaseline) {
        a.kind = KeeperKind::Stop;
        std::snprintf(b, sizeof b, "sharpness is down to %.0f%%, but the keeper has already moved %+d steps, its limit of %d "
                      "from the baseline: refocus by hand or run REFINE", 100.0 * o.scoreRatio, s.applied, c.maxFromBaseline);
        a.why = b;
        return a;
    }
    if (c.slopeConfident && std::fabs(pending) >= z.Half()) {
        int st = (int)std::lround(pending);
        st = (std::max)(-c.maxMove, (std::min)(c.maxMove, st));
        const int room = c.maxFromBaseline - std::abs(s.applied);
        if (std::abs(st) > room) st = st > 0 ? room : -room;
        const int sg = st > 0 ? 1 : -1;
        if (s.dirLock != 0 && sg != s.dirLock) {
            std::snprintf(b, sizeof b, "not moving: temperature now points the other way (%+.0f steps) and the keeper never "
                          "reverses within a sequence", pending);
            a.why = b;
            return a;
        }
        a.kind = KeeperKind::Micro;
        a.steps = st;
        std::snprintf(b, sizeof b, "micro move %+d steps: sharpness down to %.0f%% and temperature predicts %+.0f steps "
                      "(past half a zone, %d)", st, 100.0 * o.scoreRatio, pending, z.Half());
        a.why = b;
        return a;
    }
    a.kind = KeeperKind::Refine;
    std::snprintf(b, sizeof b, "sharpness down to %.0f%% with no confident temperature direction: a micro-refine "
                  "(probes one zone apart, at most %d steps from the baseline)", 100.0 * o.scoreRatio, c.maxFromBaseline);
    a.why = b;
    return a;
}

// After a move: book it; a move that made the picture worse beyond its
// noise stops the keeper for the sequence (no reversal: with this
// focuser's slack a reversal may not move the mirror at all).
inline void KeeperAfterMove(KeeperState& s, int steps, double ratioBefore, double ratioAfter, double noise) {
    s.applied += steps;
    if (steps != 0) s.dirLock = steps > 0 ? 1 : -1;
    // Backlog 1.3: "worse" means worse beyond the noise (three standard
    // errors, at least the 8% seeing alone moves a score), as the button's
    // bursts are judged; a smaller fall is the seeing and does not stop the
    // keeper. Was the larger of 3% and two standard errors.
    if (ratioAfter < ratioBefore - (std::max)(kReproduceFloor, kReproduceSigmas * noise)) {
        char b[200];
        std::snprintf(b, sizeof b, "the %+d step move made it worse (%.0f%% -> %.0f%% of the baseline); focus left there, "
                      "not reversed", steps, 100.0 * ratioBefore, 100.0 * ratioAfter);
        s.stopped = true;
        s.stopWhy = b;
    }
}

// ── 198.6: a steady slope with no peak, and the walk that follows it ──
// 2026-12-20 01:37 (Jupiter, the mechanical zone of 66 steps): REFINE's
// five probes scored 0.349, 0.336, 0.314, 0.321, 0.300 from 161,595 up to
// 161,859, rising every way toward lower numbers with every point kept.
// The fit said "the scores do not rise to a peak" and REFINE left the
// focuser where it was. Focus was 5,110 steps in (the owner moved there by
// hand two minutes later). A steady slope with good signal says which way
// focus is even when the probes never reach it, so REFINE now follows it.
//
// ReadSlope judges the probes. It says a direction only when all of these
// hold, so a flat or noisy set, or a set whose low probes share one mirror
// position (slack bigger than the take-up: the end pair reads the same),
// never qualifies:
//   - at least four kept points;
//   - a weighted straight line through them is clear of zero by
//     kSlopeMinT of its own error (inflated by any scatter beyond the
//     points' own noise);
//   - the scores' rank order follows position (Spearman |rho| at least
//     kSlopeMinRho);
//   - the best kept point is the end the slope rises toward;
//   - that end is better than its neighbour by kSlopeEndSe of their
//     combined error (the slope still rises at the edge, it is not a
//     plateau).
// UNVERIFIED(item 161): a steady slope with these thresholds on a real planet points at focus, and the walk finds the peak
inline constexpr double kSlopeMinT   = 3.0;
inline constexpr double kSlopeMinRho = 0.7;
inline constexpr double kSlopeEndSe  = 1.0;

struct SlopeRead {
    int    dir = 0;          // +1: focus lies above the probes, -1: below, 0: no clear slope
    double t = 0.0;          // the line's slope over its error
    double rho = 0.0;        // Spearman's rank correlation of score with position
    double endSe = 0.0;      // the rising end over its neighbour, in combined errors
    int    n = 0;            // kept points
    double from = 0.0;       // the best kept point (the end it rises toward)
    double fromScore = 0.0;
    std::string why;         // in words, why it does or does not say a direction
};

// xs: positions; ys: scores; ws: 1/se^2 (<= 0: left out).
inline SlopeRead ReadSlope(const std::vector<double>& xs, const std::vector<double>& ys, const std::vector<double>& ws) {
    SlopeRead r;
    struct P { double x, y, w; };
    std::vector<P> v;
    for (size_t i = 0; i < xs.size() && i < ys.size() && i < ws.size(); ++i)
        if (ws[i] > 0 && std::isfinite(ys[i]) && ys[i] > 0) v.push_back({xs[i], ys[i], ws[i]});
    std::sort(v.begin(), v.end(), [](const P& a, const P& b) { return a.x < b.x; });
    r.n = (int)v.size();
    char b[220];
    if (r.n < 4) { r.why = "fewer than four kept points: no slope read"; return r; }
    // Weighted least squares, y = a + k x.
    double sw = 0, sx = 0, sy = 0;
    for (const P& p : v) { sw += p.w; sx += p.w * p.x; sy += p.w * p.y; }
    const double mx = sx / sw, my = sy / sw;
    double sxx = 0, sxy = 0;
    for (const P& p : v) { sxx += p.w * (p.x - mx) * (p.x - mx); sxy += p.w * (p.x - mx) * (p.y - my); }
    if (!(sxx > 0)) { r.why = "the points share one position"; return r; }
    const double k = sxy / sxx;
    double chi = 0;
    for (const P& p : v) { const double e = p.y - (my + k * (p.x - mx)); chi += p.w * e * e; }
    const double s2 = (std::max)(1.0, chi / (double)(r.n - 2));   // never deflated below the points' own noise
    const double se = std::sqrt(s2 / sxx);
    r.t = se > 0 ? k / se : 0.0;
    // Spearman on ranks (ties share their mean rank).
    auto ranks = [](std::vector<double> a) {
        std::vector<size_t> idx(a.size());
        for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
        std::sort(idx.begin(), idx.end(), [&](size_t i, size_t j) { return a[i] < a[j]; });
        std::vector<double> rk(a.size());
        for (size_t i = 0; i < idx.size();) {
            size_t j = i;
            while (j + 1 < idx.size() && a[idx[j + 1]] == a[idx[i]]) ++j;
            for (size_t q = i; q <= j; ++q) rk[idx[q]] = 0.5 * (double)(i + j);
            i = j + 1;
        }
        return rk;
    };
    std::vector<double> px, py;
    for (const P& p : v) { px.push_back(p.x); py.push_back(p.y); }
    const std::vector<double> rx = ranks(px), ry = ranks(py);
    double mrx = 0, mry = 0;
    for (size_t i = 0; i < rx.size(); ++i) { mrx += rx[i]; mry += ry[i]; }
    mrx /= (double)rx.size(); mry /= (double)ry.size();
    double cxy = 0, cxx = 0, cyy = 0;
    for (size_t i = 0; i < rx.size(); ++i) {
        cxy += (rx[i] - mrx) * (ry[i] - mry); cxx += (rx[i] - mrx) * (rx[i] - mrx); cyy += (ry[i] - mry) * (ry[i] - mry);
    }
    r.rho = (cxx > 0 && cyy > 0) ? cxy / std::sqrt(cxx * cyy) : 0.0;
    const int dir = k > 0 ? 1 : -1;
    const P& end = dir > 0 ? v.back() : v.front();
    const P& nb = dir > 0 ? v[v.size() - 2] : v[1];
    size_t best = 0;
    for (size_t i = 1; i < v.size(); ++i) if (v[i].y > v[best].y) best = i;
    const double seEnd = std::sqrt(1.0 / end.w + 1.0 / nb.w);
    r.endSe = seEnd > 0 ? (end.y - nb.y) / seEnd : 0.0;
    r.from = end.x;
    r.fromScore = end.y;
    if (std::fabs(r.t) < kSlopeMinT) {
        std::snprintf(b, sizeof b, "no clear slope: the line is %.1f of its error from flat (%.1f needed)", std::fabs(r.t), kSlopeMinT);
        r.why = b; return r;
    }
    if (std::fabs(r.rho) < kSlopeMinRho) {
        std::snprintf(b, sizeof b, "no steady slope: the scores follow position only %.2f in rank (%.2f needed)", std::fabs(r.rho), kSlopeMinRho);
        r.why = b; return r;
    }
    if (&v[best] != &end) {
        r.why = "the best probe is not at the end the slope rises toward";
        return r;
    }
    if (r.endSe < kSlopeEndSe) {
        std::snprintf(b, sizeof b, "the slope flattens at its end (the end probe is %.1f errors above its neighbour, %.1f needed): "
                      "a plateau, or probes sharing one mirror position", r.endSe, kSlopeEndSe);
        r.why = b; return r;
    }
    r.dir = dir;
    std::snprintf(b, sizeof b, "a steady slope toward %s positions: %.1f errors from flat, rank %.2f, the end probe %.1f errors above its neighbour",
                  dir > 0 ? "higher" : "lower", std::fabs(r.t), r.rho, r.endSe);
    r.why = b;
    return r;
}

// The walk's limits and how it grows. A step starts at a zone (or, toward a
// far baseline, at the whole gap) and doubles while the score keeps rising,
// up to kChaseMaxStepZones zones; the whole walk stays within `limit` steps
// of where REFINE began and the focuser's bounds, and takes at most
// kChaseMaxPoints measurements before the fine passes.
inline constexpr int kChaseMaxStepZones = 16;
inline constexpr int kChaseMaxPoints    = 12;
inline constexpr int kChaseFinePasses   = 3;
// A point whose light fell below this fraction of the previous point's is
// cloud or a lost disc: it ends the walk and is left out of the fits.
inline constexpr double kChaseLightDrop = 0.5;
// A start this many zones from tonight's baseline (FocusExpect.h), and
// beyond twice the baseline's sigma, is far: REFINE widens its search to
// cover the gap instead of refusing.
inline constexpr int kBaselineFarZones = 4;

inline bool FarFromBaseline(int start, int basePos, double baseSigma, int zoneSteps) {
    const double g = std::fabs((double)(basePos - start));
    return g > (double)kBaselineFarZones * (double)(std::max)(1, zoneSteps) && g > 2.0 * baseSigma;
}

inline int ChaseNextStep(int step, int zone) {
    return (std::min)(step * 2, kChaseMaxStepZones * (std::max)(1, zone));
}

// Fine-pass probes across [lo, hi]: five points, at least a zone apart,
// centred on c, ordered to be walked the final way.
inline std::vector<int> FinePassProbes(int c, int spacing, int finalDir, int minBound, int maxBound) {
    std::vector<int> p;
    for (int k = -2; k <= 2; ++k) {
        const int pos = c + k * spacing;
        if (pos >= minBound && pos <= maxBound) p.push_back(pos);
    }
    if (finalDir < 0) std::reverse(p.begin(), p.end());
    return p;
}


// ── 2026-12-27: the AUTO FOCUS button's nudge ───────────────────
// The owner, 2026-12-26 18:16: "autofocus ruined a mostly good focus
// instead of making minor adjustments." The fine-tune reached its probes
// after a 1,500-step take-up. The 8SE's knob has slack of thousands of
// steps (unmeasured), so the take-up moved the mirror the way the slack
// was loaded and the return leg only crossed the slack: the mirror stayed
// ~1,500 steps out while the step count said "back where it began".
//
// The nudge never travels further than one zone on trust. Its rules:
//   - a probe is one zone, sent directly (no take-up);
//   - a probe is kept only when it measures BETTER than the start;
//   - after a probe that measured WORSE the mirror is walked back one zone
//     at a time until the picture the start had comes back (the slack is
//     crossed on evidence, not on a backlash figure);
//   - a walk back began against the knob's loaded side, so if it fails
//     (the light changed, a limit) reversing it by count returns the
//     mirror exactly to where the walk began, one zone from the start.
// So a wrong backlash number cannot ruin focus: the mirror rests only where
// the picture measured as good as the start or better, or within a zone or
// two of where the owner left it.
enum class NudgeRead { Better, Same, Worse, Lost };

inline const char* NudgeReadName(NudgeRead r) {
    switch (r) {
        case NudgeRead::Better: return "better";
        case NudgeRead::Same:   return "the same picture";
        case NudgeRead::Worse:  return "worse";
        default:                return "not judged";
    }
}

// Two scores' allowance: the take-up check's (three combined standard
// errors, or 8% of the larger: seeing alone moves it that much).
inline double PairTolerance(const PointScore& a, const PointScore& b) {
    const double sea = a.spread / std::sqrt((double)(std::max)(1, a.used));
    const double seb = b.spread / std::sqrt((double)(std::max)(1, b.used));
    return (std::max)(kReproduceSigmas * std::sqrt(sea * sea + seb * seb),
                      kReproduceFloor * (std::max)(a.score, b.score));
}

// A point against the start. Lost: no score, no planet light, or light
// outside the band (one zone of focus cannot change the peak that much, so
// that is cloud, haze or the planet leaving the frame, not focus).
inline NudgeRead JudgeNudge(const PointScore& base, double basePeak, const PointScore& p, double peak,
                            std::string* why = nullptr) {
    if (!p.ok) { if (why) *why = "too few frames scored (is the planet in the frame?)"; return NudgeRead::Lost; }
    if (basePeak > 0) {
        if (!(peak > 0)) {
            if (why) *why = "no planet light measured (the planet may have left the frame or the crop)";
            return NudgeRead::Lost;
        }
        std::string band;
        if (!PeakInBand(peak, basePeak, &band)) {
            if (why) *why = band + "; a zone of focus cannot do that, so the sky or the framing changed";
            return NudgeRead::Lost;
        }
    }
    const double tol = PairTolerance(base, p);
    char b[200];
    std::snprintf(b, sizeof b, "score %.5f against the start's %.5f (allowed +/-%.5f)", p.score, base.score, tol);
    if (why) *why = b;
    if (p.score > base.score + tol) return NudgeRead::Better;
    if (p.score < base.score - tol) return NudgeRead::Worse;
    return NudgeRead::Same;
}

// The walk back after a worse probe. While the knob's slack is being
// crossed the mirror does not move and the picture holds at the worse
// probe's score; then it climbs back to the start's. Stops:
//   Recovered  as good as the start, or better;
//   Lost       the light or the framing changed (JudgeNudge);
//   Fell       worse than where the walk began before it ever climbed:
//              the slack holds the mirror still, so that is the sky;
//   Passed     it climbed and then fell again without reaching the start:
//              the start's figure was a moment of good seeing, or the sky
//              changed. Nothing here says where the walk's best really is.
struct NudgeWalk {
    enum class Step { Continue, Recovered, Lost, Fell, Passed };
    PointScore base; double basePeak = 0;
    PointScore from;            // the worse probe the walk starts from
    PointScore best;            // the best point since it began to climb
    bool rising = false;
    int  climbPoints = 0;       // points that read above where the walk began since it began to climb
    bool reanchored = false;    // a first fall was taken as the walk's level, once
    Step Next(const PointScore& p, double peak, std::string* why = nullptr) {
        const NudgeRead r = JudgeNudge(base, basePeak, p, peak, why);
        if (r == NudgeRead::Lost) return Step::Lost;
        if (r == NudgeRead::Better || r == NudgeRead::Same) return Step::Recovered;
        const double tolFrom = PairTolerance(from, p);
        if (!rising) {
            if (p.score < from.score - tolFrom && !reanchored) {
                // 2026-12-28 (backlog 1.3; focus_approach_routine failed once
                // on PR 523's CI with "the score fell to 0.01394 from the
                // 0.01875 the walk began at"): while the slack holds the
                // mirror still, one point below the worse probe's figure says
                // that figure read high, or a moment of poorer seeing. Take it
                // as the walk's level once and keep crossing; a second fall
                // below that, or light that changes (Lost), still stops it.
                reanchored = true;
                from = p;
                return Step::Continue;
            }
            if (p.score < from.score - tolFrom) {
                if (why) {
                    char b[220];
                    std::snprintf(b, sizeof b, "the score fell to %.5f from the %.5f the walk began at, while the knob's slack "
                                  "should hold the mirror still: the sky or the framing changed", p.score, from.score);
                    *why = b;
                }
                return Step::Fell;
            }
            if (p.score > from.score + tolFrom) { rising = true; best = p; climbPoints = 1; }
            return Step::Continue;
        }
        if (p.score > from.score + tolFrom) ++climbPoints;
        if (p.score > best.score) { best = p; return Step::Continue; }
        if (p.score < best.score - PairTolerance(best, p)) {
            // 2026-12-27 (backlog 1.1, the CI flake "found from below, focus
            // -60"): while the slack is crossed the mirror holds still and the
            // scores scatter round the worse probe's. One point a little
            // above that scatter, then a point back at its level, is the
            // seeing, not a climb: the walk keeps crossing. A climb of two
            // points or more that then falls is still "passed".
            if (climbPoints <= 1 && p.score <= from.score + tolFrom) {
                rising = false;
                climbPoints = 0;
                return Step::Continue;
            }
            if (why) {
                char b[220];
                std::snprintf(b, sizeof b, "it climbed to %.5f and fell to %.5f without reaching the start's %.5f: "
                              "the sky changed, or the start's figure was a moment of good seeing",
                              best.score, p.score, base.score);
                *why = b;
            }
            return Step::Passed;
        }
        return Step::Continue;
    }
};


// ── 2026-12-27: the decision before the nudge ───────────────────
// The owner, 2026-12-27 02:55: "Autofocus should start with a decision. Is
// this focus good? Are conditions stable enough to make meaningful
// improvement?" The button starts from focus a person thinks is perfect;
// "no adjustment needed" is an expected answer, and "in focus but the air
// is unsteady" (with what to wait for, and about how long) is another.
//
// Assess: several looks at the same focus, no move. Steady when every look
// scored, the planet's light held inside the band between looks, and the
// looks reproduce each other. Measurable when the smallest change a probe
// could be sure of is less than what a zone of defocus costs.
//
// kZoneScoreDrop: the edge score a zone from focus, against focus. 14%
// for the edge score's curve with a half width of 2.5 zones (the shape the
// emulator and REFINE's tests use). UNVERIFIED on the sky: the telemetry
// rows the nudge writes (focus_decision, kind "nudge") are what will
// calibrate it, with the hand moves that follow a verdict.
inline constexpr double kZoneScoreDrop = 0.14;

struct NudgeAssess {
    bool steady = false;       // the looks agree and the light held
    bool lightHeld = false;    // false: frames missing, no planet light or the light varied (not the air)
    bool measurable = false;   // a zone's defocus would show
    double drift = 0.0;        // (best - worst look) / mean look score
    double tolRel = 0.0;       // the change a probe must show, relative to the start
    double peakSpread = 1.0;   // brightest look's peak over the dimmest's
    std::string why;
};

inline NudgeAssess AssessNudge(const std::vector<PointScore>& looks, const std::vector<double>& peaks,
                               const PointScore& combined, double zoneDrop = kZoneScoreDrop) {
    NudgeAssess a;
    char b[260];
    if (looks.empty() || !combined.ok) { a.why = "no look scored (is the planet in the frame?)"; return a; }
    double pmin = 1e300, pmax = 0, smin = 1e300, smax = 0, ssum = 0;
    for (size_t i = 0; i < looks.size(); ++i) {
        const double pk = i < peaks.size() ? peaks[i] : 0.0;
        if (!looks[i].ok || !(pk > 0)) {
            a.why = "a look had too few frames or no planet light (the planet may be leaving the frame or the crop)";
            return a;
        }
        pmin = (std::min)(pmin, pk); pmax = (std::max)(pmax, pk);
        smin = (std::min)(smin, looks[i].score); smax = (std::max)(smax, looks[i].score); ssum += looks[i].score;
    }
    a.peakSpread = pmax / pmin;
    a.drift = (smax - smin) / (ssum / (double)looks.size());
    if (a.peakSpread > kBandHigh) {
        std::snprintf(b, sizeof b, "the planet's light varied %.2fx between looks at the same focus (cloud, haze or framing)", a.peakSpread);
        a.why = b;
        return a;
    }
    a.lightHeld = true;
    for (size_t i = 0; i < looks.size(); ++i)
        for (size_t j = i + 1; j < looks.size(); ++j)
            if (!ReproducesBaseline(looks[i], looks[j])) {
                std::snprintf(b, sizeof b, "the score moved %.0f%% between looks at the same focus: the air is unsteady", 100.0 * a.drift);
                a.why = b;
                a.tolRel = PairTolerance(combined, looks[0]) / combined.score;
                return a;
            }
    a.steady = true;
    a.tolRel = PairTolerance(combined, looks[0]) / combined.score;
    a.measurable = a.tolRel < zoneDrop;
    std::snprintf(b, sizeof b, "looks agree within %.0f%%; a probe must change the score by %.0f%% to be sure, and a zone of defocus "
                  "costs about %.0f%%", 100.0 * a.drift, 100.0 * a.tolRel, 100.0 * zoneDrop);
    a.why = b;
    if (!a.measurable) {
        std::snprintf(b, sizeof b, "the seeing hides a zone's difference: a probe must change the score by %.0f%% to be sure, "
                      "and a zone of defocus costs about %.0f%%", 100.0 * a.tolRel, 100.0 * zoneDrop);
        a.why = b;
    }
    return a;
}

// What the app knows about the conditions when the button is pressed, for
// the "what to wait for" line. Every field may be unknown.
struct NudgeConditions {
    std::string thermal;            // ThermalFeed's state key ("cooling", "ready", ...); empty: unknown
    double tubeDeltaC = NAN;        // tube minus air, now
    double mirrorDeltaC = NAN;      // the model's mirror minus air, when fitted
    double readyInMin = -1.0;       // the model's estimate; < 0 unknown
    double airRateCPerHour = NAN;   // negative when falling
    double altDeg = NAN;            // the target's altitude
    // 2026-12-27 (the owner, 02:58: "why did human think this focus was
    // already good? ... is any of the telemetry misleading?"): what the
    // person was looking at when they judged it.
    int    liveStackFrames = -1;    // frames in the preview's live stack; < 0 unknown
    int    planetLock = -1;         // 1 locked, 0 not, -1 unknown
    double edgeMarginPx = NAN;      // the planet's centre to the nearest frame edge
    double frameMinPx = NAN;        // the frame's shorter side
    std::string readout;            // the focus readout's verdict (FOCUSED, SOFT, OUT, NO REF)
};

// What may have misled the person into thinking the focus was good (or
// poor). Each finding is a code (for the telemetry row) and a sentence.
// A first version (UNVERIFIED which of these matter most); the rig model
// is meant to learn that from the hand moves that follow each verdict.
struct NudgeMislead { std::vector<std::string> codes, notes; };
inline NudgeMislead NudgeMisleading(const NudgeConditions& c) {
    NudgeMislead m;
    char b[240];
    auto add = [&](const char* code, const std::string& note) { m.codes.push_back(code); m.notes.push_back(note); };
    if (c.liveStackFrames > 1) {
        std::snprintf(b, sizeof b, "the preview's live stack averages %d frames, so a boiling image can look smoother (or doubled) "
                      "next to a single frame", c.liveStackFrames);
        add("livestack", b);
    }
    if (c.planetLock == 0)
        add("nolock", "planet lock is off, so the planet drifts; as it nears the edge its light falls, which looks like focus loss");
    if (std::isfinite(c.edgeMarginPx) && std::isfinite(c.frameMinPx) && c.frameMinPx > 0 && c.edgeMarginPx < 0.15 * c.frameMinPx) {
        std::snprintf(b, sizeof b, "the planet is %.0f px from the frame's edge: part of its light and edge can be cut off", c.edgeMarginPx);
        add("edge", b);
    }
    if (!c.readout.empty() && c.readout != "NO REF" && c.readout != "WAIT")
        add("readout", "the focus readout (" + c.readout + ") compares with the reading after the last good autofocus, "
                       "not with best focus; other seeing or exposure moves it");
    if (std::isfinite(c.tubeDeltaC) && c.tubeDeltaC > 1.0) {
        std::snprintf(b, sizeof b, "the tube is %+.1f C against the air: tube currents blur and clear by turns, and focus moves "
                      "as it cools", c.tubeDeltaC);
        add("tube", b);
    }
    return m;
}
inline std::string NudgeMisleadText(const NudgeMislead& m) {
    if (m.notes.empty()) return std::string();
    std::string t = " What may mislead you: ";
    for (size_t i = 0; i < m.notes.size(); ++i) t += (i ? "; " : "") + m.notes[i];
    return t + ".";
}

// "In focus but the air is unsteady", then what to wait for and about how
// long. Every time is an estimate and says so.
inline std::string NudgeWaitAdvice(const NudgeConditions& c) {
    char b[320], extra[96] = "";
    const bool tube = std::isfinite(c.tubeDeltaC);
    if (c.thermal == "cooling" && c.readyInMin > 0) {
        if (std::isfinite(c.mirrorDeltaC)) std::snprintf(extra, sizeof extra, " (the mirror about %+.1f C)", c.mirrorDeltaC);
        std::snprintf(b, sizeof b, "the tube is still %+.1f C against the air%s; wait for the mirror to cool: about %.0f min "
                      "by the cooling model (an estimate)", c.tubeDeltaC, extra, std::ceil(c.readyInMin / 5.0) * 5.0);
        return b;
    }
    if (c.thermal == "trailing") {
        if (tube) std::snprintf(extra, sizeof extra, " (tube %+.1f C against the air)", c.tubeDeltaC);
        std::snprintf(b, sizeof b, "the air is falling %.1f C an hour, faster than the mirror can follow%s; wait for the air "
                      "to level off (an hour or more; an estimate)",
                      std::isfinite(c.airRateCPerHour) ? -c.airRateCPerHour : 0.0, extra);
        return b;
    }
    if ((c.thermal == "learning" || c.thermal == "cooling" || c.thermal.empty()) && tube && c.tubeDeltaC > 1.0) {
        std::snprintf(b, sizeof b, "the tube is %+.1f C against the air and still cooling; wait for it to come within about 1 C: "
                      "try again in about %d min (an estimate; the cooling rate is not learned yet)",
                      c.tubeDeltaC, c.tubeDeltaC > 3.0 ? 45 : 30);
        return b;
    }
    const bool settled = c.thermal == "ready" || c.thermal == "steady" || (tube && std::fabs(c.tubeDeltaC) <= 1.0);
    const char* why = settled ? "the telescope is at the air's temperature, so this is the sky's seeing"
                              : "there is no tube and air temperature to say why";
    if (std::isfinite(c.altDeg) && c.altDeg < 30.0) {
        std::snprintf(b, sizeof b, "%s, and the planet is low (altitude %.0f deg): seeing usually improves as it climbs; "
                      "try again in about 30 to 60 min (an estimate)", why, c.altDeg);
        return b;
    }
    std::snprintf(b, sizeof b, "%s; try again in about 15 min, or in a calmer spell (an estimate)", why);
    return b;
}

// The inputs behind a verdict, as key=value pairs for the telemetry row's
// why (focus_decision, kind "nudge"), so the rig model can learn from them
// without a schema change.
inline std::string NudgeInputs(const NudgeAssess& a, const NudgeConditions& c, double startScore, int slackSteps) {
    const NudgeMislead m = NudgeMisleading(c);
    std::string codes;
    for (const auto& k : m.codes) codes += (codes.empty() ? "" : ",") + k;
    char b[480];
    std::snprintf(b, sizeof b, " [inputs score=%.5f drift=%.3f tol=%.3f zone_drop=%.2f peak_spread=%.2f steady=%d measurable=%d "
                  "thermal=%s tube_air_c=%.2f mirror_air_c=%.2f ready_min=%.0f air_rate_cph=%.2f alt_deg=%.1f slack_steps=%d "
                  "live_stack=%d lock=%d edge_px=%.0f readout=%s mislead=%s]",
                  startScore, a.drift, a.tolRel, kZoneScoreDrop, a.peakSpread, a.steady ? 1 : 0, a.measurable ? 1 : 0,
                  c.thermal.empty() ? "unknown" : c.thermal.c_str(), c.tubeDeltaC, c.mirrorDeltaC, c.readyInMin,
                  c.airRateCPerHour, c.altDeg, slackSteps, c.liveStackFrames, c.planetLock, c.edgeMarginPx,
                  c.readout.empty() ? "unknown" : c.readout.c_str(), codes.empty() ? "none" : codes.c_str());
    return b;
}

}  // namespace raduk::core::refine
