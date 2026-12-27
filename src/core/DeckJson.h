#pragma once
// ============================================================
// DeckJson.h -- the telemetry deck's data as JSON, both ways (2026-12-27)
//
// The owner, 2026-12-27: "Recreate the same telemetry panels though, and
// from here forward I want those maintained as the same. This way when I
// am at a star party I can just give people my website."
//
// So the live page does not have panels of its own. The app sends the
// deck's own data (core/TelemetryScene.h's Data, exactly what the
// Telemetry deck draws from) and the relay on Google Cloud draws it with
// the deck's own code: cloud/live-relay/deck/render.cpp compiles this
// header, TelemetryScene.h, Raster3D.h and DeckLayout.h, kept word for
// word the same as src/core by tools/deck_sync.py --check in CI. A change
// to a panel in the app is a change on the website, by construction.
//
// ToJson runs in the app; FromJson in the cloud renderer. Pure, no
// Windows; tests/deck_json.cpp proves the round trip.
// ============================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "TelemetryScene.h"

namespace raduk::core::deckjson {

namespace ds = raduk::core::deckscene;
namespace fh = raduk::core::focushud;

// ── Writing ─────────────────────────────────────────────────────────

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

// A number in few characters: NaN and infinities are null.
inline void Num(std::string& o, double v, int sig = 5) {
    if (!std::isfinite(v)) { o += "null"; return; }
    char b[32];
    std::snprintf(b, sizeof(b), "%.*g", sig, v);
    o += b;
}
inline void Int(std::string& o, long long v) { o += std::to_string(v); }
inline void Bool(std::string& o, bool v) { o += v ? "true" : "false"; }

template <class Seq>
inline void Floats(std::string& o, const Seq& v, int sig = 4) {
    o += '[';
    bool first = true;
    for (float f : v) { if (!first) { o += ','; } first = false; Num(o, f, sig); }
    o += ']';
}
template <size_t N>
inline void Bytes(std::string& o, const std::array<uint8_t, N>& a) {
    static const char* hex = "0123456789abcdef";
    o += '"';
    for (uint8_t b : a) { o += hex[b >> 4]; o += hex[b & 15]; }
    o += '"';
}

struct Obj {
    std::string& o;
    bool first = true;
    explicit Obj(std::string& s) : o(s) { o += '{'; }
    ~Obj() { o += '}'; }
    std::string& K(const char* k) { if (!first) { o += ','; } first = false; o += '"'; o += k; o += "\":"; return o; }
};

inline void Lane(std::string& o, const fh::Lane& l) {
    Obj j(o);
    Str(j.K("name"), l.name);
    Str(j.K("range"), l.range);
    j.K("series") += '[';
    bool first = true;
    for (const auto& s : l.series) {
        if (!first) { o += ','; } first = false;
        Obj sj(o);
        Str(sj.K("key"), s.key);
        Str(sj.K("now"), s.now);
        Int(sj.K("rgb"), (long long)s.rgb);
        Int(sj.K("stroke"), (int)s.stroke);
        Num(sj.K("width"), s.width, 3);
        Floats(sj.K("y"), s.y, 4);
    }
    o += ']';
}

}  // namespace detail

