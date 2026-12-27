// ============================================================
// cloud/live-relay/deck/render.cpp -- the Telemetry deck, drawn in the
// cloud for the live page (2026-12-27)
//
// The owner, 2026-12-27: "Recreate the same telemetry panels though, and
// from here forward I want those maintained as the same. This way when I
// am at a star party I can just give people my website."
//
// So this is not a copy of the panels: it compiles the app's own deck
// code (core/ here is src/core, file for file, kept identical by
// tools/deck_sync.py --check in CI) and draws the reading StarMachine
// sent, the way gui/TelemetryDeck.h lays it out and tools/deck_mockup.py
// puts the mock-ups together. The text is drawn by the page, sharp at any
// size, as the window draws it with DirectWrite.
//
//   render W H < feed.json > out   (the relay's whole feed, core/DeckJson.h)
//
// out: one line of JSON (the layout, the header, the panel lines and every
// scene's labels, in deck pixels), a newline, then W*H*3 bytes of RGB:
// the panels and their 3D, without text. Exit 2 for a reading that does
// not parse; nothing is written then.
// ============================================================

#include "core/DeckJson.h"
#include "core/DeckLayout.h"
#include "core/Raster3D.h"
#include "core/TelemetryScene.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

using namespace raduk::core;

namespace {

std::string Esc(const std::wstring& w) {
    std::string o;
    for (wchar_t wc : w) {
        const uint32_t ch = (uint32_t)wc;
        if (ch == '"' || ch == '\\') { o += '\\'; o += (char)ch; }
        else if (ch < 0x20) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", ch); o += b; }
        else if (ch < 0x80) o += (char)ch;
        else if (ch < 0x800) { o += (char)(0xC0 | (ch >> 6)); o += (char)(0x80 | (ch & 0x3F)); }
        else { o += (char)(0xE0 | (ch >> 12)); o += (char)(0x80 | ((ch >> 6) & 0x3F)); o += (char)(0x80 | (ch & 0x3F)); }
    }
    return o;
}

std::string Hex(uint32_t rgb) {
    char b[8];
    std::snprintf(b, sizeof(b), "%06X", rgb & 0xFFFFFF);
    return b;
}

struct Rgb { uint8_t r, g, b; };

// The window's panel: a rounded box, filled, with a one-pixel outline
// (tools/deck_mockup.py: fill (18,19,22), outline (43,46,51)).
void RoundBox(std::vector<uint8_t>& px, int W, int H, float x0, float y0, float w, float h, float rad, Rgb fill, Rgb line) {
    const int xa = (std::max)(0, (int)x0), ya = (std::max)(0, (int)y0);
    const int xb = (std::min)(W, (int)(x0 + w + 0.5f)), yb = (std::min)(H, (int)(y0 + h + 0.5f));
    for (int y = ya; y < yb; ++y)
        for (int x = xa; x < xb; ++x) {
            const float cx = (std::max)(x0 + rad, (std::min)((float)x + 0.5f, x0 + w - rad));
            const float cy = (std::max)(y0 + rad, (std::min)((float)y + 0.5f, y0 + h - rad));
            const float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d > rad) continue;
            const Rgb c = d > rad - 1.0f ? line : fill;
            uint8_t* p = &px[((size_t)y * W + x) * 3];
            p[0] = c.r; p[1] = c.g; p[2] = c.b;
        }
}

bool InRound(float x, float y, float w, float h, float rad) {
    const float cx = (std::max)(rad, (std::min)(x, w - rad));
    const float cy = (std::max)(rad, (std::min)(y, h - rad));
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= rad * rad;
}

}  // namespace

