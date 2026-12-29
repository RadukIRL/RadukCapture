#pragma once
// ============================================================
// DeckJson.h -- the Telemetry deck's feed as JSON (2026-12-27)
//
// The owner, 2026-12-27: "Recreate the same telemetry panels though, and
// from here forward I want those maintained as the same. This way when I
// am at a star party I can just give people my website."
//
// So the live page does not have panels of its own. The relay on Google
// Cloud draws the deck with the deck's own code: cloud/live-relay/deck/
// render.cpp compiles this header, TelemetryScene.h, Raster3D.h,
// DeckLayout.h and FocusHud.h, kept word for word the same as src/core by
// tools/deck_sync.py --check in CI. A change to a panel in the app is a
// change on the website, by construction.
//
// What travels is the deck's FEED, not its drawing, and only what is new
// (the owner expected the telemetry to be much lighter than the video):
//
//   - the focus and temperature history's new points and marks (the
//     window keeps one every 10 s), its newest reading, its aux names, the
//     temperature unit, and the panel's text lines (the app writes those
//     from the AF runs and the fit, which stay on StarMachine);
//   - the deck's once-a-second series (histogram rows, sharpness, seeing,
//     what reached the disk) since the last reading, and the mount's trail
//     points since then;
//   - the numbers of the moment (capture, pose, clock), and (phase 240.0)
//     the weather window's reading for the WEATHER scene.
//
// About 5 KB every 5 seconds, most of it the five histogram rows. The
// first reading after the live view turns on (or after the relay lost its
// copy) is full: the whole night's history, once. The relay keeps the
// history from successive readings (the same caps as the app's) and hands
// the renderer one full feed, which FeedToData turns back into the deck's
// Data with the app's own BuildPanel.
//
// Pure, no Windows; tests/telemetry_deck.cpp proves a deck drawn from the
// feed is the deck the app draws.
// ============================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "FocusEnv.h"
#include "FocusHud.h"
#include "TelemetryScene.h"
#include "TempText.h"
#include "WeatherLines.h"   // phase 240.0

