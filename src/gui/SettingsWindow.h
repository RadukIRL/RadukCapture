#pragma once
// SETTINGS (2026-12-15): choices that hold for the whole app.
//
// The owner: "Instead of showing temp in both Celsius and Fahrenheit; add a
// settings button. The settings button will allow the changing for the
// entire app between the two different types of temperature readings. This
// is also where we will hold the settings for changes to the font, font
// size, font color. None of the font changes go there now, just the option
// to change what measurement to use. Default is Fahrenheit."
//
// So one choice for now: Fahrenheit or Celsius. Every temperature on screen
// (status bar, focus box, focus panel, the Shift+T window and its graphs,
// the small graph, weather, the Dash) follows it through core/TempText.h.
// Logs, telemetry.db, focus history, sidecars and reports stay in Celsius,
// so changing it never changes what was recorded.
//
// The window only shows the choice and reports a click; main.cpp applies it,
// saves it to rig.ini [Rig] TempUnit and repaints. The rail button is PREFS
// (SETTINGS does not fit the 64 px rail).
//
// Phase 210.0, the owner, 2026-12-20: "Need a safety feature when the
// recording memory cache hits 95% it stops recording and flushes" and "It
// should be adjustable under preferences". RECORDING SAFETY STOP: minus and
// plus step the threshold 5% at a time, 50 to 100 (core/CacheGuard.h);
// main.cpp applies it at once, to a run in progress too, and saves it to
// rig.ini [Rig] CacheStopPct.
//
// Phase 217.0, the owner, 2026-12-20: "When we slew to a planet it should
// always default to full view. At least until we have far more precision
// with the mount. Make this a preference. Default is Full. Preference
// allows you to switch it to 'profile ROI'". FRAME AFTER A SLEW TO A
// PLANET: Full or Profile ROI (core/SlewFrame.h); main.cpp saves it to
// rig.ini [Rig] SlewFrame and it applies from the next slew.
//
// Phase 236, the owner, 2026-12-28: "Add a Live Streaming section under
// Preferences, off by default on a fresh install. Once configured it saves
// locally only: token in Windows Credential Manager, settings in a local
// config file, OBS stream-key style." LIVE STREAMING, a second column: Off
// or On, the relay address, the site address viewers open, the publish
// token (masked; SHOW while needed, CLEAR forgets it), the upload limit,
// a place name and Bortle class for the page, SAVE and TEST CONNECTION.
// Unlike the choices on the left, it is not applied click by click: SAVE
// hands the form to main.cpp, which checks it, puts a pasted token in
// Credential Manager (net/LiveCredential.h) and the rest in
// live_streaming.ini (core/LiveStreaming.h), and says what it did in the
// section's status line. The token box is emptied after SAVE: the window
// never holds or shows a stored token, only whether one is stored. TEST
// CONNECTION runs off the UI thread in main.cpp; its answer comes back by
// PostLiveTestResult. In the emulator the token box and TEST are off.
//
// Phase 237.0, the owner, 2026-12-28: "Also provide for the ability to turn
// these off in Preferences" (the sky maps' Rocket, NEO, Satellite and Flight
// layers). SKY MAP LAYERS: four buttons, ticked while that layer is drawn;
// a click turns it off or on. The same set as the boxes in both maps'
// legends (sky/MapLayers.h); main.cpp saves it to rig.ini [Rig] MapRockets,
// MapNeos, MapSatellites and MapFlights and hands it to both maps.

#include <windows.h>
#include "../core/TempText.h"
#include "../core/CacheGuard.h"   // phase 210.0
#include "../core/SlewFrame.h"    // phase 217.0
#include "../core/LiveStreaming.h" // phase 236
#include "../sky/MapLayers.h"     // phase 237.0
#include "Theme.h"
#include "FlatControls.h"
#include "Tooltips.h"

#include <cwchar>
#include <functional>
#include <memory>
#include <string>

namespace raduk::gui {

class SettingsWindow {
public:
    // Called with the unit he picked, on the main thread.
    void SetUnitCallback(std::function<void(raduk::core::TempUnit)> cb) { m_onUnit = std::move(cb); }
    // Phase 210.0: called with the new safety-stop percent, on the main thread.
    void SetCacheStopCallback(std::function<void(int)> cb) { m_onCacheStop = std::move(cb); }
    // The value shown (main.cpp passes rig.ini's at start and after a change).
    void SetCacheStopPct(int pct) { m_cacheStopPct = raduk::core::ClampCacheStopPct(pct); Refresh(); }
    // Phase 217.0: called with the frame he picked for after a slew, on the main thread.
    void SetSlewFrameCallback(std::function<void(raduk::core::SlewFrameMode)> cb) { m_onSlewFrame = std::move(cb); }
    // The choice shown (main.cpp passes rig.ini's at start).
    void SetSlewFrameMode(raduk::core::SlewFrameMode m) { m_slewFrame = m; Refresh(); }
    // Phase 237.0: called with the whole set after a click, on the main thread.
    void SetMapLayersCallback(std::function<void(const raduk::sky::MapLayers&)> cb) { m_onMapLayers = std::move(cb); }
    // The set shown (main.cpp passes rig.ini's at start, and the maps' after a box is clicked).
    void SetMapLayers(const raduk::sky::MapLayers& l) { m_mapLayers = l; Refresh(); }
    // For the scenario runner: a click on that layer's button, as a person
    // would make it ("Rockets", "NEOs", "Satellites", "Flights"). False for
    // another name or before the window exists.
    bool ScenarioMapLayer(const std::string& name) {
        if (!m_hwnd) return false;
        for (int i = 0; i < raduk::sky::kMapLayerCount; ++i)
            if (_stricmp(raduk::sky::MapLayerName(raduk::sky::kMapLayers[i]), name.c_str()) == 0) {
                SendMessageW(m_hwnd, WM_COMMAND, MAKEWPARAM(ID_MAP_ROCKETS + i, BN_CLICKED), (LPARAM)m_map[i]);
                return true;
            }
        return false;
    }

