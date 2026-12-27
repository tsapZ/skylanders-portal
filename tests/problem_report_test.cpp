#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "portal_rex/problem_report.h"
#include "test_util.h"

namespace fs = std::filesystem;
using namespace skylanders;

namespace {

void WriteFile(const fs::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(text.data(), std::streamsize(text.size()));
}

void Age(const fs::path& path, int minutes) {
  fs::last_write_time(path, fs::file_time_type::clock::now() - std::chrono::minutes(minutes));
}

std::vector<std::string> PartNames(const std::string& report) {
  std::vector<std::string> names;
  const std::string prefix = "===== ";
  size_t pos = 0;
  while ((pos = report.find(prefix, pos)) != std::string::npos) {
    const size_t begin = pos + prefix.size();
    const size_t end = report.find(" =====", begin);
    if (end == std::string::npos) break;
    names.push_back(report.substr(begin, end - begin));
    pos = end + 6;
  }
  return names;
}

std::string PartText(const std::string& report, const std::string& name) {
  const std::string header = "===== " + name + " =====\n";
  const size_t pos = report.find(header);
  if (pos == std::string::npos) return {};
  const size_t begin = pos + header.size();
  const size_t end = report.find("===== ", begin);
  return report.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
}

}  // namespace

int main() {
  const fs::path root = fs::temp_directory_path() / L"gr_problem_report";
  std::error_code ec;
  fs::remove_all(root, ec);
  fs::create_directories(root / L"work" / L"logs", ec);
  fs::create_directories(root / L"exe" / L"logs", ec);
  const fs::path work = root / L"work";
  const fs::path exe = root / L"exe";

  // The game's settings file, with the private folder in it.
  WriteFile(exe / L"testgame.toml",
            "path = \"C:\\Users\\TestPlayer\\Documents\"\nsettings = \"on\"\n");

  // Five logs across the two logs folders, one longer than the 512 KB kept.
  const size_t big_size = 600 * 1024;
  std::string big(big_size, 'x');
  const std::string old_marker = "OLD-START";
  const std::string end_marker = "NEW-END";
  big.replace(0, old_marker.size(), old_marker);
  big.replace(big.size() - end_marker.size() - 1, end_marker.size(), end_marker);
  big.back() = '\n';
  WriteFile(work / L"logs" / L"big.log", big);
  WriteFile(work / L"logs" / L"work_1.log", "work one C:/Users/TESTPLAYER/save\n");
  WriteFile(work / L"logs" / L"work_2.log", "work two\n");
  WriteFile(exe / L"logs" / L"exe_1.log", "exe one\n");
  WriteFile(exe / L"logs" / L"exe_2.log", "exe two\n");
  Age(work / L"logs" / L"big.log", 0);
  Age(exe / L"logs" / L"exe_1.log", 5);
  Age(work / L"logs" / L"work_1.log", 15);
  Age(exe / L"logs" / L"exe_2.log", 25);
  Age(work / L"logs" / L"work_2.log", 35);

  // Four notes, so the oldest is left out too.
  WriteFile(work / L"logs" / L"problem-work-new.txt", "NOTE work new\n");
  WriteFile(work / L"logs" / L"problem-work-old.txt", "NOTE work old\n");
  WriteFile(exe / L"logs" / L"problem-exe-new.txt", "NOTE exe new\n");
  WriteFile(exe / L"logs" / L"problem-exe-old.txt", "NOTE exe old\n");
  Age(work / L"logs" / L"problem-work-new.txt", 0);
  Age(exe / L"logs" / L"problem-exe-new.txt", 10);
  Age(work / L"logs" / L"problem-work-old.txt", 30);
  Age(exe / L"logs" / L"problem-exe-old.txt", 40);

  const std::vector<std::pair<std::string, std::string>> words = {
      {"C:\\Users\\TestPlayer", "%USERPROFILE%"},
      {"C:/Users/TestPlayer", "%USERPROFILE%"},
  };
  const std::string report = BuildGameReport(work, exe, "testgame", words);

  const std::vector<std::string> names = PartNames(report);
  const std::vector<std::string> expected = {
      "info",
      "summary",
      "testgame/notes/problem-work-new.txt",
      "testgame/notes/problem-exe-new.txt",
      "testgame/notes/problem-work-old.txt",
      "testgame/logs/big.log",
      "testgame/logs/exe_1.log",
      "testgame/logs/work_1.log",
      "testgame/logs/exe_2.log",
      "testgame/testgame.toml",
  };
  CHECK(names == expected);

  CHECK(PartText(report, "info") ==
        "Game: testgame\nMade by the game's Report a problem (without Core of Light)\n");

  const std::string settings = PartText(report, "testgame/testgame.toml");
  CHECK(settings.find("settings = \"on\"") != std::string::npos);
  CHECK(settings.find("%USERPROFILE%") != std::string::npos);
  CHECK(settings.find("TestPlayer") == std::string::npos);

  const std::string big_text = PartText(report, "testgame/logs/big.log");
  CHECK(big_text.size() == 512 * 1024);
  CHECK(big_text.find(old_marker) == std::string::npos);
  CHECK(big_text.find(end_marker) != std::string::npos);

  const std::string log_text = PartText(report, "testgame/logs/work_1.log");
  CHECK(log_text.find("%USERPROFILE%") != std::string::npos);
  CHECK(log_text.find("TESTPLAYER") == std::string::npos);

  // A short name goes only where it stands alone: inside an ordinary word it stays, or the word
  // would give it away ("frame time" was "frame %COMPUTERNAME%e" for a computer named "tim").
  {
    const fs::path words_exe = root / L"words_exe";
    fs::create_directories(words_exe / L"logs", ec);
    WriteFile(words_exe / L"testgame.toml",
              "pc = tim\nlog = frame time 16 ms, timer TIMED\nother = Timothy Victim\n"
              "where = \"C:\\Users\\tim\\Documents\"\nhost = TIM-PC\nnote = tim's\nfolder = tim_2\n");
    const std::vector<std::pair<std::string, std::string>> tim = {
        {"C:\\Users\\tim", "%USERPROFILE%"},
        {"tim", "%COMPUTERNAME%"},
    };
    const std::string words_report = BuildGameReport(words_exe, words_exe, "testgame", tim);
    const std::string text = PartText(words_report, "testgame/testgame.toml");
    CHECK(text.find("pc = %COMPUTERNAME%\n") != std::string::npos);
    CHECK(text.find("log = frame time 16 ms, timer TIMED\n") != std::string::npos);
    CHECK(text.find("other = Timothy Victim\n") != std::string::npos);
    CHECK(text.find("\"%USERPROFILE%\\Documents\"") != std::string::npos);
    CHECK(text.find("host = %COMPUTERNAME%-PC\n") != std::string::npos);
    CHECK(text.find("note = %COMPUTERNAME%'s\n") != std::string::npos);
    CHECK(text.find("folder = %COMPUTERNAME%_2\n") != std::string::npos);
  }

  CHECK(PartText(report, "testgame/notes/problem-work-new.txt").find("NOTE work new") !=
        std::string::npos);
  CHECK(PartText(report, "testgame/notes/problem-exe-new.txt").find("NOTE exe new") !=
        std::string::npos);
  CHECK(PartText(report, "testgame/notes/problem-work-old.txt").find("NOTE work old") !=
        std::string::npos);

  // The launcher's settings probes don't take a session's place, folders stay out, repeats are collapsed.
  {
    const fs::path tidy = root / L"tidy";
    fs::create_directories(tidy / L"logs", ec);
    for (int i = 0; i < 5; ++i) {
      const fs::path probe = tidy / L"logs" / ("probe_" + std::to_string(i) + ".log");
      WriteFile(probe, "start\nSettings schema written\nend\n");
      Age(probe, i);
    }
    std::string log = "disc D:\\Old Games\\Mine\\default.xex (4 MB)\n";
    for (int i = 0; i < 9; ++i) log += "[12:00:0" + std::to_string(i) + "] saved changes back to slot 1's figure file\n";
    log +=
        "[12:00:10] Where: Level_1 at 1.0 2.0 3.0\n[12:05:10] Where: Level_1 at 4.0 5.0 6.0\n"
        "cannot load 'E:\\Somebody's Toys\\Somebody's Knight.dump'\nlast F:\\Spyro's Adventure\\Somebody\\d.xex\n"
        "figure 'E:\\Toys\\Somebody 1.dump' on\npath='game:\\movies\\a.bik'\nsee https://example.org/a/b\n"
        "audio endpoint 'Tim's Head: Phones': 2 ch, 48000 Hz\nfrom C:/one/a.txt to C:/two/b.txt\nmine %USERPROFILE%\\OneDrive\\Somebody 2.dump\ndrive /run/media/someone/Disk/c.iso\n";
    WriteFile(tidy / L"logs" / L"session.log", log);
    Age(tidy / L"logs" / L"session.log", 60);
    WriteFile(tidy / L"testgame.toml", "disc = \"D:\\\\Old Games\\\\Mine\\\\default.xex\"\n");
    const std::string tidy_report = BuildGameReport(tidy, tidy, "testgame", {});
    CHECK((PartNames(tidy_report) ==
           std::vector<std::string>{"info", "summary", "testgame/logs/session.log", "testgame/testgame.toml"}));
    const std::string text = PartText(tidy_report, "testgame/logs/session.log");
    CHECK(text.find("disc <path>\\default.xex (4 MB)\n") != std::string::npos);
    CHECK(text.find("12:00:02") != std::string::npos && text.find("12:00:03") == std::string::npos);
    CHECK(text.find("[12:00:08] saved changes back to slot 1's figure file (9 of these in all)\n") != std::string::npos);
    CHECK(text.find("4.0 5.0 6.0") != std::string::npos);
    CHECK(text.find("'<path>\\<figure>.dump' on") != std::string::npos);
    CHECK(text.find("cannot load '<path>\\<figure>.dump'\nlast <path>\\d.xex\n") != std::string::npos);
    CHECK(text.find("path='game:\\movies\\a.bik'") != std::string::npos);
    CHECK(text.find("https://example.org/a/b") != std::string::npos);
    CHECK(text.find("from <path>/a.txt to <path>/b.txt\n") != std::string::npos);
    CHECK(text.find("mine %USERPROFILE%\\OneDrive\\<figure>.dump\n") != std::string::npos);
    CHECK(text.find("drive <path>/c.iso\n") != std::string::npos);
    CHECK(text.find("audio endpoint '<name>': 2 ch, 48000 Hz\n") != std::string::npos);
    CHECK(text.find("Somebody") == std::string::npos && text.find("someone") == std::string::npos);
    CHECK(PartText(tidy_report, "testgame/testgame.toml") == "disc = \"<path>\\\\default.xex\"\n");
  }

  // What no private word matches (review 2026-12-27). Every name here is made up.
  {
    const auto same = [](const char* text, const char* clean) {
      const std::string got = CleanReportText(text);
      if (got != clean) std::printf("  got  %s\n  want %s\n", got.c_str(), clean);
      CHECK(got == clean);
      const std::string twice = CleanReportText(got);  // a second time changes nothing
      if (twice != got) std::printf("  once  %s\n  twice %s\n", got.c_str(), twice.c_str());
      CHECK(twice == got);
    };
    // The short form of a user's folder, in every setup's log.
    same("Created temporary directory: C:\\Users\\TIMBEI~1\\AppData\\Local\\Temp\\is-1A.tmp", "Created temporary directory: <path>\\is-1A.tmp");
    same("home C:\\Users\\TIMBEI~1", "home <path>\\<user>");
    same("dir = \"C:\\\\Users\\\\timbe\"", "dir = \"<path>\\\\<user>\"");
    same("wine Z:\\home\\lena\\x.iso, /var/home/lena/y.iso", "wine <path>\\x.iso, <path>/y.iso");
    same("C:\\Users\\Public\\a.lnk and %USERPROFILE%\\Desktop\\b.txt", "<path>\\a.lnk and %USERPROFILE%\\Desktop\\b.txt");
    // A word already in place of a name doesn't end the path.
    same("from D:\\<user>\\Lena Beispiel\\Lena Knight.dump", "from <path>\\<figure>.dump");
    same("on D:\\<computer>\\Lena\\x.iso", "on <path>\\x.iso");
    // Network folders, the long form, more of Linux.
    same("disc import: \\\\NAS-BEISPIEL\\tim\\x.iso", "disc import: <path>\\x.iso");
    same("disc import: //NAS-BEISPIEL/tim/x.iso", "disc import: <path>/x.iso");
    same("open '\\\\?\\D:\\Lena\\x.iso'", "open '<path>\\x.iso'");
    same("/run/user/1000/gvfs/smb-share:server=nas,share=lena/x.iso", "<path>/x.iso");
    same("C:/Lena (2)/data/x.iso", "<path>/x.iso");
    same("\"D:\\\\Lena (2)\\\\x.iso\"", "\"<path>\\\\x.iso\"");
    // Any figure file's name.
    same("D:\\a\\Lena Knight.dmp", "<path>\\<figure>.dmp");
    same("D:\\a\\Lena Knight.DUMP", "<path>\\<figure>.DUMP");
    // Who the player is and where they work.
    same("user_name = \"Lena\"\nvsync = true", "user_name = \"<own>\"\nvsync = true");
    same("start --user_name=Lena B --vsync=true", "start --user_name=<own> --vsync=true");
    same("%USERPROFILE%\\OneDrive - Beispiel GmbH\\Documents", "%USERPROFILE%\\OneDrive - <name>\\Documents");
    // What is nobody's stays: the game's own disc, web addresses, comments, ratios.
    same("path='D:\\character\\x.bld'", "path='D:\\character\\x.bld'");
    same("ResolvePath(E:\\) failed - device not found", "ResolvePath(E:\\) failed - device not found");
    same("VFS: 'D:\\a\\b.bik' -> [no device]", "VFS: 'D:\\a\\b.bik' -> [no device]");
    same("see https://example.org/a/b // note, 16/9", "see https://example.org/a/b // note, 16/9");
    same("vsync = true  # // off\n\\Device\\Harddisk0\\Partition1", "vsync = true  # // off\n\\Device\\Harddisk0\\Partition1");
  }

  // The summary: from the logs alone, the newest first.
  {
    const std::string at = "[2026-01-02 03:04:05.678] [info] [core] [t1] ";
    const std::string first = at + "Skylanders: Test Game 1.0.0-beta.2 (build abc1234); Windows 11\r\n" +
                              at + "DXGI adapter: Some Card (vendor 0x1, device 0x2, driver 3)\r\n" +
                              at + "Settings that differ from the defaults: scale=2 (1), limit=120 (60)\r\n" +
                              at + "Where: Level_1 at 1.0 2.0 3.0\r\n" + at + "D3D12: 58.0 FPS over 30 s, 17 ms\r\n" +
                              at + "Where (problem note): Level_2 at 4.0 5.0 6.0\r\n";
    const std::string before = at + "Skylanders: Test Game 1.0.0-beta.1 (build abc1233); Windows 11\n" +
                               at + "Settings that differ from the defaults: scale=2 (1), limit=30 (60)\n" +
                               at + "Crash: exception C0000005, read of guest 00000040 on thread 7; call chain: "
                                    "sub_82110000+0x12 <- sub_82220000+0x3 <- sub_82330000\n";
    const std::string summary = SessionSummary("testgame", {first, before}, "Kind: Picture or graphics (quick note, F12)\n");
    CHECK(summary.find("Version: Test Game 1.0.0-beta.2 (build abc1234); Windows 11\n") != std::string::npos);
    CHECK(summary.find("Version before: 1.0.0-beta.1\n") != std::string::npos);
    CHECK(summary.find("Graphics card: Some Card") != std::string::npos);
    CHECK(summary.find("Where: Level_2 at 4.0 5.0 6.0\n") != std::string::npos);
    CHECK(summary.find("Speed: D3D12: 58.0 FPS over 30 s") != std::string::npos);
    CHECK(summary.find("Changed since the session before: now limit=120 (60), was limit=30 (60)\n") != std::string::npos);
    CHECK(summary.find("The session before: crash|C0000005|sub_82110000|sub_82220000\n") != std::string::npos);
    CHECK(summary.find("Crash in this session") == std::string::npos);
    CHECK(summary.find("Signature: testgame|Picture or graphics|Level_2\n") != std::string::npos);
    CHECK(SessionSummary("testgame", {before}, "").find("Signature: testgame|crash|C0000005|sub_82110000|sub_82220000\n") !=
          std::string::npos);
    CHECK(SessionSummary("testgame", {first, at + "Session: closed\n"}, "").find("The session before: closed normally\n") !=
          std::string::npos);
    CHECK(SessionSummary("testgame", {first, at + "x\n"}, "").find("The session before: stopped without") != std::string::npos);
    CHECK(SessionSummary("testgame", {first, at + "Title terminated; hard-exiting process.\n"}, "")
              .find("The session before: closed normally\n") != std::string::npos);
    CHECK(SessionSummary("testgame", {first, at + "Window closing, shutting down...\n"}, "")
              .find("The session before: stopped without") != std::string::npos);
    CHECK(SessionSummary("testgame", {}, "").empty());
    CHECK(SessionSummary("testgame", {at + "Input: controllers: none\n" + at +
                                      "Input: controllers: 1. Some Pad (054C:0CE6, USB); 2. Some Pad (054C:0CE6, "
                                      "Bluetooth), left out: the same controller as 1\n"},
                         "")
              .find("Controllers: 1. Some Pad (054C:0CE6, USB); 2. Some Pad (054C:0CE6, Bluetooth), left out: the same "
                    "controller as 1\n") != std::string::npos);

    // The last events with their time: each level once, no other lines, the newest 20.
    CHECK(summary.find("Last events:\n  03:04:05 Level: Level_1\n  03:04:05 Level: Level_2\n") != std::string::npos);
    std::string played = "[2026-12-22 23:12:57.109] [info] [core] [t1] Where: Level_1 at 1.0 2.0 3.0\n"
                         "[2026-12-22 23:12:58.000] [info] [core] [t1] Where (moved): Level_1 at 9.0 2.0 3.0\n"
                         "[2026-12-22 23:13:01.000] [info] [core] [t1] Movie: skipped at frame 46 of 1032\r\n"
                         "[2026-12-22 23:13:02.000] [info] [core] [t1] Scene size: something else\n"
                         "[2026-12-22 23:13:05.000] [info] [core] [t1] Settings menu: limit 60 -> 120\n"
                         "[2026-12-22 23:13:09.000] [info] [core] [t1] Where: Level_2 (no player)\n";
    CHECK(SessionSummary("testgame", {played}, "").find("Last events:\n  23:12:57 Level: Level_1\n"
                                                        "  23:13:01 Movie: skipped at frame 46 of 1032\n"
                                                        "  23:13:05 Settings menu: limit 60 -> 120\n"
                                                        "  23:13:09 Level: Level_2 (no player)\n") != std::string::npos);
    for (int i = 0; i < 25; ++i) played += "Input: event " + std::to_string(i) + "\n";
    const std::string many = SessionSummary("testgame", {played}, "");
    CHECK(many.find("Input: event 4\n") == std::string::npos);
    CHECK(many.find("  Input: event 5\n") != std::string::npos);
    CHECK(many.find("  Input: event 24\n") != std::string::npos);
  }

  // Linux: the home folder, user and host name, the longest match first (CoL #135).
  {
    const auto words = PosixPrivateWords("/home/tuxplayer/", "tuxplayer", "tuxbox.lan");
    const fs::path linux_exe = root / L"linux_exe";
    fs::create_directories(linux_exe / L"logs", ec);
    WriteFile(linux_exe / L"testgame.toml",
              "dir = \"/home/tuxplayer/Documents/Skylanders\"\nuser = tuxplayer\nhost = tuxbox\n"
              "fqdn = tuxbox.lan\n");
    const std::string linux_report = BuildGameReport(linux_exe, linux_exe, "testgame", words);
    const std::string linux_settings = PartText(linux_report, "testgame/testgame.toml");
    CHECK(linux_settings.find("\"$HOME/Documents/Skylanders\"") != std::string::npos);
    CHECK(linux_settings.find("user = $USER") != std::string::npos);
    CHECK(linux_settings.find("host = $HOSTNAME\n") != std::string::npos);
    CHECK(linux_settings.find("fqdn = $HOSTNAME\n") != std::string::npos);
    CHECK(linux_settings.find("tux") == std::string::npos);
  }
  // A home of "/" and names under 3 characters stay, as on Windows.
  CHECK(PosixPrivateWords("/", "ab", "pc").empty());
  CHECK(PosixPrivateWords("", "", "").empty());
  CHECK(PosixPrivateWords("/home/deck", "deck", "steamdeck").size() == 3);

  fs::remove_all(root, ec);
  return Finish("problem_report");
}
