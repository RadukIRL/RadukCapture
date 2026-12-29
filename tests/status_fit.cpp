// status_fit: status-bar fields never overlap; the least important go
// first when the bar is narrow (2026-11-24).
#include "core/StatusFit.h"
#include "core/StatusLine.h"
#include <cstdio>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    const std::vector<float> w = {40, 70, 80, 110, 230, 90, 300, 150, 90};
    const std::vector<int>   p = { 1,  2,  6,   7,   5,  4,   3,   2,  6};
    float all = 0; for (float x : w) all += x;
    all += 8 * 12.0f;
    auto k = FitByPriority(w, p, 12.0f, all);
    for (bool b : k) CHECK(b);                         // everything fits
    k = FitByPriority(w, p, 12.0f, all - 1.0f);         // one short: the last priority-7
    CHECK(!k[3]);
    for (size_t i = 0; i < k.size(); ++i) if (i != 3) CHECK(k[i]);
    k = FitByPriority(w, p, 12.0f, all - 150.0f);       // then the 6s, later first
    CHECK(!k[3] && !k[8] && k[2]);
    k = FitByPriority(w, p, 12.0f, 500.0f);             // narrow: only the most important
    float t = 0; int n = 0;
    for (size_t i = 0; i < k.size(); ++i) if (k[i]) { t += w[i]; ++n; }
    CHECK(t + 12.0f * (n - 1) <= 500.0f);
    CHECK(k[0] && k[1] && k[7]);                        // LIVE, FPS and the clock stay
    CHECK(!k[4] && !k[5]);
    k = FitByPriority(w, p, 12.0f, 10.0f);              // nothing fits: nothing drawn
    for (bool b : k) CHECK(!b);
    // 2026-12-27: the strip's fields (core/StatusLine.h), which the live
    // page's strip draws from too: the planet's profile, the capture's
    // numbers and the clock, each in its tone and priority.
    {
        using namespace raduk::core::statusline;
        raduk::core::SetTempUnit(raduk::core::TempUnit::F);
        Inputs in;
        in.fps = 38.25; in.drops = 0; in.roiW = 3840; in.roiH = 2160; in.bitDepth = 8;
        in.mountConn = true; in.ra = "12h 34m 56s"; in.dec = "+01 02 03"; in.tracking = "APP_LOCK";
        in.eafPos = 152600; in.sensorTemp = 15.0f; in.eafTemp = 10.0f;
        in.clock = L"22:41:00  \u00B7  05:41 UTC"; in.profileName = "Jupiter";
        in.liveText = "SHARING 3 viewers"; in.liveLight = 1;
        const auto f = Build(in);
        std::vector<std::wstring> texts;
        for (const auto& x : f) texts.push_back(x.text);
        CHECK(texts.size() == 10);
        CHECK(texts[0] == L"LIVE" && f[0].tone == Tone::Green && f[0].prio == 1);
        CHECK(texts[1] == L"SHARING 3 viewers" && f[1].tone == Tone::Green && f[1].id == Id::Live);
        CHECK(texts[2] == L"38.2 FPS" || texts[2] == L"38.3 FPS");
        CHECK(f[2].tone == Tone::Accent && f[2].prio == 2);
        CHECK(texts[3] == L"DROPS 0" && f[3].tone == Tone::Dim && f[3].prio == 6);
        CHECK(texts[4] == L"3840x2160 RAW8");
        CHECK(texts[5] == L"RA 12h 34m 56s  DEC +01 02 03  APP_LOCK");
        CHECK(texts[6] == L"EAF 152600");
        CHECK(texts[7] == L"CAM 59\u00B0F   FOC 50\u00B0F" || texts[7].find(L"CAM 59") == 0);
        CHECK(f[8].id == Id::Clock && f[8].right);
        CHECK(texts[9] == L"[Jupiter]" && f[9].right && f[9].tone == Tone::Accent);
        // What the view's dock and panel carry leaves the strip.
        in.dockFps = true; in.panelFocus = true; in.panelTemps = true; in.drops = 2;
        const auto g = Build(in);
        bool fps = false, eaf = false, temps = false;
        for (const auto& x : g) { fps |= x.id == Id::Fps; eaf |= x.id == Id::Focuser; temps |= x.id == Id::Temps; }
        CHECK(!fps && !eaf && !temps);
        for (const auto& x : g) if (x.id == Id::Drops) CHECK(x.tone == Tone::Amber && x.prio == 3);
        // Phase 238.0: the open MOUNT tab is RA and Dec's home; the strip
        // carries them again when it closes.
        {
            Inputs m = in; m.panelMount = true;
            bool mount = false;
            for (const auto& x : Build(m)) mount |= x.id == Id::Mount;
            CHECK(!mount);
            m.panelMount = false;
            for (const auto& x : Build(m)) mount |= x.id == Id::Mount;
            CHECK(mount);
        }        // As JSON for the live page, in the app's Theme colours.
        const uint32_t rgb[6] = { 0xE2E2DF, 0x8FA7C4, 0x8E9096, 0x7DB38E, 0xD9A441, 0xE5484D };
        const std::string j = ToJson(f, rgb);
        CHECK(j.rfind("[[\"LIVE\",\"7DB38E\",1,false,1],[\"SHARING 3 viewers\",\"7DB38E\",2,false,3],", 0) == 0);
        CHECK(j.find("[\"[Jupiter]\",\"8FA7C4\",6,true,12]]") != std::string::npos);
        CHECK(j.find("\xC2\xB7") != std::string::npos);   // the clock's middle dot, as UTF-8
    }

    std::printf("status_fit: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
