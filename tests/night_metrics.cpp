// ============================================================
//  Phase 235.0 (backlog 1.20): the night metrics from telemetry.db
//  (core/NightMetrics.h)
//
//    1. Holds: from "locked" to the lock's end; a loss ends one, a
//       reacquire starts the next; a hold open at the session's end closes
//       there, or at the last locked sample when the end was not recorded.
//    2. Losses: "lost" or "abandoned" while held; back by itself
//       (reacquired), locked again later (re-locked, the 2026-12-27 jolt's
//       shape: 8 m 58 s), or not recovered. A loss while centring is apart.
//    3. The locked error: median and 90th percentile; a bad value is left out.
//    4. Autofocus: runs, searches and keeper looks, calibrations left out;
//       the gain from the run's json; close pairs (30 min and 1 C, or
//       15 min with no temperature) and the spread on the most focused
//       target, from searches only.
//    5. Hardware only: an emulator session's rows are left out and counted.
//    6. Nights are evenings: a run at 02:00 MST belongs to the night before.
//    7. Load: SELECTs only; the json's improvement and run_kind; an old
//       keeper line known by its message; a failed table is a note; no
//       session table is an error.
//    8. The Markdown report: one row a night.
// ============================================================

#include "core/NightMetrics.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace nm = raduk::core::nightmetrics;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static bool Near(double a, double b, double tol = 1e-6) { return std::isfinite(a) && std::fabs(a - b) <= tol; }
static std::string D(double v) { char b[48]; std::snprintf(b, sizeof b, "%.4f", v); return b; }

// 2026-12-28 03:00 UTC: the evening of 2026-12-27 in Arizona (20:00 MST).
static const int64_t kS1 = 1798426800000LL;
static const int64_t kS2 = kS1 + 86400000LL;          // the next evening
static const int64_t kS3 = kS2 + 4 * 3600000LL;       // later that night, no end recorded
static const int64_t kEmu = kS1 + 1000;               // an emulator session
static int64_t S(int64_t base, double sec) { return base + (int64_t)std::llround(sec * 1000.0); }

static nm::Inputs Sample() {
    nm::Inputs in;
    in.hardware = {kS1, kS2, kS3};
    in.sessionEnd[kS1] = S(kS1, 4000);
    in.sessionEnd[kS2] = S(kS2, 3600);
    int64_t id = 0;
    auto ev = [&](int64_t s, double sec, const char* kind) { in.locks.push_back({s, S(s, sec), ++id, kind, "Jupiter"}); };
    // Night 1.
    ev(kS1, 0, "searching");
    ev(kS1, 0, "locked");          // same instant: the id keeps the order
    ev(kS1, 600, "lost");          // loss 1
    ev(kS1, 604, "reacquired");    // back by itself in 4 s
    ev(kS1, 1800, "lost");         // loss 2
    ev(kS1, 1810, "off");          // the lock reset
    ev(kS1, 2338, "searching");
    ev(kS1, 2338, "locked");       // locked again 538 s after the loss
    ev(kS1, 3000, "off");          // the owner stopped it
    ev(kS1, 3100, "calibrating");
    ev(kS1, 3110, "lost");         // while acquiring
    ev(kS1, 3200, "locked");
    ev(kS1, 3300, "abandoned");    // loss 3, never recovered
    // Night 2: held to the session's end; then a session with no end recorded.
    ev(kS2, 0, "locked");
    ev(kS3, 0, "locked");
    for (int i = 0; i <= 120; i += 10) in.track.push_back({kS3, S(kS3, i), 2.0});
    // The emulator never counts.
    ev(kEmu, 5, "locked");
    ev(kEmu, 50, "lost");

    for (int i = 1; i <= 10; ++i) in.track.push_back({kS1, S(kS1, 100 + i), (double)i});
    in.track.push_back({kS1, S(kS1, 200), -1.0});     // bad: left out
    in.track.push_back({kEmu, S(kS1, 300), 1.0});     // emulator: left out

    auto af = [&](double sec, const char* target, const char* kind, bool ok, int best, double tempC, double gain) {
        nm::AfRow f;
        f.session = kS1; f.t = S(kS1, sec); f.target = target; f.kind = kind; f.success = ok;
        f.start = best - 50; f.best = best; f.tempC = tempC; f.gain = gain;
        in.af.push_back(f);
    };
    af(1000, "Jupiter", "sweep", true, 10000, 10.0, 5.0);
    af(1600, "Jupiter", "refine", true, 10012, 10.5, 3.0);     // close to the first: 12 steps
    af(2000, "Jupiter", "keep", true, 10012, 10.4, 0.5);       // a keeper look: not repeatability
    af(2500, "Jupiter", "sweep", false, 9000, 10.3, NAN);      // failed
    af(2600, "Jupiter", "calibrate", true, 10500, 10.3, 9.0);  // not counted at all
    af(5000, "Jupiter", "", true, 10040, 9.0, -1.0);           // 57 min later: not a close pair
    af(6000, "Saturn", "sweep", true, 20000, NAN, NAN);
    af(7200, "Saturn", "fine only", true, 20030, NAN, NAN);    // 20 min, no temperature: not close

    in.recordings.push_back({kS1, S(kS1, 700), 60.0, "Jupiter"});
    in.recordings.push_back({kS1, S(kS1, 900), 90.0, "Jupiter"});
    in.recordings.push_back({kEmu, S(kS1, 950), 30.0, "Jupiter"});
    return in;
}

