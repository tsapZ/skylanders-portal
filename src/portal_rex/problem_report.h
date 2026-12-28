#pragma once

// The report a game writes by itself for a GitHub issue (the dialog's Save in problem_note.cpp), so
// Report a problem works without Core of Light. BuildGameReport is plain C++ and lives in
// src/portal/problem_report_text.cpp, which the core unit tests can build without ReXGlue (so does
// PosixPrivateWords); the desktop file and PrivateWords are here because they ask the system.

#include <ctime>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace skylanders {

// The report text: the game, its settings (*.toml), the newest logs and notes, with private words
// replaced. Each part starts with a line "===== <part> =====".
std::string BuildGameReport(const std::filesystem::path& work_dir,
                            const std::filesystem::path& exe_dir, const std::string& program,
                            const std::vector<std::pair<std::string, std::string>>& private_words);

// The first lines of a report, "name: value" each: what a reader looks for first and what a script groups reports by. `logs`
// are the sessions' logs, the newest first (their start and their end are enough), `note` the newest problem note or empty,
// `program` the exe's name. A line without an answer is left out. Plain C++, for Core of Light's report too.
std::string SessionSummary(const std::string& program, const std::vector<std::string>& logs, const std::string& note);
// `text` with each private word (what to look for, what to put there) replaced where it stands alone, the longest first: in any
// case, umlauts too, also ones written as two characters or in Windows' own code page. A name that is one of the games' or the
// settings' own words stays: "%USERNAME%'s Adventure" would tell it. Plain C++.
std::string WithoutPrivateWords(const std::string& text, const std::vector<std::pair<std::string, std::string>>& words);
// What the private words don't cover, for the games' report and Core of Light's: the name of any user folder, also the short one
// Windows writes ("TIMBEI~1"), the folders of every path, also the last one when it isn't one everybody has, the names of figure
// files and sound devices, and a user_name from the settings. Paths on the game's own disc and the text behind a path stay.
// After the private words. Plain C++.
std::string CleanReportText(const std::string& text);

// A log as SessionSummary wants it: whole when it is small, else its start and its end.
std::string ReadSessionLog(const std::filesystem::path& log);

// The words to keep private: the Windows user's folder, user name and computer name; on Linux
// the home folder, user and host name (PosixPrivateWords).
std::vector<std::pair<std::string, std::string>> PrivateWords();

// PrivateWords for Linux and other POSIX systems, from HOME, USER (or LOGNAME) and the host name:
// the home folder becomes $HOME, the user $USER, the host $HOSTNAME (and its first label, when
// the name has dots). Like the Windows words, a name shorter than 3 characters stays, and so does
// a home of "/": replacing them would blank ordinary text all over the report.
std::vector<std::pair<std::string, std::string>> PosixPrivateWords(std::string home,
                                                                   const std::string& user,
                                                                   const std::string& host);

// BuildGameReport for this game as it runs. Any thread.
std::string GameProblemReport(const std::string& program);
// Where this report goes: "Giants report 2026-12-28 143205.zip" on the desktop (on Linux in ~/Documents), a name that is free.
// Empty when there is no folder for it.
std::filesystem::path NewReportFile(const std::string& program, const std::tm& when);

}  // namespace skylanders
