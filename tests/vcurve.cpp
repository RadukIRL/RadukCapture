// vcurve: Phase 238.0. The Focus tab's V-curve (core/VCurve.h): what it
// draws from a run, never what autofocus decides.
//
//   1-3   HFD sweeps: the hyperbola's x0, y0 and wing slope; amber when the
//         steps sit off it; OUT and IN visits kept apart; clipped steps.
//   4-5   the Lorentzian on edge scores: z0, w, A/B; low A/B is amber.
//   6-7   a burst's band-mean (85th-95th, 75th-90th under 80 frames, spikes
//         out first) and bursts matched to a run's steps, with seconds.
//   8     telemetry.db rows: the start's score from a probe's why.
//   9     the shape: width at half depth, two dips, no bottom, set aside.
//   10    the CFZ: +/-2 lambda N^2, derived or measured.
//   11    the newest run in the history, this rig only.
#include "core/VCurve.h"
#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::core::vcurve;
namespace afrun = raduk::core::afrun;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static double Hfd(double x, double x0, double y0, double a) { const double d = (x - x0) / a; return std::sqrt(y0 * y0 + d * d); }

static std::string Arr(const std::vector<double>& v, bool score) {
    std::string o = "[";
    for (size_t i = 0; i < v.size(); ++i) {
        char b[32];
        std::snprintf(b, sizeof b, "%s%.5f", i ? "," : "", score ? (v[i] > 0 ? 1000.0 / v[i] : 0.0) : v[i]);
        o += b;
    }
    return o + "]";
}

// A sweep line as the app writes it: the coarse score is 1000/HFD, out and back.
static std::string SweepLine(const std::string& id, long long unix, const std::vector<double>& pos,
                             const std::vector<double>& out, const std::vector<double>& back,
                             const std::vector<double>& peakOut = {}, const char* rig = "hardware") {
    return "{\"kind\":\"sweep\",\"format\":1,\"id\":\"" + id + "\",\"unix\":" + std::to_string(unix) +
           ",\"at\":{\"target\":\"Saturn\",\"rig\":\"" + rig + "\",\"train\":\"\"},\"success\":true," +
           "\"start\":168034,\"result\":167988,\"message\":\"\",\"coarse\":{\"pos\":" + Arr(pos, false) +
           ",\"out\":" + Arr(out, true) + ",\"back\":" + Arr(back, true) + ",\"peak_out\":" + Arr(peakOut, false) +
           ",\"peak_back\":[]},\"fine\":{\"used\":false,\"pos\":[]}}";
}

static raduk::core::replay::J Parse(const std::string& s) {
    raduk::core::replay::J j;
    raduk::core::replay::Reader(s).Parse(j);
    return j;
}

static bool Near(double a, double b, double tol) { return std::isfinite(a) && std::fabs(a - b) <= tol; }