namespace raduk::core::deckjson {

namespace ds = raduk::core::deckscene;
namespace fh = raduk::core::focushud;
namespace fe = raduk::core::focusenv;

// The app's caps, which the relay keeps too (cloud/live-relay/server.js
// FEED_CAPS): the history's points and marks (focusenv::History), and the
// deck's series (gui/TelemetryDeck.h).
constexpr size_t kCapPoints = 4320, kCapMarks = 200, kCapHist = 60, kCapSecond = 600, kCapWrite = 60;
constexpr int64_t kTrailMs = 30 * 60000;
constexpr int64_t kHistoryPeriodMs = 10000;

// ── Writing (in the app) ────────────────────────────────────────────

namespace detail {

inline void Utf8(std::string& o, const std::wstring& w) {
    for (wchar_t wc : w) {
        const uint32_t ch = (uint32_t)wc;
        if (ch == '"' || ch == '\\') { o += '\\'; o += (char)ch; }
        else if (ch < 0x20) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", ch); o += b; }
        else if (ch < 0x80) o += (char)ch;
        else if (ch < 0x800) { o += (char)(0xC0 | (ch >> 6)); o += (char)(0x80 | (ch & 0x3F)); }
        else if (ch < 0x10000) {
            o += (char)(0xE0 | (ch >> 12)); o += (char)(0x80 | ((ch >> 6) & 0x3F)); o += (char)(0x80 | (ch & 0x3F));
        } else {
            o += (char)(0xF0 | (ch >> 18)); o += (char)(0x80 | ((ch >> 12) & 0x3F));
            o += (char)(0x80 | ((ch >> 6) & 0x3F)); o += (char)(0x80 | (ch & 0x3F));
        }
    }
}
inline void Str(std::string& o, const std::wstring& w) { o += '"'; Utf8(o, w); o += '"'; }
inline void StrA(std::string& o, const std::string& a) {
    std::wstring w;
    for (unsigned char c : a) w += (wchar_t)c;
    Str(o, w);
}
// A number in few characters: NaN and infinities are null.
inline void Num(std::string& o, double v, int sig = 6) {
    if (!std::isfinite(v)) { o += "null"; return; }
    char b[32];
    std::snprintf(b, sizeof(b), "%.*g", sig, v);
    o += b;
}
inline void Int(std::string& o, long long v) { o += std::to_string(v); }
inline void Bool(std::string& o, bool v) { o += v ? "true" : "false"; }

// base64, for the histogram rows (128 bytes a channel).
inline void B64(std::string& o, const uint8_t* p, size_t n) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    o += '"';
    for (size_t i = 0; i < n; i += 3) {
        const uint32_t v = (uint32_t)p[i] << 16 | (i + 1 < n ? (uint32_t)p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
        o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63];
        o += i + 1 < n ? t[(v >> 6) & 63] : '=';
        o += i + 2 < n ? t[v & 63] : '=';
    }
    o += '"';
}

struct Obj {
    std::string& o;
    bool first = true;
    explicit Obj(std::string& s) : o(s) { o += '{'; }
    ~Obj() { o += '}'; }
    std::string& K(const char* k) { if (!first) { o += ','; } first = false; o += '"'; o += k; o += "\":"; return o; }
};

// A history sample as [ms, focPos, focC, camC, airC, dewC, humPct, cloudPct, sharpPct, aux0, aux1, aux2,
// windMs, gustMs, altDeg, pressHpa] (the last four 2026-12-27; an older reading has twelve).
// withPose=false (the public feed, phase 236.0): the altitude is written as
// null, since the altitude with the time and the target gives the site away.
inline void SampleJson(std::string& o, const fe::Sample& s, bool withPose = true) {
    // Steps to the step, degrees to a hundredth, percentages to a tenth:
    // finer than any sensor here reads.
    o += '['; Int(o, s.unixMs);
    o += ','; Num(o, std::isfinite(s.focPos) ? std::round(s.focPos) : s.focPos, 8);
    for (double v : { s.focC, s.camC, s.airC, s.dewC }) { o += ','; Num(o, std::isfinite(v) ? std::round(v * 100) / 100 : v, 6); }
    for (double v : { s.humPct, s.cloudPct, s.sharpPct }) { o += ','; Num(o, std::isfinite(v) ? std::round(v * 10) / 10 : v, 6); }
    for (int a = 0; a < fe::kAux; ++a) { o += ','; Num(o, std::isfinite(s.aux[a]) ? std::round(s.aux[a] * 100) / 100 : s.aux[a], 6); }
    // Wind to a centimetre a second, pressure to a hundredth of a hPa, the
    // altitude to a hundredth of a degree: the ribbons draw them on scales
    // a few units tall, so a tenth would show.
    for (double v : { s.windMs, s.gustMs, withPose ? s.altDeg : (double)NAN }) { o += ','; Num(o, std::isfinite(v) ? std::round(v * 100) / 100 : v, 6); }
    { o += ','; Num(o, std::isfinite(s.pressHpa) ? std::round(s.pressHpa * 100) / 100 : s.pressHpa, 7); }
    o += ']';
}

template <class Seq>
inline void Tail(std::string& o, const Seq& v, size_t n, int sig = 5) {
    o += '[';
    const size_t from = v.size() > n ? v.size() - n : 0;
    for (size_t i = from; i < v.size(); ++i) { if (i > from) { o += ','; } Num(o, v[i], sig); }
    o += ']';
}

}  // namespace detail

// What has already gone to the relay, so the next reading carries only
// what is new. valid=false: the next reading is full.
struct FeedCursor {
    bool valid = false;
    uint64_t seq = 0;          // the reading that put the cursor here (the relay checks it)
    int64_t ptMs = INT64_MIN, markMs = INT64_MIN, trailMs = INT64_MIN;
    uint64_t secSeq = 0, histSeq = 0;
};

