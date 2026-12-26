#pragma once
// ============================================================
// AppShell.h -- architecture stage 1, A1.1 (backlog 1.10): RunApp's
// locals as members, in the same order
// ============================================================
//
// docs/ARCHITECTURE-PLAN.md 5.1. RunApp cannot be split into functions
// as it stands: its lambdas capture locals by reference. With the locals
// held here, a block can move to `WireX(AppShell& s)` later with its body
// unchanged but for `s.`.
//
// Each member is a core::Slot (core/Slot.h): RunApp builds it on the line
// the local stood on and binds a reference under the old name, so the
// order of construction is exactly today's. RunApp makes the shell
// before anything else and it dies last, and members die in reverse
// order of declaration, so the order of destruction is today's too.
// KEEP THE MEMBERS IN RUNAPP'S ORDER: destruction order is behaviour
// (the exit path stops the preview streamer before the WebSocket server
// it sends through, for one).
//
// The move is staged. A1.1a (this file's first version) holds the locals
// RunApp declares before AppCore; A1.1b, AppCore to the Moon anchor;
// A1.1c, the camera's format to the focuser's battery watch; A1.1d, the
// mount's state to HOME's controller; A1.1e, HOME's drive thread to the
// USB traffic manager; A1.1f, the WebSocket server to the preview
// streamer; A1.1g, the recovery notice to the remote command queue;
// A1.1h, the control panel to the pointing model's advice; A1.1i, the
// pending RUNS bound to the object panel. The rest follow in RunApp's
// order;
// lambdas, references and function statics stay in RunApp, since a
// lambda's type has no name and a reference or static has no lifetime
// for the shell to keep.
//
// This header sits at the top of src/ beside main.cpp: it is the
// composition root, which may include every layer (tools/layer_check.py
// does not check it).
// ============================================================

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// First: it brings winsock2.h, which must come before windows.h.
#include "net/WebSocketServer.h"

#include "app/AppCore.h"
#include "app/HomeController.h"
#include "app/RigCheckController.h"
#include "app/MoonAnchor.h"
#include "app/MoonMapController.h"
#include "app/NightPlanController.h"

#include "core/BuildFreshness.h"
#include "core/CordWrap.h"
#include "core/EafLink.h"
#include "core/FocuserTrust.h"
#include "core/IMount.h"
#include "core/MountHome.h"
#include "core/MountPosFeed.h"
#include "core/LocateSearch.h"
#include "core/ChaseSolve.h"
#include "core/ProbeCentre.h"
#include "core/PointingOffset.h"
#include "core/AltAzPointingModel.h"
#include "core/TrackLearn.h"
#include "core/UsbScanWin.h"
#include "core/DewHeaterLink.h"
#include "core/DewView.h"
#include "core/SeeingTally.h"
#include "core/SeeingFeed.h"
#include "core/SeeingRun.h"
#include "core/FadeWatch.h"
#include "core/AfReadiness.h"
#include "core/ADCAlignment.h"
#include "core/SkyConditions.h"
#include "app/SerDeleteView.h"
#include "app/DatabasesView.h"
#include "profiles/TargetProfile.h"
#include "core/PointingDrift.h"
#include "core/RelockPolicy.h"
#include "core/RoiFollower.h"
#include "core/SatImageLock.h"
#include "core/SiteWeather.h"
#include "core/SkyWeatherClient.h"
#include "core/SessionLog.h"
#include "core/SlewFrame.h"
#include "core/Slot.h"
#include "core/TelemetryStore.h"
#include "core/USBTrafficManager.h"
#include "core/ValidationLog.h"
#include "net/APEXTelemetry.h"
#include "net/FlightClient.h"
#include "net/LeobenClient.h"
#include "net/PreviewStreamer.h"
#include "gui/Window.h"
#include "gui/ControlPanel.h"
#include "gui/ToolbarStrip.h"
#include "gui/GoToPanel.h"
#include "gui/SkyMapWindow.h"
#include "gui/WorkspaceLayout.h"
#include "gui/ObjectInfoPanel.h"
#include "gui/MountController.h"
#include "gui/HelpWindow.h"
#include "gui/AIChatPanel.h"
#include "gui/HistogramWindow.h"
#include "gui/SharpnessWindow.h"
#include "gui/TemperatureWindow.h"
#include "gui/StatusWindow.h"
#include "gui/TelemetryDeck.h"
#include "gui/LinesWindow.h"
#include "gui/DatabasesWindow.h"
#include "gui/ADCAlignWindow.h"
#include "gui/ShareView.h"
#include "gui/ObjectPanel.h"
#include "core/WorkerSet.h"
#include "profiles/ProfileManager.h"
#include "sky/LunarFootprint.h"

