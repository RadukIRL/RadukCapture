#pragma once
// ============================================================
// WeatherLines.h -- phase 240.0: the weather's words, for the Telemetry
// deck's WEATHER panel and Browser mode's lines
//
// The owner, 2026-12-29: "plan a phase to add the Weather Window to the
// Telemetry deck", then "begin work on 536" and "phase 240". And earlier,
// 2026-12-27: "The weather window should be part of the telemetry panel".
//
// The words were the weather window's (app/WeatherView.h, phase 166.1);
// they move here, word for word, so the deck (core, which may not reach
// app/) and the cloud's copy of the deck say exactly what the window said.
// app/WeatherView.h now builds its lines from these.
//
// Reading is what the deck is fed and what its feed carries to the live
// page (core/DeckJson.h): plain numbers and short words, never a
// coordinate, an elevation or an address. A value the reading did not give
// is NaN and shows as "--", never a guess. Every reading here is a forecast
// or worked out from one (the owner, 2026-12-19: only the computer, the
// EAF and the camera have real temperature sensors); the screen says where
// the reading came from and how old it is, and puts no "inferred" word on
// a value (his rule of the same day).
//
// Each line has a short form for a narrow panel (the layout contract's
// rule 4), and says whether the FOCUS AND TEMPERATURE ribbons already show
// that reading, so the six-panel deck can leave it out (rule 3, one home
// per reading) and the panel shown alone carries it again.
//
// Pure: no windows.h. Gated by tests/weather_view.cpp and
// tests/telemetry_deck.cpp.
// ============================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

#include "DataAge.h"
#include "TempText.h"

