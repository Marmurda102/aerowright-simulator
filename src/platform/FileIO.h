#pragma once
// Reads and writes whole files. Any letters work in their names.

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace aw::fileio {

// The whole file, or nothing if it can't be read or is larger than maxBytes.
std::optional<std::string> readFile(const std::filesystem::path& path, std::size_t maxBytes);

// Writes a temporary file first and then swaps it in, so a crash never leaves half a file.
bool writeFileAtomic(const std::filesystem::path& path, std::string_view data, std::string& error);

}  // namespace aw::fileio