namespace raduk {

// RunApp's local types, named here so the shell can hold them (A1.1b).

// A recording made for a section of the Moon is filed under the section:
// by a run, or by a person who went to one with the map's GOTO.
struct MoonRec {
    bool        on = false;       // the next recording is a section's
    std::string prefix, dir;
    std::string armed;            // GOTO went here; RECORD files it
    std::string manual;           // the section a hand recording is of
    bool        donePending = false, doneNormal = false;
    std::string donePath;
};

// Phase 162h: where on the Moon the recording in hand was pointed, worked
// out as it starts (the observation record carries it), and handed to the
// map when the writer says it is done. The completion arrives on the
// writer's thread, hence the lock.
struct MoonFp {
    std::mutex  mx;
    bool        have = false;
    sky::LunarFootprint fp;
    bool        donePending = false, doneNormal = false;
    std::string donePath;
};

// 2026-12-12: where the target sits inside a box waiting to be applied
// (frame pixels). Was an unnamed struct in RunApp.
struct BoxCentre { bool valid = false; float x = 0.f, y = 0.f; };

// The mount poll thread's latest readings: motor counts and the hand
// control's alt/az.
struct HomeFeed {
    std::mutex mx;
    unsigned seq = 0;
    bool eOk = false, zOk = false;
    double eAz = 0, eAlt = 0, zAlt = 0, zAz = 0;
};

// HOME's drive thread. Its destructor joins as a backstop; RunApp joins it
// earlier, where the local stood, through JoinHere.
struct HomeRunner {
    std::mutex thMx;
    std::thread th;
    std::atomic<bool> run{false};
    void Join() { run = false; if (th.joinable()) th.join(); }
    ~HomeRunner() { Join(); }
};

// A joiner's state can live in the shell while its join stays on its old
// line: this local's destructor joins where the old local's did, before
// the locals its thread uses die. A second Join (the backstop) is a no-op.
template <class T>
struct JoinHere {
    T& t;
    explicit JoinHere(T& joiner) : t(joiner) {}
    JoinHere(const JoinHere&) = delete;
    JoinHere& operator=(const JoinHere&) = delete;
    ~JoinHere() { t.Join(); }
};

// The same for an object whose thread ends with Stop() (the WebSocket
// server, the preview streamer, the weather and flight clients). Their
// Stop() may be called twice; the second, from their destructor, does
// nothing.
template <class T>
struct StopHere {
    T& t;
    explicit StopHere(T& stoppable) : t(stoppable) {}
    StopHere(const StopHere&) = delete;
    StopHere& operator=(const StopHere&) = delete;
    ~StopHere() { t.Stop(); }
};

// The same for an object whose resources go with Destroy() (the main
// window: its HWND). Destroy() may be called twice; the second, from the
// destructor, does nothing.
template <class T>
struct DestroyHere {
    T& t;
    explicit DestroyHere(T& destroyable) : t(destroyable) {}
    DestroyHere(const DestroyHere&) = delete;
    DestroyHere& operator=(const DestroyHere&) = delete;
    ~DestroyHere() { t.Destroy(); }
};

// The same for an object whose end is some other method: the status
// window's drive scanner (Close), the databases controller's
// running job (Close). The method may be called twice; the second, from
// the destructor, does nothing.
template <class T, void (T::*End)()>
struct EndHere {
    T& t;
    explicit EndHere(T& endable) : t(endable) {}
    EndHere(const EndHere&) = delete;
    EndHere& operator=(const EndHere&) = delete;
    ~EndHere() { (t.*End)(); }
};

// Phase 227.0: the thread that reads the mount's position every 2 s. Its
// destructor joins as a backstop; RunApp joins it where the local stood
// (JoinHere). Was a local struct in RunApp (A1.1g).
struct MountPosReader {
    std::atomic<bool> run{true};
    std::thread th;
    void Join() { run = false; if (th.joinable()) th.join(); }
    ~MountPosReader() { Join(); }
};

// A dashboard command, queued by the WebSocket thread and drained on the
// window thread (WM_USER+1). Was a local struct in RunApp (A1.1g).
struct RemoteCmd { std::string cmd; std::string arg; };

// RunApp's unnamed structs for GoTo, LOCATE and CHASE, named here so the
// shell can hold them (A1.1g). Fields and defaults unchanged.

// Phase 176.0: the last GoTo, for the pointing record.
struct LastGoTo { std::string name; double raH = 0, decDeg = 0; bool valid = false; };

// Phase 176.5: the frame the owner had before LOCATE, given back after.
struct LocateFrame {
    bool saved = false; int w = 0, h = 0, cx = 0, cy = 0;
    bool restoreOnLock = false;
    core::LocateSearch::State lastState = core::LocateSearch::State::Idle;
};

// Phase 208.0: a running chase.
struct ChaseRun {
    bool on = false;              // the running LOCATE is a chase
    bool baseMount = false;       // from the hand control's position near the loss (else round the GoTo's target)
    double baseRa = 0, baseDec = 0;   // J2000, the hand control's frame
    core::ChaseLoss loss;
    core::ChaseTuning tune;
    bool offered = false;         // the "press LOCATE to chase it" line, once per loss
    double offeredFor = -1.0;
    double altDeg = 45.0;         // the planet's altitude, from the last position read
    double lastMountRead = -1e9;
    bool   missRead = false;      // a position read on the first frame without the planet
};

// Phase 208.0: a found planet brought to the middle before PLANET LOCK.
struct LocateCentre { bool on = false; double t0 = 0; bool moved = false; };

// Phase 208.2: the probe moves that read the axes off the planet itself.
struct LocateProbe {
    bool on = false;          // a probe sequence is running
    bool settling = false;    // a move went out; waiting for the mount
    bool moved = false;       // the mount stopped slewing after it
    int misses = 0;           // settled frames without the planet; three say it is gone
    double t0 = 0;
    double baseDx = 0, baseDy = 0;   // locate.Cur() at the find, deg
    core::ProbeCentre p;
};

// 2026-12-23: the hand control's position at the LOCATE press.
struct LocateHand { bool on = false; double ra = 0, dec = 0; };

// Phase 176.2: a pointing model point queued by the solve worker. Was a
// local struct in RunApp.
struct AltAzPending { double raJ, decJ, mAlt, mAz; std::string src, target; };

// A GOTO + RUNS bound waiting for its slew, applied to the next RUNS the
// chain starts. Was a local struct in RunApp (A1.1i).
struct PendingRunsBound {
    bool armed = false;      // a GOTO + RUNS is waiting for its slew
    bool applyNext = false;  // the next startRunsAs takes the bound
    std::string target;
    gui::GoToPanel::RunsBound b;
};

// Phase 85: the hooks ApplyProfile calls, so a profile's format reaches
// the camera and its values the panel. Moved here from main.cpp (A1.1i) so
// the shell can hold RunApp's; main.cpp names it with a using. Comments on
// each hook are main.cpp's, unchanged.
struct ProfileApplyHooks {
    // Null leaves the capture format alone. Supplied only for an
    // explicit target selection -- startup must stay at full frame.
    std::function<void(int w, int h, int bits)> setFormat;
    // Null leaves the panel showing whatever it showed before.
    std::function<void(const profiles::TargetProfile&)>   syncUi;
    // Phase 95. Null leaves star mode as it was. Told on every profile
    // apply, because whether the star metrics mean anything depends
    // entirely on what the scope is pointed at.
    std::function<void(bool)>                   setStarMode;
    // Phase 100. Null leaves the assistant's clamp where it was. Told
    // on every profile apply, because a DSO rail and a planetary rail
    // differ by four orders of magnitude and an assistant capped at a
    // planetary ceiling cannot expose a deep-sky sub at all.
    std::function<void(const profiles::TargetProfile&)>   setAERails;
    // 2026-11-12. True while the centroid tracker holds the mount's axes
    // (hand control tracking off, the app driving the rates): the
    // profile's tracking mode and rate are then left alone, because
    // writing them would switch the hand control's tracking back on
    // underneath the guider. Null means never busy.
    std::function<bool()>                       mountBusy;
};

// 2026-11-24: the owner's limit while a recording runs to the derotation
// window instead (core/RecordingCap.h); put back after. Was an unnamed
// struct in RunApp.
struct OwnLimit { bool active = false; bool byFrames = true; uint32_t frames = 0; double sec = 0.0; };

struct AppShell {
    template <class T> using Slot = core::Slot<T>;

