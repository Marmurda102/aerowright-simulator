#include "app/Log.h"

#include <chrono>
#include <deque>
#include <mutex>

namespace aw {
namespace {

constexpr std::size_t kMaxEntries = 2000;

struct LogStore {
    std::mutex mutex;
    std::deque<LogEntry> entries;
    unsigned long long revision = 0;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};

LogStore& store() {
    static LogStore s;
    return s;
}

}  // namespace

void logMessage(LogLevel level, std::string text) {
    auto& s = store();
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - s.start).count();
    std::lock_guard lock(s.mutex);
    s.entries.push_back({t, level, std::move(text)});
    if (s.entries.size() > kMaxEntries) s.entries.pop_front();
    ++s.revision;
}

std::vector<LogEntry> logSnapshot() {
    auto& s = store();
    std::lock_guard lock(s.mutex);
    return {s.entries.begin(), s.entries.end()};
}

unsigned long long logRevision() {
    auto& s = store();
    std::lock_guard lock(s.mutex);
    return s.revision;
}

void logClear() {
    auto& s = store();
    std::lock_guard lock(s.mutex);
    s.entries.clear();
    ++s.revision;
}

}  // namespace aw