    // ── Phase 236: LIVE STREAMING ──────────────────────────────
    // What SAVE hands over: the settings, and a token only when one was
    // pasted (empty = keep the stored one). clearToken: CLEAR was pressed.
    struct LiveForm {
        raduk::core::livestream::Config cfg;
        std::string newToken;
        bool clearToken = false;
    };
    // main.cpp answers SAVE with what happened (true = saved).
    void SetLiveSaveCallback(std::function<bool(LiveForm&, std::wstring& said)> cb) { m_onLiveSave = std::move(cb); }
    // TEST CONNECTION pressed: main.cpp starts the test off the UI thread
    // and calls PostLiveTestResult when it has an answer.
    void SetLiveTestCallback(std::function<void()> cb) { m_onLiveTest = std::move(cb); }
    // The test's answer, back on the UI thread, for main.cpp to keep.
    void SetLiveTestDoneCallback(std::function<void(bool ok, const std::wstring& text)> cb) { m_onLiveTestDone = std::move(cb); }
    // The saved settings and whether a token is stored (main.cpp, at start
    // and after each SAVE). The form shows them; a stored token as dots.
    void SetLiveState(const raduk::core::livestream::Config& cfg, bool tokenStored, bool emulator) {
        m_live = cfg; m_liveToken = tokenStored; m_liveEmu = emulator;
        FillLive();
    }
    // Any thread: the test's verdict. Posted to the window's own thread.
    void PostLiveTestResult(bool ok, const std::wstring& text) {
        if (!m_hwnd) return;
        auto* msg = new std::wstring(text);
        if (!PostMessageW(m_hwnd, WM_LIVE_TEST, ok ? 1 : 0, (LPARAM)msg)) delete msg;
    }
    // For the scenario runner and tests: the section's status line.
    std::wstring LiveStatusText() const { return m_liveStatusText; }
    // The scenario runner (phase 236), on the window's own controls, as a
    // person would: "RELAY=<text>", "SITE=", "UPLOAD=", "PLACE=", "BORTLE="
    // type into the box; "ON", "OFF", "SAVE", "TEST", "SHOW", "CLEAR" press
    // the button. Never a token: the emulator has no token path. False for
    // an unknown command or before the window exists.
    bool ScenarioLive(const std::string& cmd) {
        if (!m_hwnd) return false;
        const size_t eq = cmd.find('=');
        if (eq != std::string::npos) {
            const std::string k = cmd.substr(0, eq), v = cmd.substr(eq + 1);
            HWND h = k == "RELAY" ? m_liveRelay : k == "SITE" ? m_liveSite : k == "UPLOAD" ? m_liveUp
                   : k == "PLACE" ? m_livePlace : k == "BORTLE" ? m_liveBortle : nullptr;
            if (!h) return false;
            SetWindowTextW(h, std::wstring(v.begin(), v.end()).c_str());
            return true;
        }
        const int id = cmd == "ON" ? ID_LIVE_ON : cmd == "OFF" ? ID_LIVE_OFF : cmd == "SAVE" ? ID_LIVE_SAVE
                     : cmd == "TEST" ? ID_LIVE_TEST : cmd == "SHOW" ? ID_LIVE_SHOW : cmd == "CLEAR" ? ID_LIVE_CLEAR : 0;
        if (!id) return false;
        SendMessageW(m_hwnd, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)GetDlgItem(m_hwnd, id));
        return true;
    }
    std::wstring LiveStateText() const {
        if (!m_liveState) return L"";
        wchar_t b[64] = {};
        GetWindowTextW(m_liveState, b, 64);
        return b;
    }

    void Show(HWND owner) {
        if (!m_hwnd) Create(owner);
        if (!m_hwnd) return;
        Refresh();
        ShowWindow(m_hwnd, SW_SHOW);
        SetForegroundWindow(m_hwnd);
    }

