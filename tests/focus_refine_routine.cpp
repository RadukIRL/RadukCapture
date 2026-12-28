// tests/focus_refine_routine.cpp -- phase 198.1: REFINE on the emulated EAF
//
// REFINE is autofocus for a planet already in focus (the owner's MVP1,
// 2026-12-06): a baseline where the focuser is, five probes one critical
// zone apart each reached the final way, a weighted robust fit of
// 1/score, no move inside half a zone, one capped correction outside it,
// and a check that the new position is no worse.
//
// The emulated planet: an edge score that is a Lorentzian in defocus
// (an edge's gradient energy goes as 1/blur^2), 2.5 zones to half height,
// frame-to-frame seeing noise, optional spike frames, and the planet's
// peak brightness, which a "cloud" can drop on chosen probes.
#define RADUK_EMULATOR 1
#include "core/AutofocusRoutine.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& detail = "") {
    std::printf("  [%s] %-70s %s\n", ok ? "PASS" : "FAIL", what, detail.c_str());
    if (!ok) ++g_fail;
}
static std::string N(double v, int dp = 0) { char b[40]; std::snprintf(b, 40, "%.*f", dp, v); return b; }
static void Ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

constexpr int kZone = 66;

struct Case {
    int focusOffset = 0;        // true focus, steps from the start
    double noise = 0.05;        // frame-to-frame seeing, relative
    double spikeEvery = 0;      // one frame in N is a 15x spike
    int slack = 0;              // the emulated knob's slack
    int overshoot = 1500;       // the routine's take-up
    int foundFrom = +1;         // the owner's last move came from below (+1) or above (-1)
    std::function<bool(int)> cloudAt;   // optical offset -> light dimmed there
    unsigned seed = 1;
    // Phase 198.6: the curve's half width in zones (2.5: the edge score
    // near focus; wider: a curve whose wings still slope thousands of steps
    // out), tonight's baseline as an offset from the start (none unless
    // set), the walk's limit, and how long to wait.
    double widthZones = 2.5;
    double floor = 0.0;      // a score every frame reads however far from focus (noise, background)
    bool   haveBaseline = false;
    int    baselineOffset = 0;
    double baselineSigma = 400.0;
    int    walkSteps = 8000;
    int    waitSec = 60;
    bool   fineTune = false;   // 2026-12-23: the button's fine-tune, not REFINE
    bool   loadSlack = false;  // 2026-12-27: the owner's last move took the whole slack up
    std::function<bool()> recording;   // 2026-12-28 (backlog 1.3): the recording probe, when set
    bool   haveCond = false;   // 2026-12-27: conditions handed to the nudge
    refine::NudgeConditions cond;
};
struct Run {
    bool done = false; AFResult res; int end = 0, lo = 0, hi = 0;
    std::vector<std::string> log;
    bool Saw(const char* s) const { for (auto& l : log) if (l.find(s) != std::string::npos) return true; return false; }
};

