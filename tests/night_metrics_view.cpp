// ============================================================
//  Phase 235.0 (backlog 1.20): TOOLS > NIGHT METRICS...
//  (app/NightMetricsView.h)
//
//    1. Before a read: a prompt and REFRESH. While reading: REFRESH is off
//       and a second press does nothing.
//    2. A failed read says why, in the window, and REFRESH comes back.
//    3. A read that cannot start (the app closing) is an error, not a
//       window stuck on "reading".
//    4. A good read: a block a night, newest first; each loss and how it
//       came back; a loss never recovered is a warning; a night with no
//       loss says so; autofocus runs, gain and repeatability.
//    5. Temperatures in the chosen unit.
//    6. No hardware night: says so. More nights than the window shows:
//       points to the REPORT.
//    7. The job outlives the panel safely (it holds its state by value).
// ============================================================

#include "app/NightMetricsView.h"

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace nm = raduk::core::nightmetrics;
using raduk::app::NightMetricsPanel;
using raduk::app::NightMetricsState;
using raduk::app::ViewLine;
using raduk::core::TempUnit;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static const ViewLine* Find(const raduk::app::LinesView& v, const std::string& needle) {
    for (const auto& l : v.lines) if (l.text.find(needle) != std::string::npos) return &l;
    return nullptr;
}

static const int64_t kS1 = 1798426800000LL, kS2 = kS1 + 86400000LL;

static nm::Inputs Sample() {
    nm::Inputs in;
    in.hardware = {kS1, kS2};
    in.sessionEnd[kS1] = kS1 + 4000000;
    in.sessionEnd[kS2] = kS2 + 3600000;
    int64_t id = 0;
    auto ev = [&](int64_t s, int sec, const char* k) { in.locks.push_back({s, s + sec * 1000LL, ++id, k, "Jupiter"}); };
    ev(kS1, 0, "locked"); ev(kS1, 600, "lost"); ev(kS1, 604, "reacquired");
    ev(kS1, 1800, "lost"); ev(kS1, 1810, "off"); ev(kS1, 2338, "locked");
    ev(kS1, 3000, "abandoned");                       // never recovered
    ev(kS2, 0, "locked");                             // held to the end, no loss
    for (int i = 1; i <= 10; ++i) in.track.push_back({kS1, kS1 + (100 + i) * 1000LL, (double)i});
    auto af = [&](int sec, const char* kind, int best, double t, double gain) {
        nm::AfRow f; f.session = kS1; f.t = kS1 + sec * 1000LL; f.target = "Jupiter"; f.kind = kind;
        f.success = true; f.best = best; f.tempC = t; f.gain = gain; in.af.push_back(f);
    };
    af(1000, "sweep", 10000, 10.0, 5.0);
    af(1600, "refine", 10012, 10.5, 3.0);
    af(2000, "keep", 10012, 10.4, 0.5);
    in.recordings.push_back({kS1, kS1 + 700000, 60.0, "Jupiter"});
    return in;
}

static NightMetricsState Ready(const nm::Inputs& in) {
    NightMetricsState s;
    s.step = NightMetricsState::Step::Ready;
    s.report = nm::Compute(in);
    s.readAt = "21:04";
    return s;
}

static void TestStates() {
    printf("\n1-3. Idle, reading, failed\n");
    std::vector<std::function<void()>> jobs;
    NightMetricsPanel::Io io;
    bool readOk = true;
    io.read = [&](nm::Inputs& in, std::string& why) { if (!readOk) { why = "no such file"; return false; } in = Sample(); return true; };
    io.spawn = [&](std::function<void()> f) { jobs.push_back(std::move(f)); return true; };
    io.clock = [] { return std::string("21:04"); };
    NightMetricsPanel p(io);

    auto v = p.View(TempUnit::C);
    Check(v.headline == "Night metrics" && Find(v, "Press REFRESH"), "idle: a prompt");
    Check(v.Button("REFRESH") && v.Button("REFRESH")->enabled, "idle: REFRESH on");

    Check(p.Press("REFRESH"), "REFRESH starts a read");
    v = p.View(TempUnit::C);
    Check(!v.Button("REFRESH")->enabled && v.Button("REFRESH")->label == "READING...", "reading: REFRESH off");
    Check(!p.Press("REFRESH") && jobs.size() == 1, "a second press does nothing");
    Check(!p.Press("SOMETHING"), "an unknown button does nothing");
    jobs[0]();
    Check(p.State().step == NightMetricsState::Step::Ready, "the job finishes the read");

    readOk = false;
    Check(p.Press("REFRESH"), "REFRESH again");
    jobs.back()();
    v = p.View(TempUnit::C);
    Check(p.State().step == NightMetricsState::Step::Error && Find(v, "no such file"), "a failed read says why");
    Check(v.Button("REFRESH")->enabled, "and REFRESH comes back");

    NightMetricsPanel::Io closing = io;
    closing.spawn = [](std::function<void()>) { return false; };
    NightMetricsPanel pc(closing);
    pc.Press("REFRESH");
    Check(pc.State().step == NightMetricsState::Step::Error && pc.State().error.find("closing") != std::string::npos,
          "a read that cannot start is an error");
}