// The deck's feed, since `from` (everything when !from.valid). `hist` is
// the focus and temperature window's history, `deck` the deck's data now
// (its panel's lines are sent; its lanes are rebuilt in the cloud from the
// history), secSeq/histSeq the deck's counts of seconds pushed and
// histogram rows kept. `to` is where the reading leaves the cursor.
// skyYawDeg: the SKY AND MOUNT scene's yaw, as the deck draws it
// (deckscene::SkyYawFor of SkyStandBearing), so the website's dome is seen
// from where the app's is.
// withPose=false (phase 236.0, the owner, 2026-12-28: "no coordinates or
// alt/az in captions"): the reading for the public live page carries no
// altitude, azimuth or airmass anywhere -- not in the history's samples,
// not as the mount's trail, not as the numbers of the moment -- because
// any of them with the time and the target works the site back out
// (LIVE-VIEW-SPEC 8.2). The deck there draws its sky without the pointer.
inline std::string FeedJson(const fe::History& hist, TempUnit unit, const ds::Data& deck,
                            uint64_t secSeq, uint64_t histSeq, const FeedCursor& from, FeedCursor& to,
                            float skyYawDeg = 0.0f, bool withPose = true) {
    using namespace detail;
    const auto& pts = hist.Points();
    // A history that went back (a clock sync cleared it) is sent again whole.
    const bool full = !from.valid || (!pts.empty() && pts.back().unixMs < from.ptMs) ||
                      secSeq < from.secSeq || histSeq < from.histSeq;
    to = from;
    to.valid = true;
    to.secSeq = secSeq;
    to.histSeq = histSeq;
    std::string o;
    o.reserve(full ? 512 * 1024 : 8 * 1024);
    {
        Obj j(o);
        Bool(j.K("full"), full);
        Int(j.K("nowMs"), deck.nowMs);
        Int(j.K("offsetMin"), deck.offsetMin);
        StrA(j.K("unit"), TempUnitKey(unit));
        Num(j.K("skyYaw"), skyYawDeg, 6);
        // The history: new points and marks, the newest reading, the aux names.
        j.K("pts") += '[';
        bool first = true;
        for (const auto& p : pts) {
            if (!full && p.unixMs <= from.ptMs) continue;
            if (!first) { o += ','; } first = false;
            SampleJson(o, p, withPose);
            to.ptMs = p.unixMs;
        }
        o += ']';
        j.K("marks") += '[';
        first = true;
        for (const auto& m : hist.Markers()) {
            if (!full && m.unixMs <= from.markMs) continue;
            if (!first) { o += ','; } first = false;
            o += '['; Int(o, m.unixMs); o += ','; Int(o, (int)m.kind); o += ','; Int(o, m.from); o += ',';
            Int(o, m.to); o += ','; Bool(o, m.ok); o += ','; Num(o, m.focC, 6); o += ']';
            to.markMs = m.unixMs;
        }
        o += ']';
        if (hist.HasNow()) SampleJson(j.K("now"), hist.Now(), withPose);
        j.K("aux") += '[';
        for (int a = 0; a < fe::kAux; ++a) {
            if (a) { o += ','; }
            o += '['; StrA(o, hist.auxName[a]); o += ','; Str(o, hist.auxKey[a]); o += ']';
        }
        o += ']';
        j.K("lines") += '[';
        first = true;
        for (const auto& l : deck.panel.lines) {
            if (!first) { o += ','; } first = false;
            o += '['; Str(o, l.text); o += ','; Str(o, l.shortText); o += ','; Int(o, (int)l.tone); o += ',';
            Int(o, (int)l.kind); o += ']';
        }
        o += ']';
        // The deck's series: what was added since the last reading.
        const size_t nSec = full ? kCapSecond : (size_t)(std::min<uint64_t>)(secSeq - from.secSeq, kCapSecond);
        const size_t nHist = full ? kCapHist : (size_t)(std::min<uint64_t>)(histSeq - from.histSeq, kCapHist);
        j.K("hist") += '[';
        {
            const size_t a = deck.hist.size() > nHist ? deck.hist.size() - nHist : 0;
            for (size_t i = a; i < deck.hist.size(); ++i) {
                const ds::HistRow& r = deck.hist[i];
                if (i > a) { o += ','; }
                o += '['; B64(o, r.v.data(), r.v.size()); o += ','; Num(o, r.clipPct, 4);
                if (r.rgb) {
                    o += ','; B64(o, r.r.data(), r.r.size()); o += ','; B64(o, r.g.data(), r.g.size());
                    o += ','; B64(o, r.b.data(), r.b.size());
                    o += ','; Num(o, r.clipR, 4); o += ','; Num(o, r.clipG, 4); o += ','; Num(o, r.clipB, 4);
                }
                o += ']';
            }
        }
        o += ']';
        Tail(j.K("sharp"), deck.sharp, nSec, 4);
        Tail(j.K("seeing"), deck.seeing, nSec, 4);
        Tail(j.K("writeHist"), deck.cap.writeHist, full ? kCapWrite : (std::min)(nSec, kCapWrite), 4);
        Int(j.K("seriesEndMs"), deck.seriesEndMs);
        j.K("trail") += '[';
        first = true;
        for (const auto& t : deck.trail) {
            if (!withPose) break;
            if (!full && t.ms <= from.trailMs) continue;
            if (!first) { o += ','; } first = false;
            o += '['; Int(o, t.ms); o += ','; Num(o, t.altDeg, 6); o += ','; Num(o, t.azDeg, 6); o += ']';
            to.trailMs = t.ms;
        }
        o += ']';
        // The numbers of the moment.
        Bool(j.K("poseValid"), withPose && deck.poseValid);
        Num(j.K("alt"), withPose ? (double)deck.altDeg : (double)NAN, 6);
        Num(j.K("az"), withPose ? (double)deck.azDeg : (double)NAN, 6);
        Num(j.K("airmass"), withPose ? (double)deck.airmass : (double)NAN, 4);
        Str(j.K("seeingNow"), deck.seeingNow);
        // Phase 240.0: the weather window's reading, for the WEATHER scene.
        // Short words and numbers only (wxlines::PublicReading): no
        // coordinate, elevation or address, and a reason that carries one
        // (a fetch's path holds the site's latitude and longitude) is sent
        // as "no fresh reading".
        {
            const wxlines::Reading w = wxlines::PublicReading(deck.weather);
            Obj wj(j.K("wx"));
            Bool(wj.K("configured"), w.configured);
            Bool(wj.K("fresh"), w.fresh);
            Bool(wj.K("offline"), w.offline);
            Bool(wj.K("refreshable"), w.refreshable);
            Bool(wj.K("modeOff"), w.modeOff);
            StrA(wj.K("modeText"), w.modeText);
            StrA(wj.K("source"), w.source);
            StrA(wj.K("state"), w.state);
            StrA(wj.K("verdict"), w.verdict);
            StrA(wj.K("dewRisk"), w.dewRisk);
            Int(wj.K("fetchedUnix"), (long long)w.fetchedUnix);
            Int(wj.K("imagingScore"), w.imagingScore);
            Num(wj.K("cloudPct"), w.cloudPct, 4);
            Num(wj.K("tempC"), w.tempC, 5);
            Num(wj.K("humidityPct"), w.humidityPct, 4);
            Num(wj.K("windMs"), w.windMs, 4);
            Num(wj.K("gustMs"), w.gustMs, 4);
            Num(wj.K("dewPointC"), w.dewPointC, 5);
            Num(wj.K("pressureMslHpa"), w.pressureMslHpa, 6);
            Num(wj.K("seeing7Timer"), w.seeing7Timer, 2);
        }
        const ds::Capture& k = deck.cap;
        Obj cj(j.K("cap"));
        Bool(cj.K("streaming"), k.streaming);
        Bool(cj.K("recording"), k.recording);
        Num(cj.K("fps"), k.fps, 5);
        Num(cj.K("writeMBs"), k.writeMBs, 5);
        Num(cj.K("bufferPct"), k.bufferPct, 4);
        Int(cj.K("bufferFrames"), k.bufferFrames);
        Int(cj.K("bufferTotal"), k.bufferTotal);
        Bool(cj.K("retroShow"), k.retroShow);
        Num(cj.K("retroPct"), k.retroPct, 4);
        Str(cj.K("retroText"), k.retroText);
        Num(cj.K("writtenGB"), k.writtenGB, 5);
        Int(cj.K("framesLost"), k.framesLost);
        Int(cj.K("frames"), (long long)k.frames);
        Num(cj.K("elapsedSec"), k.elapsedSec, 8);
        Num(cj.K("remainingSec"), k.remainingSec, 8);
        Int(cj.K("roiW"), k.roiW);
        Int(cj.K("roiH"), k.roiH);
        Int(cj.K("bitDepth"), k.bitDepth);
        Int(cj.K("diskLetter"), (int)(unsigned char)k.diskLetter);
        Num(cj.K("diskTotalGB"), k.diskTotalGB, 7);
        Num(cj.K("diskFreeGB"), k.diskFreeGB, 7);
        cj.K("drives") += '[';
        first = true;
        for (const auto& dv : k.drives) {
            if (!first) { o += ','; } first = false;
            o += '['; Int(o, (int)(unsigned char)dv.letter); o += ','; Num(o, dv.totalGB, 7); o += ','; Num(o, dv.freeGB, 7); o += ']';
        }
        o += ']';
    }
    return o;
}

