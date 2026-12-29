#pragma once
// ============================================================
// LivePublisher.h -- the live view's publisher (LV1, 2026-12-26)
//
// docs/LIVE-VIEW-SPEC.md 4.3, first cut. Posts the browser preview's
// finished JPEG (PreviewStreamer's tap: the app window's picture since
// the same day) to the live view relay on Google Cloud, one HTTPS POST
// a picture, outbound only. No port is opened here, nothing listens.
//
// Rules, in order:
//   OFF AT EVERY START. Nothing runs until the owner turns it on
//     (Ctrl+Shift+L). Turning it off stops the thread at once.
//   IT READS NOTHING BACK BUT A STATUS CODE and the X-Viewers number.
//     The relay cannot ask this app to do anything: there is no code
//     here that would act on a reply.
//   NEWEST WINS, NOTHING QUEUES. One pending picture; a slow uplink
//     costs pictures, never camera frames. Off the capture thread and
//     the recording path: the only cost to the render loop is the tap's
//     copy of a finished JPEG, once a second.
//   CAPPED. One picture a second, and a byte budget (2 Mbit/s averaged
//     over 10 s) on top. 429 slows it down; any other failure backs off,
//     up to 30 s.
//   NO METADATA LEAVES. A JPEG with an APP1..APP15 or comment segment
//     (EXIF, XMP: places a location can hide) is not sent. WIC writes
//     only JFIF's APP0, so this should never trigger; it is the check.
//   THE TOKEN lives in Windows Credential Manager
//     (RadukCapture/LiveView/relay), never in rig.ini, a log or the repo.
//
// Header-only on purpose: main.cpp (the composition root) is the one
// includer, and tests/live_publisher.cpp tests the pacing, the metadata
// check and the thread against a fake transport, with no network.
// ============================================================

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace raduk::net {

// ── Pure parts ───────────────────────────────────────────────

// True if the JPEG carries anything but image data and JFIF's APP0.
// Also true for anything that is not a well-formed JPEG header, so a
// bad buffer is never sent either.
inline bool JpegHasMetadata(const std::vector<uint8_t>& b) {
    if (b.size() < 4 || b[0] != 0xFF || b[1] != 0xD8) return true;
    size_t i = 2;
    while (i + 4 <= b.size()) {
        if (b[i] != 0xFF) return true;
        const uint8_t m = b[i + 1];
        if (m == 0xDA) return false;                       // start of scan
        if ((m >= 0xE1 && m <= 0xEF) || m == 0xFE) return true;
        const size_t len = ((size_t)b[i + 2] << 8) | b[i + 3];
        if (len < 2) return true;
        i += 2 + len;
    }
    return true;
}

// A generic credential's blob as text. cmdkey and Credential Manager
// store the password as UTF-16LE (every second byte 0 for a hex token);
// another tool may store plain bytes. Either way the token comes back as
// ASCII, with surrounding spaces and line ends trimmed, since a token
// pasted with a trailing newline must still match.
inline std::string DecodeCredentialBlob(const uint8_t* b, size_t n) {
    std::string out;
    if (!b || !n) return out;
    bool utf16 = n >= 2 && n % 2 == 0;
    for (size_t i = 1; utf16 && i < n; i += 2)
        if (b[i] != 0) utf16 = false;
    if (utf16) {
        for (size_t i = 0; i + 1 < n; i += 2) {
            if (b[i] == 0) break;
            out.push_back((char)b[i]);
        }
    } else {
        for (size_t i = 0; i < n && b[i]; ++i) out.push_back((char)b[i]);
    }
    auto ws = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!out.empty() && ws(out.back())) out.pop_back();
    size_t s = 0;
    while (s < out.size() && ws(out[s])) ++s;
    return out.substr(s);
}

