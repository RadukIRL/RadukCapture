#pragma once
// ============================================================
//  TabLayout.h -- phase 238.0 (roadmap 207.1, backlog 1.12, OS-4):
//  the panel's tabs under the view layout contract
//
//  The owner, 2026-12-19: "be intent driven with the redesign. We have lots
//  of other features that overlap into the UI. Clip. Ghost. the Reticle.
//  and eventually the other tabs too." And: "Tabs after release".
//
//  docs/View-Layout-Contract.md gave every overlay and readout on the main
//  view one home (207.0c). This does the same for the panel's five tabs:
//
//    Table()  every control and readout on CAMERA, FOCUS, MOUNT, OUTPUT and
//             DEW, its kind and its one home. A reading that the main view
//             already shows (the dock, the tool row's chips) is not repeated
//             on a tab; where a tab showed one, the tab now leaves it out.
//             A reading only an open tab shows (RA and Dec on MOUNT) the
//             status strip leaves out while that tab is open, as it does for
//             the dock's readings (207.0): dock first, then the open tab,
//             then the strip.
//    Check()  the measured test of an open tab: every control inside the
//             panel's width, no two controls with something to show on the
//             same pixels, and no clipped text. The scenario step `tab NAME`
//             logs its verdict as "[VIEW] tab NAME fits, N controls" or
//             "[VIEW] tab NAME DOES NOT FIT", one line per problem after it
//             (tests/scenarios/tabs.scn, a CI gate).
//
//  Pure: no Windows. tests/tab_layout.cpp.
// ============================================================

#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core::tablayout {

// What a thing on a tab is (the contract's five kinds, plus the control).
enum class Kind {
    Control,      // something pressed, dragged or typed into
    Value,        // a control's own setting or state, beside it (the gain box)
    ViewState,    // what the main view is showing (zoom, night vision)
    Measurement,  // a figure measured from the sky or the rig
    DeviceState,  // what a device or the session is doing
    Notice,       // a message that comes and goes
};

// Where its one home is.
enum class Home {
    Tab,       // the tab it is on
    Dock,      // the main view's dock (histogram, sharpness, telemetry panel)
    ToolRow,   // the main view's tool row (a view-state chip)
    Strip,     // the status strip
    Foot,      // the panel's fixed foot, on every tab
};

struct Entry {
    const char* tab;      // CAMERA, FOCUS, MOUNT, OUTPUT, DEW, or ALL
    const char* item;     // what it is, in the owner's words where he has them
    Kind kind;
    Home home;
    bool onTab;           // drawn on the tab (false: the tab leaves it out)
    const char* note;     // why, where it is not obvious
};

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Control:     return "control";
        case Kind::Value:       return "value";
        case Kind::ViewState:   return "view state";
        case Kind::Measurement: return "measurement";
        case Kind::DeviceState: return "device state";
        case Kind::Notice:      return "notice";
    }
    return "?";
}
inline const char* HomeName(Home h) {
    switch (h) {
        case Home::Tab:     return "tab";
        case Home::Dock:    return "dock";
        case Home::ToolRow: return "tool row";
        case Home::Strip:   return "strip";
        case Home::Foot:    return "foot";
    }
    return "?";
}

