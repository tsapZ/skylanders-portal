#pragma once

#include <filesystem>
#include <string>

namespace skylanders::portal {

// Writes `text` as `path` through a temporary file beside it, so the file is the old one or the whole new one: on a full disk writing
// in place leaves it empty. False (the old one is still there) when it couldn't; `why` gets the reason for a log. Up to 0.3 s while
// another program holds the file.
bool WriteWholeFile(const std::filesystem::path& path, const std::string& text, std::string* why = nullptr);

}  // namespace skylanders::portal