// What a publish failure means, for the log and the notice. Never holds
// the token.
inline std::string DescribePublishStatus(int status, unsigned long winhttpError) {
    if (status >= 200 && status < 300) return "ok";
    if (status == 401) return "the relay refused the publish token (paste it again in PREFS > LIVE STREAMING)";
    if (status == 413) return "the picture was larger than the relay takes";
    if (status == 415) return "the relay refused the picture as not a plain JPEG";
    if (status == 429) return "the relay asked it to slow down";
    if (status == 0) return "no answer from the relay (WinHTTP error " + std::to_string(winhttpError) + ")";
    return "the relay answered HTTP " + std::to_string(status);
}

// The status strip's SHARING field (the owner, 2026-12-26: "Add it to
// the display"). Empty text: the field is hidden (live view off).
// light: 1 green (the relay is taking pictures), 2 red (it is not),
// 3 amber (on, no answer yet).
struct LiveIndicator { std::string text; int light = 0; };
inline LiveIndicator MakeLiveIndicator(bool active, int lastStatus, uint64_t sent, int viewers) {
    LiveIndicator li;
    if (!active) return li;
    if (lastStatus >= 200 && lastStatus < 300) {
        const int v = viewers < 0 ? 0 : viewers;
        li.text = "SHARING " + std::to_string(v) + (v == 1 ? " viewer" : " viewers");
        li.light = 1;
    } else if (lastStatus == 0 && sent == 0) {
        li.text = "SHARING...";
        li.light = 3;
    } else {
        li.text = lastStatus == 401 ? "SHARING: TOKEN REFUSED"
                : lastStatus == 413 ? "SHARING: TOO LARGE"
                : lastStatus == 0   ? "SHARING: NO ANSWER"
                : "SHARING: HTTP " + std::to_string(lastStatus);
        li.light = 2;
    }
    return li;
}

// The viewer's live badge (the owner, 2026-12-27: "I need an indicator on
// the Star Machine viewer that shows 'Live on RadukCapture.com' so a person
// walking by could pull it up on their phone And I will know that the
// session is live. When it's not live it should say 'no active live
// session on RadukCapture.com' there should be a red light when active and
// a grey light when inactive"). Live means the relay is taking pictures
// now (the SHARING field's green), not just that the live view is on: a
// refused token or no answer shows the grey light.
//
// Phase 236 (2026-12-28): the address is the user's own, from PREFS > LIVE
// STREAMING's site address (core/LiveStreaming.h SiteDisplay), not a fixed
// "RadukCapture.com": "so anyone can point it at their own website the way
// I use radukcapture.com". With no site address set the words name no site.
struct LiveBadge { bool live = false; std::wstring text; };
inline LiveBadge MakeLiveBadge(bool active, int lastStatus, uint64_t sent, int viewers,
                               const std::wstring& site = std::wstring()) {
    LiveBadge b;
    b.live = MakeLiveIndicator(active, lastStatus, sent, viewers).light == 1;
    if (b.live) {
        b.text = site.empty() ? L"Live now" : L"Live on " + site;
        if (viewers > 0) b.text += L"  \u00B7  " + std::to_wstring(viewers) + (viewers == 1 ? L" viewer" : L" viewers");
    } else {
        b.text = site.empty() ? L"no active live session" : L"no active live session on " + site;
    }
    return b;
}

// Who watched (the owner, 2026-12-27: "Add it after 507"). The relay
// answers each picture with the number watching now (X-Viewers) and
// tonight's visits, distinct visitors and peak (X-Viewer-Visits,
// -Visitors, -Peak), -1 where an older relay sends none. The app logs
// them once a minute and sums the session up when live view turns off.
struct RelayCounts {
    int viewers  = -1;
    int visits   = -1;
    int visitors = -1;
    int peak     = -1;
};

// The session's own record, from the counts seen while live view was on:
// the most watching at once and when (local time), and the relay's
// latest night totals.
struct ViewerTally {
    int     peak      = 0;
    int64_t peakAt    = 0;      // time_t of the first time it reached the peak; 0 = never
    int     visits    = -1;     // the relay's, tonight
    int     visitors  = -1;
    int     relayPeak = -1;

