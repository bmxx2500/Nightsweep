#pragma once
#include "games.h"

enum class AppGroup { Xbox, Extras, Tools, Maker };

/** One app Nightsweep is willing to remove. Anything that isn't in the table is never offered. */
struct BuiltIn {
    const char *name, *about;  // what it does, or what you'd lose
    AppGroup group;
    bool suggested;                     // few people miss it
    std::vector<const wchar_t*> parts;  // full package family names, the main one first
    const char* careful = nullptr;      // shown as a warning before removing
    bool maybeGone = false;             // Microsoft has retired it, so the Store may not have it any more
};

extern const std::vector<BuiltIn> kBuiltIn;

struct FoundApp {
    const BuiltIn* app = nullptr;
    uint64_t size = 0;
    bool picked = false;
};

std::vector<FoundApp> FindBuiltIn(std::stop_token st);  // only what's installed for this account
std::string RemoveBuiltIn(const BuiltIn& b);            // empty when it worked, otherwise the reason
std::vector<const BuiltIn*> RemovedApps();              // removed with Nightsweep, so they can be offered back
bool GetBack(const BuiltIn& b);                         // opens its page in the Microsoft Store

std::string RemoveFamily(const std::wstring& family);   // removes for this account only. Used by RemoveBuiltIn.
std::string RemoveForGood(const std::wstring& family);  // also tries again if another program puts it straight back
bool HasFamily(const std::wstring& family);

bool HasEdge();
bool OtherBrowser();                         // something else to browse the web with
std::string RemoveEdge(std::stop_token st);  // needs administrator access. Empty when it worked.
bool EdgeRemoved();                          // Nightsweep removed it and it hasn't come back
bool HasOneDrive();

/* Ordinary programs, removed with their own uninstallers */
enum class Bloat { No, Antivirus, Extra };
Bloat IsBloat(const Program& p);  // other companies' antivirus, and programs PCs often come with
bool SplitCommand(const std::wstring& command, std::wstring& exe, std::wstring& args);
bool StillThere(const Program& p);
std::string RunUninstaller(const Program& p, std::stop_token st);  // empty if it ran. Waits for it to close.
enum class Guard { On, Off, Unknown };
Guard AntivirusOn();  // whether any antivirus is protecting this PC, as Windows Security sees it