inline std::string ToJson(const ds::Data& d) {
    using namespace detail;
    std::string o;
    o.reserve(64 * 1024);
    {
    Obj j(o);
    Int(j.K("v"), 1);
    Int(j.K("nowMs"), d.nowMs);
    Int(j.K("offsetMin"), d.offsetMin);
    {
        const fh::Panel& p = d.panel;
        Obj pj(j.K("panel"));
        pj.K("lines") += '[';
        bool first = true;
        for (const auto& l : p.lines) {
            if (!first) { o += ','; } first = false;
            Obj lj(o);
            Str(lj.K("text"), l.text);
            Str(lj.K("short"), l.shortText);
            Int(lj.K("tone"), (int)l.tone);
            Int(lj.K("kind"), (int)l.kind);
        }
        o += ']';
        Floats(pj.K("x"), p.x, 5);
        Lane(pj.K("focus"), p.focus);
        Lane(pj.K("temp"), p.temp);
        Lane(pj.K("air"), p.air);
        pj.K("marks") += '[';
        first = true;
        for (const auto& m : p.marks) {
            if (!first) { o += ','; } first = false;
            o += '['; Num(o, m.x, 4); o += ','; Int(o, (int)m.tone); o += ']';
        }
        o += ']';
        Int(pj.K("spanMs"), p.spanMs);
        Int(pj.K("t0Ms"), p.t0Ms);
        Int(pj.K("t1Ms"), p.t1Ms);
    }
    j.K("hist") += '[';
    {
        bool first = true;
        for (const auto& r : d.hist) {
            if (!first) { o += ','; } first = false;
            Obj hj(o);
            Bytes(hj.K("v"), r.v);
            Num(hj.K("clip"), r.clipPct, 4);
            if (r.rgb) {
                Bytes(hj.K("r"), r.r); Bytes(hj.K("g"), r.g); Bytes(hj.K("b"), r.b);
                Num(hj.K("clipR"), r.clipR, 4); Num(hj.K("clipG"), r.clipG, 4); Num(hj.K("clipB"), r.clipB, 4);
            }
        }
    }
    o += ']';
    Floats(j.K("sharp"), d.sharp, 4);
    Floats(j.K("seeing"), d.seeing, 4);
    Int(j.K("seriesEndMs"), d.seriesEndMs);
    Bool(j.K("poseValid"), d.poseValid);
    Num(j.K("alt"), d.altDeg, 6);
    Num(j.K("az"), d.azDeg, 6);
    Num(j.K("airmass"), d.airmass, 4);
    j.K("trail") += '[';
    {
        bool first = true;
        for (const auto& t : d.trail) {
            if (!first) { o += ','; } first = false;
            o += '['; Int(o, t.ms); o += ','; Num(o, t.altDeg, 6); o += ','; Num(o, t.azDeg, 6); o += ']';
        }
    }
    o += ']';
    Str(j.K("seeingNow"), d.seeingNow);
    {
        const ds::Capture& k = d.cap;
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
        Floats(cj.K("writeHist"), k.writeHist, 4);
        Int(cj.K("diskLetter"), (int)(unsigned char)k.diskLetter);
        Num(cj.K("diskTotalGB"), k.diskTotalGB, 7);
        Num(cj.K("diskFreeGB"), k.diskFreeGB, 7);
        cj.K("drives") += '[';
        bool first = true;
        for (const auto& dv : k.drives) {
            if (!first) { o += ','; } first = false;
            o += '['; Int(o, (int)(unsigned char)dv.letter); o += ','; Num(o, dv.totalGB, 7); o += ','; Num(o, dv.freeGB, 7); o += ']';
        }
        o += ']';
    }
    }   // j closes the outer brace here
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
template <size_t K>
inline void HexBytes(const Value* v, std::array<uint8_t, K>& a) {
    a.fill(0);
    if (!v || v->type != Value::String) return;
    auto h = [](char c) -> int { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0; };
    for (size_t i = 0; i < K && 2 * i + 1 < v->s.size(); ++i) a[i] = (uint8_t)(h(v->s[2 * i]) * 16 + h(v->s[2 * i + 1]));
}
inline fh::Lane LaneOf(const Value* v) {
    fh::Lane l;
    if (!v) return l;
    l.name = S(v->Get("name"));
    l.range = S(v->Get("range"));
    for (const auto& e : A(v->Get("series"))) {
        fh::Series s;
        s.key = S(e.Get("key"));
        s.now = S(e.Get("now"));
        s.rgb = (uint32_t)N(e.Get("rgb"), 0xFFFFFF);
        const int st = (int)N(e.Get("stroke"), 0);
        s.stroke = st == 1 ? fh::Stroke::Dash : st == 2 ? fh::Stroke::Dot : fh::Stroke::Solid;
        s.width = (float)N(e.Get("width"), 1.5);
        s.y = Fs(e.Get("y"));
        l.series.push_back(std::move(s));
    }
    return l;
}

}  // namespace detail

// Limits on what the cloud accepts, so a bad reading cannot make the
// renderer allocate without end.
constexpr size_t kMaxPoints = 4096, kMaxHistRows = 120, kMaxTrail = 1000, kMaxSeries = 16, kMaxDrives = 32;

inline bool Parse(const std::string& text, Value& out) {
    detail::Parser ps{ text.data(), text.data() + text.size() };
    if (!ps.Parse(out)) return false;
    ps.Ws();
    return ps.p == ps.end;
}