    void Observe(const RelayCounts& c, int64_t now) {
        if (c.viewers > peak) { peak = c.viewers; peakAt = now; }
        if (c.visits >= 0)   visits = c.visits;
        if (c.visitors >= 0) visitors = c.visitors;
        if (c.peak >= 0)     relayPeak = c.peak;
    }
};

inline std::string ClockText(int64_t t) {
    if (t <= 0) return "-";
    std::time_t tt = (std::time_t)t;
    std::tm lt{};
#ifdef _WIN32
    localtime_s(&lt, &tt);
#else
    localtime_r(&tt, &lt);
#endif
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", lt.tm_hour, lt.tm_min);
    return buf;
}

// The once-a-minute log line.
inline std::string ViewerMinuteLine(const RelayCounts& now, const ViewerTally& t) {
    std::string s = "[LIVE] viewers " + (now.viewers < 0 ? std::string("?") : std::to_string(now.viewers));
    s += "; this session's peak " + std::to_string(t.peak);
    if (t.peakAt) s += " at " + ClockText(t.peakAt);
    if (t.visits >= 0) s += "; tonight on the relay " + std::to_string(t.visits) + " visits, " +
                            std::to_string(t.visitors < 0 ? 0 : t.visitors) + " visitors, peak " +
                            std::to_string(t.relayPeak < 0 ? 0 : t.relayPeak);
    return s + "\n";
}

// The line written when live view turns off.
inline std::string ViewerSummaryLine(const ViewerTally& t) {
    std::string s = "[LIVE] session viewers: peak " + std::to_string(t.peak);
    if (t.peakAt) s += " at " + ClockText(t.peakAt);
    if (t.visits >= 0) s += "; tonight on the relay " + std::to_string(t.visits) + " visits, " +
                            std::to_string(t.visitors < 0 ? 0 : t.visitors) + " visitors, peak " +
                            std::to_string(t.relayPeak < 0 ? 0 : t.relayPeak);
    else s += "; the relay sent no totals (redeploy it for visits and visitors)";
    return s + "\n";
}

// When to send. Times in ms on any steady clock.
struct LivePacer {
    int64_t  minIntervalMs = 1000;            // one picture a second
    uint64_t budgetBytes   = 2500000;         // 2 Mbit/s over...
    int64_t  budgetWindowMs = 10000;          // ...10 s
    int64_t  maxBackoffMs  = 30000;

    int64_t  lastSentMs    = -1000000;
    int64_t  backoffUntil  = 0;
    int64_t  backoffMs     = 0;
    std::deque<std::pair<int64_t, uint64_t>> window;   // (time, bytes) of sends

    uint64_t InWindow(int64_t now) {
        while (!window.empty() && now - window.front().first >= budgetWindowMs) window.pop_front();
        uint64_t s = 0;
        for (const auto& w : window) s += w.second;
        return s;
    }
    // Earliest time a send may start.
    int64_t NextAt() const { return (std::max)(lastSentMs + minIntervalMs, backoffUntil); }
    bool Due(int64_t now) const { return now >= NextAt(); }
    // Whether `bytes` more stays inside the budget.
    bool Fits(int64_t now, uint64_t bytes) { return InWindow(now) + bytes <= budgetBytes; }
    void Sent(int64_t now, uint64_t bytes) {
        lastSentMs = now;
        window.emplace_back(now, bytes);
    }
    // After the relay answered `status` (0 = no answer at all).
    void Answered(int64_t now, int status) {
        if (status >= 200 && status < 300) { backoffMs = 0; backoffUntil = 0; return; }
        if (status == 429) backoffMs = 2000;
        else backoffMs = backoffMs ? (std::min)(backoffMs * 2, maxBackoffMs) : 1000;
        backoffUntil = now + backoffMs;
    }
};

// ── The thread ───────────────────────────────────────────────

