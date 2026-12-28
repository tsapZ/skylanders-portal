// The one file of a problem report. With a path it writes a sample there, which report_zip_test.py opens with Python's zipfile: a
// reader that isn't ours.

#include "portal/report_zip.h"

#include <ctime>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "portal/zip_file.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

std::tm When() {
  std::tm when{};
  when.tm_year = 126;
  when.tm_mon = 11;
  when.tm_mday = 28;
  when.tm_hour = 14;
  when.tm_min = 32;
  when.tm_sec = 6;
  return when;
}

ReportFile File(std::string name, size_t size, char fill) {
  return {std::move(name), std::make_shared<const std::string>(size, fill)};
}

bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

}  // namespace

int main(int argc, char** argv) {
  const std::vector<ReportGroup> groups = {
      {"The picture", {File("picture.png", 3000, 'p')}},
      {"The last seconds before", {File("last-seconds/03_0.4s-before.jpg", 500, '3'), File("last-seconds/02_0.9s-before.jpg", 500, '2'),
                                   File("last-seconds/01_1.4s-before.jpg", 500, '1')}},
  };
  const std::string zip = BuildReportZip(When(), "report.txt", "caf\xC3\xA9\n", groups);
  if (argc > 1) {
    std::ofstream out(argv[1], std::ios::binary);
    out << zip;
    return out ? 0 : 1;
  }

  // Everything fits: the text says what lies beside it.
  CHECK(zip.starts_with("PK\x03\x04"));
  CHECK(Has(zip, "The picture: picture.png\n"));
  CHECK(Has(zip, "The last seconds before: last-seconds/01_1.4s-before.jpg to last-seconds/03_0.4s-before.jpg, 3 pictures\n"));

  // Too little room: the text always, then what is named first; of the last seconds the newest.
  const std::string tight = BuildReportZip(When(), "report.txt", "text\n", groups, 4096 + 3000 + 256 + 2 * 800);
  CHECK(tight.size() <= 4096 + 3000 + 256 + 2 * 800);
  CHECK(Has(tight, "The last seconds before: last-seconds/02_0.9s-before.jpg to last-seconds/03_0.4s-before.jpg, 2 pictures (1 more left "
                   "out, too big)\n"));
  CHECK(!Has(tight, std::string(500, '1')));
  const std::string bare = BuildReportZip(When(), "report.txt", std::string(9000, 't'), groups, 5000);
  CHECK(Has(bare, std::string(9000, 't')) && Has(bare, "The picture: left out, too big\n"));
  CHECK(Has(BuildReportZip(When(), "report.txt", "t", {{"The picture", {}}}), "The picture: none\n"));

  // Names that must not be there twice or lead out of the folder.
  ZipFile file(When());
  CHECK(file.Add("a/b.txt", "1") && !file.Add("a/b.txt", "2"));
  for (const char* bad : {"", "/a", "a/", "../a", "a/../b", "a//b", "C:a", "a\\b", "."}) CHECK(!file.Add(bad, "x"));
  CHECK(file.files() == 1);
  const size_t with_one_more = file.SizeWith("c.txt", 4);
  CHECK(file.Add("c.txt", "four"));
  CHECK(std::move(file).Finish().size() == with_one_more);
  return Finish("report_zip");
}
