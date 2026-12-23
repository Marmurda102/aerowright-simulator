#pragma once
// Messages shown in the Console panel. Safe to call from any thread.

#include <string>
#include <vector>

namespace aw {

enum class LogLevel { Info, Warning, Error };

struct LogEntry {
    double time = 0.0;  // seconds since the app started
    LogLevel level = LogLevel::Info;
    std::string text;
};

void logMessage(LogLevel level, std::string text);
inline void logInfo(std::string text) { logMessage(LogLevel::Info, std::move(text)); }
inline void logWarning(std::string text) { logMessage(LogLevel::Warning, std::move(text)); }
inline void logError(std::string text) { logMessage(LogLevel::Error, std::move(text)); }

// Copy of the current messages (oldest first) and a counter that changes
// whenever a message is added, so the Console knows when to scroll.
std::vector<LogEntry> logSnapshot();
unsigned long long logRevision();
void logClear();

}  // namespace aw
