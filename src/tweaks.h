#pragma once
#include "util.h"
struct Tweak {
    std::string id, name, about;
    bool recommended = false, needsAdmin = false;
    std::function<bool()> get;
    std::function<bool(bool)> set;
    bool on = false;
};
std::vector<Tweak> Tweaks();
bool Apply(Tweak& t, bool on);        // remembers how it was before the first change
int  Changed(const std::vector<Tweak>& t);
bool PutBack(std::vector<Tweak>& t);  // returns every changed setting to how it was
uint64_t HibernateSize();