    // The buttons say which unit is in use (a check mark on that one).
    void Refresh() {
        if (!m_hwnd) return;
        const bool c = raduk::core::CurrentTempUnit() == raduk::core::TempUnit::C;
        SetWindowTextW(m_f, c ? L"Fahrenheit (°F)" : L"✓  Fahrenheit (°F)");
        SetWindowTextW(m_c, c ? L"✓  Celsius (°C)" : L"Celsius (°C)");
        InvalidateRect(m_f, nullptr, TRUE);
        InvalidateRect(m_c, nullptr, TRUE);
        // Phase 210.0
        SetWindowTextW(m_cacheVal, raduk::core::CacheStopLabel(m_cacheStopPct).c_str());
        EnableWindow(m_cacheDown, m_cacheStopPct > raduk::core::kCacheStopMinPct);
        EnableWindow(m_cacheUp,   m_cacheStopPct < raduk::core::kCacheStopMaxPct);
        InvalidateRect(m_cacheVal, nullptr, TRUE);
        // Phase 217.0
        const bool roi = m_slewFrame == raduk::core::SlewFrameMode::ProfileRoi;
        SetWindowTextW(m_slewFull, roi ? L"Full" : L"\u2713  Full");
        SetWindowTextW(m_slewRoi,  roi ? L"\u2713  Profile ROI" : L"Profile ROI");
        InvalidateRect(m_slewFull, nullptr, TRUE);
        InvalidateRect(m_slewRoi, nullptr, TRUE);
        RefreshLive();
        // Phase 237.0
        for (int i = 0; i < raduk::sky::kMapLayerCount; ++i) {
            const auto l = raduk::sky::kMapLayers[i];
            const std::string n = raduk::sky::MapLayerName(l);
            const std::wstring w(n.begin(), n.end());
            SetWindowTextW(m_map[i], (m_mapLayers.Shown(l) ? L"\u2713  " + w : w).c_str());
            InvalidateRect(m_map[i], nullptr, TRUE);
        }
    }

private:
    static constexpr UINT WM_LIVE_TEST = WM_APP + 236;
    enum { ID_TEMP_HEAD = 100, ID_TEMP_F, ID_TEMP_C, ID_NOTE,
           ID_CACHE_HEAD, ID_CACHE_DOWN, ID_CACHE_VAL, ID_CACHE_UP, ID_CACHE_NOTE,    // phase 210.0
           ID_SLEW_HEAD, ID_SLEW_FULL, ID_SLEW_ROI, ID_SLEW_NOTE,                    // phase 217.0
           ID_LIVE_HEAD = 300, ID_LIVE_OFF, ID_LIVE_ON, ID_LIVE_STATE,                 // phase 236
           ID_LIVE_RELAY_L, ID_LIVE_RELAY, ID_LIVE_SITE_L, ID_LIVE_SITE,
           ID_LIVE_TOKEN_L, ID_LIVE_TOKEN, ID_LIVE_SHOW, ID_LIVE_CLEAR, ID_LIVE_TOKEN_NOTE,
           ID_LIVE_UP_L, ID_LIVE_UP, ID_LIVE_UP_UNIT, ID_LIVE_PLACE_L, ID_LIVE_PLACE,
           ID_LIVE_BORTLE_L, ID_LIVE_BORTLE, ID_LIVE_SAVE, ID_LIVE_TEST, ID_LIVE_STATUS, ID_LIVE_NOTE,
           ID_MAP_HEAD = 400, ID_MAP_ROCKETS, ID_MAP_NEOS, ID_MAP_SATS, ID_MAP_FLIGHTS, ID_MAP_NOTE };   // phase 237.0, in kMapLayers' order


    // ── Phase 236 ──
    // The form from the saved settings. The token box is left empty: a
    // stored token is never read back into the window.
    void FillLive() {
        if (!m_hwnd) return;
        m_liveOn = m_live.enabled;
        m_clearPending = false;
        auto set = [](HWND h, const std::string& s) { SetWindowTextW(h, std::wstring(s.begin(), s.end()).c_str()); };
        set(m_liveRelay, m_live.relay);
        set(m_liveSite, m_live.site);
        SetWindowTextW(m_liveTokenEdit, L"");
        set(m_liveUp, raduk::core::livestream::Num1(raduk::core::livestream::ClampUpload(m_live.uploadMbps)));
        set(m_livePlace, m_live.placeName);
        SetWindowTextW(m_liveBortle, m_live.bortle ? std::to_wstring(m_live.bortle).c_str() : L"");
        if (!m_live.lastTest.empty()) {
            m_liveStatusText = L"Last test: " + std::wstring(m_live.lastTest.begin(), m_live.lastTest.end());
        } else {
            m_liveStatusText = L"";
        }
        RefreshLive();
    }

