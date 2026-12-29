// ============================================================
// tests/live_streaming.cpp -- PREFS > LIVE STREAMING (phase 236)
//
//   1. Off on a fresh install: a default Config is off, SHARE is refused
//      until it is on, has a relay and a stored token, and always in the
//      emulator.
//   2. The relay address: any https host the user runs, in the forms
//      people paste; plain http only to this PC; no user:password, query
//      or fragment; /publish, /check and /telemetry beside each other.
//   3. The site address shown on the badge, and the token's shape.
//   4. The file: Serialize/Parse round trip, no field for a token, a
//      hand-written Token= key is never read, the upload limit clamped,
//      the one-time import of a pre-236 rig.ini setup (no coordinates).
//   5. TEST CONNECTION's verdicts, for a new relay (/check) and an older
//      one (the empty-publish probe).
//   6. Windows Credential Manager, on a test target of its own: store,
//      read back, replace, delete; the token is in no file written here.
//   7. The publisher takes the upload limit as its byte budget.
// ============================================================

#include "core/LiveStreaming.h"
#include "net/LiveCredential.h"
#include "net/LivePublisher.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace raduk::core::livestream;
using raduk::net::ReadLiveToken;
using raduk::net::HasLiveToken;
using raduk::net::StoreLiveToken;
using raduk::net::DeleteLiveToken;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static std::string ReadAll(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}

