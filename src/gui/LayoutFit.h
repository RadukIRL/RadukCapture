#pragma once
// Phase 236.0 and 236.1 (roadmap 207.1, backlog 1.12): a window's controls,
// measured, for core/TabLayout.h to judge.
//
// Boxes() lists a window's visible child controls: where each is in that
// window's client area, what kind it is, its words, whether it has anything
// to show (an empty label does not; an owner-drawn picture does) and, from
// gui/TextFitCheck.h, how far its text runs past its box. The panel's open
// tab (ControlPanel::TabFitLines) and every other studio window (the
// scenario press VIEW:WINDOWS) are measured with it.
//
// Only the children of the one window are compared with each other: a
// control inside another control (a list view's header) is that control's
// business, and Windows draws it there by construction.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include "TextFitCheck.h"
#include "../core/TabLayout.h"

namespace raduk::gui::layoutfit {

inline std::vector<raduk::core::tablayout::Box> Boxes(HWND parent) {
    namespace tl = raduk::core::tablayout;
    std::vector<tl::Box> boxes;
    if (!parent) return boxes;
    struct Ctx { HWND parent; std::vector<tl::Box>* out; };
    Ctx ctx{ parent, &boxes };
    EnumChildWindows(parent, [](HWND h, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        if (GetParent(h) != c->parent || !IsWindowVisible(h)) return TRUE;
        RECT r{};
        GetWindowRect(h, &r);
        MapWindowPoints(nullptr, c->parent, reinterpret_cast<POINT*>(&r), 2);
        wchar_t cls[64] = {};
        GetClassNameW(h, cls, 64);
        tl::Box b;
        b.id = GetDlgCtrlID(h);
        b.l = r.left; b.t = r.top; b.r = r.right; b.b = r.bottom;
        const std::wstring text = raduk::gui::textfit::TextOf(h);
        b.text = raduk::gui::textfit::Utf8(text);
        const LONG st = (LONG)GetWindowLongPtrW(h, GWL_STYLE);
        if (_wcsicmp(cls, L"Static") == 0) {
            // A label with no words shows nothing; an owner-drawn block
            // (a drawn picture, a section header) does.
            b.kind = "static";
            b.shows = !text.empty() || (st & SS_TYPEMASK) == SS_OWNERDRAW;
        } else if (_wcsicmp(cls, L"Button") == 0) {
            b.kind = (st & BS_TYPEMASK) == BS_GROUPBOX ? "group" : "button";
            // A group box frames the controls inside it on purpose.
            if (b.kind == "group") b.shows = false;
        } else if (_wcsicmp(cls, L"Edit") == 0) {
            b.kind = "edit";
        } else if (_wcsicmp(cls, L"ComboBox") == 0) {
            b.kind = "combo";
        } else if (_wcsicmp(cls, TRACKBAR_CLASSW) == 0) {
            b.kind = "slider";
        } else {
            b.kind = raduk::gui::textfit::Utf8(cls);
        }
        c->out->push_back(b);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    // The text: TextFit.h's verdict on each measured control, by its id.
    for (const auto& it : raduk::gui::textfit::MeasureChildren(parent, "window")) {
        const auto v = raduk::core::textfit::Judge(it);
        if (!v.clipped) continue;
        for (auto& b : boxes)
            if (b.id == it.id && b.text == it.text) { b.clipW = v.overW; b.clipH = v.overH; break; }
    }
    return boxes;
}

// The verdict on one window: its own children against its client width.
inline raduk::core::tablayout::Report Judge(HWND parent) {
    RECT cr{};
    GetClientRect(parent, &cr);
    return raduk::core::tablayout::Check(Boxes(parent), (int)cr.right);
}

} // namespace raduk::gui::layoutfit