    void RefreshLive() {
        if (!m_hwnd) return;
        SetWindowTextW(m_liveOff, m_liveOn ? L"Off" : L"✓  Off");
        SetWindowTextW(m_liveOnBtn, m_liveOn ? L"✓  On" : L"On");
        InvalidateRect(m_liveOff, nullptr, TRUE);
        InvalidateRect(m_liveOnBtn, nullptr, TRUE);
        const bool stored = m_liveToken && !m_clearPending;
        std::wstring state;
        if (m_liveEmu) state = L"not in the emulator";
        else if (!m_live.enabled) state = L"off";
        else state = raduk::core::livestream::Configured(m_live, m_liveToken) ? L"configured" : L"not configured";
        SetWindowTextW(m_liveState, state.c_str());
        SetWindowTextW(m_liveTokenNote, m_liveEmu ? L"The emulator never reads or stores the token."
                                        : m_clearPending ? L"The stored token will be forgotten when you press SAVE."
                                        : stored ? L"A token is stored in Windows Credential Manager. Paste a new one to replace it."
                                                 : L"No token stored. Paste the one your relay's setup printed.");
        SendMessageW(m_liveTokenEdit, EM_SETCUEBANNER, TRUE,
                     (LPARAM)(stored ? L"●●●●●●●●  stored" : L"paste the publish token"));
        EnableWindow(m_liveTokenEdit, !m_liveEmu);
        EnableWindow(m_liveShow, !m_liveEmu);
        EnableWindow(m_liveClear, !m_liveEmu && (stored || GetWindowTextLengthW(m_liveTokenEdit) > 0));
        EnableWindow(m_liveTest, !m_liveEmu && !m_testRunning);
        SetWindowTextW(m_liveTest, m_testRunning ? L"TESTING..." : L"TEST CONNECTION");
        SetWindowTextW(m_liveStatus, m_liveStatusText.c_str());
        for (HWND h : {m_liveState, m_liveTokenNote, m_liveStatus}) InvalidateRect(h, nullptr, TRUE);
    }

    static std::string TextOf(HWND h) {
        const int n = GetWindowTextLengthW(h);
        std::wstring w((size_t)n + 1, L'\0');
        GetWindowTextW(h, w.data(), n + 1);
        w.resize((size_t)n);
        std::string s;
        for (wchar_t c : w) s += (c > 0 && c < 0x7f) ? (char)c : '?';
        SecureZeroMemory(w.data(), w.size() * sizeof(wchar_t));
        return s;
    }

    void SaveLive() {
        LiveForm f;
        f.cfg = m_live;   // keeps the last test's record
        f.cfg.enabled = m_liveOn;
        f.cfg.relay = TextOf(m_liveRelay);
        f.cfg.site = TextOf(m_liveSite);
        f.cfg.uploadMbps = std::strtod(TextOf(m_liveUp).c_str(), nullptr);
        f.cfg.placeName = TextOf(m_livePlace);
        f.cfg.bortle = std::atoi(TextOf(m_liveBortle).c_str());
        if (!m_liveEmu) f.newToken = TextOf(m_liveTokenEdit);
        f.clearToken = m_clearPending;
        std::wstring said;
        const bool ok = m_onLiveSave ? m_onLiveSave(f, said) : false;
        SecureZeroMemory(f.newToken.data(), f.newToken.size());
        if (ok) SetWindowTextW(m_liveTokenEdit, L"");   // the token is in the store now, not here
        m_liveStatusText = said;
        RefreshLive();
    }

    void ToggleShow() {
        m_showToken = !m_showToken;
        SendMessageW(m_liveTokenEdit, EM_SETPASSWORDCHAR, m_showToken ? 0 : (WPARAM)L'●', 0);
        SetWindowTextW(m_liveShow, m_showToken ? L"HIDE" : L"SHOW");
        InvalidateRect(m_liveTokenEdit, nullptr, TRUE);
    }

    void ClearToken() {
        SetWindowTextW(m_liveTokenEdit, L"");
        if (m_liveToken) m_clearPending = true;
        m_liveStatusText = m_liveToken ? L"Press SAVE to forget the stored token (SHARE turns off)." : L"";
        RefreshLive();
    }

    void StartTest() {
        if (m_testRunning || m_liveEmu) return;
        m_testRunning = true;
        m_liveStatusText = L"Testing the saved relay and token... (nothing is published)";
        RefreshLive();
        if (m_onLiveTest) m_onLiveTest();
        else { m_testRunning = false; RefreshLive(); }
    }

    void TestDone(bool ok, const std::wstring& text) {
        m_testRunning = false;
        m_liveStatusText = (ok ? L"Test: " : L"Test failed: ") + text;
        if (m_onLiveTestDone) m_onLiveTestDone(ok, text);
        RefreshLive();
    }