static Run Refine(const Case& c) {
    EAFFocuser f; f.Open(0);
    f.SetMaxTravel(0);
    f.SetApproachBacklash(c.overshoot);
    f.SetApproachDirection(+1);
    f.SetSimulatedSlack(c.slack);
    {
        // The owner's last move into position, from below or above: a real
        // knob always rests with its slack taken up one way.
        // 2026-12-27: loadSlack goes past the whole slack, so it is taken up
        // (2,000 alone leaves a 3,500-step slack half open, the knob resting
        // inside it, and a zone's move then never reaches the mirror).
        const int at = f.GetPosition();
        f.MoveToDirect(at - c.foundFrom * (c.loadSlack ? std::max(2000, c.slack + 500) : 2000));
        for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
        f.MoveToDirect(at);
        for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
    }
    const int home = f.GetOpticalPosition();   // the mirror as found
    AutofocusRoutine af;
    af.SetFocuser(&f);
    AutofocusParams p;
    p.settleMs = 15;
    p.backlash = 200;
    p.overshoot = c.overshoot;
    p.finalDir = 1;
    p.fineFrames = 20;
    p.refineZoneSteps = kZone;
    p.refineZoneSource = "test";
    p.refineCap = 100;
    p.refineWalkSteps = c.walkSteps;
    af.SetParams(p);
    Run out;
    std::mutex lm;
    af.SetLogger([&](const char* s) { std::lock_guard<std::mutex> lk(lm); out.log.push_back(s); });
    out.lo = out.hi = 0;
    const int focus = home + c.focusOffset;
    std::atomic<bool> done{false}, feed{true};
    af.SetOnComplete([&](AFResult r) { out.res = r; done.store(true); });
    std::mt19937 rng(c.seed);
    std::thread feeder([&] {
        std::normal_distribution<double> seeing(1.0, c.noise);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        while (feed.load()) {
            const int op = f.GetOpticalPosition();
            out.lo = std::min(out.lo, op - home); out.hi = std::max(out.hi, op - home);
            const double d = (op - focus) / (c.widthZones * kZone);
            const bool cloud = c.cloudAt && c.cloudAt(op - home);
            const int peak = (int)std::lround((cloud ? 0.45 : 1.0) * (150.0 + 50.0 / (1.0 + d * d)));
            af.SubmitSharpness((float)(50.0 / (1.0 + d * d)), true, peak);
            if (af.WantsFastScores()) {
                double v = (c.floor + 0.020 / (1.0 + d * d)) * std::max(0.2, seeing(rng));
                if (cloud) v *= 0.7;   // a dimmer, noisier frame scores lower too
                if (c.spikeEvery > 0 && u(rng) < 1.0 / c.spikeEvery) v *= 15.0;
                af.SubmitFastScore((float)v, 0, peak);
            }
            Ms(2);
        }
    });
    int startPos = 0;
    f.TryGetPosition(startPos);
    if (c.haveBaseline) {
        AutofocusRoutine::RefineBaseline b;
        b.ok = true; b.pos = startPos + c.baselineOffset; b.sigma = c.baselineSigma; b.source = "hand search";
        b.why = "test baseline";
        af.SetRefineBaseline(b);
    }
    if (c.haveCond) af.SetNudgeConditions(c.cond);
    if (c.recording) af.SetRecordingProbe(c.recording);
    if (!(c.fineTune ? af.StartFineTune(startPos) : af.StartRefine(startPos))) { feed.store(false); feeder.join(); f.Close(); return out; }
    for (int i = 0; i < c.waitSec * 100 && !done.load(); ++i) Ms(10);
    out.done = done.load();
    feed.store(false);
    feeder.join();
    out.end = f.GetOpticalPosition() - home;
    f.Close();
    return out;
}

