#pragma once
// ============================================================
// net/LiveCredential.h -- the live view's publish token in Windows
// Credential Manager (phase 236, PRD PO-27, LIVE-VIEW-SPEC 7.7)
//
// The one place in RadukCapture that reads or writes the token. It is a
// generic credential named RadukCapture/LiveView/relay, for the signed-in
// user, persisted to this machine only (CRED_PERSIST_LOCAL_MACHINE: never
// roams with the profile). Windows protects it for that user (DPAPI).
// The same name `cmdkey /generic:RadukCapture/LiveView/relay` used before
// phase 236, so a token stored that way keeps working.
//
// PREFS > LIVE STREAMING hands a pasted token straight here; it is never
// in live_streaming.ini, rig.ini, a profile, telemetry.db, a log, a report
// bundle or the repository. Log lines say "the token", never its value.
//
// The emulator build has no path to it (LV-10): including this header
// there stops the build, so an indoor run can never publish with the real
// token.
// ============================================================

#ifdef RADUK_EMULATOR
#error "net/LiveCredential.h: the emulator build never reads or writes the live view token (LIVE-VIEW-SPEC 5.4, LV-10)"
#endif

#include <windows.h>
#include <wincred.h>

#include <string>
#include <vector>

#pragma comment(lib, "advapi32.lib")

#include "net/LivePublisher.h"   // DecodeCredentialBlob

namespace raduk::net {

inline constexpr const wchar_t* kLiveTokenTarget = L"RadukCapture/LiveView/relay";

// The token, or "" when none is stored. Held by the caller only as long as
// it needs it (the transport, while SHARE is on).
inline std::string ReadLiveToken(const wchar_t* target = kLiveTokenTarget) {
    PCREDENTIALW cred = nullptr;
    if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &cred) || !cred) return {};
    std::string out = DecodeCredentialBlob(cred->CredentialBlob, cred->CredentialBlobSize);
    SecureZeroMemory(cred->CredentialBlob, cred->CredentialBlobSize);
    CredFree(cred);
    return out;
}

// Whether a token is stored, without keeping it.
inline bool HasLiveToken(const wchar_t* target = kLiveTokenTarget) {
    std::string t = ReadLiveToken(target);
    const bool has = !t.empty();
    SecureZeroMemory(t.data(), t.size());
    return has;
}

// Stores `token` (ASCII, already checked by livestream::TokenProblem) as
// UTF-16, the way cmdkey and the Credential Manager window do. False, with
// `why` in plain words (never the token), when Windows refuses.
inline bool StoreLiveToken(const std::string& token, std::string& why,
                           const wchar_t* target = kLiveTokenTarget) {
    std::wstring w(token.begin(), token.end());
    CREDENTIALW c{};
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = const_cast<LPWSTR>(target);
    c.UserName = const_cast<LPWSTR>(L"relay");
    c.Comment = const_cast<LPWSTR>(L"RadukCapture live streaming publish token (PREFS > LIVE STREAMING)");
    c.Persist = CRED_PERSIST_LOCAL_MACHINE;
    c.CredentialBlobSize = (DWORD)(w.size() * sizeof(wchar_t));
    c.CredentialBlob = reinterpret_cast<LPBYTE>(w.data());
    const bool ok = CredWriteW(&c, 0) != FALSE;
    const DWORD err = ok ? 0 : GetLastError();
    SecureZeroMemory(w.data(), w.size() * sizeof(wchar_t));
    if (!ok) why = "Windows Credential Manager refused it (error " + std::to_string(err) + ")";
    return ok;
}

// Forgets the token. True when none is left (none there counts).
inline bool DeleteLiveToken(const wchar_t* target = kLiveTokenTarget) {
    if (CredDeleteW(target, CRED_TYPE_GENERIC, 0)) return true;
    return GetLastError() == ERROR_NOT_FOUND;
}

} // namespace raduk::net