    void Create(HWND owner) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = Theme::Brush(Theme::Rgb::DEEP);
        wc.lpszClassName = L"RadukSettingsWindow";
        RegisterClassExW(&wc);   // fails harmlessly when already registered
        m_hwnd = CreateWindowExW(0, wc.lpszClassName, L"Settings",
                                 WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 900, 610, owner, nullptr,
                                 wc.hInstance, this);
        if (!m_hwnd) return;
        HFONT ui = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        auto label = [&](const wchar_t* txt, int id) {
            HWND h = CreateWindowExW(0, L"STATIC", txt, WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10,
                                     m_hwnd, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
            flat::Prepare(h);
            SendMessageW(h, WM_SETFONT, (WPARAM)ui, TRUE);
            return h;
        };
        m_head = label(L"TEMPERATURE", ID_TEMP_HEAD);
        m_f = flat::Button(m_hwnd, L"Fahrenheit (°F)", 0, 0, 10, 10, ID_TEMP_F);
        m_c = flat::Button(m_hwnd, L"Celsius (°C)", 0, 0, 10, 10, ID_TEMP_C);
        m_note = label(L"Every temperature on screen and in Browser mode uses this. "
                       L"Logs and recorded data stay in Celsius.", ID_NOTE);
        // Phase 210.0: RECORDING SAFETY STOP.
        m_cacheHead = label(L"RECORDING SAFETY STOP", ID_CACHE_HEAD);
        m_cacheDown = flat::Button(m_hwnd, L"\u2212  5%", 0, 0, 10, 10, ID_CACHE_DOWN);
        m_cacheVal  = label(L"", ID_CACHE_VAL);
        SetWindowLongPtrW(m_cacheVal, GWL_STYLE, GetWindowLongPtrW(m_cacheVal, GWL_STYLE) | SS_CENTER);
        m_cacheUp   = flat::Button(m_hwnd, L"+  5%", 0, 0, 10, 10, ID_CACHE_UP);
        m_cacheNote = label(L"When the recording's memory cache is this full, recording stops "
                            L"and every frame in memory is written to disk, so the disk falling "
                            L"behind never drops frames. 95% unless you change it.", ID_CACHE_NOTE);
        // Phase 217.0: FRAME AFTER A SLEW TO A PLANET.
        m_slewHead = label(L"FRAME AFTER A SLEW TO A PLANET", ID_SLEW_HEAD);
        m_slewFull = flat::Button(m_hwnd, L"Full", 0, 0, 10, 10, ID_SLEW_FULL);
        m_slewRoi  = flat::Button(m_hwnd, L"Profile ROI", 0, 0, 10, 10, ID_SLEW_ROI);
        m_slewNote = label(L"Full (the default): a GoTo to a planet opens the whole sensor, so a "
                           L"miss is still in view; the profile's frame comes back on the planet "
                           L"once it is locked. Profile ROI: the profile's frame straight away.",
                           ID_SLEW_NOTE);
        // Phase 236: LIVE STREAMING.
        m_liveHead  = label(L"LIVE STREAMING", ID_LIVE_HEAD);
        m_liveState = label(L"", ID_LIVE_STATE);
        SetWindowLongPtrW(m_liveState, GWL_STYLE, GetWindowLongPtrW(m_liveState, GWL_STYLE) | SS_RIGHT);
        m_liveOff   = flat::Button(m_hwnd, L"Off", 0, 0, 10, 10, ID_LIVE_OFF);
        m_liveOnBtn = flat::Button(m_hwnd, L"On", 0, 0, 10, 10, ID_LIVE_ON);
        m_liveRelayL = label(L"Relay address", ID_LIVE_RELAY_L);
        m_liveRelay  = flat::Edit(m_hwnd, L"", ES_AUTOHSCROLL, 0, 0, 10, 10, ID_LIVE_RELAY);
        m_liveSiteL  = label(L"Site address", ID_LIVE_SITE_L);
        m_liveSite   = flat::Edit(m_hwnd, L"", ES_AUTOHSCROLL, 0, 0, 10, 10, ID_LIVE_SITE);
        m_liveTokenL = label(L"Publish token", ID_LIVE_TOKEN_L);
        m_liveTokenEdit = flat::Edit(m_hwnd, L"", ES_AUTOHSCROLL | ES_PASSWORD, 0, 0, 10, 10, ID_LIVE_TOKEN);
        SendMessageW(m_liveTokenEdit, EM_SETPASSWORDCHAR, (WPARAM)L'●', 0);
        SendMessageW(m_liveTokenEdit, EM_LIMITTEXT, 512, 0);
        m_liveShow  = flat::Button(m_hwnd, L"SHOW", 0, 0, 10, 10, ID_LIVE_SHOW);
        m_liveClear = flat::Button(m_hwnd, L"CLEAR", 0, 0, 10, 10, ID_LIVE_CLEAR);
        m_liveTokenNote = label(L"", ID_LIVE_TOKEN_NOTE);
        m_liveUpL    = label(L"Upload limit", ID_LIVE_UP_L);
        m_liveUp     = flat::Edit(m_hwnd, L"", ES_AUTOHSCROLL, 0, 0, 10, 10, ID_LIVE_UP);
        m_liveUpUnit = label(L"Mbit/s (0.5 to 20)", ID_LIVE_UP_UNIT);
        m_livePlaceL = label(L"Place on the page", ID_LIVE_PLACE_L);
        m_livePlace  = flat::Edit(m_hwnd, L"", ES_AUTOHSCROLL, 0, 0, 10, 10, ID_LIVE_PLACE);
        m_liveBortleL = label(L"Bortle", ID_LIVE_BORTLE_L);
        m_liveBortle  = flat::Edit(m_hwnd, L"", ES_AUTOHSCROLL | ES_NUMBER, 0, 0, 10, 10, ID_LIVE_BORTLE);
        SendMessageW(m_livePlace, EM_LIMITTEXT, 40, 0);
        SendMessageW(m_liveBortle, EM_LIMITTEXT, 1, 0);
        SendMessageW(m_liveRelay, EM_SETCUEBANNER, TRUE, (LPARAM)L"https://your-relay.example.com");
        SendMessageW(m_liveSite, EM_SETCUEBANNER, TRUE, (LPARAM)L"example.com/live");
        SendMessageW(m_livePlace, EM_SETCUEBANNER, TRUE, (LPARAM)L"a town, not coordinates");
        m_liveSave = flat::Button(m_hwnd, L"SAVE", 0, 0, 10, 10, ID_LIVE_SAVE);
        m_liveTest = flat::Button(m_hwnd, L"TEST CONNECTION", 0, 0, 10, 10, ID_LIVE_TEST);
        m_liveStatus = label(L"", ID_LIVE_STATUS);
        m_liveNote = label(L"Off until you set it up here. SHARE (Ctrl+Shift+L) starts off every time "
                           L"the app starts. The token is kept only in Windows Credential Manager on "
                           L"this PC; the rest in live_streaming.ini beside the app. The page never "
                           L"gets coordinates, altitude or azimuth.", ID_LIVE_NOTE);
        for (HWND h : {m_f, m_c, m_cacheDown, m_cacheUp, m_slewFull, m_slewRoi,
                       m_liveOff, m_liveOnBtn, m_liveRelay, m_liveSite, m_liveTokenEdit, m_liveShow,
                       m_liveClear, m_liveUp, m_livePlace, m_liveBortle, m_liveSave, m_liveTest})
            SendMessageW(h, WM_SETFONT, (WPARAM)ui, TRUE);
        // Phase 237.0: SKY MAP LAYERS.
        m_mapHead = label(L"SKY MAP LAYERS", ID_MAP_HEAD);
        for (int i = 0; i < raduk::sky::kMapLayerCount; ++i) {
            m_map[i] = flat::Button(m_hwnd, L"", 0, 0, 10, 10, ID_MAP_ROCKETS + i);
            SendMessageW(m_map[i], WM_SETFONT, (WPARAM)ui, TRUE);
        }
        m_mapNote = label(L"Ticked layers are drawn on both sky maps (M and Shift+M); the boxes in "
                          L"each map's legend do the same. Flights off still warns of aircraft "
                          L"near the scope. All on unless you change them.", ID_MAP_NOTE);
        m_tips.Create(m_hwnd);
        m_tips.Add(m_liveOff, "settings.live_off");
        m_tips.Add(m_liveOnBtn, "settings.live_on");
        m_tips.Add(m_liveRelay, "settings.live_relay");
        m_tips.Add(m_liveSite, "settings.live_site");
        m_tips.Add(m_liveTokenEdit, "settings.live_token");
        m_tips.Add(m_liveShow, "settings.live_show");
        m_tips.Add(m_liveClear, "settings.live_clear");
        m_tips.Add(m_liveUp, "settings.live_upload");
        m_tips.Add(m_livePlace, "settings.live_place");
        m_tips.Add(m_liveBortle, "settings.live_bortle");
        m_tips.Add(m_liveSave, "settings.live_save");
        m_tips.Add(m_liveTest, "settings.live_test");
        m_tips.Add(m_f, "settings.fahrenheit");
        m_tips.Add(m_c, "settings.celsius");
        m_tips.Add(m_cacheDown, "settings.cachestop_down");
        m_tips.Add(m_cacheUp, "settings.cachestop_up");
        m_tips.Add(m_slewFull, "settings.slew_full");
        m_tips.Add(m_slewRoi, "settings.slew_profile_roi");
        m_tips.Add(m_map[0], "settings.map_rockets");      // phase 237.0
        m_tips.Add(m_map[1], "settings.map_neos");
        m_tips.Add(m_map[2], "settings.map_satellites");
        m_tips.Add(m_map[3], "settings.map_flights");
        Layout();
        FillLive();
        Refresh();
    }

