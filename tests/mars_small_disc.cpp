// ============================================================
//  mars_small_disc: focus, finding and following a 14" Mars (phase 232.2,
//  backlog 1.19, Mars readiness)
//
//  Phase 145.0 (tests/focus_metric_compare.cpp) showed the two focus
//  metrics on Saturn- and Jupiter-sized discs, 90 and 220 px. Mars at the
//  2027 opposition is 68 px on this rig, a third of Jupiter's width and a
//  third of its limb, in the 480 x 360 frame 232.1 picks for it. The
//  questions here are whether the same metrics, windows and finder still
//  work at that size, measured on the bench rather than assumed:
//
//    The scene: a 68 px disc with Mars's markings and north cap as the
//    2027 opposition shows them (core/MarsSurface.h, the emulator's
//    globe), limb darkening, peak about 150 DN (59%, inside the profile's
//    50-70% aim), in 480 x 360. Each frame: defocus (a box blur), seeing
//    (a further 0-2 px blur and a shift up to 1 px), read noise 12 DN.
//    The fine pass's window is AutofocusFeed::EdgeRegionHalf from the
//    disc's HFD, as the app sizes it.
//
//  What is asserted:
//    1. Near focus (blur 0 against 3 px), the edge metric separates the
//       two positions by at least 1.5 single-frame scatters, the bar
//       focus_metric_compare holds Jupiter to (24 frames a position and
//       their 75th percentile make that about 4), and by more than HFD.
//    2. The edge score falls steadily: 0 > 2 > 4 > 8 px of blur.
//    3. Far out (blur 16 against 24 px, scaled to the disc as 145.0's 48
//       against 72 was to Saturn's 90 px), HFD separates them by over 5.
//    4. The finder (TargetFinder.h) and the capture thread's fast
//       centroid (RoiFollower.h, stride 2) find the disc in every frame
//       from focus out to 24 px of blur, within 4 px (0.8") of its
//       centre: the frame's own shift is up to 1.4 px, and the bright cap
//       and dark markings pull a light-weighted centre off the geometric
//       one (measured 2.1 to 2.7 px). That is half a finder cell, and a
//       fiftieth of 480 x 360's 146 px of room.
//    5. The window: EdgeRegionHalf gives 60 to 80 px each side, which
//       holds the whole disc and stays inside 480 x 360.
//
//    6. Following it in 480 x 360 (RoiFollower, the camera applying a move
//       3 frames late, 250 fps): the altitude coast seen on 2026-12-05/06
//       (27" at 23"/s, HARDWARE-LIMITS 1.1) and a 25" let-go inside one
//       frame each keep the whole disc, limb included, in the window; and
//       after the let-go the window is back round the disc within a
//       second.
//
//  Printed for the record: Saturn's 90 px disc on the same terms, so the
//  cost of the smaller disc reads as a number.
//
//  What this does not show: that autofocus finds focus on Mars on the
//  real rig. Autofocus is unsolved there (PR 506's first scope test);
//  this shows the measurement is not the weak link at Mars's size.
// ============================================================

#include "core/FocusMetric.h"
#include "core/MarsSurface.h"
#include "core/RoiFollower.h"
#include "app/AutofocusFeed.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <utility>
#include <vector>

using namespace raduk::core;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); \
    std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const int W = 480, H = 360;
static const double kMarsR = 34.0;   // 13.8" at 0.203"/px = 68 px across