// ── Reading: a small JSON parser, enough for the above ──────────────

struct Value {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double n = 0.0;
    std::string s;                                   // UTF-8
    std::vector<Value> a;
    // An object's keys and values, side by side (a vector of the type being
    // defined is allowed; a pair holding it is not, on every library).
    std::vector<std::string> keys;
    std::vector<Value> vals;
    const Value* Get(const char* k) const {
        for (size_t i = 0; i < keys.size(); ++i) if (keys[i] == k) return &vals[i];
        return nullptr;
    }
};

namespace detail {

struct Parser {
    const char* p;
    const char* end;
    int depth = 0;
    bool ok = true;
    void Ws() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p; }
    bool Lit(const char* w) {
        const size_t n = std::strlen(w);
        if ((size_t)(end - p) < n || std::memcmp(p, w, n) != 0) return false;
        p += n; return true;
    }
    static void PutUtf8(std::string& o, uint32_t ch) {
        if (ch < 0x80) o += (char)ch;
        else if (ch < 0x800) { o += (char)(0xC0 | (ch >> 6)); o += (char)(0x80 | (ch & 0x3F)); }
        else if (ch < 0x10000) { o += (char)(0xE0 | (ch >> 12)); o += (char)(0x80 | ((ch >> 6) & 0x3F)); o += (char)(0x80 | (ch & 0x3F)); }
        else { o += (char)(0xF0 | (ch >> 18)); o += (char)(0x80 | ((ch >> 12) & 0x3F)); o += (char)(0x80 | ((ch >> 6) & 0x3F)); o += (char)(0x80 | (ch & 0x3F)); }
    }
    bool StrBody(std::string& out) {
        // after the opening quote
        while (p < end && *p != '"') {
            if ((unsigned char)*p < 0x20) return false;
            if (*p == '\\') {
                if (++p >= end) return false;
                switch (*p) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        if (end - p < 5) return false;
                        char h[5] = { p[1], p[2], p[3], p[4], 0 };
                        char* e = nullptr;
                        const unsigned long v = std::strtoul(h, &e, 16);
                        if (!e || *e) return false;
                        PutUtf8(out, (uint32_t)v);
                        p += 4;
                        break;
                    }
                    default: return false;
                }
                ++p;
            } else out += *p++;
        }
        if (p >= end) return false;
        ++p;
        return true;
    }
    bool Parse(Value& v) {
        if (++depth > 64) return false;
        Ws();
        if (p >= end) return false;
        bool r = true;
        if (*p == '{') {
            ++p; v.type = Value::Object;
            Ws();
            if (p < end && *p == '}') { ++p; }
            else for (;;) {
                Ws();
                if (p >= end || *p != '"') { r = false; break; }
                ++p;
                std::string k;
                if (!StrBody(k)) { r = false; break; }
                Ws();
                if (p >= end || *p != ':') { r = false; break; }
                ++p;
                v.keys.push_back(std::move(k));
                v.vals.emplace_back();
                if (!Parse(v.vals.back())) { r = false; break; }
                Ws();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == '}') { ++p; break; }
                r = false; break;
            }
        } else if (*p == '[') {
            ++p; v.type = Value::Array;
            Ws();
            if (p < end && *p == ']') { ++p; }
            else for (;;) {
                v.a.emplace_back();
                if (!Parse(v.a.back())) { r = false; break; }
                Ws();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == ']') { ++p; break; }
                r = false; break;
            }
        } else if (*p == '"') {
            ++p; v.type = Value::String;
            r = StrBody(v.s);
        } else if (Lit("true")) { v.type = Value::Bool; v.b = true; }
        else if (Lit("false")) { v.type = Value::Bool; v.b = false; }
        else if (Lit("null")) { v.type = Value::Null; }
        else {
            char* e = nullptr;
            std::string num;
            while (p < end && (std::strchr("+-0123456789.eE", *p))) num += *p++;
            if (num.empty()) return false;
            v.type = Value::Number;
            v.n = std::strtod(num.c_str(), &e);
            r = e && *e == 0;
        }
        --depth;
        return r;
    }
};