static void TestReady() {
    printf("\n4-5. A good read\n");
    const auto v = raduk::app::BuildNightMetricsView(Ready(Sample()), TempUnit::C);
    Check(v.headline == "Night metrics: 2 nights (read 21:04)", "the headline counts the nights", v.headline);
    size_t h1 = 0, h2 = 0;
    for (size_t i = 0; i < v.lines.size(); ++i) {
        if (v.lines[i].heading && v.lines[i].text.rfind("2026-12-28", 0) == 0) h2 = i;
        if (v.lines[i].heading && v.lines[i].text.rfind("2026-12-27 (Jupiter)", 0) == 0) h1 = i;
    }
    Check(h2 > 0 && h1 > h2, "a block a night, newest first");
    const ViewLine* loss = Find(v, "lock losses, ");
    Check(loss && loss->text.find("3 lock losses") == 0, "three losses", loss ? loss->text : "");
    Check(loss && loss->text.find("1 back by itself (4s median)") != std::string::npos, "back by itself, with the time");
    Check(loss && loss->text.find("1 locked again (8m 58s median") != std::string::npos, "locked again, with the time",
          loss ? loss->text : "");
    Check(loss && loss->text.find("1 not recovered") != std::string::npos && loss->tone == ViewLine::Tone::Warn,
          "one not recovered: a warning");
    Check(loss && loss->text.find("1 where guiding gave up") != std::string::npos, "the abandoned one named");
    const ViewLine* none = Find(v, "No lock losses.");
    Check(none && none->tone == ViewLine::Tone::Good, "a night with no loss says so");
    Check(Find(v, "still holding when the session ended") != nullptr, "a hold to the session's end says so");
    Check(Find(v, "Locked error 5.50\" median, 9.00\" at 90%") != nullptr, "the locked error");
    const ViewLine* af = Find(v, "Autofocus: 3 runs (2 searches, 1 keeper look), 3 succeeded; gain +3.0 points median, 3 of 3 sharper");
    Check(af != nullptr, "autofocus runs and gain");
    const ViewLine* rep = Find(v, "Focus repeatability: 1 close pair 12 steps apart (median); spread on Jupiter 8 steps over 2 searches, 10.0 to 10.5");
    Check(rep != nullptr && rep->text.find("\xC2\xB0" "C") != std::string::npos, "repeatability in Celsius", rep ? rep->text : "");
    Check(Find(v, "Recordings: 1, 1m 00s") != nullptr, "recordings");

    const auto vf = raduk::app::BuildNightMetricsView(Ready(Sample()), TempUnit::F);
    Check(Find(vf, "50.0 to 50.9\xC2\xB0" "F") != nullptr, "repeatability's temperatures in Fahrenheit");
}

static void TestEmptyAndMany() {
    printf("\n6. No night, and many\n");
    const auto v = raduk::app::BuildNightMetricsView(Ready(nm::Inputs{}), TempUnit::C);
    Check(Find(v, "No night on the real rig recorded yet") != nullptr, "no hardware night: says so");

    nm::Inputs in;
    for (int d = 0; d < 20; ++d) {
        const int64_t s = kS1 + d * 86400000LL;
        in.hardware.insert(s);
        in.sessionEnd[s] = s + 600000;
        in.locks.push_back({s, s, d + 1, "locked", ""});
    }
    const auto vm = raduk::app::BuildNightMetricsView(Ready(in), TempUnit::C);
    int heads = 0;
    for (const auto& l : vm.lines) if (l.heading) ++heads;
    Check(heads == raduk::app::kNightsShown, "the window shows 14 nights", std::to_string(heads));
    Check(Find(vm, "6 older nights are in every REPORT's night_metrics.md.") != nullptr, "the rest point to the REPORT");
}

static void TestOutlives() {
    printf("\n7. The job outlives the panel\n");
    std::function<void()> job;
    {
        NightMetricsPanel::Io io;
        io.read = [](nm::Inputs& in, std::string&) { in = Sample(); return true; };
        io.spawn = [&](std::function<void()> f) { job = std::move(f); return true; };
        NightMetricsPanel p(io);
        p.Press("REFRESH");
    }
    job();   // the panel is gone; the job must not touch it
    Check(true, "the job runs after the panel is gone");
}

int main() {
    printf("=== TOOLS > NIGHT METRICS (phase 235.0, backlog 1.20) ===\n");
    TestStates();
    TestReady();
    TestEmptyAndMany();
    TestOutlives();
    printf("\n%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