static void TestCompute() {
    printf("\n1-6. The figures on built nights\n");
    const nm::Report r = nm::Compute(Sample());
    Check(r.nights.size() == 2, "two nights", std::to_string(r.nights.size()));
    if (r.nights.size() != 2) return;
    const nm::Night& n2 = r.nights[0];
    const nm::Night& n1 = r.nights[1];
    Check(n1.date == "2026-12-27" && n2.date == "2026-12-28", "newest first, named by the evening", n1.date + " " + n2.date);

    Check(n1.holds == 4, "night 1: four holds", std::to_string(n1.holds));
    Check(Near(n1.heldS, 600 + 1196 + 662 + 100), "night 1: held 2558 s", D(n1.heldS));
    Check(Near(n1.longestS, 1196), "night 1: longest 1196 s", D(n1.longestS));
    Check(Near(n1.medianHoldS, 631), "night 1: median hold 631 s", D(n1.medianHoldS));
    Check(n1.losses == 3 && n1.abandoned == 1, "night 1: three losses, one abandoned",
          std::to_string(n1.losses) + " " + std::to_string(n1.abandoned));
    Check(n1.reacquired == 1 && Near(n1.reacquireMedianS, 4), "night 1: one back by itself in 4 s", D(n1.reacquireMedianS));
    Check(n1.relocked == 1 && Near(n1.relockMedianS, 538) && Near(n1.relockLongestS, 538),
          "night 1: one locked again after 538 s", D(n1.relockMedianS));
    Check(n1.notRecovered == 1, "night 1: the abandoned one not recovered", std::to_string(n1.notRecovered));
    Check(n1.lostAcquiring == 1, "night 1: one loss while calibrating, apart", std::to_string(n1.lostAcquiring));
    Check(Near(n1.LossesPerHour(), 3.0 / (2558.0 / 3600.0)), "night 1: losses per hour held", D(n1.LossesPerHour()));
    Check(n1.ranToEnd == 0, "night 1: no hold ran to the end");

    Check(n1.errSamples == 10 && Near(n1.errMedian, 5.5) && Near(n1.errP90, 9.0),
          "locked error: 10 samples, median 5.5, 90% 9", D(n1.errMedian) + " " + D(n1.errP90));

    Check(n1.afRuns == 7 && n1.afSearches == 6 && n1.afKeeps == 1, "autofocus: 7 runs, 6 searches, 1 keeper look",
          std::to_string(n1.afRuns) + " " + std::to_string(n1.afSearches) + " " + std::to_string(n1.afKeeps));
    Check(n1.afOk == 6, "autofocus: 6 succeeded", std::to_string(n1.afOk));
    Check(n1.gainKnown == 4 && n1.gainBetter == 3 && Near(n1.gainMedian, 1.75), "gain: median +1.75 points, 3 of 4 sharper",
          D(n1.gainMedian));
    Check(n1.pairs == 1 && Near(n1.pairMedianSteps, 12), "close pairs: one, 12 steps apart", std::to_string(n1.pairs));
    Check(n1.spreadTarget == "Jupiter" && n1.spreadRuns == 3, "spread on the most focused target, searches only",
          n1.spreadTarget + " " + std::to_string(n1.spreadRuns));
    Check(Near(n1.spreadSd, 20.5264, 1e-3), "spread: SD of 10000, 10012, 10040", D(n1.spreadSd));
    Check(Near(n1.spreadTempLoC, 9.0) && Near(n1.spreadTempHiC, 10.5), "spread: 9.0 to 10.5 C");

    Check(n1.recordings == 2 && Near(n1.recordedS, 150), "recordings: 2, 150 s", D(n1.recordedS));
    Check(n1.targets.count("Jupiter") == 1, "night 1's targets");

    Check(n2.holds == 2 && n2.ranToEnd == 2, "night 2: two holds, both still holding at the end", std::to_string(n2.ranToEnd));
    Check(Near(n2.heldS, 3600 + 120), "night 2: to the recorded end, and to the last sample", D(n2.heldS));
    Check(n2.losses == 0 && Near(n2.LossesPerHour(), 0.0), "night 2: no losses, 0 an hour");

    Check(r.dropped == 5, "left out: 2 emulator events, 1 bad error, 1 emulator sample, 1 emulator recording",
          std::to_string(r.dropped));
}

