#pragma once
// Reading and writing whole files by path (any characters in the path work).

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace aw::fileio {

// The whole file, or nothing if it can't be read or is larger than maxBytes.
std::optional<std::string> readFile(const std::filesystem::path& path, std::size_t maxBytes);

// Writes to "<path>.tmp" first, then swaps it into place, so a crash or a full
// disk never leaves a half-written file where the good one was.
bool writeFileAtomic(const std::filesystem::path& path, std::string_view data, std::string& error);

}  // namespace aw::fileio
