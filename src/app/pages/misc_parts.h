// Pieces shared by the tabs of the Misc page.
#pragma once
#include "../pages.h"

// Name and explanation on the left, and room for a control on the right
void Row(const char* name, const char* about, float width, const std::function<void()>& control);
// A few choices side by side. True when a different one is picked.
bool Choice(const char* id, std::initializer_list<std::pair<const char*, int>> all, int* now, float wide = 76);
bool JustLooking();  // the developer build that takes pictures of the pages must never change anything real
void DiscordTab(App& a);
