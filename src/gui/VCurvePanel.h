#pragma once
// ============================================================
// VCurvePanel.h -- draws the Focus tab's V-curve (phase 239.0)
// ============================================================
//
// One autofocus run as core/VCurve.h describes it: the points with their
// bars, the robust fit in the panel's accent with its two trend lines
// dashed and where they meet, the fit's minimum, a fine-tune's estimate as
// a band, where the run began and ended on the position axis, and three
// lines of words: the counts, the shape (amber when it is not one clean
// dip) and that positions are as measured.
//
// The panel's own palette (gui/Theme.h): text and dim text, the accent
// for the fit and where the run ended, amber only for a warning. Plain GDI,
// drawn into a memory bitmap and copied, so it never flickers; the Focus
// tab calls it from WM_DRAWITEM, and tests/vcurve_render renders the same
// way to check it against the whole focus history.
// ============================================================

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <string>
#include <vector>

#include "Theme.h"
#include "../core/TextConv.h"
#include "../core/VCurve.h"

namespace raduk::gui::vcurvepanel {

namespace vc = raduk::core::vcurve;

struct Gdi {
    HDC dc;
    void Fill(int x0, int y0, int x1, int y1, COLORREF c) const {
        RECT r{ x0, y0, x1, y1 };
        HBRUSH b = CreateSolidBrush(c);
        FillRect(dc, &r, b);
        DeleteObject(b);
    }
    void Line(int x0, int y0, int x1, int y1, COLORREF c, int w = 1, bool dashed = false) const {
        LOGBRUSH lb{ BS_SOLID, c, 0 };
        HPEN p = dashed ? ExtCreatePen(PS_GEOMETRIC | PS_DASH | PS_ENDCAP_FLAT, (DWORD)w, &lb, 0, nullptr)
                        : CreatePen(PS_SOLID, w, c);
        HGDIOBJ o = SelectObject(dc, p);
        MoveToEx(dc, x0, y0, nullptr);
        LineTo(dc, x1, y1);
        SelectObject(dc, o);
        DeleteObject(p);
    }
    void Poly(const std::vector<POINT>& pts, COLORREF c, int w, bool dashed = false) const {
        if (pts.size() < 2) return;
        LOGBRUSH lb{ BS_SOLID, c, 0 };
        HPEN p = dashed ? ExtCreatePen(PS_GEOMETRIC | PS_DASH | PS_ENDCAP_FLAT, (DWORD)w, &lb, 0, nullptr)
                        : ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, (DWORD)w, &lb, 0, nullptr);
        HGDIOBJ o = SelectObject(dc, p);
        Polyline(dc, pts.data(), (int)pts.size());
        SelectObject(dc, o);
        DeleteObject(p);
    }
    void Frame(int x0, int y0, int x1, int y1, COLORREF c) const {
        Line(x0, y0, x1 - 1, y0, c); Line(x1 - 1, y0, x1 - 1, y1 - 1, c);
        Line(x1 - 1, y1 - 1, x0, y1 - 1, c); Line(x0, y1 - 1, x0, y0, c);
    }
    void Dot(int x, int y, int r, COLORREF fill, COLORREF edge, bool hollow) const {
        HPEN p = CreatePen(PS_SOLID, 1, edge);
        HBRUSH b = hollow ? (HBRUSH)GetStockObject(NULL_BRUSH) : CreateSolidBrush(fill);
        HGDIOBJ op = SelectObject(dc, p), ob = SelectObject(dc, b);
        Ellipse(dc, x - r, y - r, x + r + 1, y + r + 1);
        SelectObject(dc, op); SelectObject(dc, ob);
        DeleteObject(p);
        if (!hollow) DeleteObject(b);
    }
    void Tri(int x, int yBase, int s, COLORREF c) const {   // pointing up, its base on yBase
        POINT t[3] = { { x - s, yBase }, { x + s, yBase }, { x, yBase - 2 * s } };
        HPEN p = CreatePen(PS_SOLID, 1, c);
        HBRUSH b = CreateSolidBrush(c);
        HGDIOBJ op = SelectObject(dc, p), ob = SelectObject(dc, b);
        Polygon(dc, t, 3);
        SelectObject(dc, op); SelectObject(dc, ob);
        DeleteObject(p); DeleteObject(b);
    }
    void Diamond(int x, int y, int s, COLORREF c) const {
        POINT t[4] = { { x, y - s }, { x + s, y }, { x, y + s }, { x - s, y } };
        HPEN p = CreatePen(PS_SOLID, 1, c);
        HBRUSH b = CreateSolidBrush(c);
        HGDIOBJ op = SelectObject(dc, p), ob = SelectObject(dc, b);
        Polygon(dc, t, 4);
        SelectObject(dc, op); SelectObject(dc, ob);
        DeleteObject(p); DeleteObject(b);
    }
    int Text(HFONT f, COLORREF c, const std::string& s, int x0, int y0, int x1, int y1, UINT how) const {
        const std::wstring w = raduk::core::ToWide(s);
        HGDIOBJ o = SelectObject(dc, f);
        SetTextColor(dc, c);
        RECT r{ x0, y0, x1, y1 };
        DrawTextW(dc, w.c_str(), (int)w.size(), &r, how | DT_NOPREFIX);
        SIZE sz{};
        GetTextExtentPoint32W(dc, w.c_str(), (int)w.size(), &sz);
        SelectObject(dc, o);
        return sz.cx;
    }
    int Width(HFONT f, const std::string& s) const {
        const std::wstring w = raduk::core::ToWide(s);
        HGDIOBJ o = SelectObject(dc, f);
        SIZE sz{};
        GetTextExtentPoint32W(dc, w.c_str(), (int)w.size(), &sz);
        SelectObject(dc, o);
        return sz.cx;
    }
};

