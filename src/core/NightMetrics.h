#pragma once
// ============================================================
// NightMetrics.h -- phase 235.0 (backlog 1.20): the night's tracking and
// autofocus metrics, from telemetry.db
// ============================================================
//
// The owner's order, 2026-12-26 (the February backlog, step 4): every clear
// night records how long the planet was held, each lock loss and
// reacquire, and focus repeatability and the gain each autofocus gave, so
// a change can be judged on real nights and February compared with
// December.
//
// NOTHING NEW IS RECORDED. telemetry.db (phase 196) already holds every
// event this needs, written as it happens:
//
//   lock_event    PLANET LOCK's stage changes, from CentroidTracker:
//                 locked, lost, reacquired, abandoned, yielded, off,
//                 resumed, searching, calibrating (196.1).
//   track_sample  the locked error, at most once a second (196.1).
//   focus_sweep   every autofocus run: kind, success, start and result
//                 positions, temperature, and the sharpness gain
//                 (`improvement` in its json, result minus start, in
//                 sharpness percentage points; 174.6).
//   run           every recording (196.0).
//
// So this is a reading of the database, per observing night, the way the
// rig model (core/RigModel.h) reads it across nights. TOOLS > NIGHT
// METRICS... shows it (app/NightMetricsView.h) and every REPORT carries
// night_metrics.md.
//
// ── What each figure means ──────────────────────────────────
//
//  HELD. From "locked" (or "resumed", or "reacquired" after a loss) until
//    the lock ends: "lost", "abandoned", "yielded", "off", or a new
//    search. A hold still running when the session ends is closed at the
//    session's end, or at its last locked sample when the app did not
//    close cleanly, and counted as "ran to the end". The ROI follower
//    keeps the planet on the crop inside the lock and is not logged on its
//    own, so the ROI's hold is measured as PLANET LOCK's hold.
//  LOCK LOSSES. A "lost" or "abandoned" while held. A "lost" while still
//    centring or calibrating is counted apart ("while acquiring"): no
//    hold had begun.
//  BACK BY ITSELF. A "reacquired" after a loss, before the lock was reset:
//    the centroid came back within the lost grace. Time: from the loss.
//  RE-LOCKED. A loss the lock did not recover by itself, followed later in
//    the same session by a new "locked" (LOCATE, CHASE, Autorun or the
//    owner). Time: from the loss. The night of 2026-12-27 is the example:
//    a jolt at 02:08:55, locked again at 02:17:53.
//  NOT RECOVERED. A loss with no lock after it before the session ended.
//  LOCKED ERROR. The median and 90th percentile of track_sample's locked
//    error, in arcseconds. It includes the seeing.
//  AUTOFOCUS. Runs that night, calibrations left out; searches (sweep,
//    fine only, refine, approach) and keeper looks (keep, trim) apart. The
//    gain is result minus start sharpness, in percentage points, for runs
//    that succeeded. Sharpness moves with the seeing, so a gain is
//    evidence, not proof.
//  REPEATABILITY. Searches only: a keeper look that decides not to move
//    would read as perfect repeatability. Close pairs: two searches in a
//    row on the same target within 30 minutes and 1 C of each other (15
//    minutes when either temperature is unknown); the figure is the median
//    difference between their results, in focuser steps, so the
//    temperature's walk is mostly out of it. Spread: the standard
//    deviation of every search's result on the night's most focused
//    target, which includes that walk.
//
// ── The contract ────────────────────────────────────────────
//
//  * READ-ONLY. Load issues SELECTs only, on a connection the caller opens
//    read-only. Nothing in the app acts on these figures; tracking and
//    autofocus behave exactly as before.
//  * HARDWARE ONLY. Rows count only from sessions whose rig is "sky" (the
//    phase 196 rule: the emulator never teaches). Others are left out and
//    counted.
//  * BAD ROWS ARE LEFT OUT, NOT GUESSED. An error below 0 or past 3600",
//    a focuser position below 0: left out and counted.
//  * A NIGHT is the evening it began: anything before noon UTC belongs to
//    the evening before (focustemp::NightOf, as the rig model counts it).
//
// ── What can fail ───────────────────────────────────────────
//
//  * No database, or it will not open: the caller shows why.
//  * A query that fails: its figures are empty and a note says which.
//  * A very long history: each table is read newest first up to kMaxRows,
//    and a note says when the cap was reached.
//
// Pure apart from the Query it is handed. tests/night_metrics.cpp checks
// each figure on built nights with known answers and the Load contract.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "FocusReplay.h"
#include "FocusTempModel.h"

