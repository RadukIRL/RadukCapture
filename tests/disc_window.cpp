// disc_window: the frame a disc needs, and the gain said (phase 232.1,
// backlog 1.19, Mars readiness).
//
//   1. Mars at the 2027 opposition (13.8", 68 px at 0.203"/px): 480 x 360,
//      with about 30" each side.
//   2. Jupiter (45") and Saturn's rings (42"): 640 x 480, the frame their
//      profiles use; Uranus: 480 x 360; something too big for 1280 x 960
//      says so.
//   3. No disc or no scale: no answer.
//   4. The Mars profile's defaults are the frame (1) names, inside Mars's
//      automation range, and its band inside that range.
//   5. GainWarning: the profiles folder's old mars.ini (gain 120) is told
//      it is under 182; inside the range, nothing; Venus may sit low.
#include "core/DiscWindow.h"
#include "profiles/TargetProfile.h"

#include <cstdio>
#include <string>

using namespace raduk::core;
using namespace raduk::profiles;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    std::printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static std::string D(const WindowPick& p) {
    char b[96]; std::snprintf(b, sizeof b, "%dx%d, disc %.0f px, %.1f\" spare", p.w, p.h, p.discPx, p.spareArcsec);
    return b;
}

int main() {
    std::printf("disc_window\n");
    const double s = 0.203;
    {
        const WindowPick p = WindowForDiscArcsec(13.81, s);
        Check(p.valid && p.w == 480 && p.h == 360 && p.spareArcsec > 28 && p.spareArcsec < 31, "Mars at opposition: 480 x 360, about 30\" spare", D(p));
        const WindowPick q = WindowForDiscArcsec(10.2, s);   // 2027-01-01
        Check(q.w == 480 && q.h == 360, "Mars on New Year's Day (10.2\"): still 480 x 360", D(q));
    }
    {
        const WindowPick j = WindowForDiscArcsec(45.0, s);
        Check(j.w == 640 && j.h == 480, "Jupiter (45\"): 640 x 480, as its profile", D(j));
        const WindowPick sa = WindowForDiscArcsec(42.0, s);
        Check(sa.w == 640 && sa.h == 480, "Saturn's rings (42\"): 640 x 480, as its profile", D(sa));
        const WindowPick u = WindowForDiscArcsec(3.7, s);
        Check(u.w == 480 && u.h == 360, "Uranus (3.7\"): 480 x 360", D(u));
        const WindowPick big = WindowForDiscArcsec(150.0, s);
        Check(big.w == 1280 && !big.fitsLargest, "a disc too big for 1280 x 960 says it does not fit", D(big));
    }
    {
        Check(!WindowForDiscArcsec(0.0, s).valid && !WindowForDiscArcsec(13.8, 0.0).valid, "no disc or no scale: no answer");
    }
    {
        const TargetProfile m = DefaultMars();
        const WindowPick p = WindowForDiscArcsec(13.81, s);
        Check(m.roiWidth == p.w && m.roiHeight == p.h, "the Mars profile's frame is the one Mars needs");
        const TargetRange r = m.Range();
        Check(m.exposureMs >= r.expMinMs && m.exposureMs <= r.expMaxMs && m.gain >= r.gainMin && m.gain <= r.gainMax,
              "the Mars profile sits inside Mars's automation range");
        Check(m.HasBand() && m.bandFloorMs >= r.expMinMs && m.bandCeilMs <= r.expMaxMs, "and its exposure band inside that range");
        Check(m.ExposureWarning().empty() && m.GainWarning().empty(), "so it is applied without a warning");
    }
    {
        TargetProfile m = DefaultMars();
        m.gain = 120;   // profiles/mars.ini as shipped before 232.1
        const std::string w = m.GainWarning();
        Check(w.find("gain 120") != std::string::npos && w.find("182-450") != std::string::npos &&
              w.find("low-noise HCG") != std::string::npos && w.find("Applied as asked") != std::string::npos,
              "gain 120 on Mars: outside 182-450, out of HCG, applied as asked", w);
        m.gain = 500;
        Check(!m.GainWarning().empty() && m.GainWarning().find("HCG") == std::string::npos, "gain 500 on Mars: over the range, no HCG words");
        TargetProfile v = DefaultVenus();
        v.gain = 80;
        Check(v.GainWarning().empty(), "Venus at gain 80: its range starts at 0, nothing said");
        TargetProfile x; x.name = "M42"; x.targetType = "something"; x.gain = 5;
        Check(x.GainWarning().empty(), "a target with no range: nothing said");
    }
    std::printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