inline COLORREF Mix(COLORREF a, COLORREF b, double t) {
    auto m = [t](int x, int y) { return (BYTE)std::lround(x + (y - x) * t); };
    return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
}

// A tidy step for an axis: 1, 2 or 5 times a power of ten, about `want` ticks.
inline double NiceStep(double span, int want) {
    if (!(span > 0) || want < 1) return 1.0;
    const double raw = span / want;
    const double p = std::pow(10.0, std::floor(std::log10(raw)));
    const double f = raw / p;
    return (f < 1.5 ? 1.0 : f < 3.5 ? 2.0 : f < 7.5 ? 5.0 : 10.0) * p;
}

inline std::string TickText(double v, double step) {
    char b[32];
    const int dec = step >= 1.0 ? 0 : (int)std::ceil(-std::log10(step) - 1e-9);
    std::snprintf(b, sizeof b, "%.*f", (std::min)(dec, 4), v);
    return b;
}

inline std::string WhenText(int64_t unixSec) {
    if (unixSec <= 0) return "";
    const std::time_t t = (std::time_t)unixSec;
    std::tm lt{};
    localtime_s(&lt, &t);
    static const char* mon[] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
    char b[40];
    std::snprintf(b, sizeof b, "%s %02d %02d:%02d", mon[lt.tm_mon], lt.tm_mday, lt.tm_hour, lt.tm_min);
    return b;
}

// The header's words after V-CURVE: "sweep · Saturn · Dec 04 19:31 (last in history)".
inline std::string HeadText(const vc::View& v) {
    std::string s = vc::KindName(v.kind);
    if (!v.target.empty()) s += "  \xC2\xB7  " + v.target;
    const std::string w = WhenText(v.unixSec);
    if (!w.empty()) s += "  \xC2\xB7  " + w;
    if (v.rig == "emulator") s += "  [emulator]";
    if (v.fromHistory) s += "  (last in history)";
    return s;
}