int main() {
    printf("\n=== PREFS > LIVE STREAMING (phase 236) ===\n");

    printf("\n1. Off on a fresh install; SHARE only once configured\n");
    {
        Config fresh;
        Check(!fresh.enabled && fresh.relay.empty() && fresh.site.empty(), "a fresh Config is off, with no relay and no site");
        Check(!ShareRefusal(fresh, false, false).empty(), "SHARE refused on a fresh install");
        Config c = fresh;
        c.relay = "https://relay.example.com";
        Check(ShareRefusal(c, true, false).find("turn on") != std::string::npos, "  refused while off, even with relay and token");
        c.enabled = true;
        Check(ShareRefusal(c, false, false).find("token") != std::string::npos, "  refused with no token stored");
        Check(ShareRefusal(c, true, false).empty() && Configured(c, true), "  on, relay, token: SHARE may turn on");
        Check(ShareRefusal(c, true, true).find("emulator") != std::string::npos, "  never in the emulator");
        c.relay = "http://relay.example.com";
        Check(ShareRefusal(c, true, false).find("https") != std::string::npos, "  refused with a plain-http relay");
    }

    printf("\n2. The relay address\n");
    {
        auto r = ParseRelay("my-relay.example.com");
        Check(r.ok && r.secure && r.publishUrl == "https://my-relay.example.com/publish", "a bare host: https and /publish", r.publishUrl);
        r = ParseRelay("  https://Live-Relay-abc123.a.run.app/  ");
        Check(r.ok && r.publishUrl == "https://live-relay-abc123.a.run.app/publish", "a Cloud Run address, any case, trailing slash", r.publishUrl);
        r = ParseRelay("https://live-relay-abc123.a.run.app/publish");
        Check(r.ok && r.publishPath == "/publish" && r.checkPath == "/check" && r.telemetryPath == "/telemetry",
              "the pre-236 publish URL still works; the paths sit beside it");
        r = ParseRelay("https://example.com/live-relay");
        Check(r.ok && r.publishPath == "/live-relay/publish" && r.checkPath == "/live-relay/check" &&
              r.telemetryPath == "/live-relay/telemetry", "a relay behind a path on one's own domain", r.publishPath);
        r = ParseRelay("https://example.com:8443/x/publish/");
        Check(r.ok && r.hostPort == "example.com:8443" && r.publishPath == "/x/publish", "a port and a prefix", r.publishUrl);
        r = ParseRelay("http://127.0.0.1:8080");
        Check(r.ok && !r.secure && r.publishUrl == "http://127.0.0.1:8080/publish", "plain http to this PC (a local test relay)");
        Check(ParseRelay("http://localhost:8080").ok && ParseRelay("http://[::1]:8080").ok, "  localhost and ::1 too");
        Check(!ParseRelay("http://relay.example.com").ok, "plain http anywhere else is refused", ParseRelay("http://relay.example.com").why);
        Check(!ParseRelay("http://127.0.0.1.evil.com").ok, "  a host only starting like 127. is not this PC");
        Check(!ParseRelay("ftp://relay.example.com").ok, "another scheme is refused");
        Check(!ParseRelay("https://user:pass@relay.example.com").ok, "a user name and password are refused");
        Check(!ParseRelay("https://relay.example.com/publish?token=abc").ok, "a query (a token in the URL) is refused");
        Check(!ParseRelay("https://relay.example.com/#x").ok, "a fragment is refused");
        Check(!ParseRelay("https://relay example.com").ok, "a space is refused");
        Check(!ParseRelay("").ok && !ParseRelay("https://").ok, "empty, or no host, is refused");
        Check(!ParseRelay("https://exa_mple.com").ok && !ParseRelay("https://-x.com").ok, "an odd host is refused");
        Check(!ParseRelay("https://example.com/../x").ok, "  .. in the path is refused");
        Check(!ParseRelay("https://example.com:99999").ok, "  an impossible port is refused");
    }

    printf("\n3. The site address and the token's shape\n");
    {
        Check(SiteDisplay("radukcapture.com/live") == "radukcapture.com/live", "a site as typed", SiteDisplay("radukcapture.com/live"));
        Check(SiteDisplay("https://Example.org/live/") == "example.org/live", "  scheme and trailing slash dropped, host lower case");
        Check(SiteDisplay("").empty() && SiteProblem("").empty(), "no site: allowed, nothing shown");
        Check(SiteDisplay("not a site").empty() && !SiteProblem("not a site").empty(), "words that are not an address are refused");
        Check(SiteDisplay("<script>.com").empty(), "  markup is refused");
        const std::string hex64(64, 'a');
        Check(TokenProblem(TidyToken(hex64 + "\r\n")).empty(), "a 64-character token with a pasted newline is fine");
        Check(!TokenProblem("").empty() && !TokenProblem("short").empty(), "empty or short is refused");
        Check(!TokenProblem(std::string(20, 'a') + " b").empty(), "a space inside is refused");
        Check(!TokenProblem(std::string(600, 'a')).empty(), "too long is refused");
    }

    printf("\n4. The file\n");
    {
        Config c;
        c.enabled = true; c.relay = "https://relay.example.com"; c.site = "example.com/live";
        c.uploadMbps = 3.04; c.placeName = "Testville, AZ"; c.bortle = 5;
        c.lastTest = "OK, 84 ms"; c.lastTestUnix = 1798344000; c.lastTestOk = true;
        const std::string text = Serialize(c);
        const Config back = Parse(text);
        Check(back.enabled && back.relay == c.relay && back.site == c.site && back.placeName == c.placeName &&
              back.bortle == 5 && back.lastTest == c.lastTest && back.lastTestUnix == c.lastTestUnix && back.lastTestOk,
              "Serialize then Parse gives the same settings");
        Check(back.uploadMbps == 3.0, "  the upload limit to a tenth", Num1(back.uploadMbps));
        Check(text.find("Token=") == std::string::npos,
              "the file has no Token= key");
        Check(Parse("[LiveStreaming]\nUploadMbps=500\n").uploadMbps == kUploadMaxMbps &&
              Parse("[LiveStreaming]\nUploadMbps=0\n").uploadMbps == kUploadMinMbps &&
              Parse("[LiveStreaming]\nUploadMbps=x\n").uploadMbps == kUploadMinMbps, "  the upload limit is clamped");
        Check(!Parse("").enabled && !Parse("[Other]\nEnabled=1\n").enabled, "an empty file, or another section, is off");
        // A token typed into the file by hand goes nowhere.
        const Config hand = Parse("[LiveStreaming]\nEnabled=1\nRelay=https://r.example.com\nToken=secret123456789012\n"
                                  "PublishToken=secret123456789012\nKey=secret\n");
        Check(Serialize(hand).find("secret") == std::string::npos, "a hand-written Token= key is never read or written back");
        Check(Parse("[LiveStreaming]\nPlaceName=  \"Town\"\\x  \n").placeName == "Townx", "  odd characters dropped from text");
        Check(Parse("[LiveStreaming]\nBortle=12\n").bortle == 0, "  an impossible Bortle class is 0");

        const Config imp = ImportFromRig("https://live-relay-abc.a.run.app/publish", "Anthem, AZ", 6);
        Check(imp.enabled && imp.relay == "https://live-relay-abc.a.run.app/publish" && imp.placeName == "Anthem, AZ" &&
              imp.bortle == 6 && imp.site.empty(), "a pre-236 rig.ini setup is carried over (no site, no coordinates)");
        Check(!ImportFromRig("", "", 0).enabled, "  a fresh rig.ini carries nothing over: off");

        char tmp[MAX_PATH] = {}, file[MAX_PATH] = {};
        GetTempPathA(MAX_PATH, tmp);
        GetTempFileNameA(tmp, "lsi", 0, file);
        Check(SaveFile(file, c), "SaveFile writes");
        Config fromDisk;
        Check(LoadFile(file, fromDisk) && fromDisk.relay == c.relay && fromDisk.enabled, "LoadFile reads it back");
        Config missing;
        Check(!LoadFile(std::string(file) + ".none", missing) && !missing.enabled, "no file: LoadFile says so, and it is off");
        DeleteFileA(file);
    }

    printf("\n5. TEST CONNECTION\n");
    {
        auto v = JudgeTest(204, -1, 84);
        Check(v.ok && v.text == "OK, 84 ms", "the relay took the token (/check 204)", v.text);
        v = JudgeTest(401, -1, 50);
        Check(!v.ok && v.text == "the relay refused the token", "a refused token, in plain words", v.text);
        v = JudgeTest(404, 415, 120);
        Check(v.ok && v.text.find("OK, 120 ms") == 0 && v.text.find("older relay") != std::string::npos,
              "an older relay: the empty publish was refused after the token passed", v.text);
        v = JudgeTest(404, 401, 120);
        Check(!v.ok && v.text == "the relay refused the token", "  an older relay that refused the token", v.text);
        v = JudgeTest(404, 404, 10);
        Check(!v.ok && v.text.find("404") != std::string::npos, "nothing at that address", v.text);
        v = JudgeTest(0, -1, 5000);
        Check(!v.ok && v.text == "the relay did not answer", "no answer", v.text);
    }

    printf("\n6. Windows Credential Manager (a test target of its own)\n");
    {
        wchar_t target[96];
        swprintf(target, 96, L"RadukCapture/LiveView/test-%lu", GetCurrentProcessId());
        const std::string token = std::string(32, 'c') + std::string(32, '7');
        std::string why;
        DeleteLiveToken(target);
        Check(!HasLiveToken(target) && ReadLiveToken(target).empty(), "none stored at first");
        Check(StoreLiveToken(token, why, target), "stored", why);
        Check(HasLiveToken(target) && ReadLiveToken(target) == token, "read back exactly");
        PCREDENTIALW cred = nullptr;
        if (CredReadW(target, CRED_TYPE_GENERIC, 0, &cred) && cred) {
            Check(cred->Persist == CRED_PERSIST_LOCAL_MACHINE, "kept for this machine only (not roaming)");
            Check(cred->CredentialBlobSize == token.size() * 2, "stored as UTF-16, the way cmdkey stores it");
            CredFree(cred);
        } else {
            Check(false, "CredReadW found it");
        }
        const std::string other = std::string(64, 'd');
        Check(StoreLiveToken(other, why, target) && ReadLiveToken(target) == other, "a new token replaces the old one");
        Check(DeleteLiveToken(target) && !HasLiveToken(target), "CLEAR forgets it");
        Check(DeleteLiveToken(target), "  forgetting none is not an error");

        // The settings file written beside it never holds the token.
        char tmp[MAX_PATH] = {}, file[MAX_PATH] = {};
        GetTempPathA(MAX_PATH, tmp);
        GetTempFileNameA(tmp, "lsi", 0, file);
        StoreLiveToken(token, why, target);
        Config c; c.enabled = true; c.relay = "https://relay.example.com";
        SaveFile(file, c);
        Check(ReadAll(file).find(token) == std::string::npos && ReadAll(file).find("cccc") == std::string::npos,
              "live_streaming.ini never holds the token");
        DeleteLiveToken(target);
        DeleteFileA(file);
    }

    printf("\n7. The upload limit is the publisher's byte budget\n");
    {
        Check(BudgetBytes(2.0) == 2500000, "2 Mbit/s over 10 s is 2.5 MB", std::to_string(BudgetBytes(2.0)));
        Check(BudgetBytes(100) == BudgetBytes(kUploadMaxMbps) && BudgetBytes(0) == BudgetBytes(kUploadMinMbps), "  clamped");
        raduk::net::LivePublisher p;
        Check(p.BudgetBytes() == 2500000, "the publisher's default is the same 2 Mbit/s");
        p.SetBudgetBytes(BudgetBytes(5.0));
        Check(p.BudgetBytes() == 6250000, "  PREFS's limit replaces it");
        Check(!p.Active(), "  and setting it starts nothing");
    }

    printf("\n%s: %d failed\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
