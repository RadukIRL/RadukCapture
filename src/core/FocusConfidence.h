#pragma once
// ============================================================
// FocusConfidence.h -- backlog 1.1 and 1.3 (PL-3): autofocus by confidence
//
// The February 2027 order's step 4 (docs/BACKLOG.md section 3): "take a
// baseline, sweep, fit the V-curve and compare; then accept, retry once
// and warn, or restore the best position, approaching it from the side
// the backlash measurement says; and compare bursts before and after
// with a noise threshold, so a change smaller than the noise is not
// called better."
//
// The first scope test of the AUTO FOCUS button's nudge (PR 506, the night
// of 2026-12-26/27) said "focus is good" at a score that was the noise
// floor, with the focus readout at SOFT. A zone either side had measured
// the same as the start. That is not evidence of focus: a picture far from
// focus changes too little in one zone to see, and a probe sent into the
// knob's slack does not move the mirror at all. Only a picture that was
// seen to get WORSE beyond the noise, and then come back, brackets focus.
//
// This header grades what a focus decision actually saw, all pure:
//
//   Level              none, low, medium, high.
//   CompareBursts      a burst after against a burst before (refine's
//                      JudgeNudge: the light band, then the scores against
//                      three combined standard errors or 8%), with the
//                      change and the noise as shares of the start, so a
//                      change smaller than the noise is "the same".
//   NudgeEvidence      what the nudge's probes saw.
//   GradeNudge         the confidence of a nudge's verdict, and whether a
//                      "good" is earned or only "unconfirmed".
//   AfterSweep         the sweep's same-sky check graded: accept, retry
//                      once, or restore with a warning (used by the full
//                      sweep in the next step of 1.1; tested here now).
//
// The owner, 2026-12-27 03:36: "It's working well right now. The autofocus
// button also worked well after the last fix." So nothing here changes how
// the button moves when a probe shows a difference; it changes what the
// button is willing to call good, and it gives a "same either side" one
// wider look before it says it could not tell.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "FocusRefine.h"

