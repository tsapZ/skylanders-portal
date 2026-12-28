#pragma once

// The one file of a problem report (report_zip.cpp): the text and as many of the pictures as fit into what GitHub and Discord take.

#include <cstddef>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

namespace skylanders::portal {

struct ReportFile {
  std::string name;  // in the ZIP
  std::shared_ptr<const std::string> bytes;
};

// Pictures that belong together, with what they are ("The picture of that moment").
struct ReportGroup {
  std::string what;
  std::vector<ReportFile> files;  // the most important first
};

// Discord takes 10 MB from everybody, GitHub 25.
inline constexpr size_t kMostReportBytes = 8 * 1024 * 1024;

// The ZIP: the text always, then the groups in their order, each file that still fits. The text says at its end what lies beside it
// and what was left out.
std::string BuildReportZip(const std::tm& when, const std::string& text_name, std::string text, const std::vector<ReportGroup>& groups,
                           size_t most = kMostReportBytes);

}  // namespace skylanders::portal
