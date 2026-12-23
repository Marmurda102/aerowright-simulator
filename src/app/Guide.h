#pragma once
// The guide: every value, slider and box in plain words, with what it does
// to lift and drag, plus tips for getting more lift or less drag. Shown in
// Help > Guide to every value, and used by the tutorial.

#include <vector>

namespace aw {

struct GuideEntry {
    const char* group;   // where it is, e.g. "Properties: Shape"
    const char* name;    // its label in the app
    const char* what;    // what it is
    const char* effect;  // what changing it does to lift and drag (may be empty)
};
const std::vector<GuideEntry>& guideEntries();

struct GuideTip {
    const char* goal;  // e.g. "More lift"
    const char* how;   // a few lines, one idea per line
};
const std::vector<GuideTip>& guideTips();

}  // namespace aw
