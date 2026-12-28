#pragma once

// The language files built into the program: lang/<language>.txt as bytes, written by CMakeLists.txt into texts_files.cpp of the
// build folder. The last one has no name.

#include <cstddef>

namespace skylanders::texts {

struct BuiltInFile {
  const char* language;
  const unsigned char* bytes;
  size_t size;
};
extern const BuiltInFile kBuiltInFiles[];

}  // namespace skylanders::texts
