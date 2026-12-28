// ============================================================
//  ae_frame_rate: phase 234.0, auto-exposure aims for the frame rate
//
//  The owner at the scope, 2026-12-27 3:39 AM: "Auto exposure still needs
//  work. It tends to lower exposure setting and then push gain instead of
//  finding a balance and going for high FPS as a goal."
//
//    1. FrameRateFloor learns the camera's frame-rate ceiling from the live
//       rate: read-out limited looks measure it, exposure-limited ones bound
//       it, a changed exposure waits, a new frame format forgets.
//    2. Jupiter on a simulated camera (3.6 ms read-out, the 480x360 rate of
//       REPORT 20261220_001934): AE settles at the band's 4 ms floor with
//       gain filling the frame, 250 fps, and nowhere near 12 ms.
//    3. A slower read-out (6 ms): the knee rises to it, so the exposure
//       takes the free light and gain comes down at the same frame rate.
//    4. Saturn, dim: gain to its knee at the 8 ms floor, then exposure,
//       never the 25 ms and gain 570 of 2026-12-05. A brighter Saturn stays
//       at 8 ms.
//    5. The clip loop of 2026-12-05 (gain 539 <-> 570 each tick) ends: after
//       a cut, AE adds back no more than a quarter stop under what clipped.
//    6. Once the frame rate is fed, no rebalance before anything has been
//       seen on the frame format; then it moves.
// ============================================================

#include "core/AutoExposureAssistant.h"
#include "core/FrameRateFloor.h"
#include "profiles/TargetProfile.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::core;
using namespace raduk::profiles;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    std::printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) ++g_fail;
}
static std::string F(double v, int d = 2) { char b[48]; std::snprintf(b, sizeof(b), "%.*f", d, v); return b; }

// The simulated camera: highlight from the two levers, clipping at 255, and
// frames at the slower of the exposure and the read-out.
struct Cam {
    double k = 1.0;          // DN per ms at gain 0
    double readoutMs = 3.6;
    double exp = 8.0;
    int    gain = 200;
    float  Highlight() const {
        const double dn = k * exp * std::pow(10.0, gain / 200.0);
        return (float)(dn > 255.0 ? 255.0 : dn);
    }
    double Fps() const { return 1000.0 / (std::max)(exp, readoutMs); }
};

static AutoExposureAssistant ForProfile(const TargetProfile& p) {
    AutoExposureAssistant ae;
    auto cfg = ae.Config_();
    const auto r = p.AERail();
    cfg.expMinMs = r.minMs; cfg.expMaxMs = r.maxMs; cfg.expKneeMs = r.expKneeMs;
    cfg.gainMin = r.gainFloor; cfg.gainKnee = r.gainKnee; cfg.gainMax = r.gainMax;
    ae.SetConfig(cfg);
    ae.SetEnabled(true);
    ae.SetAuto(true);
    return ae;
}

struct Result { int ticks = 0; bool settled = false; int clipCuts = 0; };

static Result Run(AutoExposureAssistant& ae, Cam& c, int maxTicks = 600, bool feedFps = true) {
    Result r;
    const uint64_t key = FrameRateFloor::Key(480, 360, 8 * 16 + 1, 92 * 2 + 1);
    int settledRun = 0;
    for (; r.ticks < maxTicks; ++r.ticks) {
        const float dn = c.Highlight();
        ae.Feed(dn, 10.0f, dn >= 255.0f ? 30.0f : 0.0f, c.gain, c.exp);
        if (feedFps) ae.FeedFrameRate(key, c.Fps());
        const AESuggestion s = ae.Tick();
        if (s.clipping && (s.gain != c.gain || s.exposureMs != c.exp)) ++r.clipCuts;
        c.gain = s.gain; c.exp = s.exposureMs;
        // Settled and staying settled: the frame-rate knee is learned after
        // a few looks, and a rebalance may follow it.
        settledRun = ae.Settled() ? settledRun + 1 : 0;
        if (settledRun >= 12) { r.settled = true; break; }
    }
    return r;
}