// Every control and readout on the panel's tabs, top to bottom, as of
// phase 238.0. docs/View-Layout-Contract.md prints the same table.
inline const std::vector<Entry>& Table() {
    using K = Kind; using H = Home;
    static const std::vector<Entry> t = {
        { "ALL",    "The five tab buttons", K::Control, H::Tab, true, "" },
        { "ALL",    "RECORD", K::Control, H::Foot, true, "the fixed foot (phase 120), found in one place with any tab open" },

        { "CAMERA", "FULL, 1920, 1280, 640, 480", K::Control, H::Tab, true, "the lit button is the frame size; the strip names it" },
        { "CAMERA", "8b, 16b", K::Control, H::Tab, true, "" },
        { "CAMERA", "FRAME", K::Control, H::Tab, true, "" },
        { "CAMERA", "ZOOM, FULLSCR", K::Control, H::Tab, true, "the button names the zoom it is on; the tool row's ZOOM chip is the view state" },
        { "CAMERA", "RGB ALIGN, and its Manual slider", K::Control, H::Tab, true, "one row since 238.0" },
        { "CAMERA", "RGB ALIGN's shift (\"ALIGN +2 px\")", K::ViewState, H::ToolRow, false, "the tool row's RGB ALIGN chip shows the same shift; the button lights while it is on" },
        { "CAMERA", "FX, NIGHT, CH", K::Control, H::Tab, true, "each names its choice; the tool row's chips are the view states" },
        { "CAMERA", "DARK, FLAT, CLEAR", K::Control, H::Tab, true, "" },
        { "CAMERA", "The calibration line", K::Value, H::Tab, true, "what DARK and FLAT hold; nowhere else" },
        { "CAMERA", "Black, White", K::Control, H::Tab, true, "" },
        { "CAMERA", "The stretch line (\"Stretch: auto 12-240\")", K::Value, H::Tab, true, "the sliders' numbers; the chip says only that the view is stretched" },
        { "CAMERA", "Gain, Exposure, Gamma, WB Red, WB Blue, USB %", K::Control, H::Tab, true, "each with its box (its value)" },
        { "CAMERA", "The auto-exposure line", K::Value, H::Tab, true, "" },
        { "CAMERA", "AE", K::Control, H::Tab, true, "" },
        { "CAMERA", "The USB picture", K::Measurement, H::Tab, true, "no instrument on the main view shows it" },

        { "FOCUS",  "The focuser's position (the large number)", K::Value, H::Tab, true,
                    "the step buttons' own readout, kept at the owner's 2026-11-24 request; the dock's FOCUS key is its history" },
        { "FOCUS",  "The focuser's state line (READY, MOVING, the link)", K::DeviceState, H::Tab, true, "the tab's state; the strip keeps EAF MOVING" },
        { "FOCUS",  "The nine step buttons with STOP", K::Control, H::Tab, true, "" },
        { "FOCUS",  "MOVE TO and GO TO", K::Control, H::Tab, true, "" },
        { "FOCUS",  "The Last line", K::Value, H::Tab, true, "what the last press did" },
        { "FOCUS",  "The focuser's temperature (TEMP)", K::Measurement, H::Dock, false, "the dock's TEMP lane carries FOC, the strip when the dock does not" },
        { "FOCUS",  "AUTO FOCUS", K::Control, H::Tab, true, "" },
        { "FOCUS",  "The autofocus line", K::Value, H::Tab, true, "" },
        { "FOCUS",  "The ADC figure", K::Measurement, H::Tab, true, "left out while the view's ADC box shows it (an ADC fitted)" },
        { "FOCUS",  "The filter the ADC figure assumes", K::Value, H::Tab, true, "" },

        { "MOUNT",  "CENTROID, LOCK, ROI, FOLLOW, DEROT WARN", K::Control, H::Tab, true, "" },
        { "MOUNT",  "The mount's name and connection", K::DeviceState, H::Tab, true, "" },
        { "MOUNT",  "Az, Alt, Drift", K::Measurement, H::Tab, true, "" },
        { "MOUNT",  "RA, Dec", K::Measurement, H::Tab, true, "the strip leaves its RA and DEC out while this tab is open" },
        { "MOUNT",  "MOUNT CTRL, CABLES OK, SETUP, READY", K::Control, H::Tab, true, "" },
        { "MOUNT",  "TRK (the tracking rate)", K::DeviceState, H::Tab, true, "the strip leaves its tracking word out with RA and DEC" },
        { "MOUNT",  "The acquisition line, or PLANET LOCK ACTIVE", K::DeviceState, H::Tab, true, "" },
        { "MOUNT",  "PLANET LOCK", K::Control, H::Tab, true, "" },
        { "MOUNT",  "SKYMAP LOCKED and its target", K::DeviceState, H::Tab, true, "its own row since 238.0 (it was drawn on the acquisition line)" },
        { "MOUNT",  "TGT and GOTO", K::Control, H::Tab, true, "" },
        { "MOUNT",  "POINT SOLVE -> SYNC", K::Control, H::Tab, true, "" },
        { "MOUNT",  "The GoTo line", K::Notice, H::Tab, true, "" },

        { "OUTPUT", "Target, LOAD, SAVE, EDIT", K::Control, H::Tab, true, "" },
        { "OUTPUT", "Prefix and the folder button", K::Control, H::Tab, true, "" },
        { "OUTPUT", "Type, and the format (SER, FITS, AVI)", K::Control, H::Tab, true, "" },
        { "OUTPUT", "The output folder, PLAY, TO SER", K::Control, H::Tab, true, "" },
        { "OUTPUT", "Frames or Sec, and the limit", K::Control, H::Tab, true, "" },
        { "OUTPUT", "RUNS and RUN", K::Control, H::Tab, true, "" },
        { "OUTPUT", "MIN SEEING and GATE", K::Control, H::Tab, true, "" },
        { "OUTPUT", "The recording line (REC, time left)", K::DeviceState, H::Tab, true, "the recording against its limit; nowhere else" },
        { "OUTPUT", "The recording's frames and drops", K::Measurement, H::Tab, true, "against the limit; the dock's FRAMES counts the camera's" },
        { "OUTPUT", "Data, TAKE TIFF", K::Control, H::Tab, true, "" },
        { "OUTPUT", "The last TIFF", K::Value, H::Tab, true, "" },
        { "OUTPUT", "NOTES", K::Control, H::Tab, true, "" },
        { "OUTPUT", "The storage picture (disk, RAM)", K::Measurement, H::Tab, true, "" },

        { "DEW",    "The dew picture", K::Measurement, H::Tab, true, "" },
        { "DEW",    "OFF, MANUAL, AUTO for each heater", K::Control, H::Tab, true, "" },
        { "DEW",    "POWER and AUTO LEVEL for each heater", K::Control, H::Tab, true, "" },
        { "DEW",    "12 V OUTPUT", K::Control, H::Tab, true, "" },
    };
    return t;
}