    // ── A1.1a: from the top of RunApp to the profiles, in order ──
    Slot<core::WorkerSet>              workers;          // first, so it dies last (debt C4)
    Slot<int>                          screenW;
    Slot<int>                          screenH;
    Slot<core::freshness::Result>      buildFresh;
    Slot<bool>                         buildFreshEmuDir;
    Slot<core::SlewFrameMode>          slewFrameMode;
    Slot<core::SlewFrameHold>          slewHold;
    Slot<core::SessionLog>             slog;
    Slot<std::unique_ptr<core::telemetry::Store>> telemetryStore;
    Slot<std::atomic<bool>>            telemetryQuit;
    Slot<std::thread>                  telemetryBackup;
    Slot<profiles::ProfileManager>     profiles;

    // ── A1.1b: AppCore to the Moon anchor, in order ──
    // (RunApp's `static MainUiSink mainUi` sits between core and moonMap;
    // a function static outlives the shell, as it outlived the locals.)
    Slot<app::AppCore>                 core;
    Slot<app::MoonMapController>       moonMap;
    Slot<app::NightPlanController>     nightPlan;
    Slot<MoonRec>                      moonRec;
    Slot<MoonFp>                       moonFp;
    Slot<std::function<sky::LunarFootprint(double, double, int, int, int)>> moonFootprintNow;
    Slot<app::MoonAnchor>              moonAnchor;
    Slot<bool>                         moonAnchorOn;

