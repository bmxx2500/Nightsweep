// What every page shares: icons, small helpers and the list of pages.
#pragma once
#include "app.h"
#include "widgets.h"

// Icons from the Windows icon font
inline const char* const iHome = "\xEE\xA0\x8F";
inline const char* const iClean = "\xEE\xAA\x99";
inline const char* const iDisk = "\xEE\xB6\xA2";
inline const char* const iUsb = "\xEE\xA2\x8E";
inline const char* const iGame = "\xEE\x9F\xBC";
inline const char* const iPower = "\xEE\x9F\xA8";
inline const char* const iBoost = "\xEE\xB1\x8A";
inline const char* const iShield = "\xEE\xA8\x98";
inline const char* const iFolder = "\xEE\xA2\xB7";
inline const char* const iInfo = "\xEE\xA5\xB7";
inline const char* const iCart = "\xEE\x9E\xBF";
inline const char* const iBin = "\xEE\x9D\x8D";
inline const char* const iMisc = "\xEE\x9E\x90";
inline const char* const iLog = "\xEE\xA0\x9C";

constexpr int kUnused = 90;  // a game counts as unused after this many days

std::string Ago(uint64_t ticks);                   // "3 days ago"
std::string Plural(uint64_t n, const char* word);  // "1 file", "2 files"
bool Unused(const Game& g);
uint64_t JunkSize(const App& a, bool withBin);  // everything ticked that can be cleared now

void Heading(const char* title, const char* text);
void AdminNote(App& a, const char* why);  // only shows when not running as administrator
void NeedScan(App& a, const char* what);
bool Table(const char* id, std::initializer_list<std::pair<const char*, int>> columns,
           float height = 0);  // width 0 fills the space

void TweakRows(App& a, std::vector<Tweak>& tweaks);  // a switch for each setting

// Pages, in the order of App::page
void Home(App& a);
void Clean(App& a);
void Storage(App& a);
void AskDelete(App& a, const std::vector<std::wstring>& files);  // warns about important files first
void GamesPage(App& a);
void Startup(App& a);
void Boost(App& a);
void SystemPage(App& a);
void Logs(App& a);
void Upgrades(App& a);
void Debloat(App& a);
void Misc(App& a);
void Usb(App& a);
void AskUninstall(App& a, const Program& p);  // asks, then opens the program's own uninstaller
void AskRemoveEdge(App& a);
void AskRemove(App& a);  // asks before removing the ticked built-in apps