// ── Phase 198.2: the keeper over a sequence ─────────────────────
// One focuser and one routine across several looks, as RUNS calls it
// between runs. The world: true focus (steps from the mirror as found),
// the light (1.0 normal), the focuser's temperature.
struct World { std::atomic<int> focus{0}; std::atomic<double> light{1.0}; };
struct Keeper {
    EAFFocuser f; AutofocusRoutine af; World w; int home = 0, baselinePos = 0;
    std::atomic<bool> feed{true}, done{false}; AFResult res; std::thread feeder;
    std::vector<std::string> log; std::mutex lm;
    std::atomic<int> lo{0}, hi{0};   // 2026-12-27: the mirror's reach from home
    // slack/foundFrom (2026-12-27): the knob's slack, taken up fully the way
    // the owner's last move went (+1 from below, -1 from above).
    explicit Keeper(const refine::KeeperConfig& kc, int slack = 0, int foundFrom = +1) {
        f.Open(0); f.SetMaxTravel(0); f.SetApproachBacklash(1500); f.SetApproachDirection(+1);
        f.SetSimulatedSlack(slack);
        const int at = f.GetPosition();
        f.MoveToDirect(at - foundFrom * std::max(2000, slack + 500)); for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
        f.MoveToDirect(at);        for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
        home = f.GetOpticalPosition();
        f.TryGetPosition(baselinePos);
        af.SetFocuser(&f);
        AutofocusParams p; p.settleMs = 15; p.backlash = 200; p.overshoot = 1500; p.finalDir = 1;
        p.fineFrames = 20; p.refineZoneSteps = kZone; p.refineZoneSource = "test"; p.refineCap = 100; p.keeper = kc;
        af.SetParams(p);
        af.SetLogger([this](const char* s) { std::lock_guard<std::mutex> lk(lm); log.push_back(s); });
        af.SetOnComplete([this](AFResult r) { res = r; done.store(true); });
        feeder = std::thread([this] {
            std::mt19937 rng(99);
            std::normal_distribution<double> seeing(1.0, 0.04);
            while (feed.load()) {
                const int op = f.GetOpticalPosition() - home;
                if (op < lo.load()) lo.store(op);
                if (op > hi.load()) hi.store(op);
                const double d = (op - w.focus.load()) / (2.5 * kZone);
                const double L = w.light.load();
                const int peak = (int)std::lround(L * (150.0 + 50.0 / (1.0 + d * d)));
                af.SubmitSharpness((float)(50.0 / (1.0 + d * d)), true, peak);
                if (af.WantsFastScores())
                    af.SubmitFastScore((float)((0.020 / (1.0 + d * d)) * std::max(0.2, seeing(rng)) * (L < 0.8 ? 0.7 : 1.0)), 0, peak);
                Ms(2);
            }
        });
    }
    ~Keeper() { feed.store(false); feeder.join(); f.Close(); }
    std::string Look() {
        done.store(false);
        size_t from; { std::lock_guard<std::mutex> lk(lm); from = log.size(); }
        int pos = 0; f.TryGetPosition(pos);
        if (!af.StartKeep(pos, baselinePos)) return "not started";
        for (int i = 0; i < 6000 && !done.load(); ++i) Ms(10);
        std::lock_guard<std::mutex> lk(lm);
        std::string kind;
        for (size_t i = from; i < log.size(); ++i) if (log[i].rfind("[KEEP] ", 0) == 0 && log[i].find(": ") != std::string::npos) kind = log[i];
        return kind;
    }
    int Mirror() { return f.GetOpticalPosition() - home; }
};

static void KeeperTests() {
    std::printf("\n7. The in-run keeper (phase 198.2)\n");
    {
        // 2026-12-27 (the owner: "Fix both too"): the keeper's correction is
        // the nudge. Tonight's knob: 3,500 steps of slack, the owner's last
        // move inward. REFINE's micro-REFINE took up 1,500 steps first, the
        // way the slack was loaded, and left the mirror there.
        refine::KeeperConfig kc;
        Keeper k(kc, 3500, -1);
        k.Look();   // the picture to keep
        k.w.focus.store(70);
        const std::string r = k.Look();
        Check(k.lo.load() >= -2 * kZone - 2 && k.hi.load() <= 70 + 2 * kZone,
              "3,500 steps of slack: the keeper's correction never takes the mirror more than two zones out",
              "lo " + std::to_string(k.lo.load()) + ", hi " + std::to_string(k.hi.load()) + ": " + r.substr(0, 90));
        Check(std::abs(k.Mirror() - 70) < 70, "and it ends nearer focus than it began", "mirror " + std::to_string(k.Mirror()));
        Check(std::abs(k.af.LastKeep().applied) <= 100, "the slack is not booked against the keeper's 100-step limit",
              std::to_string((int)k.af.LastKeep().applied));
        Check(k.af.LastKeep().kind == "nudge", "the keeper's record says nudge", k.af.LastKeep().kind);
        Check(k.af.LearnedSlack() >= 3500 - kZone && k.af.LearnedSlack() <= 3500 + kZone,
              "the slack it crossed is learned, for REFINE's and focus from far's take-ups",
              std::to_string(k.af.LearnedSlack()));
    }
    {
        refine::KeeperConfig kc;   // no confident temperature model
        Keeper k(kc);
        std::string r = k.Look();
        Check(r.find("[KEEP] baseline") == 0, "the first look of a sequence records the picture to keep", r.substr(0, 90));
        r = k.Look();
        Check(r.find("[KEEP] none") == 0 && std::abs(k.Mirror()) <= 1, "nothing changed: no move", r.substr(0, 90));
        k.w.focus.store(70);   // the tube cooled: focus walked 70 steps out
        r = k.Look();
        Check(std::abs(k.Mirror() - 70) <= kZone / 2, "focus walked 70 steps: a micro-REFINE follows it inside half a zone",
              "mirror " + std::to_string(k.Mirror()) + ": " + r.substr(0, 90));
        Check(k.af.LastKeep().applied <= 100, "within 100 steps of the baseline", std::to_string((int)k.af.LastKeep().applied));
        k.w.light.store(0.5);  // cloud
        const int before = k.Mirror();
        r = k.Look();
        Check(k.Mirror() == before && r.find("light") != std::string::npos, "cloud: the light changed, not focus; no move", r.substr(0, 110));
    }
    {
        refine::KeeperConfig kc; kc.slopeConfident = true; kc.slopeStepsPerC = -20; kc.slopeSigma = 2;
        Keeper k(kc);
        k.f.SetSimulatedTemperature(12.0f);
        k.Look();   // baseline at 12 C
        k.f.SetSimulatedTemperature(9.0f);   // cooled 3 C: the model predicts +60
        k.w.focus.store(60);
        const std::string r = k.Look();
        Check(r.find("[KEEP] micro") == 0, "a confident temperature model: a micro move, no probing", r.substr(0, 100));
        Check(k.Mirror() > 0 && k.Mirror() <= 30, "at most 30 steps, in the predicted direction", std::to_string(k.Mirror()));
    }
}

