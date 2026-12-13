// Windows Wii companion. The game stays on this PC and the selected drive.
namespace wii_setup {
constexpr UINT done = WM_APP + 81;
constexpr wchar_t guide[] = L"https://melee-wii-yougame.pages.dev/beta";
constexpr wchar_t file[] = L"MU-Wii-Setup-1.2.44.exe";
constexpr char digest[] = "c38fe54c4bd8653b378194cec1956cb17a63012e98b26498f267f2acfe21a18e";
constexpr uint64_t bytes = 3355648;
bool busy = false;

bool launch(const std::filesystem::path& exe, const std::wstring& iso) {
  // Hold a read-only share through process creation so the checked file cannot be replaced.
  HANDLE lock = CreateFileW(exe.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (lock == INVALID_HANDLE_VALUE) return false;
  struct Close { HANDLE h; ~Close() { CloseHandle(h); } } close{lock};
  if (launcher::mod_catalog::sha256_file(exe) != digest) return false;
  std::wstring cmd = L"\"" + exe.wstring() + L"\"";
  if (!iso.empty() && iso.find(L'"') == std::wstring::npos) cmd += L" \"" + iso + L"\"";
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                      exe.parent_path().c_str(), &si, &pi)) return false;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

bool prepare(const std::wstring& iso) {
  namespace fs = std::filesystem;
  wchar_t local[MAX_PATH]{};
  DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
  if (!n || n >= MAX_PATH) return false;
  const auto dir = fs::path(local) / L"MeleeUnlocked" / L"Wii";
  std::error_code ec;
  fs::create_directories(dir, ec);
  if (ec) return false;
  const auto exe = dir / file;
  if (launch(exe, iso)) return true;
  auto temp = exe;
  temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".part";
  if (!mod_manager::https_get(L"melee-wii-yougame.pages.dev", std::wstring(L"/releases/") + file,
                              nullptr, temp.wstring(), "", bytes) ||
      launcher::mod_catalog::sha256_file(temp) != digest ||
      !MoveFileExW(temp.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    fs::remove(temp, ec);
    return false;
  }
  return launch(exe, iso);
}

void start() {
  if (busy) return;
  busy = true;
  SetDlgItemTextW(g_main, ID_WII_SETUP, L"Opening...");
  std::thread([hwnd = g_main, iso = widen(g_iso)] {
    bool ok = false;
    try { ok = prepare(iso); } catch (const std::exception&) {}
    PostMessageW(hwnd, done, ok, 0);
  }).detach();
}

void finish(HWND hwnd, bool ok) {
  busy = false;
  SetDlgItemTextW(hwnd, ID_WII_SETUP, L"Wii Setup");
  if (!ok && MessageBoxW(hwnd, L"Could not download, verify or open Wii Setup. Open the manual installation guide?",
                         L"Melee Unlocked for Wii", MB_YESNO | MB_ICONWARNING) == IDYES)
    ShellExecuteW(hwnd, L"open", guide, nullptr, nullptr, SW_SHOWNORMAL);
}
}