class LivePublisher {
public:
    // Sends one JPEG; returns the HTTP status (0 when nothing answered)
    // and sets the counts from the reply's X-Viewers* headers, or -1.
    using Transport = std::function<int(const std::vector<uint8_t>& jpeg, RelayCounts& counts)>;
    // Sends one telemetry JSON (2026-12-27); returns the HTTP status.
    using TelemetryTransport = std::function<int(const std::string& json)>;

    LivePublisher() = default;
    ~LivePublisher() { Stop(); }
    LivePublisher(const LivePublisher&) = delete;
    LivePublisher& operator=(const LivePublisher&) = delete;

    void Start(Transport t, TelemetryTransport tt = {}) {
        Stop();
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_transport = std::move(t);
            m_telTransport = std::move(tt);
            m_stop = false;
            m_have = false;
            m_haveTel = false;
            m_pendingTel.clear();
            m_pacer = LivePacer{};
            m_pacer.budgetBytes = m_budgetBytes;
        }
        // A new session hears its own numbers, not the last one's.
        m_viewers.store(-1); m_visits.store(-1); m_visitors.store(-1); m_relayPeak.store(-1);
        m_active.store(true);
        m_thread = std::thread(&LivePublisher::Run, this);
    }

    // The kill switch: returns once the thread is gone. A POST in flight
    // finishes or times out first (the transport's own timeouts).
    void Stop() {
        m_active.store(false);
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_stop = true;
            m_have = false;
            m_pending.clear();
            m_haveTel = false;
            m_pendingTel.clear();
        }
        m_cv.notify_all();
        if (m_thread.joinable()) m_thread.join();
    }

    bool Active() const { return m_active.load(); }

    // Called with every finished preview JPEG (twice a second). Copies it
    // only while active; the newest replaces whatever is waiting.
    void Offer(const std::vector<uint8_t>& jpeg) {
        if (!m_active.load() || jpeg.empty()) return;
        std::vector<uint8_t> copy(jpeg);
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_stop) return;
            if (m_have) m_skipped.fetch_add(1);
            m_pending.swap(copy);
            m_have = true;
        }
        m_cv.notify_one();
    }

    // The telemetry reading (main.cpp offers one every 5 seconds). The
    // newest replaces one still waiting. Sent on the same thread, between
    // pictures; dropped while the relay is being backed off from.
    void OfferTelemetry(std::string json) {
        if (!m_active.load() || json.empty()) return;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_stop) return;
            m_pendingTel.swap(json);
            m_haveTel = true;
        }
        m_cv.notify_one();
    }

    // Counters for the log and the status line.
    uint64_t Sent()    const { return m_sent.load(); }
    uint64_t Skipped() const { return m_skipped.load(); }
    uint64_t Failed()  const { return m_failed.load(); }
    uint64_t Refused() const { return m_refused.load(); }   // metadata found: never sent
    int      LastStatus() const { return m_lastStatus.load(); }
    int      Viewers()    const { return m_viewers.load(); }
    // The newest counts the relay sent back (-1 where it sent none).
    RelayCounts Counts() const {
        RelayCounts c;
        c.viewers = m_viewers.load(); c.visits = m_visits.load();
        c.visitors = m_visitors.load(); c.peak = m_relayPeak.load();
        return c;
    }
    uint64_t TelemetrySent()    const { return m_telSent.load(); }
    uint64_t TelemetryFailed()  const { return m_telFailed.load(); }
    uint64_t TelemetryDropped() const { return m_telDropped.load(); }
    int      TelemetryLastStatus() const { return m_telLastStatus.load(); }

    // Phase 236: the upload limit from PREFS (core/LiveStreaming.h
    // BudgetBytes), as bytes per the pacer's 10 s window. Applied on the
    // next Start.
    void SetBudgetBytes(uint64_t bytes) { if (bytes) m_budgetBytes = bytes; }
    uint64_t BudgetBytes() const { return m_budgetBytes; }

    // For tests: a pacer with other numbers, before Start's reset is
    // overridden. Applied on the next Start.
    void SetPacerForTest(const LivePacer& p) { m_testPacer = p; m_useTestPacer = true; }

