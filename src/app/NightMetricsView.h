#pragma once
// ============================================================
//  NightMetricsView -- phase 235.0 (backlog 1.20): TOOLS > NIGHT METRICS...
//
//  The window that shows core/NightMetrics.h's figures, one block a night,
//  newest first: how long the planet was held, each lock loss and how it
//  came back, the locked error, and what autofocus did (runs, gain,
//  repeatability). Read-only: REFRESH reads telemetry.db again on a thread
//  of its own; nothing here moves anything.
//
//  Temperatures follow the unit chosen in Settings (TempText.h); the
//  database and the Markdown report stay in Celsius.
//
//  Pure: the reading comes in as a function, so tests/night_metrics_view.cpp
//  runs every state on Linux. The window reads View() at its readout rate.
// ============================================================

#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include "LinesView.h"
#include "../core/NightMetrics.h"
#include "../core/TempText.h"

namespace raduk::app {

namespace nmet = raduk::core::nightmetrics;

struct NightMetricsState {
    enum class Step { Idle, Reading, Ready, Error };
    Step step = Step::Idle;
    std::string error;
    nmet::Report report;
    std::string readAt;        // "21:04", when it was read
};

// The window shows this many nights; the REPORT's night_metrics.md has all.
inline constexpr int kNightsShown = 14;

inline std::string NmDeg() { return "\xC2\xB0"; }   // the degree sign, UTF-8

inline std::string NmPlural(int n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

inline LinesView BuildNightMetricsView(const NightMetricsState& s, raduk::core::TempUnit u) {
    using T = ViewLine::Tone;
    LinesView v;
    const bool busy = s.step == NightMetricsState::Step::Reading;
    v.buttons.push_back({"REFRESH", busy ? "READING..." : "REFRESH", !busy, T::Accent});
    auto line = [&](const std::string& t, ViewLine::Tone tone) { v.lines.push_back({t, tone, false}); };
    auto head = [&](const std::string& t) { v.lines.push_back({t, ViewLine::Tone::Accent, true}); };
    char b[400];

    switch (s.step) {
        case NightMetricsState::Step::Idle:
            v.headline = "Night metrics";
            line("Press REFRESH to read telemetry.db.", T::Dim);
            return v;
        case NightMetricsState::Step::Reading:
            v.headline = "Night metrics: reading telemetry.db";
            return v;
        case NightMetricsState::Step::Error:
            v.headline = "Night metrics: telemetry.db could not be read";
            line(s.error, T::Bad);
            return v;
        case NightMetricsState::Step::Ready:
            break;
    }

    const nmet::Report& r = s.report;
    const int n = (int)r.nights.size();
    snprintf(b, sizeof b, "Night metrics: %s (read %s)", NmPlural(n, "night", "nights").c_str(), s.readAt.c_str());
    v.headline = b;
    line("Tracking and autofocus on each clear night, from telemetry.db. Read-only: nothing acts on these figures.", T::Dim);
    for (const auto& note : r.notes) line(note, T::Warn);
    if (n == 0) {
        line("No night on the real rig recorded yet. The emulator's nights are never counted.", T::Dim);
        return v;
    }

    const char* unit = raduk::core::TempUnitKey(u);
    for (int i = 0; i < n && i < kNightsShown; ++i) {
        const nmet::Night& x = r.nights[i];
        head(x.targets.empty() ? x.date : x.date + " (" + nmet::Targets(x) + ")");

        // How long the planet was held.
        if (x.holds > 0) {
            snprintf(b, sizeof b, "Held %s in %s, longest %s%s", nmet::Dur(x.heldS).c_str(),
                     NmPlural(x.holds, "hold", "holds").c_str(), nmet::Dur(x.longestS).c_str(),
                     x.ranToEnd ? (", " + std::to_string(x.ranToEnd) + " still holding when the session ended").c_str() : "");
            line(b, T::Normal);
        } else {
            line("PLANET LOCK never held this night.", T::Dim);
        }

        // Each loss and how it came back.
        if (x.losses > 0) {
            std::string t = NmPlural(x.losses, "lock loss", "lock losses");
            const double ph = x.LossesPerHour();
            if (std::isfinite(ph)) t += ", " + nmet::Fmt("%.1f", ph) + " an hour held";
            if (x.abandoned) t += " (" + std::to_string(x.abandoned) + " where guiding gave up)";
            t += ": ";
            t += std::to_string(x.reacquired) + " back by itself";
            if (x.reacquired) t += " (" + nmet::Dur(x.reacquireMedianS) + " median)";
            t += ", " + std::to_string(x.relocked) + " locked again";
            if (x.relocked) t += " (" + nmet::Dur(x.relockMedianS) + " median, longest " + nmet::Dur(x.relockLongestS) + ")";
            t += ", " + std::to_string(x.notRecovered) + " not recovered";
            line(t, x.notRecovered ? T::Warn : T::Normal);
        } else if (x.holds > 0) {
            line("No lock losses.", T::Good);
        }
        if (x.lostAcquiring > 0) {
            snprintf(b, sizeof b, "Lost %s while still centring or calibrating.", NmPlural(x.lostAcquiring, "time", "times").c_str());
            line(b, T::Dim);
        }

        if (x.errSamples > 0) {
            snprintf(b, sizeof b, "Locked error %.2f\" median, %.2f\" at 90%% (%d samples, seeing included)",
                     x.errMedian, x.errP90, x.errSamples);
            line(b, T::Normal);
        }

        // Autofocus.
        if (x.afRuns > 0) {
            std::string t = "Autofocus: " + NmPlural(x.afRuns, "run", "runs") + " (" +
                            NmPlural(x.afSearches, "search", "searches") + ", " +
                            NmPlural(x.afKeeps, "keeper look", "keeper looks") + "), " +
                            std::to_string(x.afOk) + " succeeded";
            if (x.gainKnown) t += "; gain " + nmet::Fmt("%+.1f", x.gainMedian) + " points median, " +
                                  std::to_string(x.gainBetter) + " of " + std::to_string(x.gainKnown) + " sharper";
            line(t, x.afOk < x.afRuns ? T::Warn : T::Normal);

            std::string rep;
            if (x.pairs) rep = NmPlural(x.pairs, "close pair", "close pairs") + " " + nmet::Fmt("%.0f", x.pairMedianSteps) + " steps apart (median)";
            if (x.spreadRuns >= 2) {
                if (!rep.empty()) rep += "; ";
                rep += "spread on " + x.spreadTarget + " " + nmet::Fmt("%.0f", x.spreadSd) + " steps over " +
                       std::to_string(x.spreadRuns) + " searches";
                if (std::isfinite(x.spreadTempLoC))
                    rep += ", " + nmet::Fmt("%.1f", raduk::core::TempIn(x.spreadTempLoC, u)) + " to " +
                           nmet::Fmt("%.1f", raduk::core::TempIn(x.spreadTempHiC, u)) + NmDeg() + unit;
            }
            if (rep.empty()) line("Focus repeatability: fewer than two searches on one target.", T::Dim);
            else line("Focus repeatability: " + rep, T::Normal);
        }

        if (x.recordings > 0) {
            snprintf(b, sizeof b, "Recordings: %d, %s", x.recordings, nmet::Dur(x.recordedS).c_str());
            line(b, T::Dim);
        }
    }
    if (n > kNightsShown) {
        snprintf(b, sizeof b, "%d older nights are in every REPORT's night_metrics.md.", n - kNightsShown);
        line(b, T::Dim);
    }
    if (r.dropped) {
        snprintf(b, sizeof b, "%d rows left out (the emulator, or values missing or out of range).", r.dropped);
        line(b, T::Dim);
    }
    return v;
}

// The state behind the window: REFRESH reads on a worker; the window reads
// View() each tick. `read` opens the database and fills the inputs; `spawn`
// runs a job off the UI thread; `clock` gives "HH:MM".
class NightMetricsPanel {
public:
    struct Io {
        std::function<bool(nmet::Inputs&, std::string&)> read;
        std::function<bool(std::function<void()>)> spawn;
        std::function<std::string()> clock;
    };
    explicit NightMetricsPanel(Io io) : m_io(std::move(io)), m_sh(std::make_shared<Shared>()) {}

    // Returns true when the press changed something.
    bool Press(const std::string& id) {
        if (id != "REFRESH") return false;
        {
            std::lock_guard<std::mutex> lk(m_sh->mx);
            if (m_sh->s.step == NightMetricsState::Step::Reading) return false;
            m_sh->s.step = NightMetricsState::Step::Reading;
        }
        // The job holds the state and the functions by value, so it stays
        // sound whichever of it and the panel ends first.
        auto job = [sh = m_sh, read = m_io.read, clock = m_io.clock]() {
            nmet::Inputs in;
            std::string why;
            const bool ok = read && read(in, why);
            nmet::Report report;
            if (ok) report = nmet::Compute(in);
            const std::string at = clock ? clock() : "";
            std::lock_guard<std::mutex> lk(sh->mx);
            if (ok) { sh->s.step = NightMetricsState::Step::Ready; sh->s.report = std::move(report); sh->s.readAt = at; sh->s.error.clear(); }
            else    { sh->s.step = NightMetricsState::Step::Error; sh->s.error = why.empty() ? "unknown error" : why; }
        };
        if (!m_io.spawn || !m_io.spawn(job)) {
            std::lock_guard<std::mutex> lk(m_sh->mx);
            m_sh->s.step = NightMetricsState::Step::Error;
            m_sh->s.error = "the app is closing: nothing was read";
        }
        return true;
    }

    NightMetricsState State() const { std::lock_guard<std::mutex> lk(m_sh->mx); return m_sh->s; }
    LinesView View(raduk::core::TempUnit u) const { return BuildNightMetricsView(State(), u); }

private:
    struct Shared { std::mutex mx; NightMetricsState s; };
    Io m_io;
    std::shared_ptr<Shared> m_sh;
};

} // namespace raduk::app