int main() {
    std::vector<double> pos;
    for (int i = 0; i < 11; ++i) pos.push_back(163000.0 + 1000.0 * i);

    // 1. A clean V: the hyperbola recovered, the wings in px per step, two
    //    visits a step (OUT and IN), the shape clean, GOOD FIT.
    {
        std::vector<double> o, b;
        for (double x : pos) { o.push_back(Hfd(x, 168000, 93.0, 60.0) * 1.003); b.push_back(Hfd(x, 168000, 93.0, 60.0) * 0.997); }
        const View v = FromSweepLine(Parse(SweepLine("1", 1796412660, pos, o, b)), true);
        CHECK(v.valid && v.kind == Kind::Sweep && v.lowerBetter);
        CHECK(v.pts.size() == 22 && v.agg.size() == 11);
        CHECK(v.haveOut && v.haveIn);
        CHECK(v.curve.kind == CurveKind::Hyperbola);
        CHECK(Near(v.curve.x0, 168000, 60));
        CHECK(Near(v.curve.y0, 93.0, 3.0));
        CHECK(Near(1.0 / v.curve.a, 1.0 / 60.0, 0.002));
        CHECK(v.fitLine.ok && v.fitLine.clean);
        CHECK(v.fitLine.text.find("wings") != std::string::npos);
        CHECK(v.shape.clean && v.shape.dips == 1);
        CHECK(v.status == "GOOD FIT" && v.statusTone == Tone::Normal);
        CHECK(v.haveEnds && v.start == 168034 && v.end == 167988);
        CHECK(CountLine(v).find("22 readings") != std::string::npos);
        CHECK(MetricLabel(v) == "HFD px, lower is sharper");
    }
    // 2. Seeing, not a V: the steps scatter about a shallow curve. Flat,
    //    and the fit (if any) is not a clean V: amber.
    {
        std::vector<double> o, b;
        const double wob[11] = { 0, 4, -3, 5, -4, 2, -5, 4, -2, 3, -4 };
        for (size_t i = 0; i < pos.size(); ++i) { o.push_back(114.0 + wob[i]); b.push_back(114.0 - wob[i] * 0.8); }
        const View v = FromSweepLine(Parse(SweepLine("2", 1795963260, pos, o, b)), true);
        CHECK(v.valid);
        CHECK(!v.shape.clean);
        CHECK(v.shape.flag.find("flat") == 0);
        CHECK(v.status != "GOOD FIT");
    }
    // 3. Clipped steps: a peak of 254 or more is marked and counted.
    {
        std::vector<double> o, b, pk;
        for (size_t i = 0; i < pos.size(); ++i) {
            o.push_back(Hfd(pos[i], 168000, 93.0, 60.0)); b.push_back(o.back());
            pk.push_back(i == 4 || i == 5 ? 255.0 : 200.0);
        }
        const View v = FromSweepLine(Parse(SweepLine("3", 1796412660, pos, o, b, pk)), true);
        CHECK(v.clipped == 2);
        CHECK(ClipLine(v).find("2 readings clipped") == 0);
    }
    // 4. The Lorentzian on nine edge scores: z0, w and A/B come back.
    {
        std::vector<Probe> pr;
        for (int i = -4; i <= 4; ++i) {
            Probe q;
            q.pos = 160000 + 60 * i;
            const double u = (q.pos - 160030.0) / 150.0;
            q.score = 0.20 + 0.10 / (1 + u * u) + 0.0005 * ((i * 7) % 3 - 1);
            q.spread = 0.002; q.dir = i < 0 ? -1 : 1;
            pr.push_back(q);
        }
        const View v = FromProbes(pr, 160000, NAN, NAN, 160030, 160020, 25, "improved", false, "Jupiter", 1798000000, false);
        CHECK(v.valid && v.kind == Kind::FineTune && !v.lowerBetter);
        CHECK(v.curve.kind == CurveKind::Lorentz);
        CHECK(Near(v.curve.z0, 160030, 15));
        CHECK(Near(v.curve.w, 150, 30));
        CHECK(Near(v.fitLine.ratio, 0.5, 0.08));
        CHECK(v.fitLine.clean && v.status == "GOOD FIT");
        CHECK(v.band && Near(v.bandPos, 160020, 0.1));
        CHECK(v.haveIn && v.haveOut);
        CHECK(CountLine(v).find("band: the run's estimate") != std::string::npos);
    }
    // 5. A peak near the noise floor: A/B under 0.10 is amber.
    {
        std::vector<Probe> pr;
        for (int i = -4; i <= 4; ++i) {
            Probe q;
            q.pos = 160000 + 60 * i;
            const double u = (q.pos - 160000.0) / 150.0;
            q.score = 1.00 + 0.04 / (1 + u * u);
            q.spread = 0.004;
            pr.push_back(q);
        }
        const View v = FromProbes(pr, 160000, NAN, NAN, 160000, NAN, NAN, "good", false, "Jupiter", 1798000000, false);
        CHECK(v.fitLine.ok && !v.fitLine.clean);
        CHECK(v.fitLine.flag.find("low A/B") == 0);
        CHECK(v.status == "POOR FIT" && v.statusTone == Tone::Amber);
    }
    // 6. A burst's band-mean.
    {
        std::vector<float> s;
        for (int i = 1; i <= 100; ++i) s.push_back((float)i);
        BandMean b = BandMeanOf(s);
        CHECK(b.ok && b.lo == 85 && b.hi == 95 && b.frames == 100);
        CHECK(Near(b.mean, 90.5, 0.6));
        CHECK(b.used >= 9 && b.used <= 11);
        CHECK(b.spread > 0);
        std::vector<float> t;
        for (int i = 1; i <= 20; ++i) t.push_back((float)i);
        t.push_back(1e6f);                       // a glitch, not a lucky frame
        b = BandMeanOf(t);
        CHECK(b.ok && b.lo == 75 && b.hi == 90 && b.spikes == 1);
        CHECK(b.mean > 14.0 && b.mean < 19.0);
        CHECK(!BandMeanOf({ 1.0f, 2.0f }).ok);
    }
    // 7. Bursts matched to a nudge's start and probes: each point becomes
    //    its burst's band-mean, with the burst's seconds and frames.
    {
        std::vector<Probe> pr;
        for (int p : { 159945, 160055, 159890, 160110 }) { Probe q; q.pos = p; q.score = 0.3; q.spread = 0.01; q.dir = p > 160000 ? 1 : -1; pr.push_back(q); }
        View v = FromProbes(pr, 160000, 0.3, 0.01, 160000, NAN, NAN, "unconfirmed", true, "Jupiter", 1798000000, false);
        CHECK(v.kind == Kind::Nudge && v.pts.size() == 5);
        std::vector<Burst> bursts;
        for (int p : { 160000, 159945, 160055, 159890, 160110 }) {
            Burst b; b.pos = p + 1; b.seconds = 0.9; b.peakMax = 180;
            for (int i = 0; i < 20; ++i) b.scores.push_back((float)(0.25 + 0.001 * i + (p - 159890) * 1e-5));
            bursts.push_back(b);
        }
        ApplyBursts(v, bursts);
        CHECK(v.banded == 5);
        CHECK(v.bandText.find("75th-90th") != std::string::npos);
        for (const auto& p : v.pts) { CHECK(p.band && Near(p.seconds, 0.9, 1e-9) && p.frames == 20); }
        CHECK(BurstLine(v).find("0.9 s a step, 20 frames") != std::string::npos);
        // An HFD sweep is left as it is: the band-mean is for planetary scores.
        std::vector<double> o, b;
        for (double x : pos) { o.push_back(Hfd(x, 168000, 93.0, 60.0)); b.push_back(o.back()); }
        View h = FromSweepLine(Parse(SweepLine("7", 1796412660, pos, o, b)), true);
        ApplyBursts(h, bursts);
        CHECK(h.banded == 0 && BurstLine(h).empty());
    }
    // 8. telemetry.db rows, the start's score from a probe's why.
    {
        CHECK(Near(StartScoreFromWhy("score 0.21646 against the start's 0.21841 (allowed +/-0.01747)"), 0.21841, 1e-9));
        CHECK(std::isnan(StartScoreFromWhy("the light changed")));
        const std::vector<std::string> dec = { "1798360115-146720", "refine", "146720", "146720", "", "", "kept",
                                               "Saturn", "1798360115000" };
        const std::vector<std::vector<std::string>> pts = {
            { "146786", "0.21646", "0.0095", "1", "score 0.21646 against the start's 0.21841 (allowed +/-0.01747)", "1", "159" },
            { "146654", "0.21984", "0.0137", "1", "score 0.21984 against the start's 0.21841 (allowed +/-0.02044)", "-1", "255" },
        };
        const View v = FromRows(dec, pts, true, "hardware");
        CHECK(v.valid && v.kind == Kind::FineTune && v.pts.size() == 3);
        CHECK(v.unixSec == 1798360115 && v.target == "Saturn");
        int starts = 0, outs = 0, ins = 0;
        for (const auto& p : v.pts) { starts += p.start; outs += p.dir > 0; ins += p.dir < 0; }
        CHECK(starts == 1 && outs == 1 && ins == 1);
        CHECK(v.clipped == 1);
        CHECK(!FromRows({ "x" }, pts, true).valid);
    }
    // 9. The shape.
    {
        auto pts = [](const std::vector<double>& y) {
            std::vector<Point> v;
            for (size_t i = 0; i < y.size(); ++i) { Point p; p.pos = 100.0 * i; p.y = y[i]; p.err = 0.1; v.push_back(p); }
            return v;
        };
        Shape s = ShapeOf(pts({ 10, 8, 6, 4, 2, 4, 6, 8, 10 }), true);
        CHECK(s.clean && Near(s.width, 400, 1) && Near(s.depth, 8, 1e-9));
        s = ShapeOf(pts({ 10, 6, 2, 6, 9, 6, 2, 6, 10 }), true);
        CHECK(!s.clean && s.dips == 2);
        s = ShapeOf(pts({ 10, 8, 6, 4, 2 }), true);
        CHECK(!s.clean && s.edge && s.flag.find("no bottom") == 0);
        s = ShapeOf(pts({ 1, 2, 5, 2, 1 }), false);   // a peak, higher is sharper
        CHECK(s.clean && s.dips == 1);
        auto aside = pts({ 1, 2, 5, 2, 1 });
        for (auto& p : aside) p.dropped = true;
        s = ShapeOf(aside, false);
        CHECK(s.ok && s.flag.find("the run set these steps aside") != std::string::npos);
        CHECK(!ShapeOf(pts({ 1, 2 }), true).ok);
    }
    // 10. The CFZ: +/-2 lambda N^2 at 550 nm, f/10, 4.06 um a step = +/-27 steps.
    {
        const Cfz z = CfzFor(10.0, 4.06, false);
        CHECK(z.ok && Near(z.halfUm, 110.0, 1e-9) && Near(z.halfSteps, 27.09, 0.01));
        CHECK(z.text.find("derived, not measured") != std::string::npos);
        const Cfz m = CfzFor(9.16, 3.5, true);
        CHECK(m.measured && m.text.find("measured") != std::string::npos && m.text.find("not measured") == std::string::npos);
        CHECK(!CfzFor(0, 4.06, false).ok);
    }
    // 11. The newest run in the history with points, on this rig only.
    {
        std::vector<double> o, b;
        for (double x : pos) { o.push_back(Hfd(x, 168000, 93.0, 60.0)); b.push_back(o.back()); }
        const std::string text = SweepLine("a", 1796000000, pos, o, b) + "\n" +
                                 SweepLine("b", 1796500000, pos, o, b, {}, "emulator") + "\n" +
                                 SweepLine("c", 1796400000, pos, o, b) + "\n";
        CHECK(LastFromHistory(text, "hardware", "").unixSec == 1796400000);
        CHECK(LastFromHistory(text, "emulator", "").unixSec == 1796500000);
        CHECK(!LastFromHistory("", "hardware", "").valid);
        const View n = Newer(LastFromHistory(text, "hardware", ""), LastFromHistory(text, "emulator", ""));
        CHECK(n.unixSec == 1796500000);
    }

    if (fails) { std::printf("vcurve: %d failed\n", fails); return 1; }
    std::printf("vcurve: all passed\n");
    return 0;
}
