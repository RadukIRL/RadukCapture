// ============================================================
// tests/live_publisher.cpp -- the live view publisher (LV1, 2026-12-26)
//
//   1. JpegHasMetadata passes a plain JPEG and stops EXIF, XMP, comments
//      and anything that is not a JPEG at all.
//   2. LivePacer: one picture a second, the byte budget, 429 slows down,
//      failures back off and a success clears it.
//   3. The thread against a fake transport: off sends nothing, newest
//      wins and nothing queues, the rate holds, metadata never leaves,
//      the viewer count is read back, and Stop is immediate.
//
// No network: the transport is a function here. The WinHTTP transport
// (LiveRelayTransport.h) is tested against the real relay on the rig.
// ============================================================

#include "net/LivePublisher.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::net;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-60s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// SOI, a JFIF APP0, a start-of-scan, two bytes of "image", EOI; `tag` is
// a byte that makes pictures tell apart.
static std::vector<uint8_t> Jpeg(uint8_t tag, size_t pad = 0) {
    std::vector<uint8_t> j = {0xFF, 0xD8,
                              0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0,
                              0xFF, 0xDA, 0x00, 0x02, tag, tag};
    j.insert(j.end(), pad, 0x11);
    j.push_back(0xFF); j.push_back(0xD9);
    return j;
}