inline std::wstring Wide(const std::string& u) {
    std::wstring w;
    for (size_t i = 0; i < u.size();) {
        const unsigned char c = (unsigned char)u[i];
        uint32_t ch = '?';
        size_t n = 1;
        if (c < 0x80) ch = c;
        else if ((c >> 5) == 6 && i + 1 < u.size()) { ch = ((c & 0x1F) << 6) | (u[i + 1] & 0x3F); n = 2; }
        else if ((c >> 4) == 14 && i + 2 < u.size()) { ch = ((c & 0x0F) << 12) | ((u[i + 1] & 0x3F) << 6) | (u[i + 2] & 0x3F); n = 3; }
        else if ((c >> 3) == 30 && i + 3 < u.size()) { ch = ((c & 0x07) << 18) | ((u[i + 1] & 0x3F) << 12) | ((u[i + 2] & 0x3F) << 6) | (u[i + 3] & 0x3F); n = 4; }
        if (sizeof(wchar_t) == 2 && ch > 0xFFFF) ch = '?';   // the deck's text is in the BMP
        w += (wchar_t)ch;
        i += n;
    }
    return w;
}

inline double N(const Value* v, double d = 0.0) {
    if (!v) return d;
    if (v->type == Value::Number) return v->n;
    if (v->type == Value::Null) return NAN;
    if (v->type == Value::Bool) return v->b ? 1.0 : 0.0;
    return d;
}
inline bool B(const Value* v) { return v && v->type == Value::Bool && v->b; }
inline std::wstring S(const Value* v) { return v && v->type == Value::String ? Wide(v->s) : std::wstring(); }
inline const std::vector<Value>& A(const Value* v) {
    static const std::vector<Value> none;
    return v && v->type == Value::Array ? v->a : none;
}
inline std::vector<float> Fs(const Value* v) {
    std::vector<float> out;
    for (const auto& e : A(v)) out.push_back((float)N(&e, NAN));
    return out;
}

}  // namespace detail