namespace raduk::core::nightmetrics {

// The same shape as telemetry::Query, so a SqliteReader's AsQuery() is
// handed straight in.
using Rows  = std::vector<std::vector<std::string>>;
using Query = std::function<bool(const std::string& sql, Rows& out)>;

inline constexpr int kMaxRows = 2000000;   // per table, newest first

// Close pairs (REPEATABILITY above).
inline constexpr int64_t kPairMs        = 30 * 60 * 1000;
inline constexpr int64_t kPairNoTempMs  = 15 * 60 * 1000;
inline constexpr double  kPairMaxDeltaC = 1.0;

// ── Inputs ──────────────────────────────────────────────────

struct LockEv  { int64_t session = 0, t = 0, id = 0; std::string kind, target; };
struct TrackPt { int64_t session = 0, t = 0; double err = NAN; };
struct AfRow   { int64_t session = 0, t = 0; std::string target, kind; bool success = false;
                 int start = -1, best = -1; double tempC = NAN, gain = NAN; };
struct RecRow  { int64_t session = 0, t = 0; double durationS = NAN; std::string target; };

struct Inputs {
    std::set<int64_t> hardware;              // session ids with rig "sky"
    std::map<int64_t, int64_t> sessionEnd;   // UTC ms; absent or 0: not recorded
    std::vector<LockEv>  locks;
    std::vector<TrackPt> track;              // stage "locked" only
    std::vector<AfRow>   af;
    std::vector<RecRow>  recordings;
    std::vector<std::string> notes;
};

// ── The figures ─────────────────────────────────────────────

struct Night {
    int night = 0;                       // focustemp::NightOf
    std::string date;                    // "2026-12-27", the evening
    std::set<std::string> targets;

    // Tracking
    int holds = 0, ranToEnd = 0;
    double heldS = 0.0, longestS = 0.0, medianHoldS = NAN;
    int losses = 0, abandoned = 0, lostAcquiring = 0;
    int reacquired = 0, relocked = 0, notRecovered = 0;
    double reacquireMedianS = NAN, relockMedianS = NAN, relockLongestS = NAN;
    double LossesPerHour() const { return heldS >= 60.0 ? losses / (heldS / 3600.0) : NAN; }
    int errSamples = 0;
    double errMedian = NAN, errP90 = NAN;

    // Recordings
    int recordings = 0;
    double recordedS = 0.0;

    // Autofocus
    int afRuns = 0, afSearches = 0, afKeeps = 0, afOk = 0;
    int gainKnown = 0, gainBetter = 0;
    double gainMedian = NAN;
    int pairs = 0;
    double pairMedianSteps = NAN;
    std::string spreadTarget;
    int spreadRuns = 0;
    double spreadSd = NAN, spreadTempLoC = NAN, spreadTempHiC = NAN;