static void BoxBlur(std::vector<double>& v, int r) {
    if (r <= 0) return;
    std::vector<double> t(v.size());
    for (int y = 0; y < H; ++y) {
        double acc = 0; int n = 0;
        for (int x = -r; x < W + r; ++x) {
            if (x + r < W) { acc += v[(size_t)y * W + x + r]; ++n; }
            if (x - r - 1 >= 0) { acc -= v[(size_t)y * W + x - r - 1]; --n; }
            if (x >= 0 && x < W) t[(size_t)y * W + x] = n ? acc / n : 0;
        }
    }
    for (int x = 0; x < W; ++x) {
        double acc = 0; int n = 0;
        for (int y = -r; y < H + r; ++y) {
            if (y + r < H) { acc += t[(size_t)(y + r) * W + x]; ++n; }
            if (y - r - 1 >= 0) { acc -= t[(size_t)(y - r - 1) * W + x]; --n; }
            if (y >= 0 && y < H) v[(size_t)y * W + x] = n ? acc / n : 0;
        }
    }
}

enum class Scene { Mars, Saturn };

static std::vector<double> Truth(Scene s) {
    std::vector<double> v((size_t)W * H, 0.0);
    const double cx = W / 2.0, cy = H / 2.0;
    MarsView mv; mv.cmDeg = 295.1f; mv.latDeg = 20.4f; mv.polePADeg = 10.6f;   // 2027-02-19 09:00 UT
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const double dx = x - cx, dy = y - cy;
            if (s == Scene::Saturn) {
                if (dx * dx + dy * dy <= 45.0 * 45.0) v[(size_t)y * W + x] = 150;
                continue;
            }
            const double ux = dx / kMarsR, uy = dy / kMarsR, r2 = ux * ux + uy * uy;
            if (r2 > 1.0) continue;
            const double z = std::sqrt(1.0 - r2);
            float r = 1.0f, g = 1.0f, b = 1.0f;
            MarsSurface((float)ux, (float)uy, (float)z, mv, r, g, b);
            // The luminance of a red disc, its markings and the cap's whitening.
            const double lum = 0.6 * r + 0.3 * g + 0.1 * b;
            v[(size_t)y * W + x] = 150.0 * (0.55 + 0.45 * z) * std::min(1.0, lum);
        }
    return v;
}

static std::vector<uint8_t> Frame(const std::vector<double>& truth, int blur, std::mt19937& rng) {
    std::vector<double> v = truth;
    BoxBlur(v, blur);
    std::uniform_int_distribution<int> seeBlur(0, 2), shift(-1, 1);
    BoxBlur(v, seeBlur(rng));
    const int sx = shift(rng), sy = shift(rng);
    std::normal_distribution<double> noise(0.0, 12.0);
    std::vector<uint8_t> b((size_t)W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const int xx = std::clamp(x - sx, 0, W - 1), yy = std::clamp(y - sy, 0, H - 1);
            const double d = 10.0 + v[(size_t)yy * W + xx] + noise(rng);
            b[(size_t)y * W + x] = (uint8_t)(d < 0 ? 0 : d > 255 ? 255 : d);
        }
    return b;
}

struct Scores { std::vector<double> hfd, edge; int found = 0, fastFound = 0, frames = 0; double worstMiss = 0, worstFast = 0; };

static Scores Measure(const std::vector<double>& truth, int blur, int half, int frames, unsigned seed) {
    std::mt19937 rng(seed);
    EdgeScratch sc;
    Scores out;
    for (int i = 0; i < frames; ++i) {
        const auto f = Frame(truth, blur, rng);
        ++out.frames;
        const TargetFind tf = FindBrightTarget(f.data(), W, H, 8);
        if (tf.found) {
            ++out.found;
            out.worstMiss = std::max(out.worstMiss, std::hypot(tf.x - W / 2.0, tf.y - H / 2.0));
        }
        float fx = 0, fy = 0;
        if (FastCentroidIn(f.data(), W, H, 8, 2, 0, 0, W, H, fx, fy)) {
            ++out.fastFound;
            out.worstFast = std::max(out.worstFast, std::hypot(fx - W / 2.0, fy - H / 2.0));
        }
        const FocusMeasure fm = MeasurePlanetFocus(f.data(), W, H, 8, tf);
        if (fm.valid) out.hfd.push_back(fm.score);
        const EdgeFocus e = MeasureEdgeFocus(f.data(), W, H, 8, W / 2.0f, H / 2.0f, half, 10.0f, sc);
        if (e.valid) out.edge.push_back(e.score);
    }
    return out;
}

