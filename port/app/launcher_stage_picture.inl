// The Stages page's hands on Windows: the game run hidden for a stage's picture, and the picture as a small JPEG.
// SPDX-License-Identifier: GPL-2.0-or-later
namespace stage_picture {
int run_game(const std::vector<std::string>& more, const std::map<std::string, std::string>& vars, int seconds) {
  std::string dir = source_exe_dir(), exe;
  if (!dir.empty()) exe = source_exe_in(dir);
  if (exe.empty() || !file_exists(exe) || g_iso.empty()) return -1;
  std::vector<std::string> args{exe, "--iso", g_iso}; args.insert(args.end(), more.begin(), more.end());
  std::string cmd;   // Windows' quoting: a path's last backslash must not eat the closing quote
  for (const auto& a : args) { std::string q = a; while (!q.empty() && q.back() == '\\') q.pop_back(); cmd += (cmd.empty() ? "\"" : " \"") + q + "\""; }
  std::wstring env;
  if (wchar_t* all = GetEnvironmentStringsW()) {
    for (const wchar_t* p = all; *p; p += wcslen(p) + 1) { const std::wstring line = p; bool ours = false; for (const auto& v : vars) ours |= line.rfind(widen(v.first) + L"=", 0) == 0; if (!ours && line.rfind(L"MELEE_YOUGAME", 0) != 0 && line.rfind(L"YOUGAME_", 0) != 0) env += line + L'\0'; }
    FreeEnvironmentStringsW(all);
  }
  for (const auto& v : vars) env += widen(v.first + "=" + v.second) + L'\0';
  env += L'\0';
  std::wstring wcmd = widen(cmd); STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
  HANDLE job = CreateJobObjectW(nullptr, nullptr);   // the launcher closing takes the hidden game with it
  if (job) { JOBOBJECT_EXTENDED_LIMIT_INFORMATION l{}; l.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(job, JobObjectExtendedLimitInformation, &l, sizeof l); }
  if (!CreateProcessW(nullptr, wcmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | BELOW_NORMAL_PRIORITY_CLASS, env.data(), widen(work_dir()).c_str(), &si, &pi)) { if (job) CloseHandle(job); return -1; }
  if (job) AssignProcessToJobObject(job, pi.hProcess);
  ResumeThread(pi.hThread); CloseHandle(pi.hThread);
  DWORD code = 1;
  if (WaitForSingleObject(pi.hProcess, seconds * 1000) != WAIT_OBJECT_0) { TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, 5000); }
  else GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hProcess); if (job) CloseHandle(job);
  log_line("stages: the picture run ended with %d", (int)code);
  return (int)code == -1 ? 1 : (int)code;
}
// The middle 16:9 of a P6 frame at 480x270, saved smaller until it fits.
std::string to_jpeg(const std::filesystem::path& ppm, size_t most) {
  std::ifstream f(ppm, std::ios::binary); std::string kind; int w = 0, h = 0, top = 0; f >> kind >> w >> h >> top; f.get();
  if (kind != "P6" || w < 16 || h < 16 || w > 8192 || h > 8192 || top != 255) return {};
  std::vector<unsigned char> px((size_t)w * h * 3); if (!f.read((char*)px.data(), (std::streamsize)px.size())) return {};
  Gdiplus::Bitmap whole(w, h, PixelFormat24bppRGB); Gdiplus::BitmapData d{}; Gdiplus::Rect all(0, 0, w, h);
  if (whole.LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat24bppRGB, &d) != Gdiplus::Ok) return {};
  for (int y = 0; y < h; ++y) { unsigned char* o = (unsigned char*)d.Scan0 + (ptrdiff_t)y * d.Stride; const unsigned char* i = px.data() + (size_t)y * w * 3; for (int x = 0; x < w; ++x, o += 3, i += 3) o[0] = i[2], o[1] = i[1], o[2] = i[0]; }
  whole.UnlockBits(&d);
  Gdiplus::Bitmap small_one(480, 270, PixelFormat24bppRGB);
  { Gdiplus::Graphics g(&small_one); g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic); g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    const float k = std::max(480.0f / w, 270.0f / h); g.DrawImage(&whole, (480 - w * k) / 2, (270 - h * k) / 2, w * k, h * k); }
  const CLSID jpeg = {0x557CF401, 0x1A04, 0x11D3, {0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E}};
  for (ULONG quality : {88, 78, 66, 52, 38}) {
    IStream* s = SHCreateMemStream(nullptr, 0); if (!s) return {};
    Gdiplus::EncoderParameters p{}; p.Count = 1; p.Parameter[0].Guid = Gdiplus::EncoderQuality; p.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong; p.Parameter[0].NumberOfValues = 1; p.Parameter[0].Value = &quality;
    std::string out;
    if (small_one.Save(s, &jpeg, &p) == Gdiplus::Ok) {
      LARGE_INTEGER zero{}; ULARGE_INTEGER end{}; s->Seek(zero, STREAM_SEEK_END, &end); s->Seek(zero, STREAM_SEEK_SET, nullptr);
      if (end.QuadPart && end.QuadPart <= most) { out.resize((size_t)end.QuadPart); ULONG got = 0; s->Read(out.data(), (ULONG)out.size(), &got); if (got != out.size()) out.clear(); }
    }
    s->Release(); if (!out.empty()) return out;
  }
  return {};
}
void open_url(const std::string& url) {
  if (g_launcher_test) { log_line("stages: open %s", url.c_str()); return; }
  ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
// The Stages approval, encrypted for this Windows user, beside the sign-in by code. Empty: forgotten.
std::filesystem::path secret_file() {
  wchar_t* base = nullptr; std::filesystem::path p;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) p = std::filesystem::path(base) / L"Melee Unlocked" / L"yougame-stages.bin";
  CoTaskMemFree(base); return p;
}
void save_secret(const std::string& s) {
  const auto p = secret_file(); std::error_code ec;
  if (s.empty()) { std::filesystem::remove(p, ec); return; }
  std::filesystem::create_directories(p.parent_path(), ec);
  DATA_BLOB in{(DWORD)s.size(), (BYTE*)s.data()}, out{};
  if (!CryptProtectData(&in, L"YouGame Stages", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return;
  { std::ofstream f(p, std::ios::binary | std::ios::trunc); f.write((const char*)out.pbData, out.cbData); }
  LocalFree(out.pbData);
}
std::string load_secret() {
  std::ifstream f(secret_file(), std::ios::binary); std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (bytes.empty()) return {};
  DATA_BLOB in{(DWORD)bytes.size(), (BYTE*)bytes.data()}, out{};
  if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
  std::string s((const char*)out.pbData, out.cbData); LocalFree(out.pbData); return s;
}
}  // namespace stage_picture
