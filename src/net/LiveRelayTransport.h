#pragma once
// ============================================================
// LiveRelayTransport.h -- WinHTTP POST for LivePublisher (LV1)
//
// One HTTPS POST /publish per picture: Bearer token, image/jpeg. Reads
// back the status code and the X-Viewers numbers, nothing else. https only. Short
// timeouts, so the kill switch never waits long on a dead line. The
// token is read from Windows Credential Manager by ReadLiveToken() and
// held only in this object; it is never logged.
// ============================================================

#include <windows.h>
#include <wincred.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "advapi32.lib")

#include "net/LivePublisher.h"   // DecodeCredentialBlob
#include "net/LiveTelemetry.h"   // TelemetryPathFor

namespace raduk::net {

// The generic credential the owner stores with
//   cmdkey /generic:RadukCapture/LiveView/relay /user:relay /pass:<token>
// cmdkey keeps the password as UTF-16; returned as UTF-8 (the token is
// hex). Empty when there is none.
inline std::string ReadLiveToken(const wchar_t* target = L"RadukCapture/LiveView/relay") {
    PCREDENTIALW cred = nullptr;
    if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &cred) || !cred) return {};
    std::string out = DecodeCredentialBlob(cred->CredentialBlob, cred->CredentialBlobSize);
    SecureZeroMemory(cred->CredentialBlob, cred->CredentialBlobSize);
    CredFree(cred);
    return out;
}

class LiveRelayTransport {
public:
    // `url` like https://live-relay-xxxx.run.app/publish. Returns false,
    // with `why`, for anything that is not an https URL with a host.
    bool Open(const std::wstring& url, const std::string& token, std::string& why) {
        Close();
        URL_COMPONENTS uc{};
        uc.dwStructSize = sizeof(uc);
        wchar_t host[256] = {}, path[1024] = {};
        uc.lpszHostName = host; uc.dwHostNameLength = 255;
        uc.lpszUrlPath = path;  uc.dwUrlPathLength = 1023;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) { why = "the publish URL does not parse"; return false; }
        if (uc.nScheme != INTERNET_SCHEME_HTTPS) { why = "the publish URL must be https"; return false; }
        if (!host[0]) { why = "the publish URL has no host"; return false; }
        if (token.empty()) { why = "no publish token in Credential Manager (RadukCapture/LiveView/relay)"; return false; }
        m_path = path[0] ? path : L"/publish";
        {
            const std::string narrow(m_path.begin(), m_path.end());
            const std::string tp = TelemetryPathFor(narrow);
            m_telPath.assign(tp.begin(), tp.end());
        }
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
                                           WINHTTP_FLAG_SECURE);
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
    std::wstring m_path;
    std::wstring m_telPath;
    std::wstring m_auth;
    std::atomic<unsigned long> m_lastError{0};
};

} // namespace raduk::net