    bool Empty() const { return holds == 0 && losses == 0 && lostAcquiring == 0 && errSamples == 0 &&
                                recordings == 0 && afRuns == 0; }
};

struct Report {
    std::vector<Night> nights;           // newest first
    int dropped = 0;                     // rows left out (emulator, or out of range)
    std::vector<std::string> notes;
};

// ── Small helpers ───────────────────────────────────────────

inline double Median(std::vector<double> v) {
    if (v.empty()) return NAN;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

// The value with q of the samples at or below it (nearest rank).
inline double Quantile(std::vector<double> v, double q) {
    if (v.empty()) return NAN;
    std::sort(v.begin(), v.end());
    size_t k = (size_t)std::ceil(q * (double)v.size());
    if (k < 1) k = 1;
    if (k > v.size()) k = v.size();
    return v[k - 1];
}

inline double SampleSd(const std::vector<double>& v) {
    if (v.size() < 2) return NAN;
    double m = 0.0;
    for (double x : v) m += x;
    m /= (double)v.size();
    double s = 0.0;
    for (double x : v) s += (x - m) * (x - m);
    return std::sqrt(s / (double)(v.size() - 1));
}

inline int NightOfMs(int64_t tMs) { return focustemp::NightOf(tMs / 1000); }

// "2026-12-27" for a night number (days since 1970, Hinnant's civil_from_days).
inline std::string NightDate(int night) {
    long long z = night + 719468LL;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    const long long y = (long long)yoe + era * 400 + (m <= 2);
    char b[40];
    std::snprintf(b, sizeof b, "%04lld-%02u-%02u", y, m, d);
    return b;
}

// "2h 14m", "52m 10s", "41s"; "-" for not known.
inline std::string Dur(double s) {
    if (!std::isfinite(s) || s < 0) return "-";
    const long long t = (long long)std::llround(s);
    char b[32];
    if (t >= 3600)    std::snprintf(b, sizeof b, "%lldh %02lldm", t / 3600, (t % 3600) / 60);
    else if (t >= 60) std::snprintf(b, sizeof b, "%lldm %02llds", t / 60, t % 60);
    else              std::snprintf(b, sizeof b, "%llds", t);
    return b;
}

// A search, or a keeper look, by the run's own kind (or, before run_kind
// was written, by its message). Calibrations are neither.
enum class AfKind { Search, Keep, Calibrate };
inline AfKind KindOf(const std::string& runKind, const std::string& message) {
    if (runKind == "calibrate") return AfKind::Calibrate;
    if (runKind == "keep" || runKind == "trim") return AfKind::Keep;
    if (runKind.empty() && message.rfind("keeper:", 0) == 0) return AfKind::Keep;
    return AfKind::Search;
}

// ── The computation ─────────────────────────────────────────

namespace detail {

struct Acc {
    std::vector<double> holds, reacquire, relock, err, gains, pairDiffs;
    Night n;
};

inline bool Ends(const std::string& k) {
    return k == "lost" || k == "abandoned" || k == "yielded" || k == "off" ||
           k == "searching" || k == "calibrating";
}

} // namespace detail

inline Report Compute(const Inputs& in) {
    Report rep;
    rep.notes = in.notes;
    std::map<int, detail::Acc> acc;
    auto night = [&](int64_t tMs) -> detail::Acc& {
        detail::Acc& a = acc[NightOfMs(tMs)];
        a.n.night = NightOfMs(tMs);
        return a;
    };
    auto hw = [&](int64_t s) { return in.hardware.count(s) != 0; };

    // The locked error, and the last locked sample of each session (where
    // a hold ends when the session's end was not recorded).
    std::map<int64_t, int64_t> lastTrack;
    for (const auto& p : in.track) {
        if (!hw(p.session)) { ++rep.dropped; continue; }
        if (!std::isfinite(p.err) || p.err < 0.0 || p.err > 3600.0) { ++rep.dropped; continue; }
        night(p.t).err.push_back(p.err);
        int64_t& lt = lastTrack[p.session];
        lt = (std::max)(lt, p.t);
    }

    // The lock's events, session by session, in order.
    std::map<int64_t, std::vector<const LockEv*>> bySession;
    for (const auto& e : in.locks) {
        if (!hw(e.session)) { ++rep.dropped; continue; }
        bySession[e.session].push_back(&e);
    }
    for (auto& kv : bySession) {
        auto& evs = kv.second;
        std::stable_sort(evs.begin(), evs.end(), [](const LockEv* a, const LockEv* b) {
            return a->t != b->t ? a->t < b->t : a->id < b->id;
        });
        bool held = false, fastPending = false, relockPending = false;
        int64_t holdStart = 0, lossT = 0;
        auto endHold = [&](int64_t t) {
            if (!held) return;
            held = false;
            const double s = (std::max)(0.0, (t - holdStart) / 1000.0);
            detail::Acc& a = night(holdStart);
            a.holds.push_back(s);
            a.n.heldS += s;
            a.n.longestS = (std::max)(a.n.longestS, s);
            ++a.n.holds;
        };
        auto startHold = [&](int64_t t) { if (!held) { held = true; holdStart = t; } };

        for (const LockEv* e : evs) {
            const std::string& k = e->kind;
            if (!e->target.empty()) night(e->t).n.targets.insert(e->target);
            if (k == "locked" || k == "resumed") {
                if (relockPending) {
                    detail::Acc& a = night(lossT);
                    ++a.n.relocked;
                    a.relock.push_back((e->t - lossT) / 1000.0);
                    relockPending = fastPending = false;
                }
                startHold(e->t);
            } else if (k == "reacquired") {
                if (fastPending) {
                    detail::Acc& a = night(lossT);
                    ++a.n.reacquired;
                    a.reacquire.push_back((e->t - lossT) / 1000.0);
                    fastPending = relockPending = false;
                    startHold(e->t);
                }
            } else if (k == "lost" || k == "abandoned") {
                if (held) {
                    endHold(e->t);
                    detail::Acc& a = night(e->t);
                    ++a.n.losses;
                    if (k == "abandoned") ++a.n.abandoned;
                    lossT = e->t;
                    relockPending = true;
                    fastPending = (k == "lost");
                } else if (k == "lost" && !relockPending) {
                    ++night(e->t).n.lostAcquiring;
                } else if (k == "abandoned") {
                    fastPending = false;   // the lock was reset: only a new lock recovers it
                }
            } else if (detail::Ends(k)) {
                endHold(e->t);
                fastPending = false;
            }
        }
        // The session ended with the lock still holding, or a loss still open.
        const auto se = in.sessionEnd.find(kv.first);
        const auto lt = lastTrack.find(kv.first);
        int64_t endT = 0;
        if (se != in.sessionEnd.end() && se->second > 0) endT = se->second;
        else if (lt != lastTrack.end()) endT = lt->second;
        if (held) {
            if (endT > holdStart) { endHold(endT); ++night(holdStart).n.ranToEnd; }
            else { held = false; ++rep.dropped; }
        }
        if (relockPending) ++night(lossT).n.notRecovered;
    }

    // Recordings.
    for (const auto& r : in.recordings) {
        if (!hw(r.session)) { ++rep.dropped; continue; }
        detail::Acc& a = night(r.t);
        ++a.n.recordings;
        if (std::isfinite(r.durationS) && r.durationS > 0) a.n.recordedS += r.durationS;
        if (!r.target.empty()) a.n.targets.insert(r.target);
    }

    // Autofocus: runs and gains, then repeatability from the searches.
    std::map<int, std::map<std::string, std::vector<const AfRow*>>> searches;   // night -> target -> runs
    for (const auto& f : in.af) {
        if (!hw(f.session)) { ++rep.dropped; continue; }
        const AfKind kd = KindOf(f.kind, "");
        if (kd == AfKind::Calibrate) continue;
        detail::Acc& a = night(f.t);
        ++a.n.afRuns;
        if (kd == AfKind::Keep) ++a.n.afKeeps; else ++a.n.afSearches;
        if (!f.success) continue;
        ++a.n.afOk;
        if (std::isfinite(f.gain)) {
            a.gains.push_back(f.gain);
            ++a.n.gainKnown;
            if (f.gain > 0.0) ++a.n.gainBetter;
        }
        if (kd == AfKind::Search) {
            if (f.best < 0) { ++rep.dropped; continue; }
            searches[NightOfMs(f.t)][f.target].push_back(&f);
        }
    }
    for (auto& nkv : searches) {
        detail::Acc& a = acc[nkv.first];
        size_t most = 0;
        for (auto& tkv : nkv.second) {
            auto& runs = tkv.second;
            std::stable_sort(runs.begin(), runs.end(), [](const AfRow* x, const AfRow* y) { return x->t < y->t; });
            for (size_t i = 1; i < runs.size(); ++i) {
                const AfRow& p = *runs[i - 1];
                const AfRow& q = *runs[i];
                const bool temps = std::isfinite(p.tempC) && std::isfinite(q.tempC);
                const int64_t dt = q.t - p.t;
                const bool close = temps ? (dt <= kPairMs && std::fabs(q.tempC - p.tempC) <= kPairMaxDeltaC)
                                         : (dt <= kPairNoTempMs);
                if (close) a.pairDiffs.push_back(std::fabs((double)(q.best - p.best)));
            }
            if (runs.size() > most || (runs.size() == most && tkv.first < a.n.spreadTarget)) {
                most = runs.size();
                a.n.spreadTarget = tkv.first;
            }
        }
        const auto& runs = nkv.second[a.n.spreadTarget];
        std::vector<double> best;
        double lo = NAN, hi = NAN;
        for (const AfRow* r : runs) {
            best.push_back((double)r->best);
            if (std::isfinite(r->tempC)) {
                lo = std::isfinite(lo) ? (std::min)(lo, r->tempC) : r->tempC;
                hi = std::isfinite(hi) ? (std::max)(hi, r->tempC) : r->tempC;
            }
        }
        a.n.spreadRuns = (int)runs.size();
        a.n.spreadSd = SampleSd(best);
        a.n.spreadTempLoC = lo;
        a.n.spreadTempHiC = hi;
    }

    for (auto& kv : acc) {
        Night n = kv.second.n;
        const detail::Acc& a = kv.second;
        n.night = kv.first;
        n.date = NightDate(kv.first);
        n.medianHoldS = Median(a.holds);
        n.reacquireMedianS = Median(a.reacquire);
        n.relockMedianS = Median(a.relock);
        if (!a.relock.empty()) n.relockLongestS = *std::max_element(a.relock.begin(), a.relock.end());
        n.errSamples = (int)a.err.size();
        n.errMedian = Median(a.err);
        n.errP90 = Quantile(a.err, 0.9);
        n.gainMedian = Median(a.gains);
        n.pairs = (int)a.pairDiffs.size();
        n.pairMedianSteps = Median(a.pairDiffs);
        if (!n.Empty()) rep.nights.push_back(n);
    }
    std::sort(rep.nights.begin(), rep.nights.end(), [](const Night& x, const Night& y) { return x.night > y.night; });
    return rep;
}

// ── Reading telemetry.db ────────────────────────────────────

inline double ToD(const std::string& s) {
    if (s.empty()) return NAN;
    char* e = nullptr;
    const double v = std::strtod(s.c_str(), &e);
    return e && *e == '\0' ? v : NAN;
}
inline int64_t ToI(const std::string& s) { return s.empty() ? 0 : std::strtoll(s.c_str(), nullptr, 10); }
inline int ToIntOr(const std::string& s, int dflt) { return s.empty() ? dflt : (int)std::strtol(s.c_str(), nullptr, 10); }

// Fills `in` from the database behind `q`. Only SELECTs. A query that fails
// leaves its figures empty with a note; it returns false only when not even
// the session table could be read.
inline bool Load(const Query& q, Inputs& in, std::string& why) {
    in = Inputs{};
    Rows rows;
    const std::string cap = " LIMIT " + std::to_string(kMaxRows) + ";";
    auto run = [&](const char* what, const std::string& sql) {
        if (!q(sql, rows)) { in.notes.push_back(std::string(what) + ": not read"); rows.clear(); return false; }
        if ((int)rows.size() >= kMaxRows) in.notes.push_back(std::string(what) + ": only the newest rows were read");
        return true;
    };

    if (!q("SELECT id, end_utc_ms FROM session WHERE rig = 'sky';", rows)) {
        why = "the session table could not be read";
        return false;
    }
    for (const auto& r : rows) {
        if (r.empty()) continue;
        const int64_t id = ToI(r[0]);
        in.hardware.insert(id);
        if (r.size() >= 2 && !r[1].empty()) in.sessionEnd[id] = ToI(r[1]);
    }

    if (run("lock_event", "SELECT session_id, t_utc_ms, id, kind, target FROM lock_event ORDER BY t_utc_ms DESC, id DESC" + cap))
        for (const auto& r : rows)
            if (r.size() >= 5) in.locks.push_back({ToI(r[0]), ToI(r[1]), ToI(r[2]), r[3], r[4]});

    if (run("track_sample", "SELECT session_id, t_utc_ms, err_arcsec FROM track_sample WHERE stage = 'locked' ORDER BY t_utc_ms DESC" + cap))
        for (const auto& r : rows)
            if (r.size() >= 3) in.track.push_back({ToI(r[0]), ToI(r[1]), ToD(r[2])});

    if (run("focus_sweep", "SELECT session_id, t_utc_ms, target, success, start_pos, best_pos, focuser_temp_c, json FROM focus_sweep ORDER BY t_utc_ms DESC" + cap))
        for (const auto& r : rows) {
            if (r.size() < 8) continue;
            AfRow f;
            f.session = ToI(r[0]); f.t = ToI(r[1]); f.target = r[2];
            f.success = ToI(r[3]) != 0;
            f.start = ToIntOr(r[4], -1); f.best = ToIntOr(r[5], -1);
            f.tempC = ToD(r[6]);
            replay::J j;
            if (!r[7].empty() && replay::Reader(r[7]).Parse(j) && j.t == replay::J::Obj) {
                f.gain = j["improvement"].num();
                // The run's kind; before run_kind was written (2026-12-17) a
                // keeper look is known by its message.
                f.kind = j["run_kind"].s;
                if (f.kind.empty() && KindOf("", j["message"].s) == AfKind::Keep) f.kind = "keep";
            }
            in.af.push_back(f);
        }

    if (run("run", "SELECT session_id, start_utc_ms, duration_s, target FROM run ORDER BY start_utc_ms DESC" + cap))
        for (const auto& r : rows)
            if (r.size() >= 4) in.recordings.push_back({ToI(r[0]), ToI(r[1]), ToD(r[2]), r[3]});
    return true;
}

// ── The report ──────────────────────────────────────────────

inline std::string Fmt(const char* f, double a) {
    if (!std::isfinite(a)) return "-";
    char b[64];
    std::snprintf(b, sizeof b, f, a);
    return b;
}

inline std::string Targets(const Night& n) {
    std::string s;
    for (const auto& t : n.targets) { if (!s.empty()) s += ", "; s += t; }
    return s.empty() ? "-" : s;
}

// A Markdown report, one row a night so nights can be compared: the REPORT
// bundle's night_metrics.md. Celsius and arcseconds, like the database.
inline std::string ReportMarkdown(const Report& r) {
    std::string o = "# Night metrics (phase 235.0, backlog 1.20)\n\n";
    char b[600];
    std::snprintf(b, sizeof b,
        "From telemetry.db: %zu night(s) of hardware sessions; %d row(s) left out (emulator, or values missing or out of range). "
        "Read-only: nothing in the app acts on these figures. Held is PLANET LOCK's hold (the ROI follower runs inside it).\n\n",
        r.nights.size(), r.dropped);
    o += b;
    for (const auto& n : r.notes) o += "- Note: " + n + "\n";
    if (!r.notes.empty()) o += "\n";

    o += "## Tracking\n\n";
    o += "| Night | Targets | Held | Holds | Longest | Ran to end | Losses | Losses/h | Back by itself (median) | Re-locked (median, longest) | Not recovered | Lost while acquiring | Locked error median / 90% |\n";
    o += "|---|---|---|---|---|---|---|---|---|---|---|---|---|\n";
    for (const auto& n : r.nights) {
        std::snprintf(b, sizeof b, "| %s | %s | %s | %d | %s | %d | %d%s | %s | %d (%s) | %d (%s, %s) | %d | %d | %s / %s |\n",
            n.date.c_str(), Targets(n).c_str(), Dur(n.heldS).c_str(), n.holds, Dur(n.longestS).c_str(), n.ranToEnd,
            n.losses, n.abandoned ? (" (" + std::to_string(n.abandoned) + " abandoned)").c_str() : "",
            Fmt("%.1f", n.LossesPerHour()).c_str(), n.reacquired, Dur(n.reacquireMedianS).c_str(),
            n.relocked, Dur(n.relockMedianS).c_str(), Dur(n.relockLongestS).c_str(), n.notRecovered, n.lostAcquiring,
            (Fmt("%.2f", n.errMedian) + (std::isfinite(n.errMedian) ? "\"" : "")).c_str(),
            (Fmt("%.2f", n.errP90) + (std::isfinite(n.errP90) ? "\"" : "")).c_str());
        o += b;
    }
    if (r.nights.empty()) o += "| - | no hardware night recorded | | | | | | | | | | | |\n";

    o += "\n## Autofocus\n\n";
    o += "| Night | Runs (searches, keeper looks) | Succeeded | Gain median (points) | Better | Close pairs | Median difference (steps) | Spread target | Searches | Spread SD (steps) | Temperature (C) |\n";
    o += "|---|---|---|---|---|---|---|---|---|---|---|\n";
    for (const auto& n : r.nights) {
        if (n.afRuns == 0) continue;
        const std::string temps = std::isfinite(n.spreadTempLoC)
            ? Fmt("%.1f", n.spreadTempLoC) + " to " + Fmt("%.1f", n.spreadTempHiC) : std::string("-");
        std::snprintf(b, sizeof b, "| %s | %d (%d, %d) | %d | %s | %d of %d | %d | %s | %s | %d | %s | %s |\n",
            n.date.c_str(), n.afRuns, n.afSearches, n.afKeeps, n.afOk, Fmt("%+.1f", n.gainMedian).c_str(),
            n.gainBetter, n.gainKnown, n.pairs, Fmt("%.0f", n.pairMedianSteps).c_str(),
            n.spreadTarget.empty() ? "-" : n.spreadTarget.c_str(), n.spreadRuns, Fmt("%.0f", n.spreadSd).c_str(), temps.c_str());
        o += b;
    }

    o += "\n## Recordings\n\n| Night | Recordings | Recorded |\n|---|---|---|\n";
    for (const auto& n : r.nights) {
        if (n.recordings == 0) continue;
        std::snprintf(b, sizeof b, "| %s | %d | %s |\n", n.date.c_str(), n.recordings, Dur(n.recordedS).c_str());
        o += b;
    }
    o += "\nHow each figure is counted: `src/core/NightMetrics.h`.\n";
    return o;
}

} // namespace raduk::core::nightmetrics
