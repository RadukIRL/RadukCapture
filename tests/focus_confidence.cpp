// tests/focus_confidence.cpp -- backlog 1.1 and 1.3 (PL-3), phase 233.0:
// what a focus decision saw, graded (core/FocusConfidence.h)
//
// The first scope test of the AUTO FOCUS button's nudge (PR 506, the night
// of 2026-12-26/27) said "focus is good" at a noise-floor score with the
// readout at SOFT. These hold the rules that stop that: a change smaller
// than the noise is "the same", "the same either side" is never "good",
// and "good" needs a probe that measured worse and the start's picture
// back. And the sweep's same-sky check: accept, retry once, or restore
// with a warning.
#include "core/FocusConfidence.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace raduk::core;
namespace cf = raduk::core::confidence;
namespace rf = raduk::core::refine;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& detail = "") {
    std::printf("  [%s] %-74s %s\n", ok ? "PASS" : "FAIL", what, detail.c_str());
    if (!ok) ++g_fail;
}

// A burst of n frames about `mean`, relative noise `rel`.
static rf::PointScore Burst(std::mt19937& rng, double mean, double rel, int n = 60) {
    std::normal_distribution<double> g(1.0, rel);
    std::vector<double> f;
    for (int i = 0; i < n; ++i) f.push_back(mean * (std::max)(0.2, g(rng)));
    return rf::ScorePoint(f);
}

static void BurstTests() {
    std::printf("\n1. Bursts before and after: a change smaller than the noise is the same\n");
    std::mt19937 rng(7);
    // 5% seeing, 60 frames: the allowance is the larger of three combined
    // standard errors and 8% of the score.
    const rf::PointScore a = Burst(rng, 0.020, 0.05);
    int sameSmall = 0, betterBig = 0, worseBig = 0;
    for (int k = 0; k < 40; ++k) {
        const rf::PointScore small = Burst(rng, 0.020 * 1.04, 0.05);   // +4%: under the 8% floor
        const rf::PointScore big   = Burst(rng, 0.020 * 1.25, 0.05);   // +25%
        const rf::PointScore down  = Burst(rng, 0.020 * 0.75, 0.05);   // -25%
        if (cf::CompareBursts(a, 200, small, 200).read == rf::NudgeRead::Same) ++sameSmall;
        if (cf::CompareBursts(a, 200, big, 200).read == rf::NudgeRead::Better) ++betterBig;
        if (cf::CompareBursts(a, 200, down, 200).read == rf::NudgeRead::Worse) ++worseBig;
    }
    Check(sameSmall == 40, "+4% against 5% seeing is the same, every time", std::to_string(sameSmall) + " of 40");
    Check(betterBig == 40, "+25% is better, every time", std::to_string(betterBig) + " of 40");
    Check(worseBig == 40, "-25% is worse, every time", std::to_string(worseBig) + " of 40");
    {
        const rf::PointScore b = Burst(rng, 0.020 * 1.04, 0.05);
        const cf::BurstChange c = cf::CompareBursts(a, 200, b, 200);
        Check(!c.Changed() && c.noiseRel >= 0.08 && c.deltaRel > 0.0 && c.deltaRel < c.noiseRel,
              "the same carries the change and the noise as shares of the start",
              "delta " + std::to_string(c.deltaRel) + ", noise " + std::to_string(c.noiseRel));
    }
    {
        // Noisier air widens the allowance: 30% seeing, a 15% gain is not proven.
        std::mt19937 r2(11);
        int same = 0;
        for (int k = 0; k < 20; ++k) {
            const rf::PointScore x = Burst(r2, 0.020, 0.30, 20);
            const rf::PointScore y = Burst(r2, 0.020 * 1.15, 0.30, 20);
            if (cf::CompareBursts(x, 200, y, 200).read == rf::NudgeRead::Same) ++same;
        }
        Check(same >= 17, "30% seeing, 20 frames: +15% is the same in 17 of 20 or more", std::to_string(same) + " of 20");
    }
    {
        const rf::PointScore b = Burst(rng, 0.020 * 1.25, 0.05);
        Check(cf::CompareBursts(a, 200, b, 80).read == rf::NudgeRead::Lost,
              "a better score with the light at 0.4x is not judged (cloud, not focus)");
    }
}

