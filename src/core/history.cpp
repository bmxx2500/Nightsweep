#include "history.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
constexpr size_t kPaths = 300, kEntries = 1000;

static std::string Line(std::string s) {
    for (auto& c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

static std::string Pack(const LogEntry& e) {
    std::ostringstream o;
    o << "E\t" << e.when << '\t' << Line(e.action) << '\t' << Line(e.what) << '\t' << e.bytes << '\t' << e.files << '\t'
      << e.skipped << '\t' << Line(e.note) << '\n';
    for (auto& p : e.paths) o << "F\t" << Line(p) << '\n';
    return o.str();
}

static uint64_t Num(const std::string& s) {
    return s.empty() || s.size() > 19 || s.find_first_not_of("0123456789") != s.npos ? 0 : std::stoull(s);
}

History::History(std::wstring f) : file(std::move(f)) {
    if (file.empty()) {
        auto l = Env(L"LOCALAPPDATA");
        if (l.empty()) return;
        file = l + L"\\Nightsweep\\history.log";
    }
    std::ifstream in(std::filesystem::path(file), std::ios::binary);
    std::string s;
    while (std::getline(in, s)) {
        std::vector<std::string> v;
        std::stringstream t(s);
        std::string x;
        while (std::getline(t, x, '\t')) v.push_back(x);
        if (v.size() >= 7 && v[0] == "E" && Num(v[1]))
            entries.push_back({Num(v[1]), v[2], v[3], Num(v[4]), Num(v[5]), Num(v[6]), v.size() > 7 ? v[7] : "", {}});
        else if (v.size() == 2 && v[0] == "F" && !entries.empty() && entries.back().paths.size() < kPaths)
            entries.back().paths.push_back(v[1]);  // damaged lines are skipped
    }
    in.close();
    bool tooMany = entries.size() > kEntries;
    if (tooMany) entries.erase(entries.begin(), entries.end() - kEntries);
    if (tooMany) {
        std::ofstream out(std::filesystem::path(file), std::ios::binary | std::ios::trunc);
        for (auto& e : entries) out << Pack(e);
    }
    std::reverse(entries.begin(), entries.end());
}

bool History::Add(LogEntry e) {
    if (!e.when) e.when = NowTicks();
    if (e.paths.size() > kPaths) e.paths.resize(kPaths);
    std::error_code c;
    std::filesystem::create_directories(std::filesystem::path(file).parent_path(), c);
    std::ofstream out(std::filesystem::path(file), std::ios::binary | std::ios::app);
    out << Pack(e);
    out.flush();
    bool ok = out.good();
    entries.insert(entries.begin(), std::move(e));
    return ok;
}

bool History::Clear() {
    entries.clear();
    return DeleteFileW(file.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND ||
           GetLastError() == ERROR_PATH_NOT_FOUND;
}
