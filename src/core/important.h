#pragma once
#include "util.h"

/**
 * Says in plain words why a file matters, or returns nothing if it looks like an ordinary file.
 * With look off it only reads the path, which is quick enough for lists.
 */
std::optional<std::string> WhyImportant(const std::wstring& path, bool look = true);
bool InOneDrive(const std::wstring& path);
