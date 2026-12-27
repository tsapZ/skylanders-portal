#pragma once

#include <cstdio>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace skylanders::portal {

// What was written to `file` is on the disk, not only in the system's memory: a rename after it can't leave a file of zeros at a
// power cut. Takes 10 to 30 ms on a hard disk.
inline bool FlushToDisk(std::FILE* file) {
  if (std::fflush(file) != 0) return false;
#ifdef _WIN32
  return _commit(_fileno(file)) == 0;
#else
  return fsync(fileno(file)) == 0;
#endif
}

}  // namespace skylanders::portal