private:
    static int64_t NowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    void Run() {
        if (m_useTestPacer) { std::lock_guard<std::mutex> lk(m_mutex); m_pacer = m_testPacer; }
        for (;;) {
            std::vector<uint8_t> jpeg;
            std::string tel;
            {
                std::unique_lock<std::mutex> lk(m_mutex);
                m_cv.wait(lk, [&] { return m_stop || m_have || m_haveTel; });
                if (m_stop) break;
                const int64_t wait = m_pacer.NextAt() - NowMs();
                if (m_haveTel) {
                    // A reading goes first: it is small. While backing off
                    // from a failing relay it is dropped, not queued.
                    tel.swap(m_pendingTel);
                    m_haveTel = false;
                    if (wait > kTelemetryBackoffMs) { m_telDropped.fetch_add(1); continue; }
                } else {
                    // Not due yet (the rate, or a back-off): wait, but let
                    // a Stop or a reading through at once, and keep taking
                    // newer pictures.
                    if (wait > 0) {
                        m_cv.wait_for(lk, std::chrono::milliseconds(wait),
                                      [&] { return m_stop || m_haveTel; });
                        if (m_stop) break;
                        continue;
                    }
                    jpeg.swap(m_pending);
                    m_have = false;
                }
            }
            if (!tel.empty()) {
                const int s = m_telTransport ? m_telTransport(tel) : 0;
                m_telLastStatus.store(s);
                if (s >= 200 && s < 300) m_telSent.fetch_add(1); else m_telFailed.fetch_add(1);
                continue;
            }
            if (JpegHasMetadata(jpeg)) { m_refused.fetch_add(1); continue; }
            const int64_t now = NowMs();
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                if (!m_pacer.Fits(now, jpeg.size())) { m_skipped.fetch_add(1); continue; }
                m_pacer.Sent(now, jpeg.size());
            }
            RelayCounts counts;
            const int status = m_transport ? m_transport(jpeg, counts) : 0;
            m_lastStatus.store(status);
            if (status >= 200 && status < 300) {
                m_sent.fetch_add(1);
                if (counts.viewers >= 0)  m_viewers.store(counts.viewers);
                if (counts.visits >= 0)   m_visits.store(counts.visits);
                if (counts.visitors >= 0) m_visitors.store(counts.visitors);
                if (counts.peak >= 0)     m_relayPeak.store(counts.peak);
            } else {
                m_failed.fetch_add(1);
            }
            std::lock_guard<std::mutex> lk(m_mutex);
            m_pacer.Answered(NowMs(), status);
        }
        m_active.store(false);
    }

    // A pause longer than this means the relay is being backed off from
    // (the normal pace is one picture a second; the first back-off 1 s,
    // the next 2 s).
    static constexpr int64_t kTelemetryBackoffMs = 1500;

    Transport               m_transport;
    TelemetryTransport      m_telTransport;
    std::string             m_pendingTel;
    bool                    m_haveTel = false;
    std::atomic<uint64_t>   m_telSent{0}, m_telFailed{0}, m_telDropped{0};
    std::atomic<int>        m_telLastStatus{0};
    std::thread             m_thread;
    std::mutex              m_mutex;
    std::condition_variable m_cv;
    std::vector<uint8_t>    m_pending;
    bool                    m_have = false;
    bool                    m_stop = false;
    LivePacer               m_pacer;
    uint64_t                m_budgetBytes = LivePacer{}.budgetBytes;
    LivePacer               m_testPacer;
    bool                    m_useTestPacer = false;
    std::atomic<bool>       m_active{false};
    std::atomic<uint64_t>   m_sent{0}, m_skipped{0}, m_failed{0}, m_refused{0};
    std::atomic<int>        m_lastStatus{0};
    std::atomic<int>        m_viewers{-1};
    std::atomic<int>        m_visits{-1}, m_visitors{-1}, m_relayPeak{-1};
};

} // namespace raduk::net
