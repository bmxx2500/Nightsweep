#pragma once
#include "util.h"

struct Game {
    std::string name, store;
    std::wstring folder, uninstall;
    uint64_t size = 0, lastPlayed = 0;
};  // lastPlayed 0: the store doesn't say

struct Program {
    std::string name, maker;
    uint64_t size = 0;
    int days = -1;
    std::wstring uninstall;  // the program's own uninstaller
    HKEY root = nullptr;     // where it is registered, to check whether it has gone
    std::wstring key;
    REGSAM view = 0;
};

std::string Quoted(const std::string& text, const std::string& key,
                   size_t from = 0);                                  // value after "key" in Steam or JSON files
std::vector<std::wstring> SteamLibraries(const std::wstring& steam);  // every folder Steam installs games in
std::vector<Game> SteamGames(const std::wstring& steam);
std::vector<Game> EpicGames(const std::wstring& manifests);
std::vector<Game> Games(std::stop_token st);
std::vector<Program> Programs();