// The table's own rule, for the bench: a thing is on a tab exactly when its
// home is that tab (or the foot), and a control always is. Returns the
// entries that break it, empty when none do.
inline std::vector<std::string> TableProblems() {
    std::vector<std::string> out;
    const auto& t = Table();
    for (size_t i = 0; i < t.size(); ++i) {
        const Entry& e = t[i];
        const bool home = e.home == Home::Tab || e.home == Home::Foot;
        if (e.onTab && !home)
            out.push_back(std::string(e.tab) + ": " + e.item + " is on the tab but lives on the " + HomeName(e.home));
        if (!e.onTab && home)
            out.push_back(std::string(e.tab) + ": " + e.item + " lives on the tab but is not drawn");
        if (e.kind == Kind::Control && !e.onTab)
            out.push_back(std::string(e.tab) + ": " + e.item + " is a control and is not drawn");
        for (size_t j = 0; j < i; ++j)
            if (std::string(t[j].tab) == e.tab && std::string(t[j].item) == e.item)
                out.push_back(std::string(e.tab) + ": " + e.item + " is listed twice");
    }
    return out;
}

// ── The other windows (phase 238.1, the UI spec's 4.7) ──────────
//
// Each studio window's regions and what each holds, with the readings the
// panel or the main view also show named and placed. The same five kinds;
// a window adds one rule of its own (the note on its first row).

struct WindowEntry {
    const char* window;   // as the owner knows it
    const char* region;   // where in it
    const char* holds;    // what that region holds
    Kind kind;
    const char* note;     // the repeat it might be, and why it stays or goes
};

inline const std::vector<WindowEntry>& WindowTable() {
    using K = Kind;
    static const std::vector<WindowEntry> t = {
        { "Sky map", "The map", "Every object, the horizon, the scope's marker, labels on the objects", K::Measurement,
          "a label on the map is a mark: a name beside its object, nothing longer" },
        { "Sky map", "The selected object's card", "Its name, altitude, SLEW (FOLLOW for a satellite or NEO), CANCEL", K::Control,
          "a paragraph is the card's, never the map's" },
        { "Sky map", "The legend", "What each mark is, with the layer boxes (237.0)", K::Control, "" },
        { "Sky map", "The foot", "The time, the counts on the map, each source's age", K::DeviceState,
          "the data ages are FD-6's and shown only here" },
        { "Sky map", "NEXT LAUNCH and the site boxes", "The next launch; the site", K::Notice, "off the sky disc since 1.14c" },
        { "GoTo", "The tab header", "TONIGHT, PASSES and the other tabs", K::Control, "the action bar never moves between tabs" },
        { "GoTo", "The list", "Each target's altitude, events, seeing", K::Measurement, "a target's figures, shown nowhere else" },
        { "GoTo", "The action bar", "GO TO, ADD TO PLAN, the tab's own actions", K::Control, "" },
        { "Moon map", "The map", "The Moon, the frame's footprint, feature names", K::Measurement, "as the sky map: a name is a mark" },
        { "Moon map", "The header and the feature card", "The run's state; the selected feature", K::DeviceState, "" },
        { "Telemetry deck", "Its panels", "As built (212.0): one home per reading; WEATHER the sixth since 240.0, with its REFRESH", K::Measurement,
          "a window of its own on the spare screen; the main view's regions are unchanged; the weather window is no longer a window of its own (240.0)" },
        { "Mount Control", "The readout", "RA, Dec, TRK, ALT and AZ", K::Value,
          "the jog's own readout, as the focuser's number is the step buttons' (rule 3); it floats on another screen while you jog, where the MOUNT tab and the strip are not in view" },
        { "Mount Control", "The pad and its rows", "The rates, the arrows, STOP, LOCATE, PARK, HOME, SET HOME", K::Control, "" },
        { "Object panel", "The profile", "Size, altitude, central meridian, the Red Spot's next transit, moons", K::Measurement,
          "the Red Spot's line is also on the main view, from the same calculation, at the owner's request (215.0: \"always telling the viewer\")" },
        { "Help, AI chat, Tools, Databases, Settings", "Header and body", "Reference: words, choices, tools", K::Control,
          "no reading is shown here that the studio does not show first" },
    };
    return t;
}

