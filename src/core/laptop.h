#pragma once
#include "games.h"
#include "tweaks.h"

/** Laptop game mode: everything it changes is remembered and put back when it's switched off. */
bool GameModeOn();
bool GameModeStart(std::vector<Tweak>& tweaks);
bool GameModeStop(std::vector<Tweak>& tweaks);
void KeepAwake(bool on);  // lasts while Nightsweep is open. Call it from the interface thread.
bool OnBattery();

/* Which graphics chip a game uses: the same choice as Settings > System > Display > Graphics */
bool UseFastGraphics(const std::wstring& exe);                                       // remembers what it was set to
int FastGraphicsCount();                                                             // how many Nightsweep has set
std::vector<std::wstring> GameExes(const std::wstring& folder, std::stop_token st);  // the game, not its helpers
std::wstring WithField(const std::wstring& settings, const std::wstring& name, const std::wstring& value);
