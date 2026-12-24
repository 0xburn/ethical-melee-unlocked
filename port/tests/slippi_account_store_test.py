"""Compile the saved-accounts store and check the account picker's rules on synthetic sign-in files."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]

PROGRAM = r'''
#include "slippi_account.h"
#include <cstdio>
#include <cstdlib>
namespace fs = std::filesystem;
using namespace slippi::account;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
static void write(const fs::path& file, const std::string& bytes) {
  fs::create_directories(file.parent_path());
  std::ofstream output(file, std::ios::binary);
  output << bytes;
}
static std::string bytes_of(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
static std::string sign_in(const char* uid, const char* name, const char* code, const char* key = "synthetic-key") {
  return nlohmann::json{{"uid", uid}, {"playKey", key}, {"displayName", name}, {"connectCode", code}}.dump(2);
}
static std::string code(const Profile& p) { return text(p.data, "connectCode"); }
int main(int argc, char** argv) {
  CHECK(argc == 2);
  const fs::path root = argv[1];
  const fs::path local = root / "MU" / "User" / "Slippi";
  const fs::path launcher = root / "Roaming" / "Slippi Launcher";
  const fs::path netplay = launcher / "netplay" / "User" / "Slippi" / "user.json";
  const std::vector<fs::path> roots{launcher};

  // Nothing yet: no accounts, nothing chosen, and following the Slippi Launcher is already the state.
  CHECK(saved(local).empty() && !pinned(local) && !followed(roots) && capture(local, roots) == 0);
  CHECK(unpin(local) && !pin(local, "uidA") && !fs::exists(local / "user.json"));

  // The Slippi Launcher's first account is saved, byte for byte, once.
  const std::string a = sign_in("uidA", "beta", "AAA#1");
  write(netplay, a);
  CHECK(capture(local, roots) == 1 && capture(local, roots) == 0);
  CHECK(bytes_of(accounts_dir(local) / "uidA" / "user.json") == a);
  CHECK(saved(local).size() == 1 && code(resolve(local, roots)) == "AAA#1" && !pinned(local));

  // A second account replaces the Slippi Launcher's file: both stay saved, sorted by name.
  write(netplay, sign_in("uidB", "Alpha", "BBB#2"));
  CHECK(capture(local, roots) == 1);
  auto accounts = saved(local);
  CHECK(accounts.size() == 2 && code(accounts[0]) == "BBB#2" && code(accounts[1]) == "AAA#1");
  CHECK(code(resolve(local, roots)) == "BBB#2");

  // Choosing the first one plays on it whatever the Slippi Launcher's file says.
  CHECK(pin(local, "uidA"));
  CHECK(bytes_of(local / "user.json") == a && !fs::exists(local / "user.json.new"));
  CHECK(code(resolve(local, roots)) == "AAA#1" && uid_of(pinned(local)) == "uidA" && code(followed(roots)) == "BBB#2");
  CHECK(capture(local, roots) == 0);

  // The chosen account cannot be dropped; the other can, and returns while the Slippi Launcher names it.
  CHECK(!forget(local, "uidA") && saved(local).size() == 2);
  CHECK(forget(local, "uidB") && saved(local).size() == 1 && !fs::exists(accounts_dir(local) / "uidB"));
  CHECK(capture(local, roots) == 1 && saved(local).size() == 2);

  // A renewed play key reaches the saved copy; the chosen file changes only when chosen again.
  const std::string renewed = sign_in("uidB", "Alpha", "BBB#2", "new-key");
  write(netplay, renewed);
  CHECK(capture(local, roots) == 1 && bytes_of(accounts_dir(local) / "uidB" / "user.json") == renewed);
  CHECK(bytes_of(local / "user.json") == a);

  // Following the Slippi Launcher again removes only the local file.
  CHECK(unpin(local) && !fs::exists(local / "user.json") && saved(local).size() == 2);
  CHECK(code(resolve(local, roots)) == "BBB#2");

  // A sign-in file somebody put in the local folder by hand is saved before it is removed.
  write(local / "user.json", sign_in("uidC", "Gamma", "CCC#3"));
  CHECK(code(resolve(local, roots)) == "CCC#3" && saved(local).size() == 2);
  CHECK(unpin(local) && !fs::exists(local / "user.json") && saved(local).size() == 3);
  // One that is not a usable sign-in is left where it is.
  write(local / "user.json", "{}");
  CHECK(!unpin(local) && fs::exists(local / "user.json"));
  fs::remove(local / "user.json");

  // Ids are folder names: nothing outside Accounts can be named, read or removed.
  for (const char* bad : {"", "..", "../uidA", "uid/A", "uid\\A", "a b", "C:evil"})
    CHECK(!uid_is_safe(bad) && !pin(local, bad) && !forget(local, bad));
  write(netplay, sign_in("../escape", "Evil", "EVL#1"));
  CHECK(capture(local, roots) == 0 && saved(local).size() == 3 && !fs::exists(local / "escape"));
  // A saved file that names another account, or sits in a folder that is not an id, is not listed.
  write(accounts_dir(local) / "uidZ" / "user.json", sign_in("uidA", "Wrong", "WRG#1"));
  write(accounts_dir(local) / "not an id" / "user.json", sign_in("uidY", "Spaces", "SPC#1"));
  CHECK(saved(local).size() == 3 && !pin(local, "uidZ"));

  // An unfinished account (no connect code) is never saved.
  write(netplay, nlohmann::json{{"uid", "uidD"}, {"playKey", "k"}, {"displayName", "NoCode"}}.dump());
  CHECK(capture(local, roots) == 0 && saved(local).size() == 3);

  std::puts("saved accounts: capture, choose, follow, forget and unsafe ids passed");
  return 0;
}
'''


class SlippiAccountStoreTest(unittest.TestCase):
    def test_store(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / 'store'
            source = Path(folder) / 'store.cpp'
            source.write_text(PROGRAM)
            subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17',
                            '-I', str(ROOT / 'port/runtime/hle'), '-I', str(ROOT / 'port/third_party'),
                            str(source), '-o', str(exe)], check=True)
            env = os.environ.copy()
            for key in ('MELEE_AGENT_COPY', 'YOUGAME_AGENT_COPY', 'YOUGAME_TEST_LABEL'):
                env.pop(key, None)
            subprocess.run([str(exe), str(Path(folder) / 'data')], env=env, check=True)

    def test_launcher_offers_the_picker(self):
        launcher = (ROOT / 'port/app/launcher.cpp').read_text(encoding='utf-8')
        line = launcher.split('std::string slippi_account_line()', 1)[1].split('\n}\n', 1)[0]
        self.assertLess(line.index('account::capture'), line.index('account::resolve'))
        menu = launcher.split('void choose_slippi_account()', 2)[2]
        for call in ('account::saved', 'account::pin', 'account::unpin', 'account::forget', 'TrackPopupMenu'):
            self.assertIn(call, menu.split('\n}\n', 1)[0], call)


if __name__ == '__main__':
    unittest.main()