static void NudgeTests() {
    std::printf("\n2. The nudge's verdict graded: no good without a worse probe behind it\n");
    cf::NudgeEvidence floor;   // the first scope test: same either side, readout SOFT
    floor.probesSame = 4; floor.widestZones = 2; floor.readout = "SOFT";
    {
        const cf::Grade g = cf::GradeNudge("same", floor);
        Check(g.decision == "unconfirmed" && g.level == cf::Level::None,
              "same either side with the readout at SOFT: unconfirmed, confidence none", g.decision + "/" + cf::LevelName(g.level));
        Check(cf::UnconfirmedAdvice(floor).find("Shift+click") != std::string::npos &&
              cf::UnconfirmedAdvice(floor).find("SOFT") != std::string::npos,
              "and it points to focus from far, naming the readout");
    }
    {
        cf::NudgeEvidence e = floor; e.readout = "FOCUSED";
        const cf::Grade g = cf::GradeNudge("same", e);
        Check(g.decision == "unconfirmed" && g.level == cf::Level::Low, "same either side, readout FOCUSED: unconfirmed, low");
        Check(g.why.find("2 zones") != std::string::npos, "it says how wide the probes went", g.why);
    }
    {
        cf::NudgeEvidence e; e.probesSame = 2; e.widestZones = 1;
        const cf::Grade g = cf::GradeNudge("good", e);
        Check(g.decision == "unconfirmed" && g.level == cf::Level::Low,
              "a good with no worse probe behind it is recorded as unconfirmed");
    }
    {
        cf::NudgeEvidence e; e.sawWorse = true; e.startBack = true; e.probesSame = 1; e.widestZones = 1;
        const cf::Grade g = cf::GradeNudge("good", e);
        Check(g.decision == "good" && g.level == cf::Level::High,
              "worse one way, the start's picture back, the other way no better: good, high");
    }
    {
        cf::NudgeEvidence e; e.sawWorse = true; e.startBack = false;
        Check(cf::GradeNudge("good", e).decision == "unconfirmed", "a worse probe without the start's picture back is not good either");
    }
    {
        cf::NudgeEvidence e; e.sawBetter = true; e.widestZones = 1;
        Check(cf::GradeNudge("improved", e).level == cf::Level::Medium, "improved, the other side not seen: medium");
        e.sawWorse = true;
        Check(cf::GradeNudge("improved", e).level == cf::Level::High, "improved and the other side fell: high");
    }
    Check(cf::GradeNudge("unsteady", cf::NudgeEvidence{}).level == cf::Level::None, "unsteady: none");
    Check(cf::GradeNudge("refused", cf::NudgeEvidence{}).level == cf::Level::None, "refused: none");
    {
        cf::NudgeEvidence e; e.sawWorse = true; e.startBack = true;
        const cf::Grade g = cf::GradeNudge("good", e);
        Check(cf::ConfidenceSentence(g).find("Confidence: high (") == 1 &&
              cf::ConfidenceToken(g) == " [confidence=high]",
              "the screen's sentence and the telemetry token", cf::ConfidenceSentence(g).substr(0, 40));
    }
}

static void SweepTests() {
    std::printf("\n3. After a sweep: accept, retry once, or restore with a warning\n");
    std::mt19937 rng(21);
    cf::SweepCheck s;
    s.zoneSteps = 66; s.startPeak = 200; s.fitPeak = 200;
    s.start = Burst(rng, 0.020, 0.05);
    {
        cf::SweepCheck c = s; c.fit = Burst(rng, 0.020 * 1.3, 0.05); c.bracketed = true; c.fitSigma = 12;
        const cf::SweepDecision d = cf::AfterSweep(c);
        Check(d.action == cf::SweepAction::Accept && d.level == cf::Level::High && !d.warn,
              "fit better beyond the noise, bracketed within half a zone: accept, high", d.why);
    }
    {
        cf::SweepCheck c = s; c.fit = Burst(rng, 0.020 * 1.3, 0.05); c.bracketed = false; c.fitSigma = NAN;
        Check(cf::AfterSweep(c).action == cf::SweepAction::Accept && cf::AfterSweep(c).level == cf::Level::Medium,
              "fit better, not bracketed: accept, medium");
    }
    {
        cf::SweepCheck c = s; c.fit = Burst(rng, 0.020 * 1.02, 0.05); c.bracketed = true; c.fitSigma = 20;
        const cf::SweepDecision d = cf::AfterSweep(c);
        Check(d.action == cf::SweepAction::Accept && d.level == cf::Level::Medium,
              "the same within the noise, a tight bracketed curve: the fit stands, medium", d.why);
    }
    {
        cf::SweepCheck c = s; c.fit = Burst(rng, 0.020 * 1.02, 0.05); c.bracketed = true; c.fitSigma = 50;
        const cf::SweepDecision d = cf::AfterSweep(c);
        Check(d.action == cf::SweepAction::Restore && d.level == cf::Level::Low && !d.warn,
              "the same within the noise, a loose curve: the start stands (a change under the noise is not better)", d.why);
    }
    {
        cf::SweepCheck c = s; c.fit = Burst(rng, 0.020 * 0.6, 0.05); c.bracketed = true; c.fitSigma = 10;
        const cf::SweepDecision d0 = cf::AfterSweep(c);
        Check(d0.action == cf::SweepAction::Retry && !d0.warn, "fit worse beyond the noise: retry once first", d0.why);
        c.attempt = 1;
        const cf::SweepDecision d1 = cf::AfterSweep(c);
        Check(d1.action == cf::SweepAction::Restore && d1.warn && d1.why.find("backlash side") != std::string::npos,
              "worse again on the retry: restore the start from the backlash side, with a warning", d1.why);
    }
    {
        cf::SweepCheck c = s; c.fit = Burst(rng, 0.020, 0.05); c.fitPeak = 60;
        const cf::SweepDecision d = cf::AfterSweep(c);
        Check(d.action == cf::SweepAction::Restore && d.warn && d.level == cf::Level::None,
              "the light changed during the check: restore, warn, confidence none", d.why.substr(0, 80));
    }
}

int main() {
    std::printf("focus_confidence: autofocus by confidence (backlog 1.1, phase 233.0)\n");
    BurstTests();
    NudgeTests();
    SweepTests();
    if (g_fail) { std::printf("\nfocus_confidence: %d FAILED\n", g_fail); return 1; }
    std::printf("\nfocus_confidence: all passed\n");
    return 0;
}
