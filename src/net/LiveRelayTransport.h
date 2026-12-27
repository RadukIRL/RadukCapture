#pragma once
// ============================================================
// LiveRelayTransport.h -- WinHTTP POST for LivePublisher (LV1)
//
// One HTTPS POST /publish per picture: Bearer token, image/jpeg. Reads
// back the status code and X-Viewers, nothing else. https only. Short
// timeouts, so the kill switch never waits long on a dead line. The
// token is read from Windows Credential Manager by ReadLiveToken() and
// held only in this object; it is never logged.
// ============================================================

#include <windows.h>
#include <wincred.h>
#include <winhttp.h>

#include <algorithm>
#include <cstdlib>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "advapi32.lib")

namespace raduk::net {

// The generic credential the owner stores with
//   cmdkey /generic:RadukCapture/LiveView/relay /user:relay /pass:<token>
// cmdkey keeps the password as UTF-16; returned as UTF-8 (the token is
// hex). Empty when there is none.
inline std::string ReadLiveToken(const wchar_t* target = L"RadukCapture/LiveView/relay") {
    PCREDENTIALW cred = nullptr;
    if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &cred) || !cred) return {};
    std::string out;
    const BYTE* b = cred->CredentialBlob;
    const DWORD n = cred->CredentialBlobSize;
    if (b && n) {
        if (n % 2 == 0) {   // UTF-16LE, as cmdkey and the Credential Manager UI store it
            for (DWORD i = 0; i + 1 < n; i += 2) {
                const wchar_t c = (wchar_t)(b[i] | (b[i + 1] << 8));
                if (c == 0) break;
                if (c < 0x80) out.push_back((char)c);
            }
        } else {
            out.assign((const char*)b, (const char*)b + n);
        }
    }
    SecureZeroMemory(cred->CredentialBlob, cred->CredentialBlobSize);
    CredFree(cred);
    while (!out.empty() && (out.back() == ' ' || out.back() == '\r' || out.back() == '\n')) out.pop_back();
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
        m_auth = L"Authorization: Bearer " + std::wstring(token.begin(), token.end()) +
                 L"\r\nContent-Type: image/jpeg";
        m_session = WinHttpOpen(L"RadukCapture-LivePublisher/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!m_session) { why = "WinHttpOpen failed"; return false; }
        // resolve, connect, send, receive: a dead line costs seconds, not minutes.
        WinHttpSetTimeouts(m_session, 5000, 5000, 5000, 5000);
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
    int Post(const std::vector<uint8_t>& jpeg, int& viewers) {
        viewers = -1;
        if (!m_connect) return 0;
        HINTERNET req = WinHttpOpenRequest(m_connect, L"POST", m_path.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           WINHTTP_FLAG_SECURE);
        if (!req) return 0;
        int status = 0;
        if (WinHttpSendRequest(req, m_auth.c_str(), (DWORD)-1L,
                               (LPVOID)jpeg.data(), (DWORD)jpeg.size(), (DWORD)jpeg.size(), 0) &&
            WinHttpReceiveResponse(req, nullptr)) {
            DWORD code = 0, len = sizeof(code);
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX))
                status = (int)code;
            wchar_t buf[16] = {};
            DWORD blen = sizeof(buf);
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, L"X-Viewers", buf, &blen,
                                    WINHTTP_NO_HEADER_INDEX))
                viewers = _wtoi(buf);
            // Drain whatever body there is (204 has none); never parsed.
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(req, &avail) && avail) {
                std::vector<char> sink(avail < 4096 ? avail : 4096);
                DWORD got = 0;
                if (!WinHttpReadData(req, sink.data(), (DWORD)sink.size(), &got) || !got) break;
            }
        }
        WinHttpCloseHandle(req);
        return status;
    }

private:
    HINTERNET    m_session = nullptr;
    HINTERNET    m_connect = nullptr;
    std::wstring m_path;
    std::wstring m_auth;
};

} // namespace raduk::net
