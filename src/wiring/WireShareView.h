#pragma once
// ============================================================
// wiring/WireShareView.h -- architecture A1.2d (backlog 1.11): the share
// view's window and its keys, out of RunApp
// ============================================================
//
// docs/ARCHITECTURE-PLAN.md section 7, A1.2. RunApp calls WireShareView
// right after building the view and its DestroyHere, and WireShareViewKeys
// where the key handlers stood. The render loop's Present and caption, and
// the dashboard's SHARE VIEW command, stay in RunApp's loop and drain until
// the tick list (A1.k) and the command table (A1.c). The handlers capture
// references (the window, the view): they refer to the shell's objects.
//
// Composition root, compiled in main.cpp's translation unit: see
// wiring/WireWebSocket.h. Between the markers, RunApp's lines unchanged
// (tools/move_check.py).
// ============================================================

// Phase 89: hidden until Shift+V.
static void WireShareView(raduk::AppShell& s) {
    raduk::gui::Window& window = s.window.get();
    raduk::gui::ShareView& shareView = s.shareView.get();
    // move_check: moved from RunApp
    shareView.Create(window.Handle(), 200, 200, 1280, 720);
    // move_check: end
}

// Shift+V shows or hides it; Ctrl+Shift+V fills its screen or gives it back.
static void WireShareViewKeys(raduk::AppShell& s) {
    raduk::gui::Window& window = s.window.get();
    raduk::gui::ShareView& shareView = s.shareView.get();
    // move_check: moved from RunApp
    window.SetShareViewToggleHandler([&]() {
        shareView.Toggle();
        Log("[SHARE] view %s\n", shareView.IsVisible() ? "on" : "off");
    });
    // Ctrl+Shift+V. The view is borderless on a screen nobody works
    // at, so the way back to a window it can be dragged by has to be
    // reachable from the screen the owner IS at.
    window.SetShareViewFullscreenHandler([&]() {
        if (!shareView.IsVisible()) shareView.Show();
        shareView.ToggleFullscreen();
        Log("[SHARE] view %s\n",
            shareView.IsFullscreen() ? "filling its screen" : "windowed");
    });
    // move_check: end
}
