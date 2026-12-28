#include "portal/report_zip.h"

#include <algorithm>
#include <utility>

#include "portal/zip_file.h"

namespace skylanders::portal {

std::string BuildReportZip(const std::tm& when, const std::string& text_name, std::string text, const std::vector<ReportGroup>& groups,
                           size_t most) {
  // Which files fit, the text and its list counted first.
  constexpr size_t kListBytes = 4096, kPerFile = 256;  // the headers and both copies of a name are smaller
  size_t size = text.size() + kListBytes;
  std::vector<const ReportFile*> fitting;
  std::string list = "\n===== files beside this text =====\n";
  for (const ReportGroup& group : groups) {
    std::vector<const ReportFile*> of_group;
    for (const ReportFile& file : group.files) {
      if (!file.bytes || file.bytes->empty() || size + file.bytes->size() + kPerFile > most) continue;
      size += file.bytes->size() + kPerFile;
      of_group.push_back(&file);
    }
    const auto by_name = [](const ReportFile* a, const ReportFile* b) { return a->name < b->name; };
    std::sort(of_group.begin(), of_group.end(), by_name);
    list += group.what + ": ";
    if (of_group.empty()) {
      list += group.files.empty() ? "none" : "left out, too big";
    } else if (of_group.size() == 1) {
      list += of_group.front()->name;
    } else {
      list += of_group.front()->name + " to " + of_group.back()->name + ", " + std::to_string(of_group.size()) + " pictures";
    }
    if (!of_group.empty() && of_group.size() < group.files.size()) {
      list += " (" + std::to_string(group.files.size() - of_group.size()) + " more left out, too big)";
    }
    list += '\n';
    fitting.insert(fitting.end(), of_group.begin(), of_group.end());
  }

  ZipFile zip(when);
  text += list;
  zip.Add(text_name, text);
  for (const ReportFile* file : fitting) zip.Add(file->name, *file->bytes);
  return std::move(zip).Finish();
}

}  // namespace skylanders::portal