static void TestEdges() {
    printf("\nEdges\n");
    nm::Inputs in;
    in.hardware = {kS1};
    // A hold whose session has no end and no sample after it: not guessed.
    in.locks.push_back({kS1, S(kS1, 10), 1, "locked", ""});
    nm::Report r = nm::Compute(in);
    Check(r.nights.empty() && r.dropped == 1, "an open hold with nothing after it is left out", std::to_string(r.dropped));

    // A reacquire with no loss before it is nothing; yielded ends a hold without a loss.
    in.locks.clear();
    in.locks.push_back({kS1, S(kS1, 0), 1, "reacquired", ""});
    in.locks.push_back({kS1, S(kS1, 5), 2, "locked", ""});
    in.locks.push_back({kS1, S(kS1, 65), 3, "yielded", "hand control"});
    r = nm::Compute(in);
    Check(r.nights.size() == 1 && r.nights[0].holds == 1 && Near(r.nights[0].heldS, 60) && r.nights[0].losses == 0,
          "yielded ends a hold, not a loss; a stray reacquire is nothing");

    // A loss reacquired after the lock reset is not "back by itself".
    in.locks.clear();
    in.locks.push_back({kS1, S(kS1, 0), 1, "locked", ""});
    in.locks.push_back({kS1, S(kS1, 100), 2, "lost", ""});
    in.locks.push_back({kS1, S(kS1, 105), 3, "off", ""});
    in.locks.push_back({kS1, S(kS1, 106), 4, "reacquired", ""});
    r = nm::Compute(in);
    Check(r.nights.size() == 1 && r.nights[0].reacquired == 0 && r.nights[0].notRecovered == 1,
          "after the reset only a new lock recovers it");

    // Night boundary: 04:59 MST is still the evening before; 05:01 MST is the next.
    Check(nm::NightOfMs(kS1 + 9 * 3600000LL - 60000) == nm::NightOfMs(kS1), "04:59 MST is the same night");
    Check(nm::NightOfMs(kS1 + 9 * 3600000LL + 60000) != nm::NightOfMs(kS1), "05:01 MST is the next night");

    Check(nm::Dur(41) == "41s" && nm::Dur(538) == "8m 58s" && nm::Dur(8040) == "2h 14m" && nm::Dur(NAN) == "-",
          "durations read as times", nm::Dur(538) + " " + nm::Dur(8040));
}

// A fake database: each SELECT's table answers from a canned set of rows.
struct FakeDb {
    std::vector<std::string> seen;
    bool failSession = false, failTrack = false;
    bool operator()(const std::string& sql, nm::Rows& out) {
        seen.push_back(sql);
        out.clear();
        if (sql.find("FROM session") != std::string::npos) {
            if (failSession) return false;
            out = {{std::to_string(kS1), std::to_string(S(kS1, 4000))}, {std::to_string(kS2), ""}};
            return true;
        }
        if (sql.find("FROM lock_event") != std::string::npos) {
            out = {{std::to_string(kS1), std::to_string(S(kS1, 600)), "2", "lost", "Jupiter"},
                   {std::to_string(kS1), std::to_string(S(kS1, 0)), "1", "locked", "Jupiter"}};
            return true;
        }
        if (sql.find("FROM track_sample") != std::string::npos) {
            if (failTrack) return false;
            out = {{std::to_string(kS1), std::to_string(S(kS1, 10)), "1.25"}, {std::to_string(kS1), std::to_string(S(kS1, 11)), ""}};
            return true;
        }
        if (sql.find("FROM focus_sweep") != std::string::npos) {
            out = {{std::to_string(kS1), std::to_string(S(kS1, 1000)), "Jupiter", "1", "9950", "10000", "10.0",
                    "{\"kind\":\"sweep\",\"improvement\":4.5,\"run_kind\":\"refine\",\"message\":\"ok\"}"},
                   {std::to_string(kS1), std::to_string(S(kS1, 1200)), "Jupiter", "1", "10000", "10000", "",
                    "{\"kind\":\"sweep\",\"improvement\":0,\"message\":\"keeper: holding\"}"},
                   {std::to_string(kS1), std::to_string(S(kS1, 1300)), "Jupiter", "0", "", "", "", "not json"}};
            return true;
        }
        if (sql.find("FROM run ") != std::string::npos) {
            out = {{std::to_string(kS1), std::to_string(S(kS1, 700)), "61.5", "Jupiter"}};
            return true;
        }
        return false;
    }
};

