#pragma once
// ============================================================
// wiring/WireObjectPanel.h -- architecture A1.2e (backlog 1.11): the
// object panel's window and its keys, out of RunApp
// ============================================================
//
// docs/ARCHITECTURE-PLAN.md section 7, A1.2. RunApp calls WireObjectPanel
// right after building the panel and its DestroyHere, and
// WireObjectPanelKeys where the key handlers stood. Its content, set each
// pass in the render loop, and its rotating facts stay in RunApp for now.
// The handlers capture references (the window, the panel): they refer to
// the shell's objects.
//
// Composition root, compiled in main.cpp's translation unit: see
// wiring/WireWebSocket.h. Between the markers, RunApp's lines unchanged
// (tools/move_check.py).
// ============================================================

// Phase 92: hidden until Shift+I.
static void WireObjectPanel(raduk::AppShell& s) {
    raduk::gui::Window& window = s.window.get();
    raduk::gui::ObjectPanel& objectPanel = s.objectPanel.get();
    // move_check: moved from RunApp
    objectPanel.Create(window.Handle(), 240, 240, 1100, 700);
    // The sink is wired further down, where `preview` exists.
    // move_check: end
}

// Shift+I shows or hides it; its fullscreen chord fills its screen or gives it back.
static void WireObjectPanelKeys(raduk::AppShell& s) {
    raduk::gui::Window& window = s.window.get();
    raduk::gui::ObjectPanel& objectPanel = s.objectPanel.get();
    // move_check: moved from RunApp
    window.SetObjectPanelToggleHandler([&]() {
        objectPanel.Toggle();
        Log("[OBJECT] panel %s\n", objectPanel.IsVisible() ? "on" : "off");
    });
    window.SetObjectPanelFullscreenHandler([&]() {
        if (!objectPanel.IsVisible()) objectPanel.Show();
        objectPanel.ToggleFullscreen();
    });
    // move_check: end
}