    void Layout() {
        RECT r; GetClientRect(m_hwnd, &r);
        const int W = r.right / 2 - 6, m = 14, rowH = 30, gap = 10;
        const int bw = (W - 2 * m - gap) / 2;
        int y = m;
        MoveWindow(m_head, m, y, W - 2 * m, 18, TRUE); y += 24;
        MoveWindow(m_f, m, y, bw, rowH, TRUE);
        MoveWindow(m_c, m + bw + gap, y, bw, rowH, TRUE); y += rowH + 12;
        MoveWindow(m_note, m, y, W - 2 * m, 40, TRUE); y += 40 + 14;
        // Phase 210.0
        const int sb = 80;
        MoveWindow(m_cacheHead, m, y, W - 2 * m, 18, TRUE); y += 24;
        MoveWindow(m_cacheDown, m, y, sb, rowH, TRUE);
        MoveWindow(m_cacheVal, m + sb + gap, y + 7, W - 2 * m - 2 * sb - 2 * gap, 18, TRUE);
        MoveWindow(m_cacheUp, W - m - sb, y, sb, rowH, TRUE); y += rowH + 12;
        MoveWindow(m_cacheNote, m, y, W - 2 * m, 56, TRUE); y += 56 + 14;
        // Phase 217.0
        MoveWindow(m_slewHead, m, y, W - 2 * m, 18, TRUE); y += 24;
        MoveWindow(m_slewFull, m, y, bw, rowH, TRUE);
        MoveWindow(m_slewRoi, m + bw + gap, y, bw, rowH, TRUE); y += rowH + 12;
        MoveWindow(m_slewNote, m, y, W - 2 * m, 56, TRUE); y += 56 + 14;
        // Phase 237.0: four in a row.
        const int qw = (W - 2 * m - 3 * 6) / 4;
        MoveWindow(m_mapHead, m, y, W - 2 * m, 18, TRUE); y += 24;
        for (int i = 0; i < raduk::sky::kMapLayerCount; ++i)
            MoveWindow(m_map[i], m + i * (qw + 6), y, qw, rowH, TRUE);
        y += rowH + 12;
        MoveWindow(m_mapNote, m, y, W - 2 * m, 56, TRUE);

        // Phase 236: LIVE STREAMING, the right-hand column.
        const int x0 = W + 12, cw = r.right - x0 - m, lw = 112, fx = x0 + lw, fw = cw - lw, eh = 24;
        y = m;
        MoveWindow(m_liveHead, x0, y, cw / 2, 18, TRUE);
        MoveWindow(m_liveState, x0 + cw / 2, y, cw / 2, 18, TRUE); y += 24;
        const int hb = (cw - gap) / 2;
        MoveWindow(m_liveOff, x0, y, hb, rowH, TRUE);
        MoveWindow(m_liveOnBtn, x0 + hb + gap, y, hb, rowH, TRUE); y += rowH + 12;
        auto row = [&](HWND l, HWND e, int w) {
            MoveWindow(l, x0, y + 4, lw - 6, 18, TRUE);
            MoveWindow(e, fx, y, w, eh, TRUE);
            y += eh + 8;
        };
        row(m_liveRelayL, m_liveRelay, fw);
        row(m_liveSiteL, m_liveSite, fw);
        const int tb = 62;
        MoveWindow(m_liveTokenL, x0, y + 4, lw - 6, 18, TRUE);
        MoveWindow(m_liveTokenEdit, fx, y, fw - 2 * tb - 2 * 6, eh, TRUE);
        MoveWindow(m_liveShow, fx + fw - 2 * tb - 6, y, tb, eh, TRUE);
        MoveWindow(m_liveClear, fx + fw - tb, y, tb, eh, TRUE); y += eh + 4;
        MoveWindow(m_liveTokenNote, fx, y, fw, 32, TRUE); y += 32 + 6;
        MoveWindow(m_liveUpL, x0, y + 4, lw - 6, 18, TRUE);
        MoveWindow(m_liveUp, fx, y, 60, eh, TRUE);
        MoveWindow(m_liveUpUnit, fx + 68, y + 4, fw - 68, 18, TRUE); y += eh + 8;
        MoveWindow(m_livePlaceL, x0, y + 4, lw - 6, 18, TRUE);
        MoveWindow(m_livePlace, fx, y, fw - 110, eh, TRUE);
        MoveWindow(m_liveBortleL, fx + fw - 100, y + 4, 50, 18, TRUE);
        MoveWindow(m_liveBortle, fx + fw - 44, y, 44, eh, TRUE); y += eh + 12;
        MoveWindow(m_liveSave, x0, y, hb, rowH, TRUE);
        MoveWindow(m_liveTest, x0 + hb + gap, y, hb, rowH, TRUE); y += rowH + 8;
        MoveWindow(m_liveStatus, x0, y, cw, 36, TRUE); y += 36 + 6;
        MoveWindow(m_liveNote, x0, y, cw, r.bottom - y - m, TRUE);
    }

