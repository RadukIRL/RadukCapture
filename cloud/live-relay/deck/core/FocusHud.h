#pragma once
// ============================================================
//  FocusHud.h -- the Focus and temperature window, in four lines on the
//  main view (phase 174.7)
//
//  The owner, 2026-12-14: "Lets add the new Temp window details to the UI
//  HUD. There is room in the upper left." The window (Shift+T) keeps the
//  whole night; this is what is worth a glance while capturing:
//
//    FOCUS 168893   trend -2.2°F/h
//    AF 42 min ago   best 168880   R² 0.98   trusted
//    since AF -1.8°F, about +120 steps
//    Focuser 48°F   Air 44.6°F   Tube-air +3.6°F
//
//  Temperatures in the one unit chosen in Settings, Fahrenheit by default
//  (2026-12-15; until then each showed both units).
//
//  A poor or failed run says so and why, in the warning colour, because
//  that run taught the temperature model nothing. "since AF" uses the
//  window's own baseline (the last run this session), else the newest
//  run on record for this rig and train when it is under 12 hours old,
//  so a restart does not lose it. Each line has a short form for a
//  narrow window. Pure: built from copies, tested by tests/focus_hud.cpp.
//
//  Phase 174.8 adds the window's FOCUS line under the four lines: the
//  focuser's position through the night with the AF and K marks.
//
//  Phase 174.10 moves all of it into one panel in the lower right with the
//  old CAM/FOC chart (BuildPanel, PanelLines, below); the four lines stay
//  built here because the panel takes its AF and since-AF lines from them.
//
//  Phase 189.1 adds one line under them: the mirror against the air and
//  when it will be ready (core/ThermalFeed.h, from the same history).
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <string>
#include <vector>

#include "AfRun.h"
#include "FocusEnv.h"
#include "TempText.h"
#include "ThermalFeed.h"

