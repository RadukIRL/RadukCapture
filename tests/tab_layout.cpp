// tab_layout: phase 236.0 (roadmap 207.1, backlog 1.12). The panel's tabs
// under the view layout contract (core/TabLayout.h): every control and
// readout has one home, the readings the main view shows are left off the
// tabs, and the check that tests/scenarios/tabs.scn runs on each open tab
// finds what is outside the panel, what overlaps and what is clipped, and
// nothing else.
#include "core/TabLayout.h"
#include <cstdio>
#include <set>
#include <string>

using namespace raduk::core::tablayout;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static Box B(int id, const char* kind, const char* text, int l, int t, int r, int b, bool shows = true) {
    Box x; x.id = id; x.kind = kind; x.text = text; x.l = l; x.t = t; x.r = r; x.b = b; x.shows = shows;
    return x;
}

static const Entry* Find(const char* tab, const char* start) {
    for (const Entry& e : Table())
        if (std::string(e.tab) == tab && std::string(e.item).rfind(start, 0) == 0) return &e;
    return nullptr;
}

int main() {
    // ── The table ──
    {
        const auto p = TableProblems();
        for (const auto& s : p) std::printf("  table: %s\n", s.c_str());
        CHECK(p.empty());
        std::set<std::string> tabs;
        for (const Entry& e : Table()) tabs.insert(e.tab);
        for (const char* t : { "ALL", "CAMERA", "FOCUS", "MOUNT", "OUTPUT", "DEW" }) CHECK(tabs.count(t) == 1);
        CHECK(tabs.size() == 6);
        // The repeats 236.0 dropped stay dropped, each with its home named.
        const Entry* align = Find("CAMERA", "RGB ALIGN's shift");
        CHECK(align && !align->onTab && align->home == Home::ToolRow);
        const Entry* temp = Find("FOCUS", "The focuser's temperature");
        CHECK(temp && !temp->onTab && temp->home == Home::Dock);
        // RECORD is the foot's, on every tab.
        const Entry* rec = Find("ALL", "RECORD");
        CHECK(rec && rec->onTab && rec->home == Home::Foot);
        // Every entry says what it is.
        for (const Entry& e : Table()) {
            CHECK(e.item && *e.item);
            CHECK(std::string(KindName(e.kind)) != "?");
            CHECK(std::string(HomeName(e.home)) != "?");
        }
    }

    // ── The check: a clean tab fits ──
    {
        std::vector<Box> v = {
            B(1, "button", "CAMERA", 10, 4, 110, 40),
            B(2, "button", "FOCUS", 112, 4, 212, 40),
            B(3, "static", "Gain", 10, 48, 86, 69),
            B(4, "slider", "", 88, 48, 470, 74),
            B(5, "edit", "100", 472, 48, 540, 74),
        };
        const Report r = Check(v, 543);
        CHECK(r.Fits());
        CHECK(r.controls == 5);
        const auto lines = Lines("CAMERA", r);
        CHECK(lines.size() == 1);
        CHECK(lines[0] == "[VIEW] tab CAMERA fits, 5 controls");
    }
    // Touching is not overlapping, and two pixels is rounding.
    {
        std::vector<Box> v = { B(1, "static", "A", 10, 10, 100, 31), B(2, "edit", "B", 10, 31, 100, 59),
                               B(3, "edit", "C", 98, 10, 200, 31) };
        CHECK(Check(v, 543).Fits());
    }
    // Two labels with words on the same pixels: the MOUNT tab's acquisition
    // line and SKYMAP LOCKED before 236.0.
    {
        std::vector<Box> v = { B(7, "static", "PLANET LOCK ACTIVE", 110, 200, 417, 221),
                               B(8, "static", "SKYMAP LOCKED", 110, 200, 313, 221) };
        const Report r = Check(v, 543);
        CHECK(!r.Fits());
        CHECK(r.problems.size() == 1);
        CHECK(r.problems[0].find("overlap") == 0);
        CHECK(r.problems[0].find("SKYMAP LOCKED") != std::string::npos);
        const auto lines = Lines("MOUNT", r);
        CHECK(lines.size() == 2);
        CHECK(lines[0].find("[VIEW] tab MOUNT DOES NOT FIT, 1 problems in 2 controls") == 0);
        CHECK(lines[1].find("[VIEW] tab MOUNT: overlap") == 0);
    }
    // ... but an empty label under another one shows nothing, so it is not one.
    {
        std::vector<Box> v = { B(7, "static", "PLANET LOCK ACTIVE", 110, 200, 417, 221),
                               B(8, "static", "", 110, 200, 313, 221, false) };
        CHECK(Check(v, 543).Fits());
    }
    // Past the panel's right edge (behind the scroll bar).
    {
        std::vector<Box> v = { B(1, "button", "GO TO", 450, 10, 560, 40) };
        const Report r = Check(v, 543);
        CHECK(!r.Fits());
        CHECK(r.problems[0].find("outside the panel") == 0);
    }
    // Text past its box, from gui/TextFitCheck's measure.
    {
        Box b = B(1, "button", "AUTO FOCUS: NOT NOW", 10, 10, 120, 40);
        b.clipW = 30;
        const Report r = Check({ b }, 543);
        CHECK(!r.Fits());
        CHECK(r.problems[0].find("clipped") == 0);
        Box ok = b; ok.clipW = 1;   // a pixel is not a clip (TextFit.h's slack)
        CHECK(Check({ ok }, 543).Fits());
    }
    // A control with no size (destroyed, or not laid out) is not counted.
    {
        std::vector<Box> v = { B(1, "button", "X", 10, 10, 10, 40), B(2, "button", "Y", 10, 10, 100, 40) };
        const Report r = Check(v, 543);
        CHECK(r.Fits());
        CHECK(r.controls == 1);
    }

    // ── 236.1: the other windows ──
    {
        std::set<std::string> wins;
        for (const WindowEntry& e : WindowTable()) {
            wins.insert(e.window);
            CHECK(e.region && *e.region);
            CHECK(e.holds && *e.holds);
        }
        // The UI spec's 4.7, and the Mount Control window, each listed.
        for (const char* w : { "Sky map", "GoTo", "Moon map", "Telemetry deck", "Mount Control",
                               "Object panel", "Help, AI chat, Tools, Databases, Settings" })
            CHECK(wins.count(w) == 1);
        // The window's verdict reads as the tab's does.
        std::vector<Box> v = { B(1, "button", "GO TO", 10, 10, 100, 40), B(2, "button", "ADD TO PLAN", 50, 10, 200, 40) };
        const auto lines = Lines("window", "GoTo", Check(v, 400));
        CHECK(lines.size() == 2);
        CHECK(lines[0] == "[VIEW] window GoTo DOES NOT FIT, 1 problems in 2 controls");
        CHECK(lines[1].find("[VIEW] window GoTo: overlap") == 0);
        CHECK(Lines("window", "Help", Check({ B(1, "edit", "", 0, 0, 300, 400) }, 300))[0] ==
              "[VIEW] window Help fits, 1 controls");
    }

    if (fails) { std::printf("tab_layout: %d FAILED\n", fails); return 1; }
    std::printf("tab_layout: all passed (%zu entries in the table)\n", Table().size());
    return 0;
}