static double Median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}
static double Sd(const std::vector<double>& v) {
    if (v.size() < 2) return 0.0;
    double m = 0; for (double x : v) m += x; m /= v.size();
    double s = 0; for (double x : v) s += (x - m) * (x - m);
    return std::sqrt(s / (v.size() - 1));
}
static double Separation(const std::vector<double>& a, const std::vector<double>& b) {
    if (a.empty() || b.empty()) return 0.0;
    const double sd = std::sqrt(0.5 * (Sd(a) * Sd(a) + Sd(b) * Sd(b)));
    if (sd <= 0) return 1e9;
    return std::fabs(Median(a) - Median(b)) / sd;
}

int main() {
    std::printf("Focus, finding and following a 14\" Mars (phase 232.2)\n");
    const int N = 16;
    const auto mars = Truth(Scene::Mars), saturn = Truth(Scene::Saturn);

    // 5. The window, as the app sizes it from the disc's HFD in focus.
    int half = 0;
    {
        std::mt19937 rng(1);
        const auto f = Frame(mars, 0, rng);
        const TargetFind tf = FindBrightTarget(f.data(), W, H, 8);
        const FocusMeasure fm = MeasurePlanetFocus(f.data(), W, H, 8, tf);
        half = raduk::app::AutofocusFeed::EdgeRegionHalf(false, fm.hfdPx);
        std::printf("\n5. The fine pass's window: HFD %.1f px in focus, %d px each side\n", fm.hfdPx, half);
        CHECK(fm.valid && half >= 60 && half <= 80, "window %d px (HFD %.1f)", half, fm.hfdPx);
        CHECK(half > kMarsR + 8 && W / 2 - half > 0 && H / 2 - half > 0, "the window %d does not hold the disc or leaves the frame", half);
    }

    std::printf("\n1. Near focus: blur 0 against 3 px\n");
    {
        const Scores a = Measure(mars, 0, half, N, 11), b = Measure(mars, 3, half, N, 12);
        const double sh = Separation(a.hfd, b.hfd), se = Separation(a.edge, b.edge);
        const Scores sa = Measure(saturn, 0, 80, N, 11), sb = Measure(saturn, 3, 80, N, 12);
        std::printf("   Mars    HFD apart by %5.1f scatters, edge by %5.1f\n", sh, se);
        std::printf("   Saturn  HFD apart by %5.1f scatters, edge by %5.1f   (for the record, 90 px)\n",
                    Separation(sa.hfd, sb.hfd), Separation(sa.edge, sb.edge));
        CHECK(se >= 1.5, "Mars: edge separation %.1f under Jupiter's bar of 1.5", se);
        CHECK(se > sh, "Mars: the edge metric %.1f did not beat HFD %.1f near focus", se, sh);
    }

    std::printf("\n2. The edge score falls with blur\n");
    {
        double prev = 1e9;
        for (int blur : { 0, 2, 4, 8 }) {
            const Scores s = Measure(mars, blur, half, N, 100 + blur);
            const double m = Median(s.edge);
            std::printf("   blur %d px: edge median %.4f\n", blur, m);
            CHECK(m < prev, "blur %d: edge %.4f not below %.4f", blur, m, prev);
            prev = m;
        }
    }

    std::printf("\n3. Far out: blur 16 against 24 px\n");
    {
        const Scores a = Measure(mars, 16, half, N, 31), b = Measure(mars, 24, half, N, 32);
        const double sh = Separation(a.hfd, b.hfd), se = Separation(a.edge, b.edge);
        std::printf("   HFD apart by %.1f scatters, edge by %.1f\n", sh, se);
        CHECK(sh > 5.0, "far out on Mars, HFD separated only %.1f", sh);
    }

    std::printf("\n4. Found in every frame, focus to 24 px of blur\n");
    for (int blur : { 0, 8, 16, 24 }) {
        const Scores s = Measure(mars, blur, half, N, 200 + blur);
        std::printf("   blur %2d px: finder %d/%d (worst %.2f px off), fast centroid %d/%d (worst %.2f px off)\n",
                    blur, s.found, s.frames, s.worstMiss, s.fastFound, s.frames, s.worstFast);
        CHECK(s.found == s.frames && s.fastFound == s.frames, "blur %d: found %d and %d of %d", blur, s.found, s.fastFound, s.frames);
        CHECK(s.worstMiss < 4.0 && s.worstFast < 4.0, "blur %d: a centre %.2f / %.2f px off", blur, s.worstMiss, s.worstFast);
    }

    std::printf("\n6. Following it in 480 x 360, 250 fps, moves landing 3 frames late\n");
    {
        // A window on the sensor; the disc's centre in sensor pixels.
        struct Sim {
            int w = 480, h = 360, sensorW = 3840, sensorH = 2160, latency = 3;
            double tx = 1920, ty = 1080;
            int shownX = 1680, shownY = 900, pendX = 0, pendY = 0, pendIn = -1;
            void Command(int x, int y) { pendX = x; pendY = y; pendIn = latency; }
            void Step(double dx, double dy) {
                tx += dx; ty += dy;
                if (pendIn >= 0 && pendIn-- == 0) { shownX = pendX; shownY = pendY; }
            }
            double Cx() const { return tx - shownX; }
            double Cy() const { return ty - shownY; }
            // The room left between the limb and the nearest edge, px.
            double Room() const { return std::min(std::min(Cx(), w - Cx()), std::min(Cy(), h - Cy())) - kMarsR; }
        };
        const double pxPerArcsec = 1.0 / 0.203, fps = 250.0;
        auto run = [&](const char* what, auto motion, int frames, double& worstRoom, int& backAt) {
            Sim s;
            RoiFollower f;
            f.Arm(s.shownX, s.shownY, s.w, s.h, s.sensorW, s.sensorH);
            worstRoom = 1e9; backAt = -1;
            for (int i = 0; i < frames; ++i) {
                const auto d = motion(i);
                s.Step(d.first, d.second);
                worstRoom = std::min(worstRoom, s.Room());
                if (backAt < 0 && i > 5 && std::hypot(s.Cx() - s.w / 2.0, s.Cy() - s.h / 2.0) < 40.0) backAt = i;
                const auto m = f.Update((float)s.Cx(), (float)s.Cy(), true);
                if (m.move) s.Command(m.x, m.y);
            }
            std::printf("   %s: at worst %.0f px (%.1f\") between the limb and the edge, %d moves\n",
                        what, worstRoom, worstRoom / pxPerArcsec, f.Moves());
        };
        double room = 0; int back = 0;
        // The coast: 27" at 23"/s, up (the altitude axis), then still.
        const double coastPx = 27.0 * pxPerArcsec, ratePx = 23.0 * pxPerArcsec / fps;
        run("the 27\" coast at 23\"/s", [&](int i) {
                const double done = i * ratePx;
                return std::make_pair(0.0, done < coastPx ? -ratePx : 0.0); }, 750, room, back);
        CHECK(room > 0, "the coast put the limb %.0f px past the edge", -room);
        // A let-go of 25" between two frames, then still for 2 s.
        run("a 25\" let-go in one frame", [&](int i) {
                return std::make_pair(0.0, i == 5 ? 25.0 * pxPerArcsec : 0.0); }, 500, room, back);
        CHECK(room > 0, "the let-go put the limb %.0f px past the edge", -room);
        std::printf("   and the window was back round the disc %d frames (%.2f s) after it\n", back - 5, (back - 5) / fps);
        CHECK(back > 0 && (back - 5) / fps < 1.0, "the window took %d frames to come back", back - 5);
    }

    std::printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