namespace raduk::core::focushud {

enum class Tone { Text, Accent, Warn, Dim };

// Which of the four lines it is (174.10: the lower-right panel takes the AF
// and since-AF lines and puts the rest in its lanes' keys).
// 189.1 adds Thermal: the mirror's estimate and when it will be ready, last
// in the panel's lines (core/ThermalFeed.h).
enum class Kind { Focus, Af, SinceAf, Temps, Tube, Thermal };

struct Line {
    std::wstring text;      // the full line
    std::wstring shortText; // for a narrow window
    Tone tone = Tone::Text;
    Kind kind = Kind::Focus;
};

// Phase 174.8: the window's FOCUS lane, small. The owner, 2026-12-14:
// "The UI update to include a focus graph line we have in the panel is
// important." The same line from the same history: the focuser's position
// on a time axis of what has been collected (at least 15 minutes), its
// range never narrower than 200 steps, and each autofocus run (AF) and
// keeper move (K) marked where it happened. Points are 0..1 on both axes,
// y up; a NaN y is a gap, drawn as one.
enum class MarkTone { AfGood, AfPoor, Keep };
struct GraphMark {
    float x = 0.0f;
    MarkTone tone = MarkTone::AfGood;
};
struct Graph {
    std::vector<float> x, y;
    std::vector<GraphMark> marks;
    double lo = NAN, hi = NAN;        // steps, bottom and top of the lane
    int64_t spanMs = 0;               // the time axis
    bool Valid() const {
        size_t finite = 0;
        for (float v : y) if (std::isfinite(v)) ++finite;
        return finite >= 2 && std::isfinite(lo) && std::isfinite(hi) && hi > lo;
    }
};

// ── Phase 174.10: one readout in the lower right ───────────────────────
//
// The owner, 2026-12-15: "combine these two UI elements into one readout in
// the lower right. Use the design from the lower right with the different
// colors for the different lines. Use the graphing. Bring in all of the
// telemetry that was added in." And: the whole lower-right corner is his to
// give it.
//
// So the four focus lines (top left) and the small CAM/FOC chart (lower
// right) are one panel, drawn the chart's way: a framed plot over a label
// row, the range dim at the left and each line's key in that line's own
// colour at the right, now with its reading beside it. Three plots on one
// time axis, the window's own lanes from the window's own history:
//
//   FOCUS  the focuser's position (AF and K marked) and the live sharpness
//          on its own scale, dotted;
//   TEMP   the focuser, the air, the camera sensor, the dew point (dashed),
//          and any plugged-in temperature (dotted), in the Settings unit,
//          never narrower than 2 degrees C;
//   AIR    humidity, and cloud (dashed), 0-100 %.
//
// Above them, the last run (AF), "since AF", and the focuser's trend with
// tube minus air (amber with DEW RISK when the weather says so). Nothing is
// said twice: the position and the temperatures are in the keys.
//
// A series with no reading at all is left out, a lane with nothing to draw
// is left out, and the colours are the day colours (the panel puts them
// through night vision). Points are 0..1, y up, NaN a gap.
enum class Stroke { Solid, Dash, Dot };

struct Series {
    std::wstring key;          // "FOC"
    std::wstring now;          // "65°F", "--" when there is no reading now
    uint32_t rgb = 0xFFFFFF;   // day colour, 0xRRGGBB
    Stroke stroke = Stroke::Solid;
    float width = 1.5f;
    std::vector<float> y;      // one per Panel::x
    // 2026-12-27 (the owner: "the more stability in the data the more
    // stable our focus"): how it has moved over the last half hour, per
    // hour. "steady" while it moves less than what shifts focus; the rate
    // ("-2.1°F/h") when it moves more (changing true); empty while there is
    // too little of it to say.
    std::wstring rate;
    bool changing = false;
    size_t Finite() const {
        size_t n = 0;
        for (float v : y) if (std::isfinite(v)) ++n;
        return n;
    }
};

struct Lane {
    std::wstring name;         // "FOCUS", "TEMP", "AIR": what the lane is
    std::wstring range;        // the left label: "62-72°F"
    std::vector<Series> series;   // key order; the first is drawn on top
    bool Valid() const {
        for (const auto& s : series) if (s.Finite() >= 2) return true;
        return false;
    }
};

// Day colours, one per line. Distinct hues by day; at night the panel's
// night vision leaves luminance and the strokes to tell them apart.
namespace colour {
constexpr uint32_t Focus = 0x8FB8E8;   // steel blue: the signal
constexpr uint32_t Sharp = 0xC08CFF;   // violet, dotted
constexpr uint32_t Foc   = 0xFFAB00;   // amber, as the old chart's FOC
constexpr uint32_t Air   = 0xF0F0F0;   // near white
constexpr uint32_t Cam   = 0x4DFF6E;   // green, as the old chart's CAM
constexpr uint32_t Dew   = 0x5AA0FF;   // blue, dashed
constexpr uint32_t Aux   = 0xFF7AC8;   // pink, dotted
constexpr uint32_t Aux2  = 0xE8D44D;   // 2026-12-23: yellow, dotted (two aux sources at once)
constexpr uint32_t Aux3  = 0xFF8A3D;   // 2026-12-23: orange, dotted (a third)
constexpr uint32_t Hum   = 0x40D0D0;   // cyan
constexpr uint32_t Cloud = 0xB0B0B0;   // grey, dashed
constexpr uint32_t Wind  = 0x7FE0B0;   // 2026-12-27: mint
constexpr uint32_t Press = 0xC8A06E;   // 2026-12-27: tan, dashed
constexpr uint32_t Alt   = 0xF2E6A0;   // 2026-12-27: pale gold, dashed: where the tube points
}  // namespace colour

// ── 2026-12-27: what is moving, beside each reading ───────────────────
// The owner: "The idea is to show how these different items all impact
// focus and the focus needing to change ... the more stability in the data
// the more stable our focus." Each cause of a focus change gets its rate
// over the last half hour, a least-squares slope over the kept points, and
// a word: "steady" below the rate that moves focus, the rate above it.
namespace drift {
constexpr int64_t kWindowMs = 30 * 60000;   // the last half hour
constexpr int64_t kMinSpanMs = 10 * 60000;  // at least ten minutes of it
constexpr size_t  kMinPts = 4;
// Per hour, at or above which a factor counts as changing.
constexpr double kTempC   = 1.0;    // a degree C an hour (1.8 F): about what moves an SCT's focus
constexpr double kHumPct  = 5.0;
constexpr double kCloud   = 20.0;
constexpr double kWindMs  = 2.0;    // about 4.5 mph an hour
constexpr double kPressHpa = 1.0;
constexpr double kAltDeg  = 10.0;   // the tube tilting: the mirror's load shifts

// Slope per hour of field over the last half hour; NaN when too little.
template <class Get>
inline double PerHour(const std::deque<focusenv::Sample>& pts, Get get) {
    if (pts.size() < kMinPts) return NAN;
    const int64_t tEnd = pts.back().unixMs;
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    int64_t tFirst = tEnd;
    for (auto it = pts.rbegin(); it != pts.rend() && tEnd - it->unixMs <= kWindowMs; ++it) {
        const double v = get(*it);
        if (!std::isfinite(v)) continue;
        const double x = (double)(it->unixMs - tEnd) / 3600000.0;
        n += 1; sx += x; sy += v; sxx += x * x; sxy += x * v;
        tFirst = it->unixMs;
    }
    if (n < (double)kMinPts || tEnd - tFirst < kMinSpanMs) return NAN;
    const double den = n * sxx - sx * sx;
    if (den <= 0) return NAN;
    return (n * sxy - sx * sy) / den;
}

// The word or the rate for one series.
inline void Mark(Series& s, double perHour, double threshold, const std::wstring& rateText) {
    if (!std::isfinite(perHour)) return;
    s.changing = std::fabs(perHour) >= threshold;
    s.rate = s.changing ? rateText : std::wstring(L"steady");
}
inline std::wstring Signed(double v, const wchar_t* unit, int decimals = 0) {
    wchar_t b[48];
    double r = std::round(v * std::pow(10.0, decimals)) / std::pow(10.0, decimals);
    if (r == 0.0) r = 0.0;
    std::swprintf(b, 48, L"%+.*f%ls/h", decimals, r, unit);
    return b;
}
}  // namespace drift

struct Panel {
    std::vector<Line> lines;   // above the lanes
    std::vector<float> x;      // the shared time axis, 0..1
    Lane focus, temp, air;
    std::vector<GraphMark> marks;
    int64_t spanMs = 0;
    int64_t t0Ms = 0, t1Ms = 0;   // 207.0: the axis's ends, Unix ms, for its clock
    bool Any() const { return focus.Valid() || temp.Valid() || air.Valid() || !lines.empty(); }
};

struct Readout {
    std::vector<Line> lines;   // empty: nothing to show yet
    Graph graph;               // 174.8: !Valid() until two points of focus
    Panel panel;               // 174.10: the lower-right readout
    thermalfeed::Now thermal;  // 189.1: the mirror against the air
};

// Phase 189.1: the mirror line, after tube minus air, which it builds on.
inline bool ThermalLine(const thermalfeed::Now& n, Line& out) {
    const thermalfeed::Text t = thermalfeed::Describe(n);
    if (t.text.empty()) return false;
    out.kind = Kind::Thermal;
    out.text = t.text;
    out.shortText = t.shortText;
    out.tone = t.tone == thermalfeed::Text::Tone::Warn ? Tone::Warn
             : t.tone == thermalfeed::Text::Tone::Dim  ? Tone::Dim : Tone::Text;
    return true;
}

// At most maxPts points, picked as the window's lane picks them (every
// stride-th point, so a gap stays a gap).
inline Graph BuildGraph(const focusenv::History& hist, size_t maxPts = 200) {
    Graph g;
    const auto& pts = hist.Points();
    if (pts.size() < 2 || maxPts < 2) return g;
    const int64_t t0 = pts.front().unixMs;
    const int64_t t1 = (std::max)(pts.back().unixMs, t0 + (int64_t)15 * 60000);
    std::vector<double> v;
    for (const auto& p : pts) v.push_back(p.focPos);
    for (const auto& m : hist.Markers()) { v.push_back(m.from); v.push_back(m.to); }
    const focusenv::Range r = focusenv::RangeOf(v, 200.0);
    if (!r.Valid()) return g;
    g.lo = r.lo; g.hi = r.hi; g.spanMs = t1 - t0;
    const size_t stride = (std::max)((size_t)1, (pts.size() + maxPts - 1) / maxPts);
    auto X = [&](int64_t t) { return (float)((double)(t - t0) / (double)(t1 - t0)); };
    for (size_t i = 0; i < pts.size(); i += stride) {
        g.x.push_back(X(pts[i].unixMs));
        g.y.push_back(std::isfinite(pts[i].focPos) ? (float)((pts[i].focPos - r.lo) / (r.hi - r.lo)) : NAN);
    }
    // The newest point always, so the line ends at now.
    if ((pts.size() - 1) % stride) {
        g.x.push_back(X(pts.back().unixMs));
        g.y.push_back(std::isfinite(pts.back().focPos) ? (float)((pts.back().focPos - r.lo) / (r.hi - r.lo)) : NAN);
    }
    for (const auto& m : hist.Markers()) {
        if (m.unixMs < t0 || m.unixMs > t1) continue;
        GraphMark gm;
        gm.x = X(m.unixMs);
        gm.tone = m.kind == focusenv::MarkKind::Keep ? MarkTone::Keep
                : m.ok ? MarkTone::AfGood : MarkTone::AfPoor;
        g.marks.push_back(gm);
    }
    return g;
}

// "last 2.4 h", "last 25 min" for the axis.
inline std::wstring SpanText(int64_t spanMs) {
    wchar_t b[40];
    const int64_t s = spanMs / 1000;
    if (s < 90 * 60) std::swprintf(b, 40, L"last %lld min", (long long)((s + 30) / 60));
    else std::swprintf(b, 40, L"last %.1f h", s / 3600.0);
    return b;
}

// ── Phase 207.0: a clock under the lanes ──────────────────────────────
//
// The owner, 2026-12-19: "The focus and temp telemetry should have a clear
// time clock as well." "last 15 min" said how much, not when. So the lanes
// share an axis with clock times on it ("21:40  21:45  21:50"), a faint line
// through every lane at each, and the right end marked now. The step is the
// smallest of 1, 2, 5, 10, 15, 20, 30 minutes, 1, 2, 3, 4, 6 hours that
// keeps the labels to maxTicks; the times are local (offsetMin east of UTC,
// the caller's), on whole multiples of the step.
struct Tick {
    float x = 0.0f;            // 0..1 along the axis
    std::wstring label;        // "21:45"
};

inline std::vector<Tick> TimeTicks(int64_t t0Ms, int64_t t1Ms, int offsetMin, int maxTicks) {
    std::vector<Tick> out;
    if (t1Ms <= t0Ms || maxTicks < 1) return out;
    static const int kStepMin[] = { 1, 2, 5, 10, 15, 20, 30, 60, 120, 180, 240, 360 };
    const double spanMin = (double)(t1Ms - t0Ms) / 60000.0;
    int step = kStepMin[sizeof(kStepMin) / sizeof(kStepMin[0]) - 1];
    for (int s : kStepMin)
        if (spanMin / s <= (double)maxTicks) { step = s; break; }
    const int64_t stepMs = (int64_t)step * 60000;
    const int64_t off = (int64_t)offsetMin * 60000;
    // The first whole step at or after t0, in local time.
    int64_t loc = t0Ms + off;
    int64_t first = loc - (((loc % stepMs) + stepMs) % stepMs);
    if (first < loc) first += stepMs;
    for (int64_t t = first; t <= t1Ms + off; t += stepMs) {
        Tick k;
        k.x = (float)((double)(t - off - t0Ms) / (double)(t1Ms - t0Ms));
        const int64_t minOfDay = ((t / 60000) % 1440 + 1440) % 1440;
        wchar_t b[16];
        std::swprintf(b, 16, L"%02d:%02d", (int)(minOfDay / 60), (int)(minOfDay % 60));
        k.label = b;
        out.push_back(std::move(k));
        if ((int)out.size() > maxTicks + 1) break;
    }
    return out;
}

inline std::wstring AgeText(int64_t ageS) {
    wchar_t b[48];
    if (ageS < 0) return L"just now";
    if (ageS < 90) return L"just now";
    if (ageS < 90 * 60) { std::swprintf(b, 48, L"%lld min ago", (long long)((ageS + 30) / 60)); return b; }
    if (ageS < 36 * 3600) { std::swprintf(b, 48, L"%.1f h ago", ageS / 3600.0); return b; }
    std::swprintf(b, 48, L"%lld days ago", (long long)(ageS / 86400));
    return b;
}

// The newest run on record as a "since AF" baseline when this session has
// none: its focuser temperature, if it is under 12 hours old. The window
// and the HUD both use it.
inline double RunBaseC(const afrun::Run* last, int64_t nowUnix) {
    if (last && std::isfinite(last->focC) && nowUnix - last->unixSec < 12 * 3600) return last->focC;
    return NAN;
}

// "62-72°F" for a range in C, in the unit chosen in Settings.
inline std::wstring TempSpan(double loC, double hiC, TempUnit u = CurrentTempUnit()) {
    if (!std::isfinite(loC) || !std::isfinite(hiC)) return L"";
    wchar_t b[48];
    const double lo = TempIn(loC, u), hi = TempIn(hiC, u);
    // A hyphen as the old chart had it, but not between two minus signs.
    std::swprintf(b, 48, std::round(lo) < 0 ? L"%.0f…%.0f%ls" : L"%.0f-%.0f%ls", lo, hi, TempUnitSymbol(u));
    return b;
}

// The three lanes, from the window's history. At most maxPts points across.
inline Panel BuildPanel(const focusenv::History& hist, size_t maxPts = 240) {
    Panel p;
    const auto& pts = hist.Points();
    const bool hasNow = hist.HasNow();
    const focusenv::Sample now = hasNow ? hist.Now() : focusenv::Sample{};
    if (pts.empty() || maxPts < 2) return p;

    const int64_t t0 = pts.front().unixMs;
    const int64_t t1 = (std::max)(pts.back().unixMs, t0 + (int64_t)15 * 60000);
    p.spanMs = t1 - t0;
    p.t0Ms = t0; p.t1Ms = t1;
    const size_t stride = (std::max)((size_t)1, (pts.size() + maxPts - 1) / maxPts);
    std::vector<size_t> idx;
    for (size_t i = 0; i < pts.size(); i += stride) idx.push_back(i);
    if (idx.back() != pts.size() - 1) idx.push_back(pts.size() - 1);   // the line ends at now
    auto X = [&](int64_t t) { return (float)((double)(t - t0) / (double)(t1 - t0)); };
    for (size_t i : idx) p.x.push_back(X(pts[i].unixMs));

    auto norm = [](double v, const focusenv::Range& r) -> float {
        return (std::isfinite(v) && r.Valid()) ? (float)((v - r.lo) / (r.hi - r.lo)) : NAN;
    };
    // One series over the chosen points; left out when it never read.
    auto add = [&](Lane& lane, const wchar_t* key, std::wstring nowText, uint32_t rgb, Stroke st,
                   float width, double focusenv::Sample::*field, const focusenv::Range& r) {
        Series s; s.key = key; s.now = std::move(nowText); s.rgb = rgb; s.stroke = st; s.width = width;
        for (size_t i : idx) s.y.push_back(norm(pts[i].*field, r));
        const bool readNow = hasNow && std::isfinite(now.*field);
        if (s.Finite() == 0 && !readNow) return;
        lane.series.push_back(std::move(s));
    };
    auto nowOf = [&](double focusenv::Sample::*field) { return hasNow ? now.*field : NAN; };
    wchar_t b[64];

    // FOCUS, with the marks' positions in its range, as the window's lane.
    {
        std::vector<double> v;
        for (const auto& q : pts) v.push_back(q.focPos);
        for (const auto& m : hist.Markers()) { v.push_back(m.from); v.push_back(m.to); }
        const focusenv::Range r = focusenv::RangeOf(v, 200.0);
        p.focus.name = L"FOCUS";
        if (r.Valid()) { std::swprintf(b, 64, L"%.0f-%.0f", r.lo, r.hi); p.focus.range = b; }
        const double fp = nowOf(&focusenv::Sample::focPos);
        if (std::isfinite(fp)) std::swprintf(b, 64, L"%.0f", fp); else std::swprintf(b, 64, L"--");
        add(p.focus, L"FOCUS", b, colour::Focus, Stroke::Solid, 2.0f, &focusenv::Sample::focPos, r);
        // The live sharpness on its own scale, as the window draws it.
        std::vector<double> sv;
        for (const auto& q : pts) sv.push_back(q.sharpPct);
        focusenv::Range rs = focusenv::RangeOf(sv, 1.0);
        if (rs.Valid()) rs.lo = (std::max)(0.0, rs.lo);
        const double sp = nowOf(&focusenv::Sample::sharpPct);
        if (std::isfinite(sp)) std::swprintf(b, 64, L"%.0f%%", sp); else std::swprintf(b, 64, L"--");
        add(p.focus, L"SHARP", b, colour::Sharp, Stroke::Dot, 1.4f, &focusenv::Sample::sharpPct, rs);
        // 2026-12-27: where the tube points, 0-90 degrees: as it tilts the
        // mirror's load moves, and so can the focus.
        {
            const double al = nowOf(&focusenv::Sample::altDeg);
            if (std::isfinite(al)) std::swprintf(b, 64, L"%.0f°", al); else std::swprintf(b, 64, L"--");
            add(p.focus, L"ALT", b, colour::Alt, Stroke::Dash, 1.4f, &focusenv::Sample::altDeg, focusenv::Range{0.0, 90.0});
            if (!p.focus.series.empty() && p.focus.series.back().key == L"ALT") {
                const double ph = drift::PerHour(pts, [](const focusenv::Sample& q) { return q.altDeg; });
                drift::Mark(p.focus.series.back(), ph, drift::kAltDeg, drift::Signed(ph, L"°"));
            }
        }
        for (const auto& m : hist.Markers()) {
            if (m.unixMs < t0 || m.unixMs > t1) continue;
            GraphMark gm;
            gm.x = X(m.unixMs);
            gm.tone = m.kind == focusenv::MarkKind::Keep ? MarkTone::Keep
                    : m.ok ? MarkTone::AfGood : MarkTone::AfPoor;
            p.marks.push_back(gm);
        }
    }

    // TEMP: every temperature on one scale, 2 C at least.
    {
        std::vector<double> v;
        for (const auto& q : pts) {
            v.push_back(q.focC); v.push_back(q.airC); v.push_back(q.camC); v.push_back(q.dewC);
            for (int a = 0; a < focusenv::kAux; ++a)
                if (!hist.auxName[a].empty()) v.push_back(q.aux[a]);
        }
        const focusenv::Range r = focusenv::RangeOf(v, 2.0);
        p.temp.name = L"TEMP";
        if (r.Valid()) p.temp.range = TempSpan(r.lo, r.hi);
        add(p.temp, L"FOC", Temp(nowOf(&focusenv::Sample::focC), 0), colour::Foc, Stroke::Solid, 2.0f,
            &focusenv::Sample::focC, r);
        add(p.temp, L"AIR", Temp(nowOf(&focusenv::Sample::airC), 1), colour::Air, Stroke::Solid, 1.6f,
            &focusenv::Sample::airC, r);
        add(p.temp, L"CAM", Temp(nowOf(&focusenv::Sample::camC), 0), colour::Cam, Stroke::Solid, 1.4f,
            &focusenv::Sample::camC, r);
        add(p.temp, L"DEW", Temp(nowOf(&focusenv::Sample::dewC), 0), colour::Dew, Stroke::Dash, 1.6f,
            &focusenv::Sample::dewC, r);
        for (int a = 0; a < focusenv::kAux; ++a) {
            if (hist.auxName[a].empty()) continue;
            static const wchar_t* kDefault[3] = { L"AUX1", L"AUX2", L"AUX3" };
            static const uint32_t kRgb[3] = { colour::Aux, colour::Aux2, colour::Aux3 };
            Series s; s.key = !hist.auxKey[a].empty() ? hist.auxKey[a] : std::wstring(kDefault[a % 3]);
            s.rgb = kRgb[a % 3]; s.stroke = Stroke::Dot; s.width = 1.4f;
            s.now = Temp(hasNow ? now.aux[a] : NAN, 0);
            for (size_t i : idx) s.y.push_back(norm(pts[i].aux[a], r));
            if (s.Finite() || (hasNow && std::isfinite(now.aux[a]))) p.temp.series.push_back(std::move(s));
        }
    }

    // Each temperature's rate: the focuser's, the air's, the camera's, the
    // dew point's and the plugged-in ones.
    for (auto& se : p.temp.series) {
        double ph = NAN;
        if (se.key == L"FOC") ph = drift::PerHour(pts, [](const focusenv::Sample& q) { return q.focC; });
        else if (se.key == L"AIR") ph = drift::PerHour(pts, [](const focusenv::Sample& q) { return q.airC; });
        else if (se.key == L"CAM") ph = drift::PerHour(pts, [](const focusenv::Sample& q) { return q.camC; });
        else if (se.key == L"DEW") ph = drift::PerHour(pts, [](const focusenv::Sample& q) { return q.dewC; });
        else {
            for (int a = 0; a < focusenv::kAux; ++a) {
                if (hist.auxName[a].empty()) continue;
                static const wchar_t* kDefault[3] = { L"AUX1", L"AUX2", L"AUX3" };
                const std::wstring k = !hist.auxKey[a].empty() ? hist.auxKey[a] : std::wstring(kDefault[a % 3]);
                if (k == se.key) { ph = drift::PerHour(pts, [a](const focusenv::Sample& q) { return q.aux[a]; }); break; }
            }
        }
        drift::Mark(se, ph, drift::kTempC, TempRate(ph, 1));
    }

    // AIR: humidity and cloud, 0-100.
    {
        const focusenv::Range r100{0.0, 100.0};
        p.air.name = L"AIR";
        p.air.range = L"0-100%";
        auto pct = [&](double focusenv::Sample::*field) {
            const double v = nowOf(field);
            if (std::isfinite(v)) std::swprintf(b, 64, L"%.0f%%", v); else std::swprintf(b, 64, L"--");
            return std::wstring(b);
        };
        add(p.air, L"RH", pct(&focusenv::Sample::humPct), colour::Hum, Stroke::Solid, 1.6f,
            &focusenv::Sample::humPct, r100);
        add(p.air, L"CLOUD", pct(&focusenv::Sample::cloudPct), colour::Cloud, Stroke::Dash, 1.6f,
            &focusenv::Sample::cloudPct, r100);
        for (auto& se : p.air.series) {
            if (se.key == L"RH") {
                const double ph = drift::PerHour(pts, [](const focusenv::Sample& q) { return q.humPct; });
                drift::Mark(se, ph, drift::kHumPct, drift::Signed(ph, L"%"));
            } else if (se.key == L"CLOUD") {
                const double ph = drift::PerHour(pts, [](const focusenv::Sample& q) { return q.cloudPct; });
                drift::Mark(se, ph, drift::kCloud, drift::Signed(ph, L"%"));
            }
        }
        // 2026-12-27: the weather window's wind and pressure, each on its
        // own scale (so the lane's range no longer applies to every line):
        // wind from 0 to its night's highest (10 mph at least), the gust
        // beside the reading; pressure across its night, 4 hPa at least.
        {
            const size_t before = p.air.series.size();
            std::vector<double> wv;
            for (const auto& q : pts) { wv.push_back(q.windMs); wv.push_back(q.gustMs); }
            double wmax = 4.4704;   // 10 mph
            for (double v : wv) if (std::isfinite(v)) wmax = (std::max)(wmax, v);
            const double wn = nowOf(&focusenv::Sample::windMs), gn = nowOf(&focusenv::Sample::gustMs);
            if (std::isfinite(wn)) {
                if (std::isfinite(gn) && gn > wn + 0.2) std::swprintf(b, 64, L"%.0f mph g%.0f", wn * 2.2369363, gn * 2.2369363);
                else std::swprintf(b, 64, L"%.0f mph", wn * 2.2369363);
            } else std::swprintf(b, 64, L"--");
            add(p.air, L"WIND", b, colour::Wind, Stroke::Solid, 1.6f, &focusenv::Sample::windMs, focusenv::Range{0.0, wmax});
            if (p.air.series.size() > before) {
                const double ph = drift::PerHour(pts, [](const focusenv::Sample& q) { return q.windMs; });
                drift::Mark(p.air.series.back(), ph, drift::kWindMs, drift::Signed(ph * 2.2369363, L" mph"));
            }
            std::vector<double> pv;
            for (const auto& q : pts) pv.push_back(q.pressHpa);
            const focusenv::Range rp = focusenv::RangeOf(pv, 4.0);
            const double pn = nowOf(&focusenv::Sample::pressHpa);
            if (std::isfinite(pn)) std::swprintf(b, 64, L"%.0f hPa", pn); else std::swprintf(b, 64, L"--");
            const size_t before2 = p.air.series.size();
            add(p.air, L"PRESS", b, colour::Press, Stroke::Dash, 1.6f, &focusenv::Sample::pressHpa, rp);
            if (p.air.series.size() > before2) {
                const double ph = drift::PerHour(pts, [](const focusenv::Sample& q) { return q.pressHpa; });
                drift::Mark(p.air.series.back(), ph, drift::kPressHpa, drift::Signed(ph, L" hPa", 1));
            }
            if (p.air.series.size() > before) p.air.range.clear();   // each line on its own scale now
        }
    }
    return p;
}

// The text above the lanes: the AF and since-AF lines as the HUD builds
// them, then the focuser's trend and tube minus air.
// 207.0: tubeElsewhere -- the mirror line already gives the tube against the
// air (thermalfeed's learning, steady and unfitted-ready lines), so this one
// keeps its trend and leaves the same figure out. Before, the panel read
// "Tube-air +4.1°F" over "Mirror: learning, tube +4.2°F".
inline bool ThermalSaysTube(const thermalfeed::Now& n) {
    using S = thermalfeed::State;
    return n.state == S::Learning || n.state == S::Steady || (n.state == S::Ready && !n.v.fitted);
}

inline std::vector<Line> PanelLines(const std::vector<Line>& hud, const focusenv::History& hist,
                                    const std::string& dewRisk, bool tubeElsewhere = false) {
    std::vector<Line> out;
    for (const auto& l : hud)
        if (l.kind == Kind::Af || l.kind == Kind::SinceAf) out.push_back(l);
    if (!hist.HasNow()) return out;
    const focusenv::Sample now = hist.Now();
    const double rate = focusenv::RateCPerHour(hist.Points(), &focusenv::Sample::focC);
    const bool dew = dewRisk == "warning" || dewRisk == "elevated";
    const bool tube = std::isfinite(now.focC) && std::isfinite(now.airC) && !tubeElsewhere;
    if (!std::isfinite(rate) && !tube && !dew) return out;
    Line l; l.kind = Kind::Tube;
    l.tone = dew ? Tone::Warn : Tone::Text;
    std::wstring a, c;
    if (std::isfinite(rate)) a = L"trend " + TempRate(rate);
    if (tube) c = L"Tube-air " + TempDelta(now.focC - now.airC);
    l.text = a;
    if (!c.empty()) l.text += (l.text.empty() ? L"" : L"   ") + c;
    l.shortText = c.empty() ? a : c;
    if (dew) {
        l.text += (l.text.empty() ? L"" : L"   ") + std::wstring(L"DEW RISK");
        l.shortText += (l.shortText.empty() ? L"" : L"   ") + std::wstring(L"DEW");
    }
    out.push_back(l);
    return out;
}

// hist: the window's history (may be empty); fit: the model for the
// target and filter in use, or null; last: the newest run on record for
// this rig and train, or null; nowUnix: seconds; dewRisk as the weather
// gives it.
inline Readout Build(const focusenv::History& hist, const focustemp::Fit* fit,
                     const afrun::Run* last, int64_t nowUnix, const std::string& dewRisk) {
    Readout r;
    wchar_t b[200];
    const bool hasNow = hist.HasNow();
    const focusenv::Sample now = hasNow ? hist.Now() : focusenv::Sample{};

    // 1. Where focus is, and which way the tube is going.
    if (hasNow && std::isfinite(now.focPos)) {
        Line l; l.tone = Tone::Accent; l.kind = Kind::Focus;
        std::swprintf(b, 200, L"FOCUS %.0f", now.focPos);
        l.shortText = b;
        const double rate = focusenv::RateCPerHour(hist.Points(), &focusenv::Sample::focC);
        l.text = b;
        if (std::isfinite(rate)) l.text += L"   trend " + TempRate(rate);
        r.lines.push_back(l);
    }

    // 2. The last autofocus run, and whether to trust it.
    if (last) {
        Line l; l.kind = Kind::Af;
        const std::wstring age = AgeText(nowUnix - last->unixSec);
        const afrun::Fit& f = last->fit;
        const bool good = f.verdict == "good" || f.verdict.empty();
        std::wstring head = L"AF " + age;
        std::wstring body;
        if (last->result != 0) { std::swprintf(b, 200, L"   best %d", last->result); body += b; }
        if (std::isfinite(f.r2)) { std::swprintf(b, 200, L"   R² %.2f", f.r2); body += b; }
        if (last->fit.verdict == "no curve") {
            body += L"   no curve recorded";
            l.tone = Tone::Dim;
        } else if (good) {
            body += L"   trusted";
            l.tone = Tone::Text;
        } else {
            std::wstring v = f.verdict == "failed" ? L"FAILED" : L"POOR";
            std::wstring why(f.why.begin(), f.why.end());
            body += L"   " + v + (why.empty() ? L"" : L": " + why);
            l.tone = Tone::Warn;
            l.shortText = head + L"   " + v;
        }
        l.text = head + body;
        if (l.shortText.empty()) {
            l.shortText = head;
            if (std::isfinite(f.r2)) { std::swprintf(b, 200, L"   R² %.2f", f.r2); l.shortText += b; }
        }
        r.lines.push_back(l);
    }

    // 3. How far the temperature has moved since then, and what the model
    //    puts on it.
    //    The same calculation as the window's header (focusenv::SinceAutofocus).
    if (const focusenv::SinceAf sa = focusenv::SinceAutofocus(hist, fit, RunBaseC(last, nowUnix)); sa.ok) {
        Line l; l.tone = Tone::Accent; l.kind = Kind::SinceAf;
        l.text = L"since AF " + TempDelta(sa.dC);
        l.shortText = l.text;
        if (sa.haveSteps) {
            const std::wstring st = focusenv::StepsText(sa.steps);
            l.text += L", about " + st + (sa.confident ? L"" : L" (model not trusted yet)");
            l.shortText += L", " + st + (sa.confident ? L"" : L"?");
        }
        r.lines.push_back(l);
    }

    // 4. The temperatures that drive it.
    if (hasNow && (std::isfinite(now.focC) || std::isfinite(now.airC))) {
        Line l; l.kind = Kind::Temps;
        l.tone = (dewRisk == "warning" || dewRisk == "elevated") ? Tone::Warn : Tone::Text;
        l.text = L"Focuser " + Temp(now.focC, 0);
        l.shortText = l.text;
        if (std::isfinite(now.airC)) {
            l.text += L"   Air " + Temp(now.airC, 1);
            if (std::isfinite(now.focC)) l.text += L"   Tube-air " + TempDelta(now.focC - now.airC);
            l.shortText += L"   Air " + Temp(now.airC, 0);
        }
        if (l.tone == Tone::Warn) { l.text += L"   DEW RISK"; l.shortText += L"   DEW"; }
        r.lines.push_back(l);
    }
    r.graph = BuildGraph(hist);
    r.panel = BuildPanel(hist);
    r.thermal = thermalfeed::Assess(hist);
    Line thermal;
    const bool haveThermal = ThermalLine(r.thermal, thermal);
    r.panel.lines = PanelLines(r.lines, hist, dewRisk, haveThermal && ThermalSaysTube(r.thermal));
    if (haveThermal) r.panel.lines.push_back(thermal);
    return r;
}

} // namespace raduk::core::focushud