    // ── A1.1c: the camera's format, the ROI follow and the focuser's
    // state, in order (the references to AppCore's devices stay in RunApp) ──
    Slot<int>                          roiWidth;
    Slot<int>                          roiHeight;
    Slot<int>                          roiBits;
    Slot<int>                          reqW;
    Slot<int>                          reqH;
    Slot<int>                          reqBits;
    Slot<bool>                         followGaveUp;
    Slot<BoxCentre>                    boxCentre;
    Slot<core::RoiEdgeWatch>           followEdge;
    Slot<core::FollowHandoff>          followHandoff;
    Slot<core::RoiFollowLink::Mode>    followMode;
    Slot<core::RelockState>            relock;
    Slot<std::atomic<double>>          relockGoToStart;
    Slot<std::atomic<double>>          relockGoToArrive;
    Slot<int>                          roiStartX;
    Slot<int>                          roiStartY;
    Slot<core::FocuserRecovery>        focuserRecovery;
    Slot<bool>                         focuserLost;
    Slot<double>                       focuserBatteryAt;
    Slot<double>                       focuserBatteryLogAt;
    Slot<int>                          focuserBatteryLogged;
    Slot<core::EafBatteryWatch>        focuserBatteryWatch;

    // ── A1.1d: the mount's state and HOME's controller, in order ──
    // Stops before RunApp's HomeRunner: its destructor joins a thread that
    // calls lambdas still local to RunApp, so it must die before them, and
    // moves only once they do. A joiner never comes here ahead of what its
    // thread uses.
    Slot<bool>                         startInRCControl;
    Slot<bool>                         mountIsSimulated;
    Slot<core::IMount*>                mount;
    Slot<core::CordWrapTracker>        cordWrap;
    Slot<core::HomeKeeper>             homeKeeper;
    Slot<core::MoveLog>                homeMoves;
    Slot<core::PointingDrift>          pointDrift;
    Slot<std::function<void(double)>>  homeAfterSample;
    Slot<std::mutex>                   homeMx;
    Slot<HomeFeed>                     homeFeed;
    Slot<app::HomeHooks>               homeHooks;
    Slot<app::HomeController>          homeCtl;

