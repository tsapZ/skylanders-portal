#pragma once

// A ZIP put together in memory, for a problem report: one file to attach instead of several (zip_file.cpp). The files are stored,
// not compressed: pictures are compressed already, and so no packer is needed.

#include <cstdint>
#include <ctime>
#include <string>
#include <string_view>
#include <vector>

namespace skylanders::portal {

class ZipFile {
 public:
  // `when`: the time every file in it gets.
  explicit ZipFile(const std::tm& when);

  // `name` in UTF-8, folders with "/". False for a name that is there already, that would leave the folder it is unpacked to
  // ("..", a drive, a root), and for what a plain ZIP can't hold.
  bool Add(std::string_view name, std::string_view data);

  // What the finished ZIP would be with one more file of this size.
  size_t SizeWith(std::string_view name, size_t size) const;
  size_t files() const { return names_.size(); }

  // The whole ZIP; nothing can be added after it.
  std::string Finish() &&;

 private:
  uint32_t date_ = 0, time_ = 0;  // as DOS keeps them
  std::string bytes_;      // the files, each after its header
  std::string directory_;  // the list at the end
  std::vector<std::string> names_;
};

}  // namespace skylanders::portal
