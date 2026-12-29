#pragma once
// ============================================================
// core/LiveStreaming.h -- PREFS > LIVE STREAMING, the settings (phase 236)
//
// The owner, 2026-12-28: "Add a Live Streaming section under Preferences,
// off by default on a fresh install. Once configured it saves locally
// only: token in Windows Credential Manager, settings in a local config
// file, OBS stream-key style. [...] Replace today's hard-wired
// radukcapture.com / Cloud Run relay with a configurable site address and
// relay, so anyone can point it at their own website the way I use
// radukcapture.com. Keep SHARE off at every start and no coordinates or
// alt/az in captions."
//
// So the live view has three parts, kept in three places:
//
//   the settings here      live_streaming.ini beside the exe (beside
//                          rig.ini; RADUK_LIVE_INI overrides the path for
//                          tests). Not secret, and gitignored all the same:
//                          it is this machine's own setup.
//   the publish token      Windows Credential Manager only
//                          (net/LiveCredential.h). This file has no field
//                          that could hold it: Serialize cannot write one.
//   SHARE                  memory only. Off at every start (LV-7); it
//                          cannot turn on until ShareRefusal() is empty.
//
// The relay is any HTTPS address the user runs (their own Cloud Run
// service, their own domain in front of it), and the site address is
// whatever page their viewers open (radukcapture.com/live for the owner).
// Nothing here names radukcapture.com or run.app.
//
// Pure: no Windows, no files beyond std streams; tests/live_streaming.cpp.
// ============================================================

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace raduk::core::livestream {

// The upload limit's range and default, Mbit/s (LIVE-VIEW-SPEC 4.3: 2).
constexpr double kUploadMinMbps = 0.5, kUploadMaxMbps = 20.0, kUploadDefaultMbps = 2.0;
// The publisher's byte budget is over a 10 s window (net/LivePublisher.h).
constexpr int kBudgetWindowSec = 10;

struct Config {
    bool        enabled = false;              // off on a fresh install
    std::string relay;                        // as typed: https://my-relay.example.com
    std::string site;                         // as typed: example.com/live (optional)
    double      uploadMbps = kUploadDefaultMbps;
    std::string placeName;                    // optional words for the page, e.g. "Anthem, AZ"
    int         bortle = 0;                   // 1..9, 0 = not shown
    // The last TEST CONNECTION, for the section's status line. Words
    // only ("OK, 84 ms"), never the relay's reply or the token.
    std::string lastTest;
    int64_t     lastTestUnix = 0;
    bool        lastTestOk = false;
};

// ── Text helpers ───────────────────────────────────────────────

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

inline std::string Lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// Printable ASCII only, no quotes or backslashes, at most maxLen: what a
// one-line ini value and a JSON string can both carry safely.
inline std::string CleanLine(const std::string& s, size_t maxLen) {
    std::string out;
    for (unsigned char c : s) {
        if (out.size() >= maxLen) break;
        if (c < 0x20 || c >= 0x7f || c == '"' || c == '\\') continue;
        out += (char)c;
    }
    return Trim(out);
}

inline double ClampUpload(double mbps) {
    if (!std::isfinite(mbps)) return kUploadDefaultMbps;
    if (mbps < kUploadMinMbps) return kUploadMinMbps;
    if (mbps > kUploadMaxMbps) return kUploadMaxMbps;
    return std::round(mbps * 10.0) / 10.0;
}

// Bytes the publisher may send per 10 s window at `mbps`.
inline uint64_t BudgetBytes(double mbps) {
    return (uint64_t)(ClampUpload(mbps) * 1e6 / 8.0 * kBudgetWindowSec);
}

// ── Addresses ──────────────────────────────────────────────────

// A host name, IPv4 address or [IPv6] literal, with an optional :port.
inline bool HostOk(const std::string& hostPort) {
    if (hostPort.empty() || hostPort.size() > 253) return false;
    std::string host = hostPort, port;
    if (host[0] == '[') {
        const size_t close = host.find(']');
        if (close == std::string::npos) return false;
        const std::string lit = host.substr(1, close - 1);
        if (lit.empty()) return false;
        for (char c : lit) if (!(std::isxdigit((unsigned char)c) || c == ':' || c == '.')) return false;
        port = host.substr(close + 1);
        if (!port.empty() && port[0] != ':') return false;
        if (!port.empty()) port.erase(0, 1);
    } else {
        const size_t colon = host.rfind(':');
        if (colon != std::string::npos) { port = host.substr(colon + 1); host.resize(colon); if (port.empty()) return false; }
        if (host.empty() || host.front() == '.' || host.back() == '.' || host.front() == '-') return false;
        for (char c : host) if (!(std::isalnum((unsigned char)c) || c == '-' || c == '.')) return false;
        if (host.find("..") != std::string::npos) return false;
    }
    if (!port.empty()) {
        if (port.size() > 5) return false;
        for (char c : port) if (!std::isdigit((unsigned char)c)) return false;
        const long p = std::strtol(port.c_str(), nullptr, 10);
        if (p < 1 || p > 65535) return false;
    }
    return true;
}

// The host without a port or brackets, lower case.
inline std::string BareHost(const std::string& hostPort) {
    std::string h = Lower(hostPort);
    if (!h.empty() && h[0] == '[') { const size_t c = h.find(']'); return c == std::string::npos ? h : h.substr(1, c - 1); }
    const size_t colon = h.rfind(':');
    return colon == std::string::npos ? h : h.substr(0, colon);
}

// This machine itself: the only place plain http is allowed (a relay run
// with `node server.js` for a test), since nothing sent there leaves it.
inline bool IsLoopback(const std::string& hostPort) {
    const std::string h = BareHost(hostPort);
    if (h == "localhost" || h == "::1") return true;
    // 127.a.b.c exactly: four numbers, nothing after (127.0.0.1.evil.com is not).
    int parts = 0, n = -1, first = -1;
    for (size_t i = 0; i <= h.size(); ++i) {
        if (i == h.size() || h[i] == '.') {
            if (n < 0 || n > 255) return false;
            if (parts == 0) first = n;
            ++parts; n = -1;
        } else if (std::isdigit((unsigned char)h[i])) {
            n = (n < 0 ? 0 : n * 10) + (h[i] - '0');
            if (n > 255) return false;
        } else {
            return false;
        }
    }
    return parts == 4 && first == 127;
}

struct RelayUrl {
    bool        ok = false;
    std::string why;           // when !ok, in plain words
    bool        secure = true; // https (false only for loopback http)
    std::string hostPort;      // "relay.example.com" or "127.0.0.1:8080"
    std::string publishPath;   // "/publish" or "/live/publish"
    std::string checkPath;     // beside it: "/check"
    std::string telemetryPath; // beside it: "/telemetry"
    std::string publishUrl;    // the whole thing, for WinHTTP
    std::string base;          // scheme://host[:port][prefix], for display
};

// The relay as typed, in any of the forms people paste:
//   my-relay.example.com             (https assumed)
//   https://my-relay.example.com/
//   https://my-relay.example.com/publish
//   https://example.com/live-relay   (a prefix: /live-relay/publish)
//   http://127.0.0.1:8080            (this machine only)
// No user name or password in it, no query, no fragment.
inline RelayUrl ParseRelay(const std::string& typed) {
    RelayUrl r;
    std::string s = Trim(typed);
    if (s.empty()) { r.why = "no relay address"; return r; }
    if (s.size() > 400) { r.why = "the relay address is too long"; return r; }
    for (unsigned char c : s) if (c <= 0x20 || c >= 0x7f) { r.why = "the relay address has a space or an odd character"; return r; }
    std::string scheme = "https";
    const size_t sep = s.find("://");
    if (sep != std::string::npos) { scheme = Lower(s.substr(0, sep)); s = s.substr(sep + 3); }
    if (scheme != "https" && scheme != "http") { r.why = "the relay address must start with https://"; return r; }
    if (s.find_first_of("?#") != std::string::npos) { r.why = "the relay address must not have ? or # in it"; return r; }
    const size_t slash = s.find('/');
    const std::string hostPort = slash == std::string::npos ? s : s.substr(0, slash);
    std::string path = slash == std::string::npos ? "" : s.substr(slash);
    if (hostPort.find('@') != std::string::npos) { r.why = "the relay address must not carry a user name or password"; return r; }
    if (!HostOk(hostPort)) { r.why = "the relay address has no usable host name"; return r; }
    r.secure = scheme == "https";
    if (!r.secure && !IsLoopback(hostPort)) {
        r.why = "the relay address must be https:// (plain http only for this PC, 127.0.0.1)";
        return r;
    }
    while (!path.empty() && path.back() == '/') path.pop_back();
    for (char c : path) if (!(std::isalnum((unsigned char)c) || c == '/' || c == '-' || c == '_' || c == '.')) {
        r.why = "the relay address's path has an odd character"; return r;
    }
    if (path.find("..") != std::string::npos) { r.why = "the relay address's path has an odd character"; return r; }
    // ".../publish" names the endpoint itself; anything else is a prefix.
    std::string prefix = path;
    const std::string tail = "/publish";
    if (prefix.size() >= tail.size() && prefix.compare(prefix.size() - tail.size(), tail.size(), tail) == 0)
        prefix.resize(prefix.size() - tail.size());
    r.hostPort = Lower(hostPort);
    r.publishPath = prefix + "/publish";
    r.checkPath = prefix + "/check";
    r.telemetryPath = prefix + "/telemetry";
    r.base = scheme + "://" + r.hostPort + prefix;
    r.publishUrl = r.base + "/publish";
    r.ok = true;
    return r;
}

// The site address as people see it: "example.com/live" for
// "https://example.com/live/". Empty when none or unusable.
inline std::string SiteDisplay(const std::string& typed) {
    std::string s = Trim(typed);
    const size_t sep = s.find("://");
    if (sep != std::string::npos) s = s.substr(sep + 3);
    while (!s.empty() && s.back() == '/') s.pop_back();
    if (s.empty() || s.size() > 120) return "";
    for (unsigned char c : s) if (c <= 0x20 || c >= 0x7f || c == '"' || c == '\\' || c == '<' || c == '>') return "";
    const size_t slash = s.find('/');
    const std::string host = slash == std::string::npos ? s : s.substr(0, slash);
    if (!HostOk(host) || host.find('@') != std::string::npos) return "";
    return Lower(host) + (slash == std::string::npos ? "" : s.substr(slash));
}

// Why the site address will not do, or "" when it is empty or fine.
inline std::string SiteProblem(const std::string& typed) {
    if (Trim(typed).empty()) return "";
    return SiteDisplay(typed).empty() ? "the site address is not a web address (like example.com/live)" : "";
}

// ── The publish token's shape (the value itself never comes here
//    from a file; PREFS hands it straight to Credential Manager) ──

// Trimmed: what a paste with a trailing newline must still match.
inline std::string TidyToken(const std::string& pasted) { return Trim(pasted); }

// Why a pasted token will not do, or "" when it is fine. The relay's
// setup script makes 64 hex characters; any 16 to 512 printable,
// space-free characters are taken, for a relay of one's own.
inline std::string TokenProblem(const std::string& tidy) {
    if (tidy.empty()) return "no token pasted";
    if (tidy.size() < 16) return "the token is too short (the setup script makes 64 characters)";
    if (tidy.size() > 512) return "the token is too long";
    for (unsigned char c : tidy) if (c <= 0x20 || c >= 0x7f) return "the token has a space or an odd character in it";
    return "";
}

// ── May SHARE turn on? ─────────────────────────────────────────

// "" when it may; otherwise the reason, for the notice and the tooltip.
inline std::string ShareRefusal(const Config& c, bool tokenStored, bool emulator) {
    if (emulator) return "not in the emulator: it never shares or reads the token";
    if (!c.enabled) return "turn on live streaming in PREFS > LIVE STREAMING first";
    const RelayUrl r = ParseRelay(c.relay);
    if (!r.ok) return "set the relay address in PREFS > LIVE STREAMING (" + r.why + ")";
    if (!tokenStored) return "paste the publish token in PREFS > LIVE STREAMING and press SAVE";
    return "";
}

inline bool Configured(const Config& c, bool tokenStored) { return ShareRefusal(c, tokenStored, false).empty(); }

// ── TEST CONNECTION ────────────────────────────────────────────

// What a test's answers mean. checkStatus is the relay's answer to
// POST <prefix>/check (a relay from phase 236 on). A relay deployed
// before that has no /check and answers 404; then legacyStatus is its
// answer to an empty POST /publish, which checks the token first and
// refuses the empty body after (415), so 415 there means the token was
// taken and nothing was published. -1: not asked. 0: no answer.
struct TestVerdict { bool ok = false; std::string text; };
inline TestVerdict JudgeTest(int checkStatus, int legacyStatus, int ms) {
    TestVerdict v;
    auto okText = [&](const char* extra) {
        v.ok = true;
        v.text = "OK, " + std::to_string(ms < 0 ? 0 : ms) + " ms" + extra;
    };
    if (checkStatus >= 200 && checkStatus < 300) { okText(""); return v; }
    if (checkStatus == 404 && legacyStatus >= 0) {
        if (legacyStatus == 415) { okText(" (an older relay: redeploy it for TEST's own check)"); return v; }
        checkStatus = legacyStatus;
    }
    if (checkStatus == 401) v.text = "the relay refused the token";
    else if (checkStatus == 0) v.text = "the relay did not answer";
    else if (checkStatus == 404) v.text = "no relay at that address (HTTP 404)";
    else if (checkStatus == 429) v.text = "the relay is busy; try again in a moment";
    else v.text = "the relay answered HTTP " + std::to_string(checkStatus);
    return v;
}

// ── The file ───────────────────────────────────────────────────

inline std::string Num1(double v) { char b[32]; std::snprintf(b, sizeof(b), "%.1f", v); return b; }

// The file's text. It holds no token: there is no field for one.
inline std::string Serialize(const Config& c) {
    std::string o;
    o += "; RadukCapture live streaming (PREFS > LIVE STREAMING). Written by the app.\n";
    o += "; This machine's own setup. The publish token is NOT here: it is in\n";
    o += "; Windows Credential Manager (RadukCapture/LiveView/relay). Never commit this file.\n";
    o += "[LiveStreaming]\n";
    o += "Enabled=" + std::string(c.enabled ? "1" : "0") + "\n";
    o += "Relay=" + CleanLine(c.relay, 400) + "\n";
    o += "Site=" + CleanLine(c.site, 120) + "\n";
    o += "UploadMbps=" + Num1(ClampUpload(c.uploadMbps)) + "\n";
    o += "PlaceName=" + CleanLine(c.placeName, 40) + "\n";
    o += "Bortle=" + std::to_string(c.bortle >= 1 && c.bortle <= 9 ? c.bortle : 0) + "\n";
    o += "LastTest=" + CleanLine(c.lastTest, 120) + "\n";
    o += "LastTestUnix=" + std::to_string(c.lastTestUnix) + "\n";
    o += "LastTestOk=" + std::string(c.lastTestOk ? "1" : "0") + "\n";
    return o;
}

// Reads what Serialize writes. Unknown keys and other sections are
// ignored; a key named like a secret (Token, Key, Password) is never read
// into anything, so a hand-edited file cannot route a token around
// Credential Manager.
inline Config Parse(const std::string& text) {
    Config c;
    std::istringstream in(text);
    std::string line;
    bool inSection = false;
    while (std::getline(in, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') { inSection = Lower(line) == "[livestreaming]"; continue; }
        if (!inSection) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = Lower(Trim(line.substr(0, eq)));
        const std::string v = Trim(line.substr(eq + 1));
        if (k == "enabled") c.enabled = v == "1" || Lower(v) == "true";
        else if (k == "relay") c.relay = CleanLine(v, 400);
        else if (k == "site") c.site = CleanLine(v, 120);
        else if (k == "uploadmbps") c.uploadMbps = ClampUpload(std::strtod(v.c_str(), nullptr));
        else if (k == "placename") c.placeName = CleanLine(v, 40);
        else if (k == "bortle") { const int b = std::atoi(v.c_str()); c.bortle = b >= 1 && b <= 9 ? b : 0; }
        else if (k == "lasttest") c.lastTest = CleanLine(v, 120);
        else if (k == "lasttestunix") c.lastTestUnix = std::strtoll(v.c_str(), nullptr, 10);
        else if (k == "lasttestok") c.lastTestOk = v == "1";
    }
    return c;
}

// One time, when live_streaming.ini does not exist yet: the setup the
// owner made by hand before phase 236 (rig.ini LivePublishUrl and
// LiveSiteName/LiveSiteBortle). A fresh install has none of these, so it
// stays off. The hand-set coordinates (LiveSiteLatDeg...) are not carried:
// the page shows none now.
inline Config ImportFromRig(const std::string& livePublishUrl, const std::string& liveSiteName, int liveSiteBortle) {
    Config c;
    c.relay = CleanLine(livePublishUrl, 400);
    c.enabled = ParseRelay(c.relay).ok;
    c.placeName = CleanLine(liveSiteName, 40);
    c.bortle = liveSiteBortle >= 1 && liveSiteBortle <= 9 ? liveSiteBortle : 0;
    return c;
}

inline bool LoadFile(const std::string& path, Config& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = Parse(ss.str());
    return true;
}

// The whole file, every time (it is a few hundred bytes).
inline bool SaveFile(const std::string& path, const Config& c) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << Serialize(c);
    return (bool)f;
}

} // namespace raduk::core::livestream