int main(int argc, char** argv) {
    int W = argc > 2 ? std::atoi(argv[1]) : 1600;
    int H = argc > 2 ? std::atoi(argv[2]) : 900;
    if (W < 640 || W > 2560 || H < 400 || H > 1600) { std::fprintf(stderr, "size out of range\n"); return 1; }
    std::string text((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
    if (text.size() > 2 * 1024 * 1024) { std::fprintf(stderr, "reading too large\n"); return 2; }
    deckscene::Data d;
    float skyYaw = 0.0f;
    if (!deckjson::FeedToData(text, d, &skyYaw)) { std::fprintf(stderr, "reading does not parse\n"); return 2; }

    const auto L = decklayout::Decide((float)W, (float)H, -1);
    std::vector<uint8_t> px((size_t)W * H * 3);
    for (size_t i = 0; i < px.size(); i += 3) { px[i] = 12; px[i + 1] = 13; px[i + 2] = 15; }
    const Rgb panel{ 18, 19, 22 }, edge{ 43, 46, 51 };
    RoundBox(px, W, H, L.header.x, L.header.y, L.header.w, L.header.h, 6.0f, panel, edge);

    std::string meta = "{";
    char b[256];
    std::snprintf(b, sizeof(b), "\"W\":%d,\"H\":%d,\"textPx\":%.0f,\"titlePx\":%.0f,\"bigPx\":%.0f,\"gap\":%.0f,\"pad\":%.0f,"
                  "\"header\":[%.0f,%.0f,%.0f,%.0f],",
                  W, H, L.textPx, L.titlePx, L.bigPx, L.gap, L.pad, L.header.x, L.header.y, L.header.w, L.header.h);
    meta += b;
    meta += "\"head\":[";
    bool first = true;
    for (const auto& h : deckscene::Header(d, deckjson::ClockAt(d.nowMs, d.offsetMin))) {
        if (!first) meta += ',';
        first = false;
        meta += "{\"text\":\"" + Esc(h.text) + "\",\"rgb\":\"" + Hex(h.rgb) + "\",\"big\":" + (h.big ? "true" : "false") +
                ",\"dot\":" + (h.dot ? "true" : "false") + "}";
    }
    meta += "],\"lines\":[";
    first = true;
    for (const auto& l : d.panel.lines) {
        if (!first) meta += ',';
        first = false;
        meta += "{\"text\":\"" + Esc(l.text) + "\",\"rgb\":\"" + Hex(deckscene::ToneRgb(l.tone)) + "\"}";
    }
    meta += "],\"scenes\":[";
    first = true;
    for (int s = 0; s < decklayout::kScenes; ++s) {
        const auto& box = L.scene[s];
        if (box.Empty()) continue;
        RoundBox(px, W, H, box.x, box.y, box.w, box.h, 8.0f, panel, edge);
        const auto v = decklayout::ViewOf(L, box);
        r3d::Canvas c;
        c.Resize((int)v.w, (int)v.h);
        deckscene::Style st;
        st.textH = L.textPx; st.smallH = L.titlePx; st.bigH = decklayout::BigPxFor(L, v.w);
        deckscene::View view;
        // SKY AND MOUNT stands where the app's does, and never sways (2026-12-27).
        if (s == decklayout::Sky) { view.sway = false; view.yaw = skyYaw; }
        const auto o = deckscene::Draw(s, c, d, 20.0, view, st);
        // The scene's picture, its corners rounded as the window's.
        for (int y = 0; y < c.H(); ++y)
            for (int x = 0; x < c.W(); ++x) {
                const int X = (int)v.x + x, Y = (int)v.y + y;
                if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
                if (!InRound(x + 0.5f, y + 0.5f, (float)c.W(), (float)c.H(), 8.0f)) continue;
                const uint32_t p = c.Pixels()[(size_t)y * c.W() + x];
                uint8_t* q = &px[((size_t)Y * W + X) * 3];
                q[0] = (uint8_t)(p >> 16); q[1] = (uint8_t)(p >> 8); q[2] = (uint8_t)p;
            }
        if (!first) meta += ',';
        first = false;
        std::snprintf(b, sizeof(b), "{\"key\":\"%d\",\"title\":\"", s + 1);
        meta += b;
        meta += Esc(decklayout::SceneTitle(s));
        std::snprintf(b, sizeof(b), "\",\"box\":[%.0f,%.0f,%.0f,%.0f],\"view\":[%.0f,%.0f,%.0f,%.0f],\"big\":%.0f,\"labels\":[",
                      box.x, box.y, box.w, box.h, v.x, v.y, v.w, v.h, st.bigH);
        meta += b;
        bool lf = true;
        for (const auto& l : o.labels) {
            if (!lf) meta += ',';
            lf = false;
            std::snprintf(b, sizeof(b), "[%.1f,%.1f,\"%s\",%.2f,%d,%d,\"", l.x, l.y, Hex(l.rgb).c_str(), l.alpha, (int)l.align, (int)l.size);
            meta += b;
            meta += Esc(l.text) + "\"]";
        }
        meta += "]}";
    }
    meta += "]}\n";
    std::fwrite(meta.data(), 1, meta.size(), stdout);
    std::fwrite(px.data(), 1, px.size(), stdout);
    std::fflush(stdout);
    return 0;
}
