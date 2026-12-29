#pragma once
// ============================================================
//  WeatherView -- phase 166.1: the weather, in the app (Shift+W)
//
//  The owner's rule (2026-11-21): the app is the instrument; Dash is a
//  remote. The whole reading, from the same core/SiteWeather.h the Status
//  row and Dash use, with the refresh as its button.
//
//  Phase 240.0 (the owner, 2026-12-29: "plan a phase to add the Weather
//  Window to the Telemetry deck", then "phase 240"): the reading now shows
//  as the Telemetry deck's WEATHER panel (core/TelemetryScene.h), and
//  Shift+W opens the deck on it. The words moved to core/WeatherLines.h,
//  word for word, so the deck and the live page's copy say what this said.
//  This file turns the app's SiteWeather into that Reading (ReadingOf) and
//  keeps BuildWeatherView, the same lines as a LinesView, which
//  tests/weather_view.cpp holds to the window's wording.
//
//  Wind in mph with m/s beside it, as Dash shows it. Temperatures in the
//  one unit chosen in Settings. A value the reading did not give is "--",
//  never a guess. Pure, tested by tests/weather_view.cpp.
// ============================================================

#include <cmath>
#include <cstdint>
#include <string>

#include "LinesView.h"
#include "../core/SiteWeather.h"
#include "../core/WeatherLines.h"

namespace raduk::app {

// The deck's Reading from the app's weather. refreshable: the app fetches
// its own weather (WeatherSource internal or both) and is not offline, so
// REFRESH can do something.
inline raduk::core::wxlines::Reading ReadingOf(const raduk::core::sky::SiteWeather& w,
                                               raduk::core::sky::WeatherMode mode, bool offline) {
    namespace wx = raduk::core::sky;
    raduk::core::wxlines::Reading r;
    auto v = [](const std::optional<double>& o) { return o ? *o : (double)NAN; };
    r.configured = w.configured;
    r.fresh = w.fresh;
    r.offline = offline;
    r.refreshable = wx::ModeUsesInternal(mode) && !offline;
    r.modeOff = mode == wx::WeatherMode::Off;
    r.modeText = wx::WeatherModeText(mode);
    r.source = w.source;
    r.state = w.state;
    r.verdict = w.verdict;
    r.dewRisk = w.dewRisk;
    r.fetchedUnix = w.fetchedUnix;
    r.imagingScore = w.imagingScore;
    r.cloudPct = v(w.cloudPct);
    r.tempC = v(w.tempC);
    r.humidityPct = v(w.humidityPct);
    r.windMs = v(w.windMs);
    r.gustMs = v(w.gustMs);
    r.dewPointC = v(w.dewPointC);
    r.pressureMslHpa = v(w.pressureMslHpa);
    r.seeing7Timer = v(w.seeing7Timer);
    return r;
}

inline ViewLine::Tone ToneOf(raduk::core::wxlines::Tone t) {
    using W = raduk::core::wxlines::Tone;
    using T = ViewLine::Tone;
    switch (t) {
        case W::Dim:    return T::Dim;
        case W::Good:   return T::Good;
        case W::Warn:   return T::Warn;
        case W::Bad:    return T::Bad;
        case W::Accent: return T::Accent;
        default:        return T::Normal;
    }
}

inline LinesView BuildWeatherView(const raduk::core::sky::SiteWeather& w, raduk::core::sky::WeatherMode mode,
                                  bool offline, int64_t now) {
    const auto r = ReadingOf(w, mode, offline);
    LinesView v;
    v.buttons.push_back({"REFRESH", "\xE2\x86\xBB  REFRESH", r.refreshable, ViewLine::Tone::Accent});
    const auto built = raduk::core::wxlines::Build(r, now);
    v.headline = built.headline;
    for (const auto& l : built.lines) v.lines.push_back({l.text, ToneOf(l.tone)});
    return v;
}

} // namespace raduk::app