int main() {
    std::printf("Auto exposure aims for the frame rate (phase 234.0)\n");

    std::printf("\n1. The frame-rate ceiling, learned\n");
    {
        FrameRateFloor f;
        const uint64_t k1 = FrameRateFloor::Key(480, 360, 8, 92);
        for (int i = 0; i < 6; ++i) f.Observe(k1, 8.0, 125.0);   // exposure-limited
        Check(f.Known() && f.bounded && !f.measured && f.KneeMs() == 0.0,
              "exposure-limited at 8 ms: bounded, not measured, no knee", F(f.boundMs) + " ms");
        FrameRateFloor::Seen last = FrameRateFloor::Seen::Nothing;
        int looks = 0;
        for (; looks < 6 && !f.measured; ++looks) last = f.Observe(k1, 2.0, 276.8);
        Check(f.measured && last == FrameRateFloor::Seen::Measured && std::fabs(f.KneeMs() - 3.613) < 0.01,
              "2 ms at 276.8 fps: read-out limited, the ceiling is 3.61 ms", F(f.KneeMs(), 3) + " ms after " + std::to_string(looks) + " looks");
        Check(looks == FrameRateFloor::kSteady, "and only after the same exposure for four looks");
        FrameRateFloor g;
        g.Observe(k1, 2.0, 276.8); g.Observe(k1, 2.0, 276.8); g.Observe(k1, 2.5, 276.8);
        g.Observe(k1, 2.5, 276.8); g.Observe(k1, 2.5, 276.8);
        Check(!g.measured, "a changed exposure starts the count again");
        for (int i = 0; i < 6; ++i) f.Observe(k1, 2.0, 280.0);
        Check(std::fabs(f.KneeMs() - 3.613) < 0.01, "a 1% wobble leaves the figure alone");
        for (int i = 0; i < 6; ++i) f.Observe(k1, 2.0, 400.0);   // 2.5 ms: faster now
        Check(std::fabs(f.KneeMs() - 2.5) < 0.01, "a clearly faster read-out replaces it", F(f.KneeMs()) + " ms");
        for (int i = 0; i < 6; ++i) f.Observe(k1, 1.5, 666.0);   // now exposure-limited at 1.5 ms
        Check(f.KneeMs() <= 1.5 * 1.081, "keeping up with a shorter exposure lowers it", F(f.KneeMs()) + " ms");
        const auto s = f.Observe(FrameRateFloor::Key(640, 480, 16, 92), 2.0, 200.0);
        Check(s == FrameRateFloor::Seen::Forgot && !f.Known(), "a new frame format forgets it all");
        FrameRateFloor z;
        for (int i = 0; i < 6; ++i) z.Observe(k1, 4.0, 0.0);
        Check(!z.Known(), "no frames, nothing learned");
    }

    std::printf("\n2. Jupiter, 3.6 ms read-out\n");
    double gainAtFloor = 0.0;
    {
        const TargetProfile jup = DefaultJupiter();
        AutoExposureAssistant ae = ForProfile(jup);
        Cam c; c.k = 200.0 / (2.0 * std::pow(10.0, 1.5)); c.readoutMs = 3.6; c.exp = 12.0; c.gain = 182;
        const Result r = Run(ae, c);
        const double dn = c.Highlight();
        std::printf("  from 12 ms g182 -> %.2f ms g%d in %d ticks, %.0f DN, %.0f fps, knee %.2f ms\n",
                    c.exp, c.gain, r.ticks, dn, c.Fps(), ae.EffectiveKneeMs());
        Check(r.settled && dn >= 185.0 && dn <= 215.0, "settles on target", F(dn, 0) + " DN");
        Check(std::fabs(c.exp - jup.bandFloorMs) < 0.05, "at the band's 4 ms floor, not 12 ms", F(c.exp) + " ms");
        Check(c.gain > 182 && c.gain <= 350, "with gain filling the frame, under its knee", std::to_string(c.gain));
        Check(c.Fps() >= 245.0, "about 250 fps, against 83 at 12 ms", F(c.Fps(), 0) + " fps");
        Check(std::fabs(ae.EffectiveKneeMs() - 4.0) < 1e-9, "the band floor stands above the 3.6 ms ceiling");
        gainAtFloor = c.gain;
    }

    std::printf("\n3. Jupiter, a slower 6 ms read-out\n");
    {
        AutoExposureAssistant ae = ForProfile(DefaultJupiter());
        Cam c; c.k = 200.0 / (2.0 * std::pow(10.0, 1.5)); c.readoutMs = 6.0; c.exp = 4.0; c.gain = (int)gainAtFloor;
        const Result r = Run(ae, c);
        const double dn = c.Highlight();
        std::printf("  -> %.2f ms g%d in %d ticks, %.0f DN, %.0f fps, knee %.2f ms\n",
                    c.exp, c.gain, r.ticks, dn, c.Fps(), ae.EffectiveKneeMs());
        Check(std::fabs(ae.EffectiveKneeMs() - 6.0) < 0.1, "the knee rises to the measured 6 ms", F(ae.EffectiveKneeMs()) + " ms");
        Check(r.settled && dn >= 185.0 && dn <= 215.0, "settles on target", F(dn, 0) + " DN");
        Check(std::fabs(c.exp - 6.0) < 0.15, "at 6 ms: the free light is taken", F(c.exp) + " ms");
        Check(c.gain < gainAtFloor - 20, "so gain comes down", std::to_string(c.gain) + " against " + F(gainAtFloor, 0));
        Check(std::fabs(c.Fps() - 1000.0 / 6.0) < 1.0, "at the same frame rate the camera allows", F(c.Fps(), 0) + " fps");
    }

    std::printf("\n4. Saturn\n");
    {
        const TargetProfile sat = DefaultSaturn();
        AutoExposureAssistant ae = ForProfile(sat);
        // Dec 11 (REPORT 20261211_191603): on target at 20 ms, gain 338.
        Cam c; c.k = 200.0 / (20.0 * std::pow(10.0, 338.0 / 200.0)); c.exp = 7.0; c.gain = 296;
        const Result r = Run(ae, c);
        double dn = c.Highlight();
        std::printf("  dim: -> %.2f ms g%d in %d ticks, %.0f DN, %.0f fps\n", c.exp, c.gain, r.ticks, dn, c.Fps());
        Check(r.settled && dn >= 185.0 && dn <= 215.0, "a dim Saturn settles on target", F(dn, 0) + " DN");
        Check(c.gain == 350, "gain went to its knee before the exposure grew", std::to_string(c.gain));
        Check(c.exp > sat.bandFloorMs && c.exp < sat.bandCeilMs, "the exposure only as long as it has to be", F(c.exp) + " ms");
        Check(r.ticks * 0.5 < AF_AE_SETTLE_LIMIT_S + 6.0, "in about the time autofocus waits", std::to_string(r.ticks) + " ticks");

        AutoExposureAssistant ae2 = ForProfile(sat);
        Cam b = c; b.k *= 2.5; b.exp = 20.0; b.gain = 182;
        Run(ae2, b);
        dn = b.Highlight();
        std::printf("  bright: -> %.2f ms g%d, %.0f DN, %.0f fps\n", b.exp, b.gain, dn, b.Fps());
        Check(std::fabs(b.exp - sat.bandFloorMs) < 0.05 && b.gain < 350 && dn >= 185.0 && dn <= 215.0,
              "a brighter Saturn stays at the 8 ms floor, gain under its knee",
              F(b.exp) + " ms, gain " + std::to_string(b.gain));
    }

    std::printf("\n5. The clip loop\n");
    {
        // The disc clips past gain 555 while its highlight reads under the
        // band (REPORT 20261205_234022): AE wants more light every tick.
        AutoExposureAssistant ae;
        auto cfg = ae.Config_();
        cfg.expMinMs = 8.0; cfg.expMaxMs = 25.0; cfg.expKneeMs = 8.0; cfg.gainKnee = 350;
        ae.SetConfig(cfg); ae.SetEnabled(true); ae.SetAuto(true);
        int exp25gain = 539, cuts = 0, ups = 0;
        bool settledAtEnd = false;
        for (int t = 0; t < 400; ++t) {
            const bool clip = exp25gain >= 555;
            ae.Feed(170.0f, 10.0f, clip ? 2.0f : 0.0f, exp25gain, 25.0);
            const AESuggestion s = ae.Tick();
            if (s.clipping && s.gain != exp25gain) ++cuts;
            else if (s.gain > exp25gain) ++ups;
            exp25gain = s.gain;
            settledAtEnd = ae.Settled();
        }
        std::printf("  400 ticks: %d clip cuts, %d moves up, ends at gain %d\n", cuts, ups, exp25gain);
        Check(cuts <= 3, "it clips at most a few times, not every other tick", std::to_string(cuts));
        Check(settledAtEnd && exp25gain < 555, "and settles under the gain that clipped", std::to_string(exp25gain));
        Check(ae.StatusText().find("holding under the light that clipped") != std::string::npos,
              "saying why it holds", ae.StatusText());
        AutoExposureAssistant off;
        cfg.clipMemoryTicks = 0;
        off.SetConfig(cfg); off.SetEnabled(true); off.SetAuto(true);
        int g = 539, cutsOff = 0;
        for (int t = 0; t < 400; ++t) {
            off.Feed(170.0f, 10.0f, g >= 555 ? 2.0f : 0.0f, g, 25.0);
            const AESuggestion s = off.Tick();
            if (s.clipping && s.gain != g) ++cutsOff;
            g = s.gain;
        }
        Check(cutsOff > 10, "with the memory off, the 2026-12-05 loop is back (the test can see it)", std::to_string(cutsOff));
    }

    std::printf("\n6. Rebalance waits for the frame format\n");
    {
        AutoExposureAssistant ae = ForProfile(DefaultJupiter());
        // 12 ms at gain 182 lit to 200 DN: in band, off the new path.
        Cam c; c.k = 200.0 / (12.0 * std::pow(10.0, 182.0 / 200.0)); c.exp = 12.0; c.gain = 182;
        const uint64_t key = FrameRateFloor::Key(480, 360, 8 * 16 + 1, 185);
        bool moved = false;
        for (int t = 0; t < 8; ++t) {
            ae.Feed(c.Highlight(), 10.0f, 0.0f, c.gain, c.exp);
            ae.FeedFrameRate(key, 0.0);          // capture not running yet
            const AESuggestion s = ae.Tick();
            if (s.exposureMs != c.exp || s.gain != c.gain) moved = true;
        }
        Check(!moved, "no frame rate yet: it stays put");
        int ticks = 0;
        for (; ticks < 20 && !moved; ++ticks) {
            ae.Feed(c.Highlight(), 10.0f, 0.0f, c.gain, c.exp);
            ae.FeedFrameRate(key, c.Fps());
            const AESuggestion s = ae.Tick();
            if (s.exposureMs < c.exp && s.gain > c.gain) moved = true;
        }
        Check(moved, "frames seen: it slides to a shorter exposure at the same light", std::to_string(ticks) + " ticks");
        AutoExposureAssistant plain = ForProfile(DefaultJupiter());
        plain.Feed(c.Highlight(), 10.0f, 0.0f, c.gain, c.exp);
        const AESuggestion s = plain.Tick();
        Check(s.exposureMs < c.exp, "a caller that never feeds the rate rebalances as before");
    }

    std::printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