namespace raduk::core::confidence {
namespace rf = raduk::core::refine;

enum class Level { None, Low, Medium, High };

inline const char* LevelName(Level l) {
    switch (l) {
        case Level::High:   return "high";
        case Level::Medium: return "medium";
        case Level::Low:    return "low";
        default:            return "none";
    }
}

// ── Bursts before and after ─────────────────────────────────────
struct BurstChange {
    rf::NudgeRead read = rf::NudgeRead::Lost;
    double deltaRel = 0.0;   // (after - before) / before
    double noiseRel = 0.0;   // the allowance, as a share of the larger score (the 8% floor's base)
    std::string why;
    // Better or worse by more than the noise. Same is never a change,
    // however the two figures differ.
    bool Changed() const { return read == rf::NudgeRead::Better || read == rf::NudgeRead::Worse; }
};

inline BurstChange CompareBursts(const rf::PointScore& before, double beforePeak,
                                 const rf::PointScore& after, double afterPeak) {
    BurstChange c;
    c.read = rf::JudgeNudge(before, beforePeak, after, afterPeak, &c.why);
    if (before.ok && before.score > 0) {
        c.deltaRel = (after.score - before.score) / before.score;
        if (after.ok) c.noiseRel = rf::PairTolerance(before, after) / (std::max)(before.score, after.score);
    }
    return c;
}

// ── The nudge ───────────────────────────────────────────────────
struct NudgeEvidence {
    bool sawWorse = false;    // a probe measured worse than the start beyond the noise
    bool sawBetter = false;   // a probe measured better than the start beyond the noise
    bool startBack = false;   // after a worse probe, the start's picture was measured again
    int  probesSame = 0;      // probes that measured the same as the start
    int  widestZones = 0;     // the widest probe's offset from the start, in zones
    std::string readout;      // the focus readout: FOCUSED, SOFT, OUT, NO REF, WAIT; empty unknown
};

// The readout disagrees with "good": it says the picture is softer than
// after the last good autofocus.
inline bool ReadoutSaysSoft(const std::string& r) { return r == "SOFT" || r == "OUT"; }

struct Grade {
    Level level = Level::None;
    std::string decision;     // the decision to record (may turn "good" into "unconfirmed")
    std::string why;          // one sentence: what the confidence rests on
};

// UNVERIFIED(item 196): near focus on a real planet a probe one or two zones out measures worse beyond the seeing's noise, so a true "good" is reachable
// decision: the nudge's own (good, improved, unsteady, refused, undone,
// failed, or "same" for "every probe measured the same as the start").
inline Grade GradeNudge(const std::string& decision, const NudgeEvidence& e) {
    Grade g;
    g.decision = decision;
    if (decision == "good") {
        if (e.sawWorse && e.startBack) {
            g.level = Level::High;
            g.why = "the picture got worse beyond the seeing's noise one way and came back, and the other way was no better";
        } else {
            // A "good" with no worse probe behind it is the noise-floor good.
            g.decision = "unconfirmed";
            g.level = Level::Low;
            g.why = "no probe measured worse than the start, so nothing showed where focus is";
        }
    } else if (decision == "same") {
        g.decision = "unconfirmed";
        g.level = ReadoutSaysSoft(e.readout) ? Level::None : Level::Low;
        char b[260];
        std::snprintf(b, sizeof b, "probes up to %d zone%s either side measured the same as the start within the seeing's noise, "
                      "which is what a picture far from focus does, and what a probe into the knob's slack does",
                      e.widestZones, e.widestZones == 1 ? "" : "s");
        g.why = b;
    } else if (decision == "improved") {
        g.level = e.sawWorse ? Level::High : Level::Medium;
        g.why = e.sawWorse ? "a probe measured better beyond the noise and the other side measured worse"
                           : "a probe measured better beyond the noise; the other side was not seen to fall";
    } else if (decision == "unsteady") {
        g.level = Level::None;
        g.why = "the seeing moved the score more than a zone of defocus would";
    } else {
        g.level = Level::None;
        g.why = "nothing was judged";
    }
    return g;
}

// The sentence for the screen and the log, after the verdict.
inline std::string ConfidenceSentence(const Grade& g) {
    return std::string(" Confidence: ") + LevelName(g.level) + " (" + g.why + ").";
}
// The token for the telemetry row's why, beside refine::NudgeInputs.
inline std::string ConfidenceToken(const Grade& g) {
    return std::string(" [confidence=") + LevelName(g.level) + "]";
}

// What the owner is told after an unconfirmed verdict.
inline std::string UnconfirmedAdvice(const NudgeEvidence& e) {
    if (ReadoutSaysSoft(e.readout))
        return "The focus readout says " + e.readout + ", so focus may be a long way off: Shift+click AUTO FOCUS (focus from far) "
               "walks on the disc's size instead.";
    return "Nothing moved. If the picture looks soft, Shift+click AUTO FOCUS (focus from far); if it looks sharp, it may well be, "
           "but the seeing did not let the button prove it.";
}

// ── After a sweep: accept, retry once, or restore ───────────────
// The sweep's same-sky check: a burst at the start position again and a
// burst at the fit, back to back. The fit is kept only when it is not
// worse than the start beyond the noise; a fit that is no better is kept
// only when the curve itself was confident (the fit's own error bar under
// half a zone and the peak bracketed), because then the start was simply
// not measurably worse. A fit worse than the start is checked once more
// (one retry: two fresh bursts), and if it is still worse the start is
// restored, approached from the backlash side, and the result is a warning.
enum class SweepAction { Accept, Retry, Restore };

inline const char* SweepActionName(SweepAction a) {
    switch (a) {
        case SweepAction::Accept: return "accept";
        case SweepAction::Retry:  return "retry";
        default:                  return "restore";
    }
}

struct SweepCheck {
    rf::PointScore start; double startPeak = 0;
    rf::PointScore fit;   double fitPeak = 0;
    bool   bracketed = false;   // the sweep's best point was not at an end
    double fitSigma = NAN;      // the fit's 1-sigma error bar, steps (NaN: none)
    int    zoneSteps = 66;
    int    attempt = 0;         // 0 the first check, 1 the retry
};

struct SweepDecision {
    SweepAction action = SweepAction::Restore;
    Level level = Level::None;
    bool warn = false;
    BurstChange change;
    std::string why;
};

inline SweepDecision AfterSweep(const SweepCheck& s) {
    SweepDecision d;
    d.change = CompareBursts(s.start, s.startPeak, s.fit, s.fitPeak);
    const bool tight = s.bracketed && std::isfinite(s.fitSigma) && s.fitSigma < 0.5 * (std::max)(1, s.zoneSteps);
    char b[300];
    switch (d.change.read) {
        case rf::NudgeRead::Better:
            d.action = SweepAction::Accept;
            d.level = tight ? Level::High : Level::Medium;
            std::snprintf(b, sizeof b, "the fit measured %+.0f%% against the start under the same sky (noise %.0f%%)%s",
                          100.0 * d.change.deltaRel, 100.0 * d.change.noiseRel,
                          tight ? ", and the curve brackets it within half a zone" : "");
            d.why = b;
            return d;
        case rf::NudgeRead::Same:
            if (tight) {
                d.action = SweepAction::Accept;
                d.level = Level::Medium;
                std::snprintf(b, sizeof b, "the fit and the start measured the same within the noise (%.0f%%); the curve brackets "
                              "the fit within half a zone, so it stands", 100.0 * d.change.noiseRel);
            } else {
                d.action = SweepAction::Restore;
                d.level = Level::Low;
                std::snprintf(b, sizeof b, "the fit was no better than the start beyond the noise (%.0f%%) and the curve did not "
                              "bracket it tightly, so the start stands", 100.0 * d.change.noiseRel);
            }
            d.why = b;
            return d;
        case rf::NudgeRead::Worse:
            if (s.attempt == 0) {
                d.action = SweepAction::Retry;
                d.level = Level::Low;
                std::snprintf(b, sizeof b, "the fit measured %+.0f%% against the start (noise %.0f%%); measuring both once more",
                              100.0 * d.change.deltaRel, 100.0 * d.change.noiseRel);
            } else {
                d.action = SweepAction::Restore;
                d.level = Level::Low;
                d.warn = true;
                std::snprintf(b, sizeof b, "the fit measured worse than the start twice (%+.0f%%, noise %.0f%%): the start is "
                              "restored from the backlash side", 100.0 * d.change.deltaRel, 100.0 * d.change.noiseRel);
            }
            d.why = b;
            return d;
        default:
            d.action = SweepAction::Restore;
            d.level = Level::None;
            d.warn = true;
            d.why = "the light or the framing changed during the check (" + d.change.why + "): the start is restored";
            return d;
    }
}

} // namespace raduk::core::confidence