    // ── A1.1e: HOME's drive thread to the USB traffic manager, in order ──
    // homeRun's join stays in RunApp (JoinHere). emuSunGuardOff, emulator
    // builds only, stays a local.
    Slot<HomeRunner>                   homeRun;
    Slot<app::RigCheckController>      rigCheck;
    Slot<std::mutex>                   rigMx;
    Slot<int>                          frameSizeBytes;
    Slot<OwnLimit>                     ownLimit;
    Slot<core::USBTrafficManager>      usbMgr;

    // ── A1.1f: the WebSocket server to the preview streamer, in order ──
    // Each threaded one is stopped in RunApp on its old line (StopHere),
    // the preview streamer before the server it sends through.
    Slot<net::WebSocketServer>         wsServer;
    Slot<net::APEXTelemetry>           telemetry;
    Slot<std::vector<net::SessionEvent>> pendingEvents;
    Slot<std::mutex>                   eventsMutex;
    Slot<bool>                         wxModeKnown;
    Slot<core::sky::WeatherMode>       wxMode;
    Slot<net::LeobenClient>            leoben;
    Slot<core::sky::SkyWeatherClient>  skyWx;
    Slot<net::FlightClient>            flights;
    Slot<bool>                         wxAirLogged;
    Slot<int64_t>                      wxCmpNext;
    Slot<std::mutex>                   valMu;
    Slot<core::validation::Recorder>   valLog;
    Slot<std::string>                  valTarget;
    Slot<std::string>                  valPath;
    Slot<net::PreviewStreamer>         previewStreamer;

    // ── A1.1g: the recovery notice to the remote command queue, in order ──
    // (capturer is a reference to AppCore's and stays in RunApp.) The
    // window's HWND is destroyed in RunApp on its old line (DestroyHere),
    // and the position reader joined there (JoinHere): window handlers and
    // the reader's thread may reach lambdas still local to RunApp.
    Slot<std::wstring>                 recoveredNotice;
    Slot<core::RoiFollowLink>          roiFollow;
    Slot<core::SatFrameTap>            satTap;
    Slot<uint32_t>                     summaryFramesRecorded;
    Slot<int>                          summaryFramesDropped;
    Slot<double>                       summaryElapsedSec;
    Slot<uint64_t>                     summaryBytesWritten;
    Slot<int>                          summaryRunCount;
    Slot<float>                        summarySeeingAcc;
    Slot<int>                          summarySeeingCount;
    Slot<bool>                         summaryWasRecording;
    Slot<gui::Window>                  window;
    Slot<core::mountpos::Feed>         mposFeed;
    Slot<std::atomic<float>>           mposAlt;
    Slot<std::atomic<float>>           mposAz;
    Slot<MountPosReader>               mposReader;
    Slot<std::vector<RemoteCmd>>       remoteCmdQueue;
    Slot<std::mutex>                   remoteCmdMutex;

