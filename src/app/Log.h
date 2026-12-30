#pragma once
// The messages in the Console panel.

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

// The messages, oldest first, and a counter that goes up with every new one.
std::vector<LogEntry> logSnapshot();
unsigned long long logRevision();
void logClear();

}  // namespace aw
