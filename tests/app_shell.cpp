// ============================================================
//  RunApp's locals as the shell's members (AppShell.h, core/Slot.h)
//
//  Architecture stage 1, A1.1a and A1.1b (backlog 1.10). The move must not change
//  when anything is built or destroyed (docs/ARCHITECTURE-PLAN.md 5.1):
//    1. a slot builds on emplace, not before, and returns the object;
//    2. slots die in reverse order of declaration, unbuilt ones skipped
//       (an early return before their line);
//    3. emplace forwards its arguments and value-initializes;
//    4. the shell is built and destroyed empty, and with A1.1a's and
//       A1.1b's members (AppCore among them) built in RunApp's order, as the headless construct-and-destroy
//       test the plan asks for;
//    5. main.cpp makes the shell first and binds each member under its
//       old name, on its old line, and the shell's order matches RunApp's.
// ============================================================

// AppCore on the emulated devices, as app_headless builds it.
#define RADUK_EMULATOR 1
#include "AppShell.h"
// AppCore's pipeline, as app_headless builds it.
#include "core/CaptureThread.cpp"
#include "core/FrameAnalyzer.cpp"
#include "core/CentroidTracker.cpp"
// A1.1g: the main window is a member, so gui/Window.cpp is linked
// (run-tests.ps1) and so are the system libraries it calls. It is built
// here and destroyed without ever making an HWND.
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "uxtheme.lib")
// A1.1h: the control panel's destructor is inline, and the windows after
// it are header-only, so nothing more is linked.
#pragma comment(lib, "dwmapi.lib")

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using raduk::core::Slot;

