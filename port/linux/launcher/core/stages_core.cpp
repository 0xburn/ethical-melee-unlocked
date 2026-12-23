// The Stages page's hands on Linux and the Mac (port/app/launcher_stages.h): the game run hidden for a stage's picture,
// the picture as a small JPEG, and the lines it says. The page itself is each front end's.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "launcher_core.h"
#include "core_internal.h"
#include "launcher_stages.h"

#include <fcntl.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fstream>
#include <mutex>
#include <utility>
#include <thread>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"

extern char** environ;

namespace core::internal {
namespace {
std::mutex g_said_mutex;
std::string g_said;

int run_game(const std::vector<std::string>& more, const std::map<std::string, std::string>& vars, int seconds) {
  const std::string exe = core::game::game_exe();
  if (g_iso.empty() || access(exe.c_str(), X_OK) != 0) return -1;
  std::vector<std::string> args{exe, "--iso", g_iso}, env;
  args.insert(args.end(), more.begin(), more.end());
  for (char** e = environ; *e; ++e) {
    bool ours = std::strncmp(*e, "YOUGAME_", 8) == 0 || std::strncmp(*e, "MELEE_YOUGAME", 13) == 0;
    for (const auto& v : vars) ours |= std::strncmp(*e, (v.first + "=").c_str(), v.first.size() + 1) == 0;
    if (!ours) env.push_back(*e);
  }
  for (const auto& v : vars) env.push_back(v.first + "=" + v.second);
  std::vector<char*> a, n;
  for (auto& s : args) a.push_back(s.data()); a.push_back(nullptr);
  for (auto& s : env) n.push_back(s.data()); n.push_back(nullptr);
  posix_spawn_file_actions_t act;
  posix_spawn_file_actions_init(&act);
  posix_spawn_file_actions_addchdir_np(&act, g_dir.c_str());
  pid_t pid = 0;
  const int rc = posix_spawn(&pid, exe.c_str(), &act, nullptr, a.data(), n.data());
  posix_spawn_file_actions_destroy(&act);
  if (rc != 0) return -1;
  setpriority(PRIO_PROCESS, pid, 10);
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
  int st = 0; bool stopped = false;
  for (;;) {
    const pid_t done = waitpid(pid, &st, stopped ? 0 : WNOHANG);
    if (done == pid || (done < 0 && errno != EINTR)) break;
    if (!stopped && std::chrono::steady_clock::now() > until) { kill(pid, SIGKILL); stopped = true; continue; }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  const int code = stopped || !WIFEXITED(st) ? 1 : WEXITSTATUS(st);
  std::fprintf(stderr, "stages: the picture run ended with %d\n", code);
  return code;
}
// The middle 16:9 of a P6 frame at 480x270 (each pixel the mean of those under it), saved smaller until it fits.
std::string to_jpeg(const std::filesystem::path& ppm, size_t most) {
  std::ifstream f(ppm, std::ios::binary);
  std::string kind; int w = 0, h = 0, top = 0;
  f >> kind >> w >> h >> top; f.get();
  if (kind != "P6" || w < 480 || h < 270 || w > 8192 || h > 8192 || top != 255) return {};
  std::vector<unsigned char> px(size_t(w) * h * 3);
  if (!f.read(reinterpret_cast<char*>(px.data()), std::streamsize(px.size()))) return {};
  const double k = std::min(w / 480.0, h / 270.0), x0 = (w - 480 * k) / 2, y0 = (h - 270 * k) / 2;
  std::vector<unsigned char> out(480 * 270 * 3);
  for (int y = 0; y < 270; ++y) for (int x = 0; x < 480; ++x) {
    const int ax = int(x0 + x * k), bx = std::min(w, std::max(ax + 1, int(x0 + (x + 1) * k))), ay = int(y0 + y * k), by = std::min(h, std::max(ay + 1, int(y0 + (y + 1) * k)));
    unsigned sum[3] = {}; unsigned n = 0;
    for (int v = ay; v < by; ++v) for (int u = ax; u < bx; ++u, ++n) for (int c = 0; c < 3; ++c) sum[c] += px[(size_t(v) * w + u) * 3 + c];
    for (int c = 0; c < 3; ++c) out[(size_t(y) * 480 + x) * 3 + c] = static_cast<unsigned char>(sum[c] / std::max(1u, n));
  }
  for (const int quality : {88, 78, 66, 52, 38}) {
    std::string jpeg;
    stbi_write_jpg_to_func([](void* to, void* data, int size) { static_cast<std::string*>(to)->append(static_cast<char*>(data), size_t(size)); }, &jpeg, 480, 270, 3, out.data(), quality);
    if (!jpeg.empty() && jpeg.size() <= most) return jpeg;
  }
  return {};
}
std::string narrow(const std::wstring& w) {   // the texts are the launcher's own, or a server's: any letter
  std::string s;
  for (const wchar_t c : w) {
    const uint32_t v = uint32_t(c);
    if (v < 0x80) s += char(v);
    else if (v < 0x800) { s += char(0xC0 | v >> 6); s += char(0x80 | (v & 63)); }
    else if (v < 0x10000) { s += char(0xE0 | v >> 12); s += char(0x80 | (v >> 6 & 63)); s += char(0x80 | (v & 63)); }
    else { s += char(0xF0 | v >> 18); s += char(0x80 | (v >> 12 & 63)); s += char(0x80 | (v >> 6 & 63)); s += char(0x80 | (v & 63)); }
  }
  return s;
}
// The Stages approval, readable by this user only, in the folder that holds the sign-in (win_ui.h's per-user folder).
std::filesystem::path secret_file() {
  const char* home = std::getenv("HOME"); std::string base = home ? home : "";
#ifdef __APPLE__
  base += "/Library/Application Support";
#else
  if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x == '/') base = x; else base += "/.local/share";
#endif
  return std::filesystem::u8path(base) / "Melee Unlocked" / "yougame-stages.bin";
}
void save_secret(const std::string& s) {
  const auto p = secret_file(); std::error_code ec;
  if (s.empty()) { std::filesystem::remove(p, ec); return; }
  std::filesystem::create_directories(p.parent_path(), ec);
  std::filesystem::permissions(p.parent_path(), std::filesystem::perms::owner_all, ec);
  std::filesystem::remove(p, ec);
  const int f = ::open(p.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (f < 0) return;
  if (::write(f, s.data(), s.size()) != ssize_t(s.size())) std::fprintf(stderr, "stages: the approval could not be kept\n");
  ::close(f);
}
std::string load_secret() { std::ifstream f(secret_file(), std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
void open_url(const std::string& url) {
  if (std::getenv("MELEE_LAUNCHER_TEST")) { std::fprintf(stderr, "test: not opening %s in the browser\n", url.c_str()); return; }
  core::open_path(url);
}
}  // namespace

void stages_init() {
  launcher::stages::start({[] { return std::filesystem::u8path(g_dir); }, [] { core::wake(); },
                           [](const std::wstring& s) { { std::lock_guard<std::mutex> lock(g_said_mutex); g_said = narrow(s); } core::wake(); },
                           [](const std::string& line) { std::fprintf(stderr, "stages: %s\n", line.c_str()); }, run_game, to_jpeg, open_url, load_secret, save_secret});
}
}  // namespace core::internal

namespace core::stages {
std::string take_said() { std::lock_guard<std::mutex> lock(core::internal::g_said_mutex); return std::exchange(core::internal::g_said, std::string()); }
}