inline bool Parse(const std::string& text, Value& out) {
    detail::Parser ps{ text.data(), text.data() + text.size() };
    if (!ps.Parse(out)) return false;
    ps.Ws();
    return ps.p == ps.end;
}

namespace detail {

inline fe::Sample SampleOf(const Value& e) {
    fe::Sample s;
    if (e.type != Value::Array || e.a.size() < 9) return s;
    s.unixMs = (int64_t)N(&e.a[0]);
    double* f[] = { &s.focPos, &s.focC, &s.camC, &s.airC, &s.dewC, &s.humPct, &s.cloudPct, &s.sharpPct };
    for (size_t i = 0; i < 8; ++i) *f[i] = N(&e.a[i + 1], NAN);
    for (int a = 0; a < fe::kAux && 9 + (size_t)a < e.a.size(); ++a) s.aux[a] = N(&e.a[9 + a], NAN);
    double* w[] = { &s.windMs, &s.gustMs, &s.altDeg, &s.pressHpa };
    for (size_t i = 0; i < 4 && 9 + fe::kAux + i < e.a.size(); ++i) *w[i] = N(&e.a[9 + fe::kAux + i], NAN);
    return s;
}
inline std::vector<uint8_t> UnB64(const std::string& s) {
    auto v = [](char c) -> int {
        return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
             : c == '+' ? 62 : c == '/' ? 63 : -1;
    };
    std::vector<uint8_t> out;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : s) {
        const int x = v(c);
        if (x < 0) continue;
        acc = (acc << 6) | (uint32_t)x;
        bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((uint8_t)(acc >> bits)); }
    }
    return out;
}
inline void Row(const Value& e, std::array<uint8_t, 128>& a) {
    a.fill(0);
    if (e.type != Value::String) return;
    const auto b = UnB64(e.s);
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) a[i] = b[i];
}

}  // namespace detail