// Draws `v` into `dst` over rc. Plain GDI; the caller owns nothing new.
inline void Draw(HDC dst, const RECT& rc, const vc::View& v) {
    const int W = rc.right - rc.left, H = rc.bottom - rc.top;
    if (W <= 20 || H <= 20) return;
    HDC dc = CreateCompatibleDC(dst);
    HBITMAP bmp = CreateCompatibleBitmap(dst, W, H);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    const Gdi g{ dc };

    namespace R = Theme::Rgb;
    // Through Theme::NV, so night vision turns the picture red with the rest.
    const COLORREF cBg = Theme::NV(R::DEEP), cGrid = Theme::NV(R::BORDER), cText = Theme::NV(R::TEXT),
                   cDim = Theme::NV(R::TEXT_DIM), cFit = Theme::NV(R::ACCENT), cAmber = Theme::NV(R::AMBER),
                   cOut = Theme::NV(R::GREEN), cIn = cText;
    auto font = [](int px, bool bold, const wchar_t* face) {
        return CreateFontW(-px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    };
    HFONT fHead = font(15, true, Theme::FONT_LABEL);
    HFONT fBody = font(14, false, Theme::FONT_LABEL);
    HFONT fSmall = font(13, false, Theme::FONT_LABEL);
    HFONT fNum = font(11, false, Theme::FONT_DATA);
    HFONT fTiny = font(10, false, Theme::FONT_DATA);
    const UINT one = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;

    g.Fill(0, 0, W, H, cBg);
    g.Frame(0, 0, W, H, cGrid);

    // ── the header ──
    const int headH = 24;
    int hx = 8 + g.Text(fHead, cText, "V-CURVE", 8, 2, W / 2, headH, one | DT_LEFT) + 12;
    int boxW = 0;
    if (v.valid) {
        boxW = g.Width(fSmall, v.status) + 22;
        const int bx1 = W - 8, bx0 = bx1 - boxW;
        const COLORREF bc = v.statusTone == vc::Tone::Amber ? cAmber : v.statusTone == vc::Tone::Normal ? cFit : cDim;
        g.Frame(bx0, 5, bx1, headH - 3, bc);
        g.Text(fSmall, bc, v.status, bx0, 5, bx1, headH - 3, one | DT_CENTER);
        g.Text(fBody, cDim, HeadText(v), hx, 2, W - boxW - 16, headH, one | DT_LEFT);
    }
    g.Line(1, headH, W - 1, headH, cGrid);

    if (!v.valid) {
        g.Text(fBody, cDim, "No autofocus run with points yet.", 12, headH + 10, W - 8, headH + 30, one | DT_LEFT);
        g.Text(fBody, cDim, "Press AUTO FOCUS: the run's curve is drawn here.", 12, headH + 30, W - 8, headH + 50,
               one | DT_LEFT);
        g.Text(fSmall, cDim, vc::kMeasuredNote, 12, H - 22, W - 8, H - 4, one | DT_LEFT);
    } else {
        // ── the foot's lines, decided first so the plot gets the rest ──
        struct FootLine { std::string text, flag; HFONT f; COLORREF c; bool ends; };
        std::vector<FootLine> foot;
        foot.push_back({ vc::CountLine(v), "", fBody, cText, v.haveEnds });
        if (!v.fitLine.text.empty())
            foot.push_back({ v.fitLine.text, v.fitLine.ok && !v.fitLine.clean ? v.fitLine.flag : "", fBody, cText, false });
        foot.push_back({ v.shape.text, v.shape.clean ? "" : v.shape.flag, fBody, cText, false });
        {
            std::string b = vc::BurstLine(v);
            const std::string c = vc::ClipLine(v);
            if (!b.empty() || !c.empty()) foot.push_back({ b, c, fSmall, cDim, false });
        }
        if (v.cfz.ok) foot.push_back({ v.cfz.text, "", fSmall, cDim, false });
        {
            std::string last = vc::kMeasuredNote;
            if (!v.decision.empty()) last = "The run's decision: " + v.decision + ".   " + last;
            else if (!v.why.empty() && v.statusTone != vc::Tone::Normal) last = "Fit: " + v.why + ".   " + last;
            foot.push_back({ last, "", fSmall, cDim, false });
        }
        // Each foot line wrapped to the panel: its parts are separated by
        // three spaces, and a part that does not fit starts a new row. A row
        // is runs of one colour each (a flag is amber).
        struct Run { std::string text; COLORREF c; };
        struct Row { std::vector<Run> runs; HFONT f; bool ends; };
        std::vector<Row> rows;
        {
            const int endsW = v.haveEnds ? g.Width(fBody, "start 0000000") + g.Width(fBody, "ended 0000000") + 64 : 0;
            for (const auto& L : foot) {
                std::vector<Run> parts;
                auto split = [&](const std::string& t, COLORREF c) {
                    size_t a = 0;
                    while (a < t.size()) {
                        size_t e = t.find("   ", a);
                        if (e == std::string::npos) e = t.size();
                        std::string part = t.substr(a, e - a);
                        // A part wider than the panel breaks at its spaces.
                        while (!part.empty() && g.Width(L.f, part) > W - 20) {
                            size_t cut = part.size();
                            while (cut != std::string::npos && cut > 0) {
                                cut = part.rfind(' ', cut - 1);
                                if (cut == std::string::npos || cut == 0) break;
                                if (g.Width(L.f, part.substr(0, cut)) <= W - 20) break;
                            }
                            if (cut == std::string::npos || cut == 0) break;
                            parts.push_back({ part.substr(0, cut), c });
                            part = part.substr(cut + 1);
                        }
                        if (!part.empty()) parts.push_back({ part, c });
                        a = e + 3;
                    }
                };
                split(L.text, !L.flag.empty() && L.c != cDim ? cAmber : L.c);
                if (!L.flag.empty()) split(L.flag, cAmber);
                const int sepW = g.Width(L.f, "   ");
                Row row{ {}, L.f, L.ends };
                int curW = L.ends ? endsW : 0;
                for (const auto& part : parts) {
                    const int tw = g.Width(L.f, part.text) + (row.runs.empty() ? 0 : sepW);
                    if (!row.runs.empty() && curW + tw > W - 20) {
                        rows.push_back(row);
                        row = Row{ {}, L.f, false };
                        curW = 0;
                    }
                    if (!row.runs.empty() && row.runs.back().c == part.c) row.runs.back().text += "   " + part.text;
                    else row.runs.push_back({ (row.runs.empty() ? "" : "   ") + part.text, part.c });
                    curW += tw;
                }
                if (!row.runs.empty() || row.ends) rows.push_back(row);
            }
        }
        const int lineH = 17, footH = (int)rows.size() * lineH + 6;
        const int px0 = 50, px1 = W - 10, py0 = headH + 10, py1 = H - footH - 20;   // the plot

        // Ranges: every point and its bar, the curve's best, the band, the ends.
        double x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY;
        for (const auto& p : v.pts) {
            if (!std::isfinite(p.pos) || !std::isfinite(p.y)) continue;
            x0 = (std::min)(x0, p.pos); x1 = (std::max)(x1, p.pos);
            y0 = (std::min)(y0, p.y - p.err); y1 = (std::max)(y1, p.y + p.err);
        }
        const double best = v.curve.Best();
        const bool bestIn = std::isfinite(best) && best >= x0 - 0.25 * (x1 - x0) && best <= x1 + 0.25 * (x1 - x0);
        if (bestIn) {
            x0 = (std::min)(x0, best); x1 = (std::max)(x1, best);
            const double yb = v.curve.At(best);
            if (std::isfinite(yb)) { y0 = (std::min)(y0, yb); y1 = (std::max)(y1, yb); }
        }
        if (v.band) { x0 = (std::min)(x0, v.bandPos - v.bandSigma); x1 = (std::max)(x1, v.bandPos + v.bandSigma); }
        if (v.haveEnds) { x0 = (std::min)(x0, (double)v.start); x1 = (std::max)(x1, (double)v.start);
                          x0 = (std::min)(x0, (double)v.end);   x1 = (std::max)(x1, (double)v.end); }
        if (!(x1 > x0)) { x0 -= 50; x1 += 50; }
        if (!(y1 > y0)) { const double d = std::fabs(y0) * 0.05 + 1e-6; y0 -= d; y1 += d; }
        { const double px = (x1 - x0) * 0.06; x0 -= px; x1 += px; }
        { const double py = (y1 - y0) * 0.08; y0 -= py; y1 += py; }
        if (!v.lowerBetter) y1 += (y1 - y0) * 0.10;   // room for the legend over a peak
        const bool legs = v.lowerBetter && v.fit.ok && v.fit.left.ok && v.fit.right.ok && std::isfinite(v.fit.crossPos) &&
                          v.fit.crossPos > x0 && v.fit.crossPos < x1;
        double crossY = NAN;
        if (legs) {
            crossY = v.fit.left.icpt + v.fit.left.slope * v.fit.crossPos;
            if (std::isfinite(crossY) && crossY > y0 - (y1 - y0) * 0.5 && crossY < y1 + (y1 - y0) * 0.5) {
                y0 = (std::min)(y0, crossY - (y1 - y0) * 0.03);
                y1 = (std::max)(y1, crossY + (y1 - y0) * 0.03);
            }
        }
        auto X = [&](double pos) { return px0 + (int)std::lround((pos - x0) / (x1 - x0) * (px1 - px0)); };
        auto Y = [&](double y) { return py1 - (int)std::lround((y - y0) / (y1 - y0) * (py1 - py0)); };

        // Grid and ticks.
        {
            const double ys = NiceStep(y1 - y0, 4);
            for (double t = std::ceil(y0 / ys) * ys; t <= y1 + 1e-12; t += ys) {
                const int yy = Y(t);
                g.Line(px0, yy, px1, yy, cGrid);
                g.Text(fNum, cDim, TickText(t, ys), 2, yy - 8, px0 - 6, yy + 8, one | DT_RIGHT);
            }
            const double xs = NiceStep(x1 - x0, (std::max)(2, (px1 - px0) / 110));
            for (double t = std::ceil(x0 / xs) * xs; t <= x1 + 1e-9; t += xs) {
                const int xx = X(t);
                g.Line(xx, py1, xx, py1 + 4, cDim);
                g.Text(fNum, cDim, TickText(t, xs), xx - 40, py1 + 4, xx + 40, py1 + 18, one | DT_CENTER);
            }
            g.Line(px0, py0, px0, py1, cGrid);
            g.Line(px0, py1, px1, py1, cDim);
        }
        HRGN clip = CreateRectRgn(px0 + 1, py0, px1, py1);
        SelectClipRgn(dc, clip);

        // The critical focus zone about the curve's best (else the run's
        // estimate): a faint band, its edges dotted, "CFZ" at its top.
        {
            const double c = std::isfinite(best) ? best : v.band ? v.bandPos : NAN;
            if (v.cfz.ok && std::isfinite(c)) {
                const int a = X(c - v.cfz.halfSteps), b = (std::max)(X(c + v.cfz.halfSteps), a + 2);
                g.Fill(a, py0, b, py1, Mix(cBg, cDim, 0.08));
                g.Line(a, py0, a, py1, Mix(cBg, cDim, 0.45), 1, true);
                g.Line(b, py0, b, py1, Mix(cBg, cDim, 0.45), 1, true);
                g.Text(fTiny, cDim, "CFZ", a - 30, py0 + 17, b + 30, py0 + 29, one | DT_CENTER);
            }
        }
        // A fine-tune's estimate: a band, its centre dashed.
        if (v.band) {
            g.Fill(X(v.bandPos - v.bandSigma), py0 + 14, (std::max)(X(v.bandPos + v.bandSigma), X(v.bandPos - v.bandSigma) + 2),
                   py1, Mix(cBg, cFit, 0.10));
            g.Line(X(v.bandPos), py0 + 14, X(v.bandPos), py1, Mix(cBg, cFit, 0.7), 1, true);
        }
        // The two trend lines, dashed, to where they meet.
        if (legs) {
            const COLORREF lc = Mix(cBg, cDim, 0.6);
            g.Line(X(x0), Y(v.fit.left.icpt + v.fit.left.slope * x0), X(v.fit.crossPos), Y(crossY), lc, 1, true);
            g.Line(X(v.fit.crossPos), Y(crossY), X(x1), Y(v.fit.right.icpt + v.fit.right.slope * x1), lc, 1, true);
            g.Dot(X(v.fit.crossPos), Y(crossY), 3, cBg, cDim, true);
        }
        // Joined steps, when there is no curve.
        if (v.joined) {
            std::vector<POINT> line;
            std::vector<vc::Point> src = vc::Live(v.agg.empty() ? v.pts : v.agg);
            if (src.size() < 2) {   // the run set its steps aside: join what it measured
                src = v.agg.empty() ? v.pts : v.agg;
                for (auto& p : src) p.dropped = false;
                src = vc::Live(src);
            }
            for (const auto& p : src) line.push_back({ X(p.pos), Y(p.y) });
            g.Poly(line, Mix(cBg, cDim, 0.75), 1, true);
        }
        // The fitted curve.
        if (v.curve.kind != vc::CurveKind::None) {
            std::vector<POINT> c;
            const int steps = (std::max)(60, (px1 - px0) / 2);
            for (int i = 0; i <= steps; ++i) {
                const double pos = x0 + (x1 - x0) * i / steps;
                const double y = v.curve.At(pos);
                if (std::isfinite(y)) c.push_back({ X(pos), Y(y) });
            }
            g.Poly(c, v.fitLine.clean ? cFit : Mix(cBg, cFit, 0.6), 2);
        }
        // Points and their bars, by the way the focuser came: OUT green, IN white.
        // Two visits at one step sit a hair apart so both show.
        const bool split = v.haveIn && v.haveOut;
        for (const auto& p : v.pts) {
            if (!std::isfinite(p.pos) || !std::isfinite(p.y)) continue;
            const int xx = X(p.pos) + (split ? (p.dir > 0 ? 2 : p.dir < 0 ? -2 : 0) : 0), yy = Y(p.y);
            const COLORREF pc = p.dir > 0 ? cOut : cIn;
            if (p.err > 0) {
                const int ya = Y(p.y + p.err), yb = Y(p.y - p.err);
                const COLORREF ec = Mix(cBg, pc, 0.55);
                g.Line(xx, ya, xx, yb, ec);
                g.Line(xx - 3, ya, xx + 4, ya, ec);
                g.Line(xx - 3, yb, xx + 4, yb, ec);
            }
            if (p.start)        g.Dot(xx, yy, 4, cBg, cFit, true);
            else if (p.dropped) g.Dot(xx, yy, 3, cBg, Mix(cBg, pc, 0.6), true);
            else                g.Dot(xx, yy, 3, pc, pc, false);
            if (p.clipped) {   // an amber cross over a clipped step
                g.Line(xx - 5, yy - 5, xx + 6, yy + 6, cAmber, 1);
                g.Line(xx - 5, yy + 5, xx + 6, yy - 6, cAmber, 1);
            }
        }
        // Each step's burst length, small over the axis, where there is room.
        {
            int lastX = -1000;
            for (const auto& p : v.pts) {
                if (!p.band || !(p.seconds > 0)) continue;
                const int xx = X(p.pos);
                if (xx - lastX < 30) continue;
                char b[24];
                std::snprintf(b, sizeof b, "%.1fs", p.seconds);
                g.Text(fTiny, cDim, b, xx - 20, py1 - 14, xx + 20, py1 - 2, one | DT_CENTER);
                lastX = xx;
            }
        }
        // The curve's best: a diamond, a dashed drop, its words.
        if (bestIn && best > x0 && best < x1) {
            const double yb = v.curve.At(best);
            const int xv = X(best), yv = Y(yb);
            g.Line(xv, yv, xv, py1, Mix(cBg, cFit, 0.7), 1, true);
            g.Diamond(xv, yv, 4, cFit);
            char b[64];
            std::snprintf(b, sizeof b, v.lowerBetter ? "fit minimum %.0f" : "fit peak %.0f", best);
            const bool right = xv < (px0 + px1) / 2;
            const int tx0 = right ? xv + 8 : xv - 160, tx1 = right ? xv + 160 : xv - 8;
            const int ty = v.lowerBetter ? yv - 24 : yv - 20;
            g.Text(fSmall, cFit, b, tx0, ty, tx1, ty + 16, one | (right ? DT_LEFT : DT_RIGHT));
        }
        if (v.band) {
            char b[64];
            std::snprintf(b, sizeof b, "run's estimate %.0f", v.bandPos);
            g.Text(fSmall, cFit, b, X(v.bandPos) - 90, py1 - 32, X(v.bandPos) + 90, py1 - 16, one | DT_CENTER);
        }
        g.Text(fSmall, cDim, vc::MetricLabel(v), px0 + 6, v.lowerBetter ? py1 - 18 : py0 + 2, px1,
               v.lowerBetter ? py1 - 2 : py0 + 18, one | DT_LEFT);
        // The legend, top right: which colour is which way.
        if (v.haveIn || v.haveOut) {
            int lx = px1 - 8;
            auto key = [&](const char* t, COLORREF c) {
                const int w = g.Width(fSmall, t);
                lx -= w;
                g.Text(fSmall, cDim, t, lx, py0 + 2, lx + w + 8, py0 + 18, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
                lx -= 10;
                g.Dot(lx + 4, py0 + 10, 3, c, c, false);
                lx -= 10;
            };
            if (v.haveIn) key("IN", cIn);
            if (v.haveOut) key("OUT", cOut);
        }
        SelectClipRgn(dc, nullptr);
        DeleteObject(clip);

        // Where the run began (dim) and where it left the focuser (accent).
        if (v.haveEnds) {
            g.Tri(X(v.start), py1, 4, cDim);
            g.Tri(X(v.end), py1, 4, cFit);
        }

        // ── the foot ──
        int fy = H - footH;
        for (const auto& L : rows) {
            int fx = 10;
            if (L.ends) {
                char b[64];
                g.Tri(fx + 4, fy + 13, 4, cDim);
                std::snprintf(b, sizeof b, "start %d", v.start);
                fx += 12 + g.Text(fBody, cText, b, fx + 11, fy, W, fy + lineH, one | DT_LEFT) + 14;
                g.Tri(fx + 4, fy + 13, 4, cFit);
                std::snprintf(b, sizeof b, "ended %d", v.end);
                fx += 12 + g.Text(fBody, cFit, b, fx + 11, fy, W, fy + lineH, one | DT_LEFT) + 16;
            }
            for (const auto& r : L.runs)
                fx += g.Text(L.f, r.c, r.text, fx, fy, W - 8, fy + lineH, one | DT_LEFT);
            fy += lineH;
        }
    }

    BitBlt(dst, rc.left, rc.top, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    DeleteObject(fHead); DeleteObject(fBody); DeleteObject(fSmall); DeleteObject(fNum); DeleteObject(fTiny);
}

} // namespace raduk::gui::vcurvepanel
