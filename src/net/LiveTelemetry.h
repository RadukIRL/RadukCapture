#pragma once
// ============================================================
// net/LiveTelemetry.h -- the reading that rides with the live view
// (2026-12-27). Every 5 seconds while the live view is on, StarMachine
// posts one of these to the relay's /telemetry.
//
// The owner, 2026-12-27: "Recreate the same telemetry panels though, and
// from here forward I want those maintained as the same." So the reading
// is the Telemetry deck's own feed, only what is new since the last one
// (core/DeckJson.h, about 5 KB), which the relay keeps and draws with the
// deck's own code, plus one line the deck does not have: the site, for the
// page's visitors.
//
// The site is only what the owner typed into rig.ini for the public
// (LiveSiteName, LiveSiteLatDeg, LiveSiteLonDeg, LiveSiteElevM,
// LiveSiteBortle): his words, "Use the center of Anthem for lat long".
// The observing site the mount uses (SiteLatDeg/SiteLonDeg) is never read
// for it. Latitude and longitude leave with at most two decimal places,
// the elevation to the nearest 10 m. No site name = no site line.
//
// Never in it: file paths, file names, PC names, serial numbers, the
// weather station's name, tokens. The relay keeps an allow-list of the
// top-level keys below and of the site's.
// ============================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <limits>
#include <string>

namespace raduk::net {

struct LiveSite {
    static constexpr double kNone = std::numeric_limits<double>::quiet_NaN();
    std::string name;             // e.g. "Anthem, AZ"; empty = no site line
    double latDeg = kNone;        // +N, a public value such as a town's center
    double lonDeg = kNone;        // +E
    double elevM  = kNone;
    int    bortle = 0;            // 1..9; 0 = not sent
};

// The most decimal places latitude and longitude ever carry out.
inline constexpr int kLiveSiteMaxDecimals = 2;

// The relay path for telemetry, beside the publish path:
// "/publish" -> "/telemetry", "/x/publish" -> "/x/telemetry".
inline std::string TelemetryPathFor(const std::string& publishPath) {
    const size_t slash = publishPath.rfind('/');
    if (slash == std::string::npos) return "/telemetry";
    return publishPath.substr(0, slash + 1) + "telemetry";
}

namespace detail {

// A short, printable ASCII string: control characters, quotes and
// backslashes dropped, cut to maxLen. The relay checks again.
inline std::string CleanText(const std::string& s, size_t maxLen = 40) {
    std::string out;
    for (unsigned char c : s) {
        if (out.size() >= maxLen) break;
        if (c < 0x20 || c >= 0x7f || c == '"' || c == '\\') continue;
        out += (char)c;
    }
    size_t a = 0, b = out.size();
    while (a < b && out[a] == ' ') ++a;
    while (b > a && out[b - 1] == ' ') --b;
    return out.substr(a, b - a);
}

inline double RoundTo(double v, int decimals) {
    const double p = std::pow(10.0, decimals);
    return std::round(v * p) / p;
}

inline std::string Fixed(double v, int decimals) {
    char b[48];
    std::snprintf(b, sizeof(b), "%.*f", decimals, v);
    std::string t = b;
    if (t[0] == '-' && t.find_first_not_of("-0.") == std::string::npos) t.erase(0, 1);   // no "-0.00"
    return t;
}

}  // namespace detail

inline std::string IsoUtc(int64_t unixSec) {
    std::time_t t = (std::time_t)unixSec;
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

// The site as its own small object, or "" for none.
inline std::string LiveSiteJson(const LiveSite& s) {
    const std::string name = detail::CleanText(s.name);
    if (name.empty()) return "";
    std::string o = "{\"name\":\"" + name + "\"";
    const int d = kLiveSiteMaxDecimals;
    if (std::isfinite(s.latDeg) && s.latDeg >= -90 && s.latDeg <= 90)
        o += ",\"lat\":" + detail::Fixed(detail::RoundTo(s.latDeg, d), d);
    if (std::isfinite(s.lonDeg) && s.lonDeg >= -180 && s.lonDeg <= 180)
        o += ",\"lon\":" + detail::Fixed(detail::RoundTo(s.lonDeg, d), d);
    if (std::isfinite(s.elevM) && s.elevM > -500 && s.elevM < 9000)
        o += ",\"elev_m\":" + detail::Fixed(detail::RoundTo(s.elevM, -1), 0);
    if (s.bortle >= 1 && s.bortle <= 9) o += ",\"bortle\":" + std::to_string(s.bortle);
    return o + "}";
}

// The whole reading: {"v":3,"seq":N,"base":M,"utc":...,"site":{...},"feed":{...}}.
// feedJson is core/deckjson::FeedJson's output (already JSON). seq numbers
// this reading; base is the reading the relay must already hold for a
// feed that carries only what is new (the relay answers 409 when it does
// not, and the next reading is full).
// stripJson: the viewer's status strip (core/StatusLine.h ToJson), so the
// live page's strip under the picture is the app's ("the viewer on the
// website should be just like the viewer on my monitor"); "" for none.
inline std::string MakeLiveTelemetryJson(int64_t utcUnix, const LiveSite& site, uint64_t seq, uint64_t base,
                                         const std::string& feedJson, const std::string& stripJson = std::string()) {
    std::string o = "{\"v\":3,\"seq\":" + std::to_string(seq) + ",\"base\":" + std::to_string(base);
    if (utcUnix > 0) o += ",\"utc\":\"" + IsoUtc(utcUnix) + "\"";
    const std::string s = LiveSiteJson(site);
    if (!s.empty()) o += ",\"site\":" + s;
    if (!stripJson.empty()) o += ",\"strip\":" + stripJson;
    if (!feedJson.empty()) o += ",\"feed\":" + feedJson;
    return o + "}";
}

} // namespace raduk::net
