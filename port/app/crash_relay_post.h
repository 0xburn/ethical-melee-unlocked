// The one POST to our crash relay (tools/crash_relay): the launcher's crash reports and Send logs
// (launcher_crash.inl) and the game's own Send logs (runtime/host/send_logs.cpp) both send through
// this, so the URL, the headers and the beta mark are the same everywhere. WinHTTP (Linux builds get
// it from their WinHTTP layer). Header-only.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>
#include <winhttp.h>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>
#include "launcher_beta.h"

namespace launcher::crash {

// The relay (deployed 2026-09-30): zip only, 8 MB, one report per IP per 2 minutes, a fixed number a day.
constexpr const wchar_t* kRelayUrl = L"https://melee-crash-relay.firescribe-share-worker.workers.dev/report";

inline std::string relay_url_encode(const std::string& s) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
    else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
  }
  return out;
}
// A header value cannot hold line breaks or anything outside printable ASCII.
inline std::string relay_header_safe(const std::string& s) {
  std::string out;
  for (unsigned char c : s) out += (c >= 32 && c < 127) ? (char)c : ' ';
  return out;
}
inline std::wstring relay_widen(const std::string& s) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)(n > 0 ? n : 0), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

// POST `zip`. `status` gets the HTTP status (0: no answer), `answer` the relay's one-line reply
// ("sent <id>" on success, else which limit refused it). True on 200.
inline bool relay_post(const std::vector<uint8_t>& zip, const std::string& version, const std::string& engine,
                       const std::string& where, const char* kind, const std::string& note, bool beta,
                       unsigned* status = nullptr, std::string* answer = nullptr) {
  if (status) *status = 0;
  if (answer) answer->clear();
  URL_COMPONENTS parts{}; parts.dwStructSize = sizeof parts;
  wchar_t host[256]{}, path[512]{};
  parts.lpszHostName = host; parts.dwHostNameLength = 256; parts.lpszUrlPath = path; parts.dwUrlPathLength = 512;
  if (!WinHttpCrackUrl(kRelayUrl, 0, 0, &parts)) return false;
  HINTERNET session = WinHttpOpen(L"MeleeUnlocked-CrashReport", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
  if (!session) session = WinHttpOpen(L"MeleeUnlocked-CrashReport", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
  if (!session) return false;
  bool ok = false;
  if (HINTERNET connect = WinHttpConnect(session, host, parts.nPort, 0)) {
    if (HINTERNET req = WinHttpOpenRequest(connect, L"POST", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE)) {
      // Beta: new lobby system: marked in the note (the relay posts it as text) and in X-MU-Beta (launcher_beta.h).
      const std::string marked = launcher::beta::mark_note(beta, note);
      const std::wstring headers = L"Content-Type: application/zip\r\nX-MU-Version: " + relay_widen(version) +
                                   L"\r\nX-MU-Engine: " + relay_widen(relay_header_safe(engine)) + L"\r\nX-MU-Crash: " + relay_widen(relay_header_safe(where)) +
                                   L"\r\nX-MU-Kind: " + relay_widen(kind) + L"\r\nX-MU-Note: " + relay_widen(relay_url_encode(marked.substr(0, 2000))) + L"\r\n" +
                                   (beta ? relay_widen(launcher::beta::kReportHeader) + L"\r\n" : std::wstring());
      if (WinHttpSendRequest(req, headers.c_str(), (DWORD)-1, (LPVOID)zip.data(), (DWORD)zip.size(), (DWORD)zip.size(), 0) &&
          WinHttpReceiveResponse(req, nullptr)) {
        DWORD code = 0, len = sizeof code;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &len, nullptr);
        ok = code == 200;
        char buf[128]{}; DWORD got = 0;
        WinHttpReadData(req, buf, sizeof buf - 1, &got);   // one short line: "sent <id>", or the limit that refused it
        if (status) *status = code;
        if (answer) answer->assign(buf, got);
      }
      WinHttpCloseHandle(req);
    }
    WinHttpCloseHandle(connect);
  }
  WinHttpCloseHandle(session);
  return ok;
}

}  // namespace launcher::crash