// ── The measured check of an open tab ──────────────────────────

struct Box {
    int id = 0;
    std::string kind;      // "button", "static", "edit", "slider", ...
    std::string text;      // what it says (UTF-8); empty for a slider or a picture
    bool shows = true;     // has something to show (an empty label does not)
    int l = 0, t = 0, r = 0, b = 0;   // in the panel's client pixels
    int clipW = 0, clipH = 0;          // text past its box (gui/TextFitCheck), 0 when it fits
};

struct Report {
    int controls = 0;
    std::vector<std::string> problems;
    bool Fits() const { return problems.empty(); }
};

inline std::string Describe(const Box& b) {
    std::string t = b.text.size() > 40 ? b.text.substr(0, 37) + "..." : b.text;
    for (char& c : t) if (c == '\n' || c == '\r') c = ' ';
    char s[160];
    if (t.empty()) std::snprintf(s, sizeof s, "%s %d", b.kind.c_str(), b.id);
    else           std::snprintf(s, sizeof s, "%s %d \"%s\"", b.kind.c_str(), b.id, t.c_str());
    return s;
}

// A pixel or two either way is rounding and borders, not an overlap or a
// clip anyone sees (TextFit.h's slack is one pixel; a combo box's frame is
// two). Two controls overlap when they share more than `slack` pixels on
// both axes and both have something to show.
inline Report Check(const std::vector<Box>& boxes, int panelW, int slack = 2) {
    Report rep;
    for (const Box& b : boxes) {
        if (b.r <= b.l || b.b <= b.t) continue;
        ++rep.controls;
        char s[256];
        if (b.l < -slack || b.r > panelW + slack) {
            std::snprintf(s, sizeof s, "outside the panel: %s at %d to %d of %d",
                          Describe(b).c_str(), b.l, b.r, panelW);
            rep.problems.push_back(s);
        }
        if (b.clipW > 1 || b.clipH > 1) {
            std::snprintf(s, sizeof s, "clipped: %s (over %d px wide, %d px high)",
                          Describe(b).c_str(), b.clipW, b.clipH);
            rep.problems.push_back(s);
        }
    }
    for (size_t i = 0; i < boxes.size(); ++i) {
        const Box& a = boxes[i];
        if (!a.shows || a.r <= a.l || a.b <= a.t) continue;
        for (size_t j = i + 1; j < boxes.size(); ++j) {
            const Box& c = boxes[j];
            if (!c.shows || c.r <= c.l || c.b <= c.t) continue;
            const int ow = (a.r < c.r ? a.r : c.r) - (a.l > c.l ? a.l : c.l);
            const int oh = (a.b < c.b ? a.b : c.b) - (a.t > c.t ? a.t : c.t);
            if (ow > slack && oh > slack) {
                char s[320];
                std::snprintf(s, sizeof s, "overlap: %s and %s (%dx%d px)",
                              Describe(a).c_str(), Describe(c).c_str(), ow, oh);
                rep.problems.push_back(s);
            }
        }
    }
    return rep;
}

// The log lines: the verdict first, then one line per problem. `what` is
// "tab" for the panel's open tab, "window" for another window (238.1).
inline std::vector<std::string> Lines(const std::string& what, const std::string& name, const Report& r) {
    std::vector<std::string> out;
    char s[256];
    if (r.Fits()) std::snprintf(s, sizeof s, "[VIEW] %s %s fits, %d controls", what.c_str(), name.c_str(), r.controls);
    else std::snprintf(s, sizeof s, "[VIEW] %s %s DOES NOT FIT, %zu problems in %d controls",
                       what.c_str(), name.c_str(), r.problems.size(), r.controls);
    out.push_back(s);
    for (const auto& p : r.problems) out.push_back("[VIEW] " + what + " " + name + ": " + p);
    return out;
}
inline std::vector<std::string> Lines(const std::string& tab, const Report& r) { return Lines("tab", tab, r); }

} // namespace raduk::core::tablayout