    // ── A1.1h: the control panel to the pointing model's advice, in order ──
    // Each window's HWND is destroyed in RunApp on its old line
    // (DestroyHere), and the USB monitor and the dew heater link are
    // stopped there (StopHere), the link first: its port lookup reads the
    // monitor. RunApp's kMaps (pointers to the two maps) and its function
    // statics stay in RunApp.
    Slot<gui::ControlPanel>            controls;
    Slot<core::usb::UsbMonitor>        usbMonitor;
    Slot<bool>                         dewAbsent;
    Slot<std::shared_ptr<core::dew::Sim>> dewSim;
    Slot<std::string>                  dewPin;
    Slot<core::dew::Names>             dewNames;
    Slot<core::dew::Link>              dewLink;
    Slot<gui::ToolbarStrip>            toolbar;
    Slot<gui::GoToPanel>               gotoPanel;
    Slot<bool>                         alignedAtStart;
    Slot<gui::SkyMapWindow>            skyMap;
    Slot<gui::SkyMapWindow>            skyMap2;
    Slot<gui::WorkspaceLayout>         workspace;
    Slot<std::string>                  kWorkspacePath;
    Slot<bool>                         workspaceHadConfig;
    Slot<LastGoTo>                     lastGoTo;
    Slot<std::mutex>                   lockRefMx;
    Slot<core::LockTargetRef>          lockRef;
    Slot<core::LocateSearch>           locate;
    Slot<LocateFrame>                  locateFrame;
    Slot<core::ChaseRecorder>          chaseRec;
    Slot<ChaseRun>                     chaseRun;
    Slot<LocateCentre>                 locateCentre;
    Slot<LocateProbe>                  locateProbe;
    Slot<LocateHand>                   locateHand;
    Slot<core::PointingOffsetKeeper>   ptOffset;
    Slot<std::mutex>                   ptOffsetMx;
    Slot<bool>                         altAzModelOn;
    Slot<core::AltAzPointingModel>     altAzModel;
    Slot<core::TrackLearner>           trackLearn;
    Slot<std::mutex>                   altAzMx;
    Slot<std::vector<AltAzPending>>    altAzQueue;
    Slot<std::string>                  altAzPath;
    Slot<std::function<void(bool)>>    altAzPushToMapsLocked;
    Slot<std::string>                  altAzAdvice;

    // ── A1.1i: the pending RUNS bound to the object panel, in order ──
    // Each window whose destructor destroyed its HWND has it destroyed in
    // RunApp on its old line (DestroyHere); the windows with no destructor
    // (histogram, sharpness, temperature, the line windows, databases,
    // ADC) never did, and still do not. The status window's drive scanner,
    // the SER delete worker and the databases job end there too (EndHere,
    // JoinHere). lastFadeAt (a time point) and the function statics stay in
    // RunApp.
    Slot<PendingRunsBound>             runsBound;
    Slot<double>                       nightSlotEndJd;
    Slot<gui::ObjectInfoPanel>         objectInfo;
    Slot<ProfileApplyHooks>            profileHooks;
    Slot<core::SeeingTally>            seeingTally;
    Slot<core::SeeingFeed>             seeingFeed;
    Slot<core::SeeingNow>              seeingNow;
    Slot<uint64_t>                     seeingLastFrame;
    Slot<std::string>                  seeingLastText;
    Slot<double>                       seeingShakeSaidAt;
    Slot<core::FadeWatch>              fadeWatch;
    Slot<core::AfReadyOut>             afReady;
    Slot<std::function<void()>>        restoreBeforeRecording;
    Slot<std::function<void(const std::string&, bool)>> profileForTarget;
    Slot<gui::MountController>         mountCtrl;
    Slot<std::shared_ptr<std::atomic<int>>> jogGeneration;
    Slot<std::shared_ptr<std::function<void()>>> invalidateWcs;
    Slot<std::function<void(int)>>     warnFastJog;
    Slot<gui::HelpWindow>              helpWindow;
    Slot<gui::AIChatPanel>             aiChat;
    Slot<gui::HistogramWindow>         histWindow;
    Slot<gui::SharpnessWindow>         sharpWindow;
    Slot<gui::TemperatureWindow>       tempWindow;
    Slot<gui::StatusWindow>            statusWindow;
    Slot<gui::TelemetryDeck>           deck;
    Slot<gui::LinesWindow>             skyRunWindow;
    Slot<gui::LinesWindow>             weatherWindow;
    Slot<gui::LinesWindow>             serDeleteWindow;
    Slot<app::SerDeleteController::Io> serDelIo;
    Slot<app::SerDeleteController>     serDelete;
    Slot<gui::DatabasesWindow>         dbWindow;
    Slot<std::wstring>                 dbIni;
    Slot<app::DatabasesController::Io> dbIo;
    Slot<std::string>                  dbTelemetry;
    Slot<app::DatabasesController>     dbVault;
    Slot<gui::ADCAlignWindow>          adcAlignWindow;
    Slot<core::ADCAlignment>           adcAlign;
    Slot<bool>                         adcHaveFrame;
    Slot<core::SkyTracker>             skyTracker;
    Slot<gui::ShareView>               shareView;
    Slot<gui::ObjectPanel>             objectPanel;
};

}  // namespace raduk