int main() {
    printf("\n=== Live view publisher ===\n");

    printf("\n1. No metadata leaves\n");
    {
        Check(!JpegHasMetadata(Jpeg(1)), "a plain JFIF JPEG passes");
        auto exif = Jpeg(1);
        const std::vector<uint8_t> app1 = {0xFF, 0xE1, 0x00, 0x08, 'E', 'x', 'i', 'f', 0, 0};
        exif.insert(exif.begin() + 2, app1.begin(), app1.end());
        Check(JpegHasMetadata(exif), "an APP1 (EXIF) segment is stopped");
        auto com = Jpeg(1);
        const std::vector<uint8_t> c = {0xFF, 0xFE, 0x00, 0x04, 'h', 'i'};
        com.insert(com.begin() + 2, c.begin(), c.end());
        Check(JpegHasMetadata(com), "  and a comment segment");
        Check(JpegHasMetadata({'h', 'e', 'l', 'l', 'o'}), "  and something that is not a JPEG");
        Check(JpegHasMetadata({}), "  and nothing at all");
    }

    printf("\n1b. The token from Credential Manager\n");
    {
        const char* tok = "0123abcd";
        std::vector<uint8_t> utf16;
        for (const char* c = tok; *c; ++c) { utf16.push_back((uint8_t)*c); utf16.push_back(0); }
        Check(DecodeCredentialBlob(utf16.data(), utf16.size()) == tok, "cmdkey's UTF-16LE blob reads as the token");
        std::vector<uint8_t> bytes(tok, tok + 8);
        Check(DecodeCredentialBlob(bytes.data(), bytes.size()) == tok, "  and a plain 8-byte blob too, not as UTF-16");
        std::vector<uint8_t> nl = utf16;
        for (char c : std::string("\r\n ")) { nl.push_back((uint8_t)c); nl.push_back(0); }
        Check(DecodeCredentialBlob(nl.data(), nl.size()) == tok, "  a pasted line end or space is trimmed");
        Check(DecodeCredentialBlob(nullptr, 0).empty(), "  nothing stored reads as empty");
        Check(DescribePublishStatus(401, 0).find("token") != std::string::npos &&
              DescribePublishStatus(0, 12002).find("12002") != std::string::npos &&
              DescribePublishStatus(204, 0) == "ok",
              "a failure is said in words, with the WinHTTP error when nothing answered");
    }

    printf("\n1c. The status strip's SHARING field\n");
    {
        Check(MakeLiveIndicator(false, 204, 5, 3).text.empty(), "off: hidden");
        auto a = MakeLiveIndicator(true, 0, 0, -1);
        Check(a.text == "SHARING..." && a.light == 3, "on, no answer yet: amber", a.text);
        auto g = MakeLiveIndicator(true, 204, 10, 3);
        Check(g.text == "SHARING 3 viewers" && g.light == 1, "working: green with the viewer count", g.text);
        Check(MakeLiveIndicator(true, 204, 10, 1).text == "SHARING 1 viewer", "  one viewer, singular");
        auto r = MakeLiveIndicator(true, 401, 0, -1);
        Check(r.text == "SHARING: TOKEN REFUSED" && r.light == 2, "a refused token: red, said plainly", r.text);
        Check(MakeLiveIndicator(true, 0, 4, 2).text == "SHARING: NO ANSWER", "  no answer after it had worked");
    }

    printf("\n2. Pacing\n");
    {
        LivePacer p;
        Check(p.Due(0), "due at once at the start");
        p.Sent(0, 50000);
        Check(!p.Due(500) && p.Due(1000), "then once a second");
        LivePacer b; b.budgetBytes = 100000;
        b.Sent(0, 60000);
        Check(!b.Fits(1000, 60000), "a picture past the 10 s byte budget does not fit");
        Check(b.Fits(10001, 60000), "  and fits once the window has moved on");
        LivePacer f;
        f.Answered(0, 503);
        Check(!f.Due(999) && f.Due(1000), "a failure backs off 1 s");
        f.Answered(1000, 0);
        Check(!f.Due(2999) && f.Due(3000), "  then 2 s, doubling");
        for (int i = 0; i < 10; i++) f.Answered(5000, 500);
        Check(f.backoffMs == 30000, "  up to 30 s", std::to_string(f.backoffMs));
        f.Answered(6000, 204);
        Check(f.backoffMs == 0 && f.backoffUntil == 0, "a success clears the back-off");
        LivePacer t;
        t.Answered(0, 429);
        Check(!t.Due(1999) && t.Due(2000), "429 waits 2 s");
    }

    printf("\n3. The thread, against a fake transport\n");
    {
        std::mutex mu;
        std::vector<std::vector<uint8_t>> got;
        std::atomic<int> status{204};
        auto fake = [&](const std::vector<uint8_t>& j, int& viewers) {
            { std::lock_guard<std::mutex> lk(mu); got.push_back(j); }
            viewers = 7;
            return status.load();
        };

        LivePublisher off;
        off.Offer(Jpeg(1));
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        Check(!off.Active() && off.Sent() == 0, "off: an offered picture is not even kept");

        LivePublisher lp;
        LivePacer fast; fast.minIntervalMs = 100;
        lp.SetPacerForTest(fast);
        lp.Start(fake);
        Check(lp.Active(), "on after Start");
        lp.Offer(Jpeg(1));
        for (int i = 0; i < 50 && lp.Sent() < 1; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        Check(lp.Sent() == 1 && lp.Viewers() == 7, "a picture goes out, and the viewer count comes back",
              std::to_string(lp.Sent()) + " sent, viewers " + std::to_string(lp.Viewers()));

        // Ten pictures inside one interval: only the newest goes.
        for (uint8_t t = 10; t < 20; t++) lp.Offer(Jpeg(t));
        for (int i = 0; i < 50 && lp.Sent() < 2; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        {
            std::lock_guard<std::mutex> lk(mu);
            Check(got.size() == 2 && got.back()[24] == 19, "newest wins: ten offered, one sent, the last",
                  std::to_string(got.size()) + " sent");
        }
        Check(lp.Skipped() >= 9, "  the nine in between are counted as skipped", std::to_string(lp.Skipped()));

        // Metadata never leaves.
        auto exif = Jpeg(30);
        const std::vector<uint8_t> app1 = {0xFF, 0xE1, 0x00, 0x04, 0, 0};
        exif.insert(exif.begin() + 2, app1.begin(), app1.end());
        lp.Offer(exif);
        for (int i = 0; i < 50 && lp.Refused() < 1; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        {
            std::lock_guard<std::mutex> lk(mu);
            Check(lp.Refused() == 1 && got.size() == 2, "a picture with EXIF is refused, not sent");
        }

        // A failing relay is counted and backed off, not hammered.
        status = 503;
        lp.Offer(Jpeg(40));
        for (int i = 0; i < 50 && lp.Failed() < 1; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        lp.Offer(Jpeg(41));
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        Check(lp.Failed() == 1 && lp.LastStatus() == 503, "a 503 is counted once and backed off",
              std::to_string(lp.Failed()) + " failed");

        // Stop is the kill switch: immediate, even during a back-off.
        const auto t0 = std::chrono::steady_clock::now();
        lp.Stop();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        Check(!lp.Active() && ms < 200, "Stop returns at once and it is off", std::to_string(ms) + " ms");
        const size_t before = got.size();
        lp.Offer(Jpeg(50));
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        { std::lock_guard<std::mutex> lk(mu); Check(got.size() == before, "  and sends nothing after"); }
        lp.Stop();
        Check(true, "Stop twice is harmless");
    }

    printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