// The deck's Data from a full feed (the relay's accumulated copy): the
// history rebuilt with the app's own History and BuildPanel, the panel's
// lines as the app wrote them, the series as they are. False when the text
// is not a feed. Sets the temperature unit (a process-wide setting, as in
// the app).
inline bool FeedToData(const std::string& text, ds::Data& d, float* skyYawDeg = nullptr) {
    using namespace detail;
    Value root;
    if (!Parse(text, root) || root.type != Value::Object) return false;
    d = ds::Data{};
    if (skyYawDeg) {
        const double y = N(root.Get("skyYaw"), 0.0);
        *skyYawDeg = std::isfinite(y) ? (float)std::fmod(y, 360.0) : 0.0f;
    }
    d.nowMs = (int64_t)N(root.Get("nowMs"));
    d.offsetMin = (int)N(root.Get("offsetMin"));
    if (const Value* u = root.Get("unit"); u && u->type == Value::String) SetTempUnit(ParseTempUnit(u->s));

    fe::History h(kHistoryPeriodMs, kCapPoints, kCapMarks);
    const auto& aux = A(root.Get("aux"));
    for (int a = 0; a < fe::kAux && (size_t)a < aux.size(); ++a) {
        if (aux[a].type != Value::Array || aux[a].a.size() < 2) continue;
        if (aux[a].a[0].type == Value::String) h.auxName[a] = aux[a].a[0].s;
        h.auxKey[a] = S(&aux[a].a[1]);
    }
    const auto& pts = A(root.Get("pts"));
    const size_t p0 = pts.size() > kCapPoints ? pts.size() - kCapPoints : 0;
    for (size_t i = p0; i < pts.size(); ++i) h.Push(SampleOf(pts[i]));
    const auto& marks = A(root.Get("marks"));
    const size_t m0 = marks.size() > kCapMarks ? marks.size() - kCapMarks : 0;
    for (size_t i = m0; i < marks.size(); ++i) {
        const Value& e = marks[i];
        if (e.type != Value::Array || e.a.size() < 6) continue;
        fe::Marker m;
        m.unixMs = (int64_t)N(&e.a[0]);
        m.kind = (int)N(&e.a[1]) == 1 ? fe::MarkKind::Keep : fe::MarkKind::Sweep;
        m.from = (int)N(&e.a[2]); m.to = (int)N(&e.a[3]);
        m.ok = B(&e.a[4]); m.focC = N(&e.a[5], NAN);
        if (!h.Points().empty() && m.unixMs < h.Points().front().unixMs) continue;   // as History::Push prunes
        h.Mark(m);
    }
    if (const Value* n = root.Get("now")) h.Push(SampleOf(*n));
    d.panel = fh::BuildPanel(h);
    for (const auto& e : A(root.Get("lines"))) {
        if (e.type != Value::Array || e.a.size() < 4) continue;
        fh::Line l;
        l.text = S(&e.a[0]);
        l.shortText = S(&e.a[1]);
        const int t = (int)N(&e.a[2]);
        l.tone = t == 1 ? fh::Tone::Accent : t == 2 ? fh::Tone::Warn : t == 3 ? fh::Tone::Dim : fh::Tone::Text;
        const int k = (int)N(&e.a[3]);
        l.kind = (k >= 0 && k <= (int)fh::Kind::Thermal) ? (fh::Kind)k : fh::Kind::Focus;
        d.panel.lines.push_back(std::move(l));
    }

    for (const auto& e : A(root.Get("hist"))) {
        if (e.type != Value::Array || e.a.size() < 2) continue;
        ds::HistRow r;
        Row(e.a[0], r.v);
        r.clipPct = (float)N(&e.a[1]);
        if (e.a.size() >= 8) {
            r.rgb = true;
            Row(e.a[2], r.r); Row(e.a[3], r.g); Row(e.a[4], r.b);
            r.clipR = (float)N(&e.a[5]); r.clipG = (float)N(&e.a[6]); r.clipB = (float)N(&e.a[7]);
        }
        d.hist.push_back(r);
    }
    ds::KeepNewest(d.hist, kCapHist);
    d.sharp = Fs(root.Get("sharp"));   ds::KeepNewest(d.sharp, kCapSecond);
    d.seeing = Fs(root.Get("seeing")); ds::KeepNewest(d.seeing, kCapSecond);
    d.seriesEndMs = (int64_t)N(root.Get("seriesEndMs"));
    for (const auto& e : A(root.Get("trail"))) {
        if (e.type != Value::Array || e.a.size() < 3) continue;
        ds::PoseSample s;
        s.ms = (int64_t)N(&e.a[0]); s.altDeg = (float)N(&e.a[1]); s.azDeg = (float)N(&e.a[2]);
        d.trail.push_back(s);
    }
    if (!d.trail.empty()) {
        const int64_t last = d.trail.back().ms;
        while (!d.trail.empty() && last - d.trail.front().ms > kTrailMs) d.trail.erase(d.trail.begin());
    }
    d.poseValid = B(root.Get("poseValid"));
    d.altDeg = (float)N(root.Get("alt"));
    d.azDeg = (float)N(root.Get("az"));
    d.airmass = (float)N(root.Get("airmass"));
    d.seeingNow = S(root.Get("seeingNow"));
    // Phase 240.0: the weather, put through the same filter as on the way
    // out, so a reading that carries anything but short words draws none.
    if (const Value* w = root.Get("wx"); w && w->type == Value::Object) {
        auto a = [&](const char* key) {
            const Value* v = w->Get(key);
            return v && v->type == Value::String ? v->s : std::string();
        };
        wxlines::Reading r;
        r.configured = B(w->Get("configured"));
        r.fresh = B(w->Get("fresh"));
        r.offline = B(w->Get("offline"));
        r.refreshable = B(w->Get("refreshable"));
        r.modeOff = B(w->Get("modeOff"));
        r.modeText = a("modeText");
        r.source = a("source");
        r.state = a("state");
        r.verdict = a("verdict");
        r.dewRisk = a("dewRisk");
        const double fu = N(w->Get("fetchedUnix"), 0.0), sc = N(w->Get("imagingScore"), -1.0);
        r.fetchedUnix = std::isfinite(fu) && fu > 0 ? (int64_t)fu : 0;
        r.imagingScore = std::isfinite(sc) ? (int)sc : -1;
        r.cloudPct = N(w->Get("cloudPct"), NAN);
        r.tempC = N(w->Get("tempC"), NAN);
        r.humidityPct = N(w->Get("humidityPct"), NAN);
        r.windMs = N(w->Get("windMs"), NAN);
        r.gustMs = N(w->Get("gustMs"), NAN);
        r.dewPointC = N(w->Get("dewPointC"), NAN);
        r.pressureMslHpa = N(w->Get("pressureMslHpa"), NAN);
        r.seeing7Timer = N(w->Get("seeing7Timer"), NAN);
        d.weather = wxlines::PublicReading(r);
    }
    if (const Value* c = root.Get("cap")) {
        ds::Capture& k = d.cap;
        k.streaming = B(c->Get("streaming"));
        k.recording = B(c->Get("recording"));
        k.fps = (float)N(c->Get("fps"));
        k.writeMBs = N(c->Get("writeMBs"), -1.0);
        k.bufferPct = (float)N(c->Get("bufferPct"));
        k.bufferFrames = (int)N(c->Get("bufferFrames"));
        k.bufferTotal = (int)N(c->Get("bufferTotal"));
        k.retroShow = B(c->Get("retroShow"));
        k.retroPct = (float)N(c->Get("retroPct"));
        k.retroText = S(c->Get("retroText"));
        k.writtenGB = (float)N(c->Get("writtenGB"));
        k.framesLost = (int)N(c->Get("framesLost"));
        k.frames = (uint64_t)N(c->Get("frames"));
        k.elapsedSec = N(c->Get("elapsedSec"));
        k.remainingSec = N(c->Get("remainingSec"), -1.0);
        k.roiW = (int)N(c->Get("roiW"));
        k.roiH = (int)N(c->Get("roiH"));
        k.bitDepth = (int)N(c->Get("bitDepth"), 8);
        k.diskLetter = (char)(int)N(c->Get("diskLetter"));
        k.diskTotalGB = N(c->Get("diskTotalGB"));
        k.diskFreeGB = N(c->Get("diskFreeGB"));
        for (const auto& e : A(c->Get("drives"))) {
            if (e.type != Value::Array || e.a.size() < 3) continue;
            ds::Capture::Drive dv;
            dv.letter = (char)(int)N(&e.a[0]); dv.totalGB = N(&e.a[1]); dv.freeGB = N(&e.a[2]);
            d.cap.drives.push_back(dv);
            if (d.cap.drives.size() >= 32) break;
        }
    }
    d.cap.writeHist = Fs(root.Get("writeHist")); ds::KeepNewest(d.cap.writeHist, kCapWrite);
    for (float* f : { &d.altDeg, &d.azDeg, &d.airmass, &d.cap.fps, &d.cap.bufferPct, &d.cap.retroPct, &d.cap.writtenGB })
        if (!std::isfinite(*f)) *f = 0.0f;
    return true;
}

// The deck's header clock, local to the PC that sent the reading.
inline std::wstring ClockAt(int64_t nowMs, int offsetMin) {
    const int64_t s = nowMs / 1000 + (int64_t)offsetMin * 60;
    const int64_t day = ((s % 86400) + 86400) % 86400;
    wchar_t b[16];
    std::swprintf(b, 16, L"%02d:%02d", (int)(day / 3600), (int)((day / 60) % 60));
    return b;
}

}  // namespace raduk::core::deckjson
