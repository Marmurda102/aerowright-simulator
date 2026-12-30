#pragma once
// "My wings": wings saved on this computer. Design one in the Airfoil section, then put it on a
// plane in the Airframe section. Each wing is a small file.

#include <filesystem>
#include <string>
#include <vector>

#include "app/Project.h"

namespace aw {

struct SavedWing {
    std::string name;
    std::filesystem::path path;
};

// The wings in a folder, sorted by name (empty if the folder doesn't exist).
std::vector<SavedWing> listSavedWings(const std::filesystem::path& folder);
// Saves a wing. Gives back the file, or nothing and an `error`.
std::filesystem::path saveWing(const std::filesystem::path& folder, const Part& wing, std::string& error);
bool loadWing(const std::filesystem::path& file, Part& out, std::string& error);

// A new design with only this wing, for testing it.
Project designForWing(const Part& wing, const TestConditions& conditions);

}  // namespace aw
