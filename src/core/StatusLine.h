#pragma once
// ============================================================
// StatusLine.h -- the status strip's fields, worked out once (2026-12-27)
//
// The owner, 2026-12-27: "the viewer on the website should be just like
// the viewer on my monitor. Show the name of the planet and telemetry from
// the capture at the bottom of the view." The strip along the bottom of the
// viewer (gui/StatusBar.h) is where the app shows them: the target's
// profile in brackets, the frame rate, drops, the format, the mount, the
// focuser and its battery, the temperatures and the clock.
//
// So the fields are decided here, in one pure function, and both places
// draw from it: the app's strip, and the live page's strip under the
// picture (the app sends the fields with the deck's feed). What a field
// says, its colour's role and when it gives way are the same in both, by
// construction. The colours themselves are the app's Theme, resolved by
// the app before sending.
//
// Pure, no Windows: tests/status_fit.cpp holds it to the strip's rules.
// ============================================================

#include <cstdio>
#include <string>
#include <vector>

#include "EafLink.h"   // EafBatteryShade
#include "TempText.h"

namespace raduk::core::statusline {

// The colour's role; the strip maps it to its brush, the live page to the
// Theme colour the app sends.
enum class Tone { Text, Accent, Dim, Green, Amber, Red };

// Which field it is (the strip's tip key, and the page's clock).
enum class Id { Solar, Mode, Flights, Live, Fps, Drops, Format, Mount, Focuser, EafBattery, Temps, Clock, Profile };

struct Field {
    std::wstring text;
    Tone tone = Tone::Text;
    int prio = 0;          // lower is kept longer (core/StatusFit.h FitByPriority)
    bool right = false;    // drawn from the right edge inward
    Id id = Id::Mode;
};

struct Inputs {
    bool solar = false, emulator = false;
    std::string flightsText; int flightsLight = 0;   // 0 off, 1 green, 2 red
    std::string liveText;    int liveLight = 0;      // 1 green, 2 red, 3 amber
    bool dockFps = false;                            // the view's dock shows the frame rate
    double fps = 0.0;
    int drops = 0;
    int roiW = 0, roiH = 0, bitDepth = 8;
    bool mountConn = false;
    std::string ra, dec, tracking;
    int eafPos = -1;
    bool eafMoving = false;
    bool panelFocus = false, panelTemps = false;     // the view's panel shows these
    bool panelMount = false;                         // 236.0: the open MOUNT tab shows RA, Dec, TRK
    std::string eafLink; int eafBattery = -1;
    float sensorTemp = 0.0f, eafTemp = 0.0f;
    std::wstring clock;                              // core/ClockText.h ClockLine
    std::string profileName;
};

// The fields, in the strip's order. Each reading has one home on the main
// view (phase 207.0): the frame rate leaves the strip while the dock shows
// it, the focuser's position and the temperatures while the panel does.
inline std::vector<Field> Build(const Inputs& in) {
    std::vector<Field> f;
    wchar_t buf[256];
    if (in.solar) f.push_back({ L"SOLAR SESSION", Tone::Red, 0, false, Id::Solar });
    f.push_back({ in.emulator ? L"EMU" : L"LIVE", in.emulator ? Tone::Amber : Tone::Green, 1, false, Id::Mode });
    if (!in.flightsText.empty()) {
        // Priority 2, beside FPS: kept at every width but the narrowest.
        std::swprintf(buf, 64, L"%hs", in.flightsText.c_str());
        f.push_back({ buf, in.flightsLight == 1 ? Tone::Green : in.flightsLight == 2 ? Tone::Red : Tone::Dim, 2, false, Id::Flights });
    }
    if (!in.liveText.empty()) {
        // Priority 2 too: while sharing, whether it works matters.
        std::swprintf(buf, 64, L"%hs", in.liveText.c_str());
        f.push_back({ buf, in.liveLight == 1 ? Tone::Green : in.liveLight == 2 ? Tone::Red : Tone::Amber, 2, false, Id::Live });
    }
    if (!in.dockFps) {   // 207.0b: once on the view
        std::swprintf(buf, 64, L"%.1f FPS", in.fps);
        f.push_back({ buf, (in.fps > 30) ? Tone::Accent : Tone::Amber, 2, false, Id::Fps });
    }
    std::swprintf(buf, 64, L"DROPS %d", in.drops);
    f.push_back({ buf, (in.drops == 0) ? Tone::Dim : Tone::Amber, in.drops > 0 ? 3 : 6, false, Id::Drops });
    std::swprintf(buf, 64, (in.bitDepth == 16) ? L"%dx%d RAW16" : L"%dx%d RAW8", in.roiW, in.roiH);
    f.push_back({ buf, Tone::Text, 7, false, Id::Format });
    if (in.mountConn && !in.panelMount) {   // 236.0: the MOUNT tab, while open
        std::swprintf(buf, 256, L"RA %hs  DEC %hs  %hs", in.ra.c_str(), in.dec.c_str(), in.tracking.c_str());
        f.push_back({ buf, Tone::Text, 3, false, Id::Mount });
    }
    if (in.eafPos >= 0 && (!in.panelFocus || in.eafMoving)) {   // 207.0: once on the view
        if (in.panelFocus) std::swprintf(buf, 64, L"EAF MOVING");
        else std::swprintf(buf, 64, L"EAF %d%ls", in.eafPos, in.eafMoving ? L"  MOVING" : L"");
        f.push_back({ buf, in.eafMoving ? Tone::Amber : Tone::Text, 4, false, Id::Focuser });
    }
    // Phase 222: the battery, so the owner knows when to plug it in; BT
    // while it runs on Bluetooth. Only from a reading, never guessed.
    if (!in.eafLink.empty() && (in.eafBattery >= 0 || in.eafLink == "Bluetooth")) {
        const bool bt = in.eafLink == "Bluetooth";
        if (in.eafBattery >= 0) std::swprintf(buf, 64, L"EAF %ls %d%%", bt ? L"BT" : L"BAT", in.eafBattery);
        else                    std::swprintf(buf, 64, L"EAF BT");
        const int shade = EafBatteryShade(in.eafBattery);
        f.push_back({ buf, shade == 2 ? Tone::Red : shade == 1 ? Tone::Amber : (bt ? Tone::Accent : Tone::Text),
                      shade > 0 ? 2 : 4, false, Id::EafBattery });
    }
    if (!in.panelTemps) {   // 207.0: the panel's TEMP keys say these when it shows
        std::wstring t = L"CAM " + Temp(in.sensorTemp);   // 2026-12-15: the unit in Settings
        if (in.eafPos >= 0) t += L"   FOC " + Temp(in.eafTemp);
        f.push_back({ t, Tone::Dim, 5, false, Id::Temps });
    }
    f.push_back({ in.clock, Tone::Text, 2, true, Id::Clock });
    if (!in.profileName.empty()) {
        std::swprintf(buf, 128, L"[%hs]", in.profileName.c_str());
        f.push_back({ buf, Tone::Accent, 6, true, Id::Profile });
    }
    return f;
}

// The fields as JSON for the live page: [[text, "RRGGBB", prio, right, id],
// ...], each tone resolved to the app's Theme colour by the caller
// (toneRgb[Tone], 0xRRGGBB), so the page draws exactly the strip's colours.
inline std::string ToJson(const std::vector<Field>& fields, const uint32_t toneRgb[6]) {
    std::string o = "[";
    bool first = true;
    for (const auto& f : fields) {
        if (!first) o += ',';
        first = false;
        o += "[\"";
        for (wchar_t wc : f.text) {
            const uint32_t ch = (uint32_t)wc;
            if (ch == '"' || ch == '\\') { o += '\\'; o += (char)ch; }
            else if (ch < 0x20) continue;
            else if (ch < 0x80) o += (char)ch;
            else if (ch < 0x800) { o += (char)(0xC0 | (ch >> 6)); o += (char)(0x80 | (ch & 0x3F)); }
            else { o += (char)(0xE0 | ((ch >> 12) & 0x0F)); o += (char)(0x80 | ((ch >> 6) & 0x3F)); o += (char)(0x80 | (ch & 0x3F)); }
        }
        char b[64];
        std::snprintf(b, sizeof(b), "\",\"%06X\",%d,%s,%d]", (unsigned)(toneRgb[(int)f.tone] & 0xFFFFFF), f.prio,
                      f.right ? "true" : "false", (int)f.id);
        o += b;
    }
    return o + "]";
}

}  // namespace raduk::core::statusline