struct NullUi final : raduk::app::IUiSink {
    void Status(const std::string&, const std::string&) override {}
    void Toast(raduk::app::ToastLevel, const std::string&) override {}
    void Line(const std::string&) override {}
};

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& why = "") {
    printf("  %s %s%s%s\n", ok ? "ok  " : "FAIL", what, why.empty() ? "" : ": ", why.c_str());
    if (!ok) ++g_fail;
}
static std::string ReadSrc(const char* rel) {
    const char* pre[] = { "", "../", "../../", "../../../", "../../../../" };
    for (const char* p : pre) {
        std::ifstream f(std::string(p) + rel, std::ios::binary);
        if (f) { std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
    }
    return "";
}

static std::vector<std::string> g_log;
struct Tracer {
    std::string name;
    explicit Tracer(std::string n) : name(std::move(n)) { g_log.push_back("+" + name); }
    ~Tracer() { g_log.push_back("-" + name); }
};
struct Three {
    Slot<Tracer> a, b, c;
};
struct Pod { int x; double y; };

static std::string Joined() {
    std::string s;
    for (const auto& e : g_log) s += e + " ";
    return s;
}

int main() {
    printf("app_shell: RunApp's locals as the shell's members\n");

    {   // 1
        g_log.clear();
        Slot<Tracer> t;
        Check(!t.built() && g_log.empty(), "1. a slot builds nothing until emplace");
        Tracer& r = t.emplace("x");
        Check(t.built() && &r == &t.get() && r.name == "x" && g_log.size() == 1, "1. emplace builds once and returns it");
    }
    {   // 2
        g_log.clear();
        {
            Three s;
            s.a.emplace("a");
            g_log.push_back("between");     // the code between two locals
            s.b.emplace("b");
            s.c.emplace("c");
        }
        Check(Joined() == "+a between +b +c -c -b -a ", "2. built in place, destroyed in reverse", Joined());
        g_log.clear();
        {
            Three s;
            s.a.emplace("a");               // an early return before b's line
        }
        Check(Joined() == "+a -a ", "2. an unbuilt slot is not destroyed", Joined());
        // A joiner held in the shell joins on its old line, through a local
        // JoinHere, before a local its thread uses dies; the backstop in its
        // own destructor then finds nothing left to join.
        struct Joiner {
            bool joined = false;
            void Join() { g_log.push_back(joined ? "join-again" : "join"); joined = true; }
            ~Joiner() { if (!joined) Join(); }
        };
        g_log.clear();
        {
            Slot<Joiner> held;
            {
                Tracer used("used");        // homeRead, say
                Joiner& j = held.emplace();
                raduk::JoinHere<Joiner> guard{j};
            }
            g_log.push_back("shell");
        }
        Check(Joined() == "+used join -used shell ", "2. JoinHere joins where the local did, before what it uses", Joined());
    }
    {   // 3
        Slot<Pod> p;
        const Pod& v = p.emplace();
        Check(v.x == 0 && v.y == 0.0, "3. a plain struct is value-initialized");
        Slot<std::string> str;
        Check(str.emplace(3, 'z') == "zzz", "3. arguments forwarded");
        Slot<std::atomic<bool>> flag;
        Check(flag.emplace(true).load(), "3. a type that cannot be copied is built in place");
    }
    {   // 4
        { auto empty = std::make_unique<raduk::AppShell>(); }
        Check(true, "4. the shell is built and destroyed with nothing in it");
        auto owner = std::make_unique<raduk::AppShell>();
        raduk::AppShell& s = *owner;
        s.workers.emplace();
        s.screenW.emplace(3840);
        s.screenH.emplace(2160);
        s.buildFresh.emplace();
        s.buildFreshEmuDir.emplace(false);
        s.slewFrameMode.emplace(raduk::core::SlewFrameMode::Full);
        s.slewHold.emplace();
        s.slog.emplace();
        s.telemetryStore.emplace();
        s.telemetryQuit.emplace(false);
        s.telemetryBackup.emplace();
        s.profiles.emplace();
        Check(s.screenW.get() == 3840 && !s.telemetryStore.get() && !s.telemetryBackup.get().joinable(),
              "4. A1.1a's members built in RunApp's order, as RunApp builds them");
        static NullUi ui;                    // RunApp's function-static sink
        s.core.emplace().SetUi(&ui);
        s.moonMap.emplace(ui);
        s.nightPlan.emplace(ui);
        s.moonRec.emplace();
        s.moonFp.emplace();
        s.moonFootprintNow.emplace();
        s.moonAnchor.emplace();
        s.moonAnchorOn.emplace(true);
        Check(!s.moonRec.get().on && !s.moonFp.get().have && !s.moonFootprintNow.get() && s.moonAnchorOn.get(),
              "4. A1.1b's members built after them, AppCore first");
        s.roiWidth.emplace(3840);  s.roiHeight.emplace(2160);  s.roiBits.emplace(8);
        s.reqW.emplace(3840);      s.reqH.emplace(2160);       s.reqBits.emplace(8);
        s.followGaveUp.emplace(false);
        s.boxCentre.emplace();
        s.followEdge.emplace();
        s.followHandoff.emplace();
        s.followMode.emplace(raduk::core::RoiFollowLink::Mode::Unknown);
        s.relock.emplace();
        s.relockGoToStart.emplace(0.0);
        s.relockGoToArrive.emplace(0.0);
        s.roiStartX.emplace(0);    s.roiStartY.emplace(0);
        s.focuserRecovery.emplace();
        s.focuserLost.emplace(false);
        s.focuserBatteryAt.emplace(-1e9);
        s.focuserBatteryLogAt.emplace(-1e9);
        s.focuserBatteryLogged.emplace(-1);
        s.focuserBatteryWatch.emplace();
        Check(!s.boxCentre.get().valid && s.relockGoToStart.get().load() == 0.0 && s.focuserBatteryLogged.get() == -1,
              "4. A1.1c's members built after them");
        s.startInRCControl.emplace(false);
        s.mountIsSimulated.emplace(false);
        s.mount.emplace(&s.core.get().mountProxy);
        s.cordWrap.emplace();
        s.homeKeeper.emplace();
        s.homeMoves.emplace();
        s.pointDrift.emplace();
        s.homeAfterSample.emplace();
        s.homeMx.emplace();
        s.homeFeed.emplace();
        s.homeHooks.emplace();
        s.homeCtl.emplace(s.homeHooks.get());
        Check(s.mount.get() == &s.core.get().mountProxy && s.homeFeed.get().seq == 0 && !s.homeAfterSample.get(),
              "4. A1.1d's members built after them");
        s.homeRun.emplace();
        s.rigCheck.emplace();
        s.rigMx.emplace();
        s.frameSizeBytes.emplace(3840 * 2160);
        s.ownLimit.emplace();
        s.usbMgr.emplace();
        Check(!s.homeRun.get().run.load() && !s.ownLimit.get().active && s.frameSizeBytes.get() == 3840 * 2160,
              "4. A1.1e's members built after them");
        s.wsServer.emplace();
        s.telemetry.emplace();
        s.pendingEvents.emplace();
        s.eventsMutex.emplace();
        s.wxModeKnown.emplace(true);
        s.wxMode.emplace(raduk::core::sky::WeatherMode::Off);
        s.leoben.emplace();
        s.skyWx.emplace();
        s.flights.emplace();
        s.wxAirLogged.emplace(false);
        s.wxCmpNext.emplace(0);
        s.valMu.emplace();
        s.valLog.emplace();
        s.valTarget.emplace();
        s.valPath.emplace();
        s.previewStreamer.emplace();
        {   // RunApp's StopHere guards, in its order: the streamer stops first
            raduk::StopHere<raduk::net::WebSocketServer> a{s.wsServer.get()};
            raduk::StopHere<raduk::net::PreviewStreamer> b{s.previewStreamer.get()};
        }
        Check(s.pendingEvents.get().empty() && s.wxModeKnown.get() && s.valPath.get().empty(),
              "4. A1.1f's members built after them, and stopped twice without harm");
        s.recoveredNotice.emplace();
        s.roiFollow.emplace();
        s.satTap.emplace();
        s.summaryFramesRecorded.emplace(0u);
        s.summaryFramesDropped.emplace(0);
        s.summaryElapsedSec.emplace(0.0);
        s.summaryBytesWritten.emplace(0ull);
        s.summaryRunCount.emplace(0);
        s.summarySeeingAcc.emplace(0.0f);
        s.summarySeeingCount.emplace(0);
        s.summaryWasRecording.emplace(false);
        s.window.emplace();
        s.mposFeed.emplace();
        s.mposAlt.emplace(-1.0f);
        s.mposAz.emplace(-1.0f);
        s.mposReader.emplace();
        s.remoteCmdQueue.emplace();
        s.remoteCmdMutex.emplace();
        {   // RunApp's guards, in its order: the reader joins, then the window goes
            raduk::DestroyHere<raduk::gui::Window> w{s.window.get()};
            s.mposReader.get().th = std::thread([&r = s.mposReader.get()] {
                while (r.run.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            });
            raduk::JoinHere<raduk::MountPosReader> j{s.mposReader.get()};
        }
        Check(!s.mposReader.get().th.joinable() && !s.mposReader.get().run.load()
              && s.mposAlt.get().load() == -1.0f && s.remoteCmdQueue.get().empty()
              && s.summaryFramesRecorded.get() == 0u && s.recoveredNotice.get().empty(),
              "4. A1.1g's members built after them; the reader joined and the window destroyed twice without harm");
        s.controls.emplace();
        s.usbMonitor.emplace();
        s.dewAbsent.emplace(false);
        s.dewSim.emplace();
        s.dewPin.emplace();
        s.dewNames.emplace();
        s.dewLink.emplace([]() -> std::unique_ptr<raduk::core::dew::Transport> { return nullptr; },
                          []() { return std::vector<std::string>{}; }, true);
        s.toolbar.emplace();
        s.gotoPanel.emplace();
        s.alignedAtStart.emplace(false);
        s.skyMap.emplace();
        s.skyMap2.emplace();
        s.workspace.emplace();
        s.kWorkspacePath.emplace("workspace.ini");
        s.workspaceHadConfig.emplace(false);
        s.lastGoTo.emplace();
        s.lockRefMx.emplace();
        s.lockRef.emplace();
        s.locate.emplace();
        s.locateFrame.emplace();
        s.chaseRec.emplace();
        s.chaseRun.emplace();
        s.locateCentre.emplace();
        s.locateProbe.emplace();
        s.locateHand.emplace();
        s.ptOffset.emplace();
        s.ptOffsetMx.emplace();
        s.altAzModelOn.emplace(true);
        s.altAzModel.emplace();
        s.trackLearn.emplace();
        s.altAzMx.emplace();
        s.altAzQueue.emplace();
        s.altAzPath.emplace("pointing_model.csv");
        s.altAzPushToMapsLocked.emplace([](bool) {});
        s.altAzAdvice.emplace();
        {   // RunApp's guards, in its order: the maps, the GoTo panel and the
            // toolbar go, the dew link stops before the USB monitor, then the panel
            raduk::DestroyHere<raduk::gui::ControlPanel> a{s.controls.get()};
            raduk::StopHere<raduk::core::usb::UsbMonitor> b{s.usbMonitor.get()};
            raduk::StopHere<raduk::core::dew::Link> c{s.dewLink.get()};
            raduk::DestroyHere<raduk::gui::ToolbarStrip> d{s.toolbar.get()};
            raduk::DestroyHere<raduk::gui::GoToPanel> e{s.gotoPanel.get()};
            raduk::DestroyHere<raduk::gui::SkyMapWindow> f{s.skyMap.get()};
            raduk::DestroyHere<raduk::gui::SkyMapWindow> g{s.skyMap2.get()};
        }
        Check(!s.lastGoTo.get().valid && !s.locateFrame.get().saved && s.chaseRun.get().altDeg == 45.0
              && s.chaseRun.get().offeredFor == -1.0 && !s.locateProbe.get().on && s.altAzQueue.get().empty()
              && s.altAzModelOn.get() && s.altAzPath.get() == "pointing_model.csv",
              "4. A1.1h's members built after them, named structs keep their defaults; stopped and destroyed twice without harm");
        s.runsBound.emplace();
        s.nightSlotEndJd.emplace(0.0);
        s.objectInfo.emplace();
        s.profileHooks.emplace();
        s.seeingTally.emplace();
        s.seeingFeed.emplace();
        s.seeingNow.emplace();
        s.seeingLastFrame.emplace(0ull);
        s.seeingLastText.emplace();
        s.seeingShakeSaidAt.emplace(-1e9);
        s.fadeWatch.emplace();
        s.afReady.emplace();
        s.restoreBeforeRecording.emplace([]() {});
        s.profileForTarget.emplace();
        s.mountCtrl.emplace();
        s.jogGeneration.emplace(std::make_shared<std::atomic<int>>(0));
        s.invalidateWcs.emplace(std::make_shared<std::function<void()>>([] {}));
        s.warnFastJog.emplace([](int) {});
        s.helpWindow.emplace();
        s.aiChat.emplace();
        s.histWindow.emplace();
        s.sharpWindow.emplace();
        s.tempWindow.emplace();
        s.statusWindow.emplace();
        s.deck.emplace();
        s.skyRunWindow.emplace();
        s.weatherWindow.emplace();
        s.serDeleteWindow.emplace();
        s.serDelIo.emplace();
        s.serDelete.emplace(s.serDelIo.get());
        s.dbWindow.emplace();
        s.dbIni.emplace(L"rig.ini");
        s.dbIo.emplace();
        s.dbTelemetry.emplace("telemetry.db");
        s.dbVault.emplace(s.dbIo.get(), raduk::core::vault::Settings{});
        s.adcAlignWindow.emplace();
        s.adcAlign.emplace();
        s.adcHaveFrame.emplace(false);
        s.skyTracker.emplace();
        s.shareView.emplace();
        s.objectPanel.emplace();
        {   // RunApp's guards, in its order (they end in reverse)
            raduk::DestroyHere<raduk::gui::ObjectInfoPanel> a{s.objectInfo.get()};
            raduk::DestroyHere<raduk::gui::MountController> b{s.mountCtrl.get()};
            raduk::DestroyHere<raduk::gui::HelpWindow> c{s.helpWindow.get()};
            raduk::DestroyHere<raduk::gui::AIChatPanel> d{s.aiChat.get()};
            raduk::EndHere<raduk::gui::StatusWindow, &raduk::gui::StatusWindow::Close> e{s.statusWindow.get()};
            raduk::DestroyHere<raduk::gui::TelemetryDeck> f{s.deck.get()};
            raduk::JoinHere<raduk::app::SerDeleteController> g{s.serDelete.get()};
            raduk::EndHere<raduk::app::DatabasesController, &raduk::app::DatabasesController::Close> h{s.dbVault.get()};
            raduk::DestroyHere<raduk::gui::ShareView> i{s.shareView.get()};
            raduk::DestroyHere<raduk::gui::ObjectPanel> j{s.objectPanel.get()};
        }
        Check(!s.runsBound.get().armed && s.runsBound.get().b.window == 3 && s.nightSlotEndJd.get() == 0.0
              && s.jogGeneration.get()->load() == 0 && s.dbTelemetry.get() == "telemetry.db"
              && !s.adcHaveFrame.get() && !s.profileHooks.get().setFormat,
              "4. A1.1i's members built after them; ended and destroyed twice without harm");
        owner.reset();
        Check(true, "4. and destroyed");
    }
    {   // 5
        const std::string m = ReadSrc("src/main.cpp");
        const std::string h = ReadSrc("src/AppShell.h");
        Check(!m.empty() && !h.empty(), "5. sources found");
        const size_t run = m.find("static int RunApp(bool useEmulator) {");
        const size_t made = m.find("auto shellOwner = std::make_unique<raduk::AppShell>();", run);
        const size_t first = m.find("raduk::core::WorkerSet& workers = shell.workers.emplace();", run);
        Check(run != std::string::npos && made != std::string::npos && first != std::string::npos && made < first,
              "5. RunApp makes the shell before its first local");
        const char* order[] = { "workers", "screenW", "screenH", "buildFresh", "buildFreshEmuDir", "slewFrameMode",
                                "slewHold", "slog", "telemetryStore", "telemetryQuit", "telemetryBackup", "profiles",
                                "core", "moonMap", "nightPlan", "moonRec", "moonFp", "moonFootprintNow",
                                "moonAnchor", "moonAnchorOn",
                                "roiWidth", "roiHeight", "roiBits", "reqW", "reqH", "reqBits", "followGaveUp",
                                "boxCentre", "followEdge", "followHandoff", "followMode", "relock",
                                "relockGoToStart", "relockGoToArrive", "roiStartX", "roiStartY",
                                "focuserRecovery", "focuserLost", "focuserBatteryAt", "focuserBatteryLogAt",
                                "focuserBatteryLogged", "focuserBatteryWatch",
                                "startInRCControl", "mountIsSimulated", "mount", "cordWrap", "homeKeeper",
                                "homeMoves", "pointDrift", "homeAfterSample", "homeMx", "homeFeed", "homeHooks",
                                "homeCtl", "homeRun", "rigCheck", "rigMx", "frameSizeBytes", "ownLimit",
                                "usbMgr", "wsServer", "telemetry", "pendingEvents", "eventsMutex", "wxModeKnown",
                                "wxMode", "leoben", "skyWx", "flights", "wxAirLogged", "wxCmpNext", "valMu", "valLog",
                                "valTarget", "valPath", "previewStreamer",
                                "recoveredNotice", "roiFollow", "satTap", "summaryFramesRecorded",
                                "summaryFramesDropped", "summaryElapsedSec", "summaryBytesWritten",
                                "summaryRunCount", "summarySeeingAcc", "summarySeeingCount",
                                "summaryWasRecording", "window", "mposFeed", "mposAlt", "mposAz", "mposReader",
                                "remoteCmdQueue", "remoteCmdMutex",
                                "controls", "usbMonitor", "dewAbsent", "dewSim", "dewPin", "dewNames", "dewLink",
                                "toolbar", "gotoPanel", "alignedAtStart", "skyMap", "skyMap2", "workspace",
                                "kWorkspacePath", "workspaceHadConfig", "lastGoTo", "lockRefMx", "lockRef",
                                "locate", "locateFrame", "chaseRec", "chaseRun", "locateCentre", "locateProbe",
                                "locateHand", "ptOffset", "ptOffsetMx", "altAzModelOn", "altAzModel", "trackLearn",
                                "altAzMx", "altAzQueue", "altAzPath", "altAzPushToMapsLocked", "altAzAdvice",
                                "runsBound", "nightSlotEndJd", "objectInfo", "profileHooks", "seeingTally",
                                "seeingFeed", "seeingNow", "seeingLastFrame", "seeingLastText", "seeingShakeSaidAt",
                                "fadeWatch", "afReady", "restoreBeforeRecording", "profileForTarget", "mountCtrl",
                                "jogGeneration", "invalidateWcs", "warnFastJog", "helpWindow", "aiChat",
                                "histWindow", "sharpWindow", "tempWindow", "statusWindow", "deck", "skyRunWindow",
                                "weatherWindow", "serDeleteWindow", "serDelIo", "serDelete", "dbWindow", "dbIni",
                                "dbIo", "dbTelemetry", "dbVault", "adcAlignWindow", "adcAlign", "adcHaveFrame",
                                "skyTracker", "shareView", "objectPanel" };
        size_t mPos = run, hPos = 0;
        bool inOrder = true;
        std::string where;
        for (const char* n : order) {
            const std::string bind = std::string(" = shell.") + n + ".emplace(";
            const std::string decl = std::string("> ") + n + ";";
            const size_t mi = m.find(bind, mPos);
            const size_t hi = h.find(n + std::string(";"), hPos);
            if (mi == std::string::npos || hi == std::string::npos) { inOrder = false; where = n; break; }
            mPos = mi + 1;
            hPos = hi + 1;
            (void)decl;
        }
        Check(inOrder, "5. each member bound on its old line, in the shell's order", where);
    }

    printf(g_fail ? "FAILED: %d\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
