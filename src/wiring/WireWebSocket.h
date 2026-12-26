#pragma once
// ============================================================
// wiring/WireWebSocket.h -- architecture A1.2a and A1.2c (backlog 1.11):
// the WebSocket server's access token and start, and its command wiring,
// out of RunApp
// ============================================================
//
// docs/ARCHITECTURE-PLAN.md section 7, A1.2. RunApp calls each function
// where its block stood: WireWebSocketServer after building the server (its
// Slot, AppShell.h) and before the weather clients; WireWebSocketCommands
// once the window and the remote command queue are built. Nothing happens
// in a new order.
//
// src/wiring/ is part of the composition root, like main.cpp and
// AppShell.h: it may include every layer, and tools/layer_check.py does not
// check it. For now each file here is included by main.cpp, after Log and
// the other file statics it uses, and compiles in main.cpp's translation
// unit (the plan's section 7 note on A1.2 says why).
//
// Between the markers, the lines are RunApp's, unchanged; above them, only
// the shell's members bound under their old names. tools/move_check.py
// proves both in CI.
// ============================================================

static void WireWebSocketServer(raduk::AppShell& s) {
    WebSocketServer& wsServer = s.wsServer.get();
    // move_check: moved from RunApp
    // Phase 57 (review S1): loopback-only by default. Set RADUK_WS_LAN=1 to
    // expose it on the LAN for the APEX dashboard machine (trusted WiFi only).
    //
    // P5.6: and a token either way. Loopback did not keep out a hostile
    // web page in the observer's own browser -- browsers let any page open
    // a WebSocket to localhost. The token lives in rig.ini (untracked) and
    // is NEVER logged: this log feeds the AI assistant's corpus. Only its
    // location is.
    {
        auto& rc = RigConfig::Get();
        if (rc.wsToken.empty()) {
            rc.wsToken = GenerateWsToken();
            if (!rc.wsToken.empty()) {
                rc.SaveWsToken();
                Log("[INIT] WebSocket: generated a new access token (rig.ini, [Rig] WsToken)\n");
            }
        }
        if (raduk::net::ws::TokenLooksStrong(rc.wsToken)) {
            wsServer.SetRequiredToken(rc.wsToken);
        } else {
            // Not replaced: overwriting a value somebody typed would hide
            // the mistake. Refusing everyone makes it visible instead.
            Log("[INIT] WebSocket: WsToken in rig.ini is not at least %zu hex characters - "
                "refusing ALL dashboard connections. Delete the line to have a new one generated.\n",
                raduk::net::ws::kMinTokenHex);
        }
    }
    {
        char wsEnv[8] = {};
        const auto& rc = RigConfig::Get();
        bool wsLan = (GetEnvironmentVariableA("RADUK_WS_LAN", wsEnv, 8) > 0
                      && wsEnv[0] == '1') || rc.wsLan;
        // WsLanOpen means nothing while the server only listens on this PC.
        const bool lanOpen = wsLan && rc.wsLanOpen;
        wsServer.SetLanOpen(lanOpen);
        // Phase 125: a scenario must never take the port from a copy the
        // owner has open, and nothing remote belongs in a test.
        if (g_scenario) Log("[INIT] WebSocket server off: scenario run\n");
        else wsServer.Start(8765, wsLan);
        Log("[INIT] WebSocket server on %s:8765%s%s\n",
            wsLan ? "0.0.0.0" : "127.0.0.1",
            wsLan ? " (home network: WsLan / RADUK_WS_LAN)" : "",
            lanOpen ? " - private-network clients need no token (WsLanOpen)" : "");
    }
    // move_check: end
}

// A1.2c: a dashboard command, parsed on the server's thread, queued, and the
// window thread woken to drain it (WM_USER+1, in RunApp). The lambda captures
// references (window, the queue and its lock): it refers to the shell's
// objects, which outlive the server's thread (StopHere in RunApp).
static void WireWebSocketCommands(raduk::AppShell& s) {
    WebSocketServer& wsServer = s.wsServer.get();
    Window& window = s.window.get();
    std::vector<raduk::RemoteCmd>& remoteCmdQueue = s.remoteCmdQueue.get();
    std::mutex& remoteCmdMutex = s.remoteCmdMutex.get();
    // move_check: moved from RunApp
    wsServer.SetCommandCallback([&](const std::string& json) {
        APEXCommand cmd;
        if (!APEXCommand::Parse(json, cmd)) return;
        Log("[WS] Command: %s arg=%s\n", cmd.cmd.c_str(), cmd.arg.c_str());
        {
            std::lock_guard<std::mutex> lk(remoteCmdMutex);
            remoteCmdQueue.push_back({ cmd.cmd, cmd.arg });
        }
        PostMessage(window.Handle(), WM_USER+1, 0, 0); // ping main thread
    });
    // move_check: end
}