    void ToggleMapLayer(int i) {   // phase 237.0
        if (i < 0 || i >= raduk::sky::kMapLayerCount) return;
        m_mapLayers.Toggle(raduk::sky::kMapLayers[i]);
        if (m_onMapLayers) m_onMapLayers(m_mapLayers);
        Refresh();
    }

    void PickSlewFrame(raduk::core::SlewFrameMode mode) {   // phase 217.0
        if (mode == m_slewFrame) return;
        m_slewFrame = mode;
        if (m_onSlewFrame) m_onSlewFrame(mode);
        Refresh();
    }

    void StepCache(int dir) {
        const int next = raduk::core::StepCacheStopPct(m_cacheStopPct, dir);
        if (next == m_cacheStopPct) return;
        m_cacheStopPct = next;
        if (m_onCacheStop) m_onCacheStop(next);
        Refresh();
    }

    void Pick(raduk::core::TempUnit u) {
        if (m_onUnit) m_onUnit(u);
        Refresh();
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        SettingsWindow* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
        {
            LRESULT r = 0;
            if (flat::HandleMessage(hwnd, msg, wp, lp, r)) return r;
        }
        switch (msg) {
        case WM_COMMAND:
            switch (LOWORD(wp)) {
            case ID_TEMP_F: self->Pick(raduk::core::TempUnit::F); return 0;
            case ID_TEMP_C: self->Pick(raduk::core::TempUnit::C); return 0;
            case ID_CACHE_DOWN: self->StepCache(-1); return 0;   // phase 210.0
            case ID_CACHE_UP:   self->StepCache(+1); return 0;
            case ID_SLEW_FULL: self->PickSlewFrame(raduk::core::SlewFrameMode::Full); return 0;        // phase 217.0
            case ID_SLEW_ROI:  self->PickSlewFrame(raduk::core::SlewFrameMode::ProfileRoi); return 0;
            case ID_LIVE_OFF:   self->m_liveOn = false; self->RefreshLive(); return 0;      // phase 236
            case ID_LIVE_ON:    self->m_liveOn = true;  self->RefreshLive(); return 0;
            case ID_LIVE_SHOW:  self->ToggleShow(); return 0;
            case ID_LIVE_CLEAR: self->ClearToken(); return 0;
            case ID_LIVE_SAVE:  self->SaveLive(); return 0;
            case ID_LIVE_TEST:  self->StartTest(); return 0;
            case ID_LIVE_TOKEN:
                if (HIWORD(wp) == EN_CHANGE) {
                    if (GetWindowTextLengthW(self->m_liveTokenEdit) > 0) self->m_clearPending = false;
                    self->RefreshLive();
                }
                return 0;
            case ID_MAP_ROCKETS: case ID_MAP_NEOS: case ID_MAP_SATS: case ID_MAP_FLIGHTS:   // phase 237.0
                self->ToggleMapLayer(LOWORD(wp) - ID_MAP_ROCKETS); return 0;
            }
            break;
        case WM_LIVE_TEST: {                                                              // phase 236
            std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lp));
            self->TestDone(wp != 0, text ? *text : std::wstring());
            return 0;
        }
        case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    Tooltips m_tips;
    HWND m_hwnd = nullptr, m_head = nullptr, m_f = nullptr, m_c = nullptr, m_note = nullptr;
    std::function<void(raduk::core::TempUnit)> m_onUnit;
    // Phase 210.0
    HWND m_cacheHead = nullptr, m_cacheDown = nullptr, m_cacheVal = nullptr,
         m_cacheUp = nullptr, m_cacheNote = nullptr;
    int  m_cacheStopPct = raduk::core::kCacheStopDefaultPct;
    std::function<void(int)> m_onCacheStop;
    // Phase 217.0
    HWND m_slewHead = nullptr, m_slewFull = nullptr, m_slewRoi = nullptr, m_slewNote = nullptr;
    raduk::core::SlewFrameMode m_slewFrame = raduk::core::SlewFrameMode::Full;
    std::function<void(raduk::core::SlewFrameMode)> m_onSlewFrame;
    // Phase 236
    HWND m_liveHead = nullptr, m_liveState = nullptr, m_liveOff = nullptr, m_liveOnBtn = nullptr,
         m_liveRelayL = nullptr, m_liveRelay = nullptr, m_liveSiteL = nullptr, m_liveSite = nullptr,
         m_liveTokenL = nullptr, m_liveTokenEdit = nullptr, m_liveShow = nullptr, m_liveClear = nullptr,
         m_liveTokenNote = nullptr, m_liveUpL = nullptr, m_liveUp = nullptr, m_liveUpUnit = nullptr,
         m_livePlaceL = nullptr, m_livePlace = nullptr, m_liveBortleL = nullptr, m_liveBortle = nullptr,
         m_liveSave = nullptr, m_liveTest = nullptr, m_liveStatus = nullptr, m_liveNote = nullptr;
    raduk::core::livestream::Config m_live;
    bool m_liveOn = false, m_liveToken = false, m_liveEmu = false;
    bool m_clearPending = false, m_showToken = false, m_testRunning = false;
    std::wstring m_liveStatusText;
    std::function<bool(LiveForm&, std::wstring&)> m_onLiveSave;
    std::function<void()> m_onLiveTest;
    std::function<void(bool, const std::wstring&)> m_onLiveTestDone;
    // Phase 237.0
    HWND m_mapHead = nullptr, m_mapNote = nullptr;
    HWND m_map[raduk::sky::kMapLayerCount] = {};
    raduk::sky::MapLayers m_mapLayers;
    std::function<void(const raduk::sky::MapLayers&)> m_onMapLayers;
};

} // namespace raduk::gui
