#pragma once
#include "util.h"
#include <atomic>

struct JunkPlace {
    std::wstring root;
    std::wstring pattern = L"*";      // file name pattern
    int  minAgeHours = 0;             // leave anything newer than this alone
};
struct JunkGroup {
    std::string section, id, name, about;
    std::vector<JunkPlace> places;
    std::vector<std::wstring> closeFirst;   // programs that must be shut before cleaning
    std::string closeName;
    bool needsAdmin = false, bin = false, picked = true, aged = false;   // aged: you choose how old files must be
    uint64_t size = 0, files = 0; bool open = false;   // open: its program is running
};
struct CleanResult { uint64_t freed = 0, deleted = 0, skipped = 0; std::string note; std::vector<std::string> paths; };   // paths: the first few hundred deleted

std::vector<JunkGroup> JunkGroups();
void SetAge(JunkGroup& g, int days);          // never less than a day
bool SafeRoot(const std::wstring& root);     // only known cache locations may ever be cleaned
void ScanJunk(JunkGroup& g, std::stop_token st);
CleanResult CleanJunk(const JunkGroup& g, std::stop_token st, std::atomic<uint64_t>* freed = nullptr);
/** Deletes old files in one place. Kept separate from SafeRoot so it can be tested on a dummy folder. */
CleanResult CleanPlace(const JunkPlace& p, std::stop_token st, std::atomic<uint64_t>* freed = nullptr);