namespace raduk::core::wxlines {

enum class Tone { Normal, Dim, Good, Warn, Bad, Accent };

// The weather the app holds now (core/SiteWeather.h, by app/WeatherView.h's
// ReadingOf), as the deck and its feed carry it.
struct Reading {
    bool configured = false;      // a source is chosen
    bool fresh = false;           // a reading under 30 minutes old
    bool offline = false;         // rig.ini Offline=1
    bool refreshable = false;     // REFRESH can do something: the app fetches its own, and is not offline
    bool modeOff = false;         // WeatherSource=off
    std::string modeText;         // "internal", "leoben", "both", "off"
    std::string source;           // "internal" or "leoben", when fresh
    std::string state;            // why there is no fresh reading
    std::string verdict;          // Leoben's GO, CAUTION or NO-GO; empty for none
    std::string dewRisk;          // "safe", "elevated", "warning"; empty for none
    int64_t fetchedUnix = 0;      // 0: nothing fetched yet
    int imagingScore = -1;        // Leoben's 0-100; -1 for none
    double cloudPct = NAN, tempC = NAN, humidityPct = NAN, windMs = NAN, gustMs = NAN,
           dewPointC = NAN, pressureMslHpa = NAN, seeing7Timer = NAN;
};

struct Line {
    std::string text;             // the window's wording
    std::string shortText;        // the same, for a narrow panel
    Tone tone = Tone::Normal;
    bool onRibbons = false;       // the FOCUS AND TEMPERATURE ribbons show this reading too
};

struct View {
    std::string headline;         // "WEATHER: GO", "WEATHER: no fresh reading", "WEATHER: off"
    std::vector<Line> lines;
};

namespace detail {
inline std::string Fmt(const char* f, double a) { char b[64]; std::snprintf(b, sizeof b, f, a); return b; }
inline std::string Fmt2(const char* f, double a, double c) { char b[64]; std::snprintf(b, sizeof b, f, a, c); return b; }
inline bool Has(double v) { return std::isfinite(v); }
// Whole degrees in Fahrenheit, a tenth in Celsius, as the window showed them.
inline std::string Temp(double c, TempUnit u) { return Has(c) ? TempPlain(c, u == TempUnit::C ? 1 : 0, u) : "--"; }
inline std::string Speed(double ms) { return Has(ms) ? Fmt2("%.0f mph (%.1f m/s)", ms * 2.2369363, ms) : "--"; }
inline std::string SpeedShort(double ms) { return Has(ms) ? Fmt("%.0f mph", ms * 2.2369363) : "--"; }
inline std::string Pct(double p) { return Has(p) ? Fmt("%.0f%%", p) : "--"; }
inline std::string Hpa(double p) { return Has(p) ? Fmt("%.0f hPa", p) : "--"; }
inline std::string TempGap(double dC, TempUnit u) {
    if (!Has(dC)) return "--";
    char b[32];
    std::snprintf(b, sizeof b, "%.*f %s", u == TempUnit::C ? 1 : 0, TempDeltaIn(dC, u), TempUnitKey(u));
    return b;
}
}  // namespace detail

inline Tone VerdictTone(const std::string& v) {
    return v == "GO" ? Tone::Good : v == "CAUTION" ? Tone::Warn : v.empty() ? Tone::Normal : Tone::Bad;
}
inline Tone DewTone(const std::string& r) {
    return r == "warning" ? Tone::Bad : r == "elevated" ? Tone::Warn : Tone::Normal;
}

// Where the reading came from, and how old it is (223.0's words).
inline std::string SourceText(const Reading& w, bool shortForm) {
    std::string s = w.source == "internal" ? std::string(shortForm ? "this PC" : "this PC (Open-Meteo, 7Timer)")
                  : w.source == "leoben"   ? std::string("Leoben") : w.source;
    return s;
}

inline View Build(const Reading& w, int64_t now, TempUnit u = CurrentTempUnit()) {
    using namespace detail;
    View v;
    if (!w.configured || w.modeOff) {
        v.headline = "WEATHER: off";
        v.lines.push_back({"No weather source: rig.ini WeatherSource is off.", "No weather source (off)", Tone::Dim, false});
        return v;
    }
    if (w.offline)
        v.lines.push_back({"Offline (rig.ini Offline=1): nothing is fetched, so the reading only ages.",
                           "Offline: the reading only ages", Tone::Warn, false});
    if (!w.fresh) {
        v.headline = "WEATHER: no fresh reading";
        const std::string why = w.state.empty() ? std::string("not known") : w.state;
        v.lines.push_back({"Why: " + why, "Why: " + why, Tone::Warn, false});
        v.lines.push_back({"Source setting: " + w.modeText, "Source: " + w.modeText, Tone::Dim, false});
        // 223.0: a reading kept from before says how old it is.
        const std::string age = w.fetchedUnix > 0 ? AgeWords(now > w.fetchedUnix ? now - w.fetchedUnix : 0) : "";
        v.lines.push_back({w.fetchedUnix > 0 ? "Last reading " + age + " old" : std::string("No reading fetched yet"),
                           w.fetchedUnix > 0 ? "Last reading " + age + " old" : std::string("Nothing fetched yet"),
                           Tone::Dim, false});
        return v;
    }

    v.headline = "WEATHER" + (w.verdict.empty() ? std::string("") : ": " + w.verdict);
    const Tone vt = VerdictTone(w.verdict);
    if (w.imagingScore >= 0)
        v.lines.push_back({"Imaging score " + std::to_string(w.imagingScore) + " of 100",
                           "Score " + std::to_string(w.imagingScore) + " of 100", vt, false});

    v.lines.push_back({"Cloud        " + Pct(w.cloudPct), "Cloud " + Pct(w.cloudPct), Tone::Normal, true});
    v.lines.push_back({"Temperature  " + Temp(w.tempC, u), "Air " + Temp(w.tempC, u), Tone::Normal, true});
    v.lines.push_back({"Humidity     " + Pct(w.humidityPct), "Humidity " + Pct(w.humidityPct), Tone::Normal, true});
    v.lines.push_back({"Wind         " + Speed(w.windMs), "Wind " + SpeedShort(w.windMs), Tone::Normal, true});
    v.lines.push_back({"Gusts        " + Speed(w.gustMs), "Gusts " + SpeedShort(w.gustMs), Tone::Normal, true});
    v.lines.push_back({"Dew point    " + Temp(w.dewPointC, u), "Dew point " + Temp(w.dewPointC, u), Tone::Normal, true});
    const Tone dt = DewTone(w.dewRisk);
    const std::string risk = w.dewRisk.empty() ? std::string("--") : w.dewRisk;
    v.lines.push_back({"Dew risk     " + risk, "Dew risk " + risk, dt, false});
    // 240.0: how far the air is above its dew point (two forecast values).
    if (Has(w.tempC) && Has(w.dewPointC))
        v.lines.push_back({"Dew margin   " + TempGap(w.tempC - w.dewPointC, u) + " (air above dew point)",
                           "Dew margin " + TempGap(w.tempC - w.dewPointC, u), dt, false});
    v.lines.push_back({"Pressure     " + Hpa(w.pressureMslHpa) + " (sea level)", "Pressure " + Hpa(w.pressureMslHpa),
                       Tone::Normal, true});
    v.lines.push_back({"Seeing       " + (Has(w.seeing7Timer) ? Fmt("%.0f of 8 (7Timer, 1 is best)", w.seeing7Timer) : std::string("--")),
                       "Seeing " + (Has(w.seeing7Timer) ? Fmt("%.0f/8 (7Timer)", w.seeing7Timer) : std::string("--")),
                       Tone::Normal, false});

    std::string src = "From " + SourceText(w, false);
    std::string srcShort = SourceText(w, true);
    if (w.fetchedUnix > 0 && now >= w.fetchedUnix) {   // 223.0
        src += ", " + AgeWords(now - w.fetchedUnix) + " old";
        srcShort += ", " + AgeWords(now - w.fetchedUnix) + " old";
    }
    v.lines.push_back({src, srcShort, Tone::Dim, false});
    return v;
}

// The headline's own words, after "WEATHER": "GO", "no fresh reading",
// "off", or empty when the reading has no verdict (the panel's title row
// already says WEATHER).
inline std::string HeadlineWord(const View& v) {
    const std::string p = "WEATHER: ";
    return v.headline.rfind(p, 0) == 0 ? v.headline.substr(p.size()) : std::string();
}

// What the live page may be told (core/DeckJson.h, both ways): short words
// only. A reason that carries anything else (a fetch's address, which holds
// the site's latitude and longitude, or a LAN address) becomes "no fresh
// reading"; a verdict, risk, mode or source that is not one of its words
// becomes empty.
inline std::string PublicState(const std::string& s) {
    if (s.empty()) return s;
    if (s.size() > 80) return "no fresh reading";
    for (unsigned char c : s) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ' ' || c == ',' || c == '-' || c == '\'';
        if (!ok) return "no fresh reading";
    }
    return s;
}
inline std::string PublicWord(const std::string& s, std::initializer_list<const char*> allowed) {
    for (const char* a : allowed) if (s == a) return s;
    return std::string();
}
inline Reading PublicReading(Reading w) {
    w.state = PublicState(w.state);
    w.source = PublicWord(w.source, {"internal", "leoben"});
    w.verdict = PublicWord(w.verdict, {"GO", "CAUTION", "NO-GO"});
    w.dewRisk = PublicWord(w.dewRisk, {"safe", "elevated", "warning"});
    w.modeText = PublicWord(w.modeText, {"internal", "leoben", "both", "off"});
    if (w.imagingScore < -1 || w.imagingScore > 100) w.imagingScore = -1;
    return w;
}

}  // namespace raduk::core::wxlines
