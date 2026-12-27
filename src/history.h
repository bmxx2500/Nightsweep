#pragma once
#include "util.h"
struct LogEntry {
    uint64_t when = 0;
    std::string action, what;            // "Cleared", "Discord"
    uint64_t bytes = 0, files = 0, skipped = 0;
    std::string note;
    std::vector<std::string> paths;      // the first few hundred files
};
/** What the app has done, kept in one text file on this PC and never sent anywhere. */
class History {
public:
    explicit History(std::wstring file = {});   // empty: the usual place, %LOCALAPPDATA%\Nightsweep\history.log
    std::vector<LogEntry> entries;              // newest first
    bool Add(LogEntry e);
    bool Clear();
    const std::wstring& File() const { return file; }
private:
    std::wstring file;
};