inline bool FromJson(const std::string& text, ds::Data& d) {
    using namespace detail;
    Value root;
    if (!Parse(text, root) || root.type != Value::Object) return false;
    d = ds::Data{};
    d.nowMs = (int64_t)N(root.Get("nowMs"));
    d.offsetMin = (int)N(root.Get("offsetMin"));
    if (const Value* p = root.Get("panel")) {
        for (const auto& e : A(p->Get("lines"))) {
            fh::Line l;
            l.text = S(e.Get("text"));
            l.shortText = S(e.Get("short"));
            const int t = (int)N(e.Get("tone"));
            l.tone = t == 1 ? fh::Tone::Accent : t == 2 ? fh::Tone::Warn : t == 3 ? fh::Tone::Dim : fh::Tone::Text;
            const int k = (int)N(e.Get("kind"));
            l.kind = (k >= 0 && k <= (int)fh::Kind::Thermal) ? (fh::Kind)k : fh::Kind::Focus;
            d.panel.lines.push_back(std::move(l));
        }
        d.panel.x = Fs(p->Get("x"));
        d.panel.focus = LaneOf(p->Get("focus"));
        d.panel.temp = LaneOf(p->Get("temp"));
        d.panel.air = LaneOf(p->Get("air"));
        for (const auto& e : A(p->Get("marks"))) {
            if (e.type != Value::Array || e.a.size() < 2) continue;
            fh::GraphMark m;
            m.x = (float)N(&e.a[0]);
            const int t = (int)N(&e.a[1]);
            m.tone = t == 1 ? fh::MarkTone::AfPoor : t == 2 ? fh::MarkTone::Keep : fh::MarkTone::AfGood;
            d.panel.marks.push_back(m);
        }
        d.panel.spanMs = (int64_t)N(p->Get("spanMs"));
        d.panel.t0Ms = (int64_t)N(p->Get("t0Ms"));
        d.panel.t1Ms = (int64_t)N(p->Get("t1Ms"));
    }
    for (const auto& e : A(root.Get("hist"))) {
        ds::HistRow r;
        HexBytes(e.Get("v"), r.v);
        r.clipPct = (float)N(e.Get("clip"));
        if (e.Get("r")) {
            r.rgb = true;
            HexBytes(e.Get("r"), r.r); HexBytes(e.Get("g"), r.g); HexBytes(e.Get("b"), r.b);
            r.clipR = (float)N(e.Get("clipR")); r.clipG = (float)N(e.Get("clipG")); r.clipB = (float)N(e.Get("clipB"));
        }
        d.hist.push_back(r);
    }
    d.sharp = Fs(root.Get("sharp"));
    d.seeing = Fs(root.Get("seeing"));
    d.seriesEndMs = (int64_t)N(root.Get("seriesEndMs"));
    d.poseValid = B(root.Get("poseValid"));
    d.altDeg = (float)N(root.Get("alt"));
    d.azDeg = (float)N(root.Get("az"));
    d.airmass = (float)N(root.Get("airmass"));
    for (const auto& e : A(root.Get("trail"))) {
        if (e.type != Value::Array || e.a.size() < 3) continue;
        ds::PoseSample s;
        s.ms = (int64_t)N(&e.a[0]); s.altDeg = (float)N(&e.a[1]); s.azDeg = (float)N(&e.a[2]);
        d.trail.push_back(s);
    }
    d.seeingNow = S(root.Get("seeingNow"));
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
        k.writeHist = Fs(c->Get("writeHist"));
        k.diskLetter = (char)(int)N(c->Get("diskLetter"));
        k.diskTotalGB = N(c->Get("diskTotalGB"));
        k.diskFreeGB = N(c->Get("diskFreeGB"));
        for (const auto& e : A(c->Get("drives"))) {
            if (e.type != Value::Array || e.a.size() < 3) continue;
            ds::Capture::Drive dv;
            dv.letter = (char)(int)N(&e.a[0]); dv.totalGB = N(&e.a[1]); dv.freeGB = N(&e.a[2]);
            k.drives.push_back(dv);
        }
    }
    // Bounds: nothing the renderer cannot draw in a moment.
    auto cut = [](auto& v, size_t n) { if (v.size() > n) v.resize(n); };
    cut(d.panel.x, kMaxPoints);
    for (fh::Lane* l : { &d.panel.focus, &d.panel.temp, &d.panel.air }) {
        cut(l->series, kMaxSeries);
        for (auto& s : l->series) s.y.resize(d.panel.x.size(), NAN);
    }
    cut(d.panel.marks, kMaxPoints);
    while (d.hist.size() > kMaxHistRows) d.hist.pop_front();
    cut(d.sharp, kMaxPoints); cut(d.seeing, kMaxPoints);
    cut(d.trail, kMaxTrail);
    cut(d.cap.writeHist, kMaxPoints);
    cut(d.cap.drives, kMaxDrives);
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
