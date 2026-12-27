#pragma once
#include "util.h"

struct StartupApp {
    std::string name, command;
    std::wstring value;
    HKEY root = nullptr;
    const wchar_t* approved = nullptr;
    bool on = true, needsAdmin = false;
};

std::vector<StartupApp> StartupApps();
bool SetStartup(StartupApp& a, bool on);  // the same switch Task Manager uses, so it can be undone there too
