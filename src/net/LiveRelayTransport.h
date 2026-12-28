#pragma once
// ============================================================
// LiveRelayTransport.h -- WinHTTP POST for LivePublisher (LV1)
//
// One HTTPS POST /publish per picture: Bearer token, image/jpeg. Reads
// back the status code and the X-Viewers numbers, nothing else. https
// only, except plain http to this PC itself (127.0.0.1, a relay run with
// `node server.js` for a test: nothing sent there leaves the machine).
// Short timeouts, so the kill switch never waits long on a dead line. The
// token comes from net/LiveCredential.h (Credential Manager), is held only
// in this object while open, and is never logged.
//
// Phase 236: the relay is whatever address PREFS > LIVE STREAMING holds
// (core/LiveStreaming.h ParseRelay), not a fixed Cloud Run service, and
// Check() is TEST CONNECTION: the token is checked, nothing is published.
// ============================================================

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")

#include "core/LiveStreaming.h"  // ParseRelay
#include "net/LivePublisher.h"   // RelayCounts

namespace raduk::net {

class LiveRelayTransport {
public:
    // `relay` as PREFS holds it (core/LiveStreaming.h ParseRelay: a host,
    // a base address or the /publish URL itself). Returns false, with
    // `why`, for an address ParseRelay refuses or an empty token.
    bool Open(const std::string& relay, const std::string& token, std::string& why) {
        Close();
        const auto r = raduk::core::livestream::ParseRelay(relay);
        if (!r.ok) { why = r.why; return false; }
        if (token.empty()) { why = "no publish token stored (paste it in PREFS > LIVE STREAMING)"; return false; }
        const std::wstring url(r.publishUrl.begin(), r.publishUrl.end());
        URL_COMPONENTS uc{};
        uc.dwStructSize = sizeof(uc);
        wchar_t host[256] = {}, path[1024] = {};
        uc.lpszHostName = host; uc.dwHostNameLength = 255;
        uc.lpszUrlPath = path;  uc.dwUrlPathLength = 1023;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || !host[0]) { why = "the relay address does not parse"; return false; }
        m_secure = uc.nScheme == INTERNET_SCHEME_HTTPS;
        m_path.assign(r.publishPath.begin(), r.publishPath.end());
        m_telPath.assign(r.telemetryPath.begin(), r.telemetryPath.end());
        m_checkPath.assign(r.checkPath.begin(), r.checkPath.end());
        m_auth = L"Authorization: Bearer " + std::wstring(token.begin(), token.end());
        m_session = WinHttpOpen(L"RadukCapture-LivePublisher/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!m_session) { why = "WinHttpOpen failed"; return false; }
        // resolve, connect, send, receive: a dead line costs seconds, not
        // minutes. Receive is longer: a relay asleep at zero instances
        // takes some seconds to start on the first picture.
        WinHttpSetTimeouts(m_session, 5000, 5000, 5000, 15000);
        m_connect = WinHttpConnect(m_session, host, uc.nPort, 0);
        if (!m_connect) { why = "WinHttpConnect failed"; Close(); return false; }
        return true;
    }

    void Close() {
        if (m_connect) { WinHttpCloseHandle(m_connect); m_connect = nullptr; }
        if (m_session) { WinHttpCloseHandle(m_session); m_session = nullptr; }
        SecureZeroMemory(m_auth.data(), m_auth.size() * sizeof(wchar_t));
        m_auth.clear();
    }

    ~LiveRelayTransport() { Close(); }

    // LivePublisher::Transport.
    int Post(const std::vector<uint8_t>& jpeg, RelayCounts& counts) {
        return Send(m_path, L"image/jpeg", jpeg.data(), jpeg.size(), counts);
    }

    // LivePublisher::TelemetryTransport: one small JSON to /telemetry.
    int PostTelemetry(const std::string& json) {
        RelayCounts counts;
        return Send(m_telPath, L"application/json", json.data(), json.size(), counts);
    }

    // TEST CONNECTION (phase 236): POST <prefix>/check with the token and
    // no body; a relay from phase 236 on checks the token and publishes
    // nothing. An older relay has no /check (404), so then an empty
    // POST /publish: it checks the token, then refuses the empty body
    // (415), and nothing is published either. Both answers and the time
    // taken go to livestream::JudgeTest. Never reads a reply body.
    void Check(int& checkStatus, int& legacyStatus, int& ms) {
        const ULONGLONG t0 = GetTickCount64();
        RelayCounts unused;
        checkStatus = Send(m_checkPath, L"application/octet-stream", nullptr, 0, unused);
        legacyStatus = -1;
        if (checkStatus == 404)
            legacyStatus = Send(m_path, L"image/jpeg", nullptr, 0, unused);
        ms = (int)(GetTickCount64() - t0);
    }

    // The WinHTTP error behind the last "no answer" (status 0).
    unsigned long LastError() const { return m_lastError.load(); }

private:
    int Send(const std::wstring& urlPath, const wchar_t* contentType,
             const void* body, size_t size, RelayCounts& counts) {
        counts = RelayCounts{};
        if (!m_connect) return 0;
        const std::wstring headers = m_auth + L"\r\nContent-Type: " + contentType;
        HINTERNET req = WinHttpOpenRequest(m_connect, L"POST", urlPath.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           m_secure ? WINHTTP_FLAG_SECURE : 0);
        if (!req) { m_lastError.store(GetLastError()); return 0; }
        int status = 0;
        if (WinHttpSendRequest(req, headers.c_str(), (DWORD)-1L,
                               (LPVOID)body, (DWORD)size, (DWORD)size, 0) &&
            WinHttpReceiveResponse(req, nullptr)) {
            DWORD code = 0, len = sizeof(code);
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX))
                status = (int)code;
            // The relay's viewer numbers; an older relay sends only X-Viewers.
            auto header = [&](const wchar_t* name) -> int {
                wchar_t buf[16] = {};
                DWORD blen = sizeof(buf);
                if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, name, buf, &blen,
                                         WINHTTP_NO_HEADER_INDEX))
                    return -1;
                const int v = _wtoi(buf);
                return v < 0 ? -1 : v;
            };
            counts.viewers  = header(L"X-Viewers");
            counts.visits   = header(L"X-Viewer-Visits");
            counts.visitors = header(L"X-Viewer-Visitors");
            counts.peak     = header(L"X-Viewer-Peak");
            // Drain whatever body there is (204 has none); never parsed.
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(req, &avail) && avail) {
                std::vector<char> sink(avail < 4096 ? avail : 4096);
                DWORD got = 0;
                if (!WinHttpReadData(req, sink.data(), (DWORD)sink.size(), &got) || !got) break;
            }
        }
        if (status == 0) m_lastError.store(GetLastError());
        WinHttpCloseHandle(req);
        return status;
    }

    HINTERNET    m_session = nullptr;
    HINTERNET    m_connect = nullptr;
    bool         m_secure = true;
    std::wstring m_path;
    std::wstring m_telPath;
    std::wstring m_checkPath;
    std::wstring m_auth;
    std::atomic<unsigned long> m_lastError{0};
};

} // namespace raduk::net