int main() {
    std::printf("REFINE on the emulated EAF (phase 198.1), zone %d steps\n", kZone);
    CoreLogHook() = [](const char*) {};

    std::printf("\n1. Already in focus: it stays\n");
    {
        int kept = 0, worst = 0;
        for (unsigned s = 1; s <= 5; ++s) {
            Case c; c.focusOffset = 10; c.seed = s;
            const Run r = Refine(c);
            if (r.done && r.res.success && std::abs(r.end) <= 1) ++kept;
            worst = std::max(worst, std::abs(r.end - c.focusOffset));
        }
        Check(kept >= 4, "focus 10 steps off (inside half a zone): no move, in 4 of 5 seeds or more",
              std::to_string(kept) + " of 5 kept, worst " + std::to_string(worst) + " from focus");
    }

    std::printf("\n2. Off by about a zone: one correction\n");
    for (int off : {+60, -60, +90}) {
        Case c; c.focusOffset = off; c.seed = 7 + (unsigned)off;
        const Run r = Refine(c);
        Check(r.done && r.res.success && std::abs(r.end - off) <= kZone / 2,
              ("focus " + std::to_string(off) + " steps away: corrected inside half a zone").c_str(),
              "ended " + std::to_string(r.end) + ": " + r.res.message);
        Check(std::abs(r.end) <= 100, "the correction is capped at 100 steps", std::to_string(r.end));
    }

    std::printf("\n3. Spike frames do not move it\n");
    {
        Case c; c.focusOffset = 0; c.spikeEvery = 12; c.seed = 21;
        const Run r = Refine(c);
        Check(r.done && std::abs(r.end) <= kZone / 2, "one frame in 12 spiked 15x: stays near focus",
              "ended " + std::to_string(r.end) + ": " + r.res.message);
    }

    std::printf("\n4. The light changes at a probe: that probe does not count\n");
    {
        Case c; c.focusOffset = 0; c.seed = 31;
        c.cloudAt = [](int off) { return off > 100 && off < 160; };   // the +2 zone probe
        const Run r = Refine(c);
        Check(r.done && r.Saw("left out: the light changed"), "the dimmed probe is left out and the log says why",
              r.res.message);
        Check(std::abs(r.end) <= kZone / 2, "and focus stays put", std::to_string(r.end));
    }

    std::printf("\n5. Slack bigger than the take-up: the fit refuses, nothing moved on it\n");
    {
        Case c; c.focusOffset = 0; c.seed = 41; c.slack = 3000; c.overshoot = 400;
        const Run r = Refine(c);
        Check(r.done && !r.res.success, "the low probes share one mirror position: REFINE refuses", r.res.message);
        Check(std::abs(r.end) <= kZone, "and leaves the mirror near where it was found", "mirror at " + std::to_string(r.end));
    }

    std::printf("\n6. Found from above with 800 steps of slack: it probes from that side\n");
    {
        Case c; c.focusOffset = 60; c.seed = 51; c.slack = 800; c.overshoot = 1500; c.foundFrom = -1;
        const Run r = Refine(c);
        Check(r.done && r.res.success && std::abs(r.end - 60) <= kZone / 2,
              "800 steps of slack, 1500 of take-up: the mirror ends at focus", "mirror ended " + std::to_string(r.end) + ": " + r.res.message);
        Check(r.Saw("probing again from the other side"),
              "the start reached outward was not the picture as found: it probed again from the other side");
    }

    std::printf("\n8. Phase 198.6: tonight's 01:37 REFINE, replayed: a steady slope, focus 5,110 steps in\n");
    {
        // A curve whose wing still slopes 5,000 steps out (half width 1,500
        // steps), as tonight's probes did: 0.349 to 0.300 across 264 steps.
        // A Lorentzian can fall at most about 10% across 264 steps from
        // 5,110 out, where tonight's probes fell 16%; 3% seeing noise
        // stands in for tonight's signal over the noise.
        Case c; c.focusOffset = -5110; c.widthZones = 1500.0 / kZone; c.seed = 61; c.waitSec = 400; c.noise = 0.03;
        const Run r = Refine(c);
        Check(r.done && r.Saw("slope: a steady slope toward lower positions"), "the five probes read as a steady slope inward",
              r.res.message.substr(0, 120));
        Check(r.Saw("[REFINE] walking inward"), "REFINE walks inward instead of refusing");
        Check(r.done && r.res.success && std::abs(r.end - c.focusOffset) <= 200,
              "it ends within 200 steps of focus, 5,110 steps in (before 198.6 it stayed put)",
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 140));
        Check(r.lo >= -8000 - 1600, "it never went past its 8,000-step limit (plus the take-up)", std::to_string(r.lo));
    }
    {
        Case c; c.focusOffset = -5110; c.widthZones = 1500.0 / kZone; c.seed = 61; c.walkSteps = 0; c.noise = 0.03;
        const Run r = Refine(c);
        Check(r.done && !r.res.success && std::abs(r.end) <= 1 && !r.Saw("walking"),
              "AutofocusWalkSteps=0: it refuses and stays put, as before", r.res.message.substr(0, 120));
    }
    {
        // A limit shorter than the gap: it walks to the limit, still rising,
        // keeps the better position and says focus lies further.
        Case c; c.focusOffset = -5110; c.widthZones = 1500.0 / kZone; c.seed = 61; c.walkSteps = 2000; c.waitSec = 300;
        c.noise = 0.02;   // calm seeing: this case tests the limit, not whether a slope is read
        const Run r = Refine(c);
        Check(r.done && r.res.success && r.end < -1000 && r.end >= -2000 && r.res.message.find("focus lies further") != std::string::npos,
              "a 2,000-step limit: it stops at the limit, better than the start, and says focus lies further",
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 160));
    }

    std::printf("\n9. Phase 198.6: the 5,110-step gap with tonight's baseline (the owner's fix)\n");
    {
        // The edge score's own width, over a floor (noise and background):
        // 5,110 steps out every probe reads the floor, flat.
        Case c; c.focusOffset = -5110; c.seed = 71; c.floor = 0.004;
        const Run r = Refine(c);
        Check(r.done && !r.res.success && std::abs(r.end) <= 1, "no baseline and flat probes: it refuses and stays put, as before",
              r.res.message.substr(0, 120));
    }
    {
        // Tonight's hand fix as the baseline, 40 steps off true focus, believed to 400.
        Case c; c.focusOffset = -5110; c.seed = 72; c.floor = 0.004; c.haveBaseline = true; c.baselineOffset = -5110 + 40;
        c.waitSec = 400;
        const Run r = Refine(c);
        Check(r.Saw("far, so the search will widen"), "the start is 5,110 steps from tonight's baseline: far");
        Check(r.Saw("toward tonight's baseline"), "with no slope, it goes toward the baseline");
        Check(r.done && r.res.success && std::abs(r.end - c.focusOffset) <= kZone,
              "and ends within a zone of focus", "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 160));
    }
    {
        // A baseline far off in the wrong place: nothing better is found
        // there, so it goes back to where it began.
        Case c; c.focusOffset = 0; c.seed = 73; c.haveBaseline = true; c.baselineOffset = +4000; c.baselineSigma = 100;
        c.waitSec = 300;
        const Run r = Refine(c);
        Check(r.done && std::abs(r.end) <= kZone / 2, "in focus already, a far baseline is not followed: the probes find the peak",
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 140));
        Check(r.Saw("the picture wins"), "and the log says the picture won over the baseline");
    }
    {
        Case c; c.focusOffset = -2000; c.seed = 74; c.floor = 0.004; c.haveBaseline = true; c.baselineOffset = +3000;
        c.baselineSigma = 100; c.waitSec = 300;
        const Run r = Refine(c);
        Check(r.done && !r.res.success && std::abs(r.end) <= 1,
              "a wrong baseline with flat probes: nothing there beats the start, so it goes back", 
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 160));
    }

    {
        // Without a floor the Lorentzian's own tail still slopes 2,000 steps
        // out, readably: the picture wins over a baseline the other way.
        Case c; c.focusOffset = -2000; c.seed = 75; c.haveBaseline = true; c.baselineOffset = +3000; c.baselineSigma = 100;
        c.waitSec = 300;
        const Run r = Refine(c);
        Check(r.done && r.res.success && std::abs(r.end - c.focusOffset) <= kZone && r.Saw("lies the other way"),
              "a readable slope away from a wrong baseline: it follows the picture to focus",
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 120));
    }

    KeeperTests();

    // 2026-12-23 (the owner, Dec 21: on a Good or Excellent focus the
    // button "makes large adjustments and ruins focus"; it should
    // "fine-tune an already focused image"). 2026-12-27: and Dec 26 18:16,
    // "autofocus ruined a mostly good focus instead of making minor
    // adjustments": the button is a nudge now (RunFineTune).
    std::printf("\n10. The button's fine-tune: a nudge of one zone, kept only if better\n");
    auto excursion = [](const Run& r) { return std::max(std::abs(r.lo), std::abs(r.hi)); };
    {
        int kept = 0, worst = 0;
        for (unsigned s = 1; s <= 5; ++s) {
            Case c; c.focusOffset = 10; c.seed = s; c.fineTune = true;
            const Run r = Refine(c);
            if (r.done && r.res.success && std::abs(r.end - c.focusOffset) <= kZone) ++kept;
            worst = std::max(worst, excursion(r));
            if (s == 1) Check(r.Saw("[AF] fine-tune from pos=") && r.Saw("a nudge of one zone"), "the log says it is a nudge");
            if (s == 1) Check(!r.Saw("steps of take-up"), "no take-up line (the old fine-tune's 1,500 steps)");
        }
        Check(kept >= 4, "already in focus (10 steps off): ends within a zone of focus, in 4 of 5 seeds or more", std::to_string(kept) + " of 5");
        Check(worst <= 2 * kZone, "the mirror never went more than two zones from where it was", "worst " + std::to_string(worst));
    }
    for (int off : {+60, -90}) {
        Case c; c.focusOffset = off; c.seed = 17 + (unsigned)(off + 100); c.fineTune = true;
        const Run r = Refine(c);
        Check(r.done && std::abs(r.end) <= kZone, ("focus " + std::to_string(off) + " steps away: the correction is at most a zone").c_str(),
              "ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 120));
        Check(std::abs(r.end - off) < std::abs(off), "and it is toward focus", "ended " + std::to_string(r.end));
    }
    {
        // Far out on a sloping wing: REFINE would walk 5,000 steps; the
        // fine-tune never does.
        Case c; c.focusOffset = -5110; c.widthZones = 1500.0 / kZone; c.seed = 61; c.noise = 0.03; c.fineTune = true;
        c.haveBaseline = true; c.baselineOffset = -5000; c.baselineSigma = 100;
        const Run r = Refine(c);
        Check(r.done && !r.Saw("[REFINE] walking") && !r.Saw("tonight's baseline:") && std::abs(r.end) <= kZone,
              "far from focus: no REFINE walk, no widening toward tonight's baseline, at most a zone",
              "ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 120));
    }

    std::printf("\n10b. The decision first: is the air steady enough to improve it?\n");
    {
        // Seeing that moves the score 35% frame to frame: in focus as far as
        // this air can tell, nothing moved, and what to wait for.
        Case c; c.focusOffset = 10; c.noise = 0.35; c.seed = 33; c.fineTune = true;
        c.haveCond = true; c.cond.thermal = "learning"; c.cond.tubeDeltaC = 2.3; c.cond.liveStackFrames = 8; c.cond.planetLock = 0;
        const Run r = Refine(c);
        Check(r.done && !r.res.success && r.res.verdictOnly && r.lo == 0 && r.hi == 0,
              "unsteady air: a verdict, and the mirror never moved", r.res.message.substr(0, 140));
        Check(r.res.message.find("the air is unsteady") != std::string::npos && r.res.message.find("Waiting for") != std::string::npos,
              "it says the air is unsteady and what to wait for", r.res.message.substr(0, 160));
        Check(r.res.message.find("+2.3 C") != std::string::npos && r.res.message.find("estimate") != std::string::npos,
              "with the tube's temperature and an estimated time");
        Check(r.res.message.find("What may mislead you") != std::string::npos && r.res.message.find("live stack") != std::string::npos,
              "and what may have misled the owner (the live stack, planet lock off)");
        Check(r.Saw("[inputs ") && r.Saw("mislead=livestack,nolock,tube"), "the telemetry inputs carry the findings");
    }
    {
        Case c; c.focusOffset = 0; c.seed = 34; c.fineTune = true;
        const Run r = Refine(c);
        Check(r.done && r.res.success && (r.Saw("[NUDGE] good:") || r.Saw("[NUDGE] improved:")) && std::abs(r.end) <= kZone,
              "steady air at focus: a verdict of good (or a one-zone improvement)", r.res.message.substr(0, 140));
        Check(r.Saw("[NUDGE] look 3"), "three looks before any move");
    }

    std::printf("\n10c. Backlog 1.1: no 'focus is good' at the noise floor (PR 506's first scope test)\n");
    {
        // Far out on a wide, flat wing with the readout at SOFT: a zone, and
        // two, either side change the score by under a percent. PR 506 said
        // "focus is good" here. Now: one retry at two zones, then a verdict
        // of unconfirmed, nothing moved, pointing to focus from far.
        Case c; c.focusOffset = -5110; c.widthZones = 1500.0 / kZone; c.seed = 62; c.noise = 0.03; c.fineTune = true;
        c.haveCond = true; c.cond.readout = "SOFT";
        const Run r = Refine(c);
        Check(r.done && !r.Saw("[NUDGE] good:") && r.Saw("[NUDGE] unconfirmed:"),
              "far from focus, every probe the same: unconfirmed, never good", r.res.message.substr(0, 140));
        Check(r.Saw("one more try at two zones"), "it tried once more at two zones before saying so");
        Check(!r.res.success && r.res.verdictOnly && std::abs(r.end) <= kZone,
              "a verdict, the mirror within a zone of where it was", "ended " + std::to_string(r.end));
        Check(std::max(std::abs(r.lo), std::abs(r.hi)) <= 2 * kZone + 2, "the mirror never went more than two zones out",
              "lo " + std::to_string(r.lo) + ", hi " + std::to_string(r.hi));
        Check(r.res.message.find("Shift+click") != std::string::npos && r.res.message.find("Confidence: none") != std::string::npos,
              "it names the readout's SOFT, points to focus from far, confidence none", r.res.message.substr(0, 200));
        Check(r.res.confidence == "none" && r.Saw("[confidence=none]"), "the result and the telemetry row carry the confidence");
    }
    {
        // At focus in steady air: when the verdict is good it stands on a
        // probe that measured worse, so its confidence is high.
        int good = 0, high = 0, improved = 0;
        for (unsigned s = 40; s < 44; ++s) {
            Case c; c.focusOffset = 0; c.seed = s; c.fineTune = true;
            const Run r = Refine(c);
            if (r.Saw("[NUDGE] good:")) { ++good; if (r.res.confidence == "high" && r.Saw("[confidence=high]")) ++high; }
            if (r.Saw("[NUDGE] improved:")) ++improved;
        }
        Check(good + improved == 4 && high == good, "at focus: good (with confidence high) or a measured improvement, every seed",
              std::to_string(good) + " good (" + std::to_string(high) + " high), " + std::to_string(improved) + " improved");
    }

    std::printf("\n10d. Backlog 1.3: the focuser never moves during a recording\n");
    {
        Case c; c.focusOffset = 30; c.seed = 70; c.fineTune = true;
        c.recording = [] { return true; };
        const Run r = Refine(c);
        Check(!r.done && r.Saw("Not started: a recording is running") && r.lo == 0 && r.hi == 0,
              "a recording already running: the button's nudge does not start, nothing moves");
    }
    {
        // A recording that begins after the first probe: the probe is asked
        // at the start and before every move, so the third ask (the second
        // move) is the first to see the recording.
        Case c; c.focusOffset = 30; c.seed = 71; c.fineTune = true;
        auto asks = std::make_shared<std::atomic<int>>(0);
        c.recording = [asks] { return asks->fetch_add(1) >= 2; };
        const Run r = Refine(c);
        Check(r.done && !r.res.success && r.res.message.find("a recording started while autofocus ran") != std::string::npos,
              "a recording that starts mid-run stops it at the next move, and says so", r.res.message.substr(0, 140));
        Check(std::max(std::abs(r.lo), std::abs(r.hi)) <= kZone, "the mirror moved no further than a zone",
              "lo " + std::to_string(r.lo) + ", hi " + std::to_string(r.hi));
    }

    std::printf("\n11. Tonight's 18:14:56 press, replayed: slack far larger than the 1,500-step take-up\n");
    // The owner's last move came inward (a hand step -5,000 that stopped at
    // 152052), the final way is outward, and the knob's slack is thousands
    // of steps: he needed +3,463 by hand afterwards. Before this fix the
    // take-up's first leg moved the mirror 1,500 steps inward and the
    // return only crossed the slack.
    for (int from : {-1, +1}) {
        for (int off : {0, +30, -60}) {
            Case c; c.focusOffset = off; c.slack = 3500; c.overshoot = 1500; c.foundFrom = from; c.fineTune = true; c.loadSlack = true;
            c.seed = 80 + (unsigned)(off + 100) + (from > 0 ? 7u : 0u); c.waitSec = 120;
            const Run r = Refine(c);
            const std::string tag = std::string("found from ") + (from < 0 ? "above" : "below") + ", focus " + std::to_string(off);
            Check(r.done && std::abs(r.end - off) <= kZone, (tag + ": the mirror ends within a zone of focus").c_str(),
                  "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 140));
            Check(excursion(r) <= 2 * kZone + 2, (tag + ": the mirror never went more than two zones out").c_str(),
                  "lo " + std::to_string(r.lo) + ", hi " + std::to_string(r.hi));
        }
    }
    {
        // A probe that measured worse, then a cloud while the walk crosses
        // the slack: the walk is reversed by count, exactly.
        Case c; c.focusOffset = -40; c.slack = 3500; c.overshoot = 1500; c.foundFrom = +1; c.fineTune = true; c.loadSlack = true; c.seed = 91;
        c.waitSec = 120;
        auto frames = std::make_shared<std::atomic<int>>(0);
        c.cloudAt = [frames](int) { return frames->fetch_add(1) > 1500; };
        const Run r = Refine(c);
        Check(r.done && !r.res.success && r.Saw("reversing it by count"),
              "a cloud during the walk back: it stops and reverses the walk by count", r.res.message.substr(0, 140));
        Check(std::abs(r.end) <= kZone + 1, "and the mirror is within a zone of where it was",
              "mirror ended " + std::to_string(r.end));
    }

    if (g_fail) { std::printf("\nfocus_refine_routine: %d FAILED\n", g_fail); return 1; }
    std::printf("\nfocus_refine_routine: all passed\n");
    return 0;
}
