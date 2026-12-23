#pragma once
// "My wings": wings saved on this computer so they can move between the
// Airfoil section (design and test a wing) and the Airframe section (build a
// plane with it). Each wing is one small file in a folder.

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
// Saves a wing (its position is not kept); returns the file, or empty with error set.
std::filesystem::path saveWing(const std::filesystem::path& folder, const Part& wing, std::string& error);
bool loadWing(const std::filesystem::path& file, Part& out, std::string& error);

// A new Airfoil-section design holding just this wing, at the origin, to test it.
Project designForWing(const Part& wing, const TestConditions& conditions);

}  // namespace aw