static void TestLoad() {
    printf("\n7. Load\n");
    FakeDb db;
    nm::Query q = [&db](const std::string& s, nm::Rows& o) { return db(s, o); };
    nm::Inputs in;
    std::string why;
    Check(nm::Load(q, in, why), "loads", why);
    bool selects = true;
    for (const auto& s : db.seen) if (s.rfind("SELECT ", 0) != 0 || s.find(';') != s.size() - 1) selects = false;
    Check(selects && db.seen.size() == 5, "five statements, each one SELECT", std::to_string(db.seen.size()));
    Check(in.hardware.size() == 2 && in.sessionEnd.count(kS1) && !in.sessionEnd.count(kS2), "sessions and the ends recorded");
    Check(in.locks.size() == 2 && in.locks[0].kind == "lost" && in.locks[0].id == 2, "lock events with their ids");
    Check(in.track.size() == 2 && Near(in.track[0].err, 1.25) && !std::isfinite(in.track[1].err), "an empty error is not known");
    Check(in.af.size() == 3, "three autofocus rows", std::to_string(in.af.size()));
    if (in.af.size() == 3) {
        Check(in.af[0].kind == "refine" && Near(in.af[0].gain, 4.5) && in.af[0].best == 10000 && Near(in.af[0].tempC, 10.0),
              "the json's run_kind and improvement");
        Check(in.af[1].kind == "keep" && !std::isfinite(in.af[1].tempC), "an old keeper line known by its message");
        Check(in.af[2].best == -1 && !in.af[2].success && !std::isfinite(in.af[2].gain), "a row with no json and no positions");
    }
    Check(in.recordings.size() == 1 && Near(in.recordings[0].durationS, 61.5), "recordings");
    const nm::Report r = nm::Compute(in);
    Check(r.nights.size() == 1 && r.nights[0].losses == 1 && r.nights[0].holds == 1, "computes from what was loaded");

    FakeDb bad; bad.failTrack = true;
    nm::Query qb = [&bad](const std::string& s, nm::Rows& o) { return bad(s, o); };
    Check(nm::Load(qb, in, why) && in.notes.size() == 1 && in.notes[0] == "track_sample: not read",
          "a table that fails is a note, the rest go on");

    FakeDb none; none.failSession = true;
    nm::Query qn = [&none](const std::string& s, nm::Rows& o) { return none(s, o); };
    why.clear();
    Check(!nm::Load(qn, in, why) && !why.empty(), "no session table: an error that says why", why);
}

static void TestMarkdown() {
    printf("\n8. The report\n");
    const std::string md = nm::ReportMarkdown(nm::Compute(Sample()));
    Check(md.find("# Night metrics") == 0, "titled");
    Check(md.find("| 2026-12-27 | Jupiter | 42m 38s | 4 | 19m 56s | 0 | 3 (1 abandoned) |") != std::string::npos,
          "night 1's tracking row");
    Check(md.find("| 2026-12-27 | 7 (6, 1) | 6 | +1.8 | 3 of 4 | 1 | 12 | Jupiter | 3 | 21 | 9.0 to 10.5 |") != std::string::npos,
          "night 1's autofocus row");
    Check(md.find("| 2026-12-27 | 2 | 2m 30s |") != std::string::npos, "night 1's recordings row");
    const std::string empty = nm::ReportMarkdown(nm::Report{});
    Check(empty.find("no hardware night recorded") != std::string::npos, "an empty history says so");
}

int main() {
    printf("=== Night metrics (phase 235.0, backlog 1.20) ===\n");
    TestCompute();
    TestEdges();
    TestLoad();
    TestMarkdown();
    printf("\n%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
