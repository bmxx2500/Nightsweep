// Upgrades: which parts fit, how fast games are likely to run, and where to buy.
//
// Where the numbers come from (read in December 2026):
//   Processors      TechSpot, 28 CPUs across 14 games     https://www.techspot.com/bestof/cpu-value-24-25/
//                   Tom's Hardware CPU hierarchy           https://www.tomshardware.com/reviews/cpu-hierarchy,4312.html
//                   Older ones use its legacy table times 1.31, which lines both sets up at the Ryzen 5 5600X.
//   Graphics cards  Tom's Hardware GPU hierarchy           https://www.tomshardware.com/reviews/gpu-hierarchy,4388.html
//                   Older ones use its 2022-2024 table times 0.85, which lines both sets up at the RTX 3060.
//   Games           TechSpot's RTX 5060 review and its CPU scaling tests (techspot.com/review/2992 and /3021)
// A few models that weren't tested sit between their closest relatives. Laptop scores are rougher still.
#include "parts.h"
#include "sysinfo.h"
#include <dxgi.h>
#include <algorithm>
#include <cmath>

const std::vector<Cpu> kCpus = {
    // 6th and 7th generation Intel
    {"i5-6500", "LGA1151 (6th and 7th gen)", 68},
    {"i5-6600K", "LGA1151 (6th and 7th gen)", 71},
    {"i7-6700", "LGA1151 (6th and 7th gen)", 71},
    {"i7-6700K", "LGA1151 (6th and 7th gen)", 73},
    {"i5-7400", "LGA1151 (6th and 7th gen)", 69},
    {"i5-7500", "LGA1151 (6th and 7th gen)", 71},
    {"i5-7600K", "LGA1151 (6th and 7th gen)", 74},
    {"i7-7700", "LGA1151 (6th and 7th gen)", 75},
    {"i7-7700K", "LGA1151 (6th and 7th gen)", 76},
    // 8th and 9th generation Intel
    {"i3-8100", "LGA1151 (8th and 9th gen)", 63},
    {"i3-9100F", "LGA1151 (8th and 9th gen)", 68},
    {"i3-8350K", "LGA1151 (8th and 9th gen)", 71},
    {"i5-8400", "LGA1151 (8th and 9th gen)", 84},
    {"i5-8500", "LGA1151 (8th and 9th gen)", 85},
    {"i5-9400F", "LGA1151 (8th and 9th gen)", 85},
    {"i5-9500", "LGA1151 (8th and 9th gen)", 86},
    {"i5-8600K", "LGA1151 (8th and 9th gen)", 86},
    {"i5-9600K", "LGA1151 (8th and 9th gen)", 88},
    {"i7-8700", "LGA1151 (8th and 9th gen)", 86},
    {"i7-8700K", "LGA1151 (8th and 9th gen)", 90},
    {"i7-9700", "LGA1151 (8th and 9th gen)", 94},
    {"i7-9700K", "LGA1151 (8th and 9th gen)", 96},
    {"i9-9900K", "LGA1151 (8th and 9th gen)", 96},
    // 10th and 11th generation Intel
    {"i3-10100F", "LGA1200", 81},
    {"i5-10400F", "LGA1200", 92},
    {"i5-10600K", "LGA1200", 99},
    {"i7-10700F", "LGA1200", 100},
    {"i7-10700K", "LGA1200", 106},
    {"i9-10850K", "LGA1200", 111},
    {"i9-10900K", "LGA1200", 111},
    {"i5-11400F", "LGA1200", 106},
    {"i5-11600K", "LGA1200", 110},
    {"i7-11700K", "LGA1200", 113},
    {"i9-11900K", "LGA1200", 121},
    // 12th to 14th generation Intel
    {"i3-12100F", "LGA1700", 95},
    {"i3-13100F", "LGA1700", 95},
    {"i3-14100F", "LGA1700", 96},
    {"i5-12400F", "LGA1700", 123},
    {"i5-13400F", "LGA1700", 124},
    {"i5-14400F", "LGA1700", 125},
    {"i5-12600K", "LGA1700", 129},
    {"i7-12700K", "LGA1700", 139},
    {"i9-12900K", "LGA1700", 145},
    {"i5-13600K", "LGA1700", 149},
    {"i5-14600K", "LGA1700", 150},
    {"i7-13700K", "LGA1700", 158},
    {"i7-14700K", "LGA1700", 159},
    {"i9-13900K", "LGA1700", 161},
    {"i9-14900K", "LGA1700", 162},
    // Intel Core Ultra
    {"Ultra 5 225F", "LGA1851", 131},
    {"Ultra 5 245K", "LGA1851", 141},
    {"Ultra 7 265K", "LGA1851", 150},
    {"Ultra 9 285K", "LGA1851", 156},
    {"Ultra 5 250K Plus", "LGA1851", 156},
    {"Ultra 7 270K Plus", "LGA1851", 165},
    // AMD Ryzen 1000 to 5000
    {"Ryzen 3 3200G", "AM4", 60},
    {"Ryzen 5 3400G", "AM4", 64},
    {"Ryzen 5 1600", "AM4", 65},
    {"Ryzen 5 1600X", "AM4", 65},
    {"Ryzen 7 1700", "AM4", 68},
    {"Ryzen 7 1700X", "AM4", 69},
    {"Ryzen 7 1800X", "AM4", 71},
    {"Ryzen 5 2600", "AM4", 74},
    {"Ryzen 5 2600X", "AM4", 75},
    {"Ryzen 7 2700", "AM4", 76},
    {"Ryzen 7 2700X", "AM4", 78},
    {"Ryzen 3 3100", "AM4", 76},
    {"Ryzen 3 3300X", "AM4", 88},
    {"Ryzen 5 3500X", "AM4", 83},
    {"Ryzen 5 3600", "AM4", 90},
    {"Ryzen 5 3600X", "AM4", 90},
    {"Ryzen 7 3700X", "AM4", 94},
    {"Ryzen 7 3800X", "AM4", 94},
    {"Ryzen 9 3900X", "AM4", 94},
    {"Ryzen 9 3950X", "AM4", 95},
    {"Ryzen 5 5600G", "AM4", 94},
    {"Ryzen 7 5700G", "AM4", 100},
    {"Ryzen 5 5500", "AM4", 100},
    {"Ryzen 5 5600", "AM4", 114},
    {"Ryzen 5 5600X", "AM4", 116},
    {"Ryzen 7 5700X", "AM4", 119},
    {"Ryzen 7 5800X", "AM4", 121},
    {"Ryzen 9 5900X", "AM4", 123},
    {"Ryzen 9 5950X", "AM4", 123},
    {"Ryzen 7 5700X3D", "AM4", 141},
    {"Ryzen 7 5800X3D", "AM4", 148},
    // AMD Ryzen 7000 to 9000
    {"Ryzen 5 7500F", "AM5", 145},
    {"Ryzen 5 7600", "AM5", 145},
    {"Ryzen 5 7600X", "AM5", 149},
    {"Ryzen 7 7700", "AM5", 153},
    {"Ryzen 7 7700X", "AM5", 156},
    {"Ryzen 9 7900X", "AM5", 150},
    {"Ryzen 9 7950X", "AM5", 154},
    {"Ryzen 5 9600X", "AM5", 151},
    {"Ryzen 7 9700X", "AM5", 158},
    {"Ryzen 9 9900X", "AM5", 151},
    {"Ryzen 9 9950X", "AM5", 159},
    {"Ryzen 5 7600X3D", "AM5", 173},
    {"Ryzen 7 7700X3D", "AM5", 177},
    {"Ryzen 7 7800X3D", "AM5", 184},
    {"Ryzen 9 7900X3D", "AM5", 168},
    {"Ryzen 9 7950X3D", "AM5", 177},
    {"Ryzen 9 9900X3D", "AM5", 187},
    {"Ryzen 9 9950X3D", "AM5", 203},
    {"Ryzen 7 9800X3D", "AM5", 206},
    {"Ryzen 7 9850X3D", "AM5", 212}};

const std::vector<Gpu> kGpus = {
    // Current models: score at 1080p, at 1440p, power supply, lowest sensible price
    {"RTX 5050", 69.3f, 45.2f, 550, 120},
    {"RTX 5060", 88.5f, 59.8f, 550, 170},
    {"RTX 5060 Ti 8GB", 100.4f, 68.6f, 600, 200},
    {"RTX 5060 Ti 16GB", 105.2f, 73.4f, 600, 250},
    {"RTX 5070", 132.6f, 96.4f, 650, 320},
    {"RTX 5070 Ti", 155.4f, 116.8f, 750, 450},
    {"RTX 5080", 166.9f, 128.3f, 850, 650},
    {"RTX 5090", 203.8f, 167.3f, 1000, 1300},
    {"RX 9060 XT 8GB", 93.2f, 62.5f, 550, 170},
    {"RX 9060 XT 16GB", 98.3f, 67.3f, 550, 200},
    {"RX 9070 GRE", 120.6f, 86.6f, 650, 300},
    {"RX 9070", 140.9f, 104.0f, 650, 320},
    {"RX 9070 XT", 156.6f, 116.5f, 750, 350},
    {"Arc B570", 63.5f, 44.3f, 600, 110},
    {"Arc B580", 71.5f, 50.7f, 600, 130},
    // Earlier models, only used to recognise what you have
    {"RTX 4090", 183.6f, 143.4f},
    {"RTX 4080 SUPER", 158.9f, 118.6f},
    {"RTX 4080", 157.3f, 117.5f},
    {"RTX 4070 Ti SUPER", 141.2f, 104.0f},
    {"RTX 4070 Ti", 135.1f, 97.9f},
    {"RTX 4070 SUPER", 126.7f, 91.2f},
    {"RTX 4070", 111.5f, 77.8f},
    {"RTX 4060 Ti", 88.0f, 58.9f},
    {"RTX 4060", 71.5f, 47.6f},
    {"RTX 3090 Ti", 131.7f, 99.9f},
    {"RTX 3090", 122.9f, 91.5f},
    {"RTX 3080 Ti", 119.6f, 89.1f},
    {"RTX 3080", 111.6f, 82.0f},
    {"RTX 3070 Ti", 94.6f, 66.9f},
    {"RTX 3070", 87.2f, 58.2f},
    {"RTX 3060 Ti", 74.2f, 51.0f},
    {"RTX 3060", 61.5f, 41.9f},
    {"RTX 3050", 44.6f, 29.8f},
    {"RX 7900 XTX", 161.5f, 122.3f},
    {"RX 7900 XT", 145.4f, 108.0f},
    {"RX 7900 GRE", 121.0f, 88.0f},
    {"RX 7800 XT", 118.4f, 84.7f},
    {"RX 7700 XT", 102.9f, 72.7f},
    {"RX 7600 XT", 78.0f, 50.2f},
    {"RX 7600", 69.9f, 45.4f},
    {"RX 6950 XT", 123.3f, 89.5f},
    {"RX 6900 XT", 117.1f, 83.9f},
    {"RX 6800 XT", 111.8f, 79.6f},
    {"RX 6800", 98.0f, 70.0f},
    {"RX 6750 XT", 83.2f, 57.6f},
    {"RX 6700 XT", 79.2f, 54.3f},
    {"RX 6650 XT", 64.3f, 40.0f},
    {"RX 6600 XT", 62.7f, 40.7f},
    {"RX 6600", 51.9f, 33.0f},
    {"RX 6500 XT", 26.0f, 15.3f},
    {"RX 6400", 20.5f, 12.0f},
    {"RTX 2080 Ti", 81.9f, 64.3f},
    {"RTX 2080 SUPER", 73.1f, 56.2f},
    {"RTX 2080", 70.1f, 53.7f},
    {"RTX 2070 SUPER", 65.8f, 49.6f},
    {"RTX 2070", 59.3f, 44.0f},
    {"RTX 2060 SUPER", 55.7f, 41.1f},
    {"RTX 2060", 47.2f, 34.1f},
    {"GTX 1660 SUPER", 39.8f, 28.3f},
    {"GTX 1660 Ti", 39.6f, 28.3f},
    {"GTX 1660", 36.2f, 25.8f},
    {"GTX 1650 SUPER", 28.8f, 18.0f},
    {"GTX 1650", 23.0f, 15.0f},
    {"GTX 1080 Ti", 56.4f, 42.7f},
    {"GTX 1080", 45.1f, 33.5f},
    {"GTX 1070 Ti", 43.4f, 32.2f},
    {"GTX 1070", 38.0f, 28.1f},
    {"GTX 1060", 27.3f, 19.6f},
    {"GTX 1050 Ti", 16.8f, 11.0f},
    {"GTX 1050", 13.0f, 8.5f},
    {"GTX 980 Ti", 30.5f, 22.6f},
    {"GTX 980", 24.6f, 17.0f},
    {"GTX 970", 22.5f, 15.5f},
    {"RX 5700 XT", 62.3f, 45.1f},
    {"RX 5700", 54.8f, 39.7f},
    {"RX 5600 XT", 49.1f, 35.7f},
    {"RX 5500 XT", 33.7f, 24.0f},
    {"RX 590", 33.4f, 24.7f},
    {"RX 580", 30.0f, 22.1f},
    {"RX 570", 23.9f, 16.9f},
    {"RX 560", 12.5f, 8.0f},
    {"Arc A770", 65.4f, 50.8f},
    {"Arc A750", 60.2f, 45.6f},
    {"Arc A580", 55.3f, 41.5f},
    {"Arc A380", 24.1f, 16.6f}};

const std::vector<GameTest> kGameTests = {// Fitted across the whole chart, as Intel and AMD chips differ more here than elsewhere
    {"Counter-Strike 2", "medium", 125, 370, 206, 668, 61.5f, 340, 132.6f, 536},
                                          {"Rainbow Six Siege X", "ultra", 114, 307, 206, 524, 98.3f, 200, 140.9f, 301},
                                          {"Marvel Rivals", "medium", 114, 120, 206, 242, 98.3f, 118, 140.9f, 169},
                                          {"Cyberpunk 2077", "high", 119, 126, 206, 219, 61.5f, 69, 132.6f, 145},
                                          {"Hogwarts Legacy", "high", 119, 91, 206, 170, 61.5f, 66, 132.6f, 141},
                                          {"Kingdom Come 2", "medium", 114, 194, 206, 339, 98.3f, 137, 140.9f, 212},
                                          {"Space Marine 2", "ultra", 119, 84, 206, 138, 61.5f, 64, 132.6f, 121},
                                          {"Starfield", "ultra", 119, 81, 206, 140, 61.5f, 41, 132.6f, 86}};

/* Recognising parts */

static std::string Plain(std::string s) {
    for (auto* cut : {"(R)", "(TM)", "(r)", "(tm)"})
        for (size_t i; (i = s.find(cut)) != s.npos;) s.erase(i, strlen(cut));
    std::string o;
    for (char c : s) o += (char)toupper((unsigned char)c);
    return o;
}

static bool HasWord(const std::string& text, const std::string& word) {
    auto edge = [&](size_t i) { return i >= text.size() || !isalnum((unsigned char)text[i]); };
    for (size_t i = text.find(word); i != text.npos; i = text.find(word, i + 1))
        if ((!i || edge(i - 1)) && edge(i + word.size())) return true;
    return false;
}

const Cpu* FindCpu(const std::string& windowsName) {
    auto n = Plain(windowsName);
    auto best = [&](auto&& matches) {
        const Cpu* b = nullptr;
        for (auto& c : kCpus)
            if (matches(Plain(c.name)) && (!b || strlen(c.name) > strlen(b->name))) b = &c;
        return b;
    };
    if (auto* c = best([&](const std::string& k) { return HasWord(n, k); })) return c;
    // The same chip is often sold with or without graphics: i5-9400 and i5-9400F, i5-9600K and i5-9600KF.
    return best([&](std::string k) {
        if (k.back() == 'F' && !k.starts_with("RYZEN")) return HasWord(n, k.substr(0, k.size() - 1));
        return !k.starts_with("RYZEN") && HasWord(n, k + "F");
    });
}

static bool LaptopName(const std::string& n) {
    return n.find("LAPTOP") != n.npos || n.find("MAX-Q") != n.npos || n.find("MOBILE") != n.npos;
}

const Gpu* FindGpu(const std::string& windowsName, uint64_t memory) {
    auto n = Plain(windowsName);
    if (LaptopName(n)) return nullptr;
    const Gpu* b = nullptr;
    size_t len = 0;
    int off = 0;
    for (auto& g : kGpus) {
        auto k = Plain(g.name);
        int gb = 0;
        if (k.ends_with("GB")) {  // Windows leaves the size out of the name
            auto cut = k.rfind(' ');
            gb = atoi(k.c_str() + cut);
            k.resize(cut);
        }
        if (!HasWord(n, k)) continue;
        int d = gb && memory ? abs(gb - int((memory + (1ull << 29)) >> 30)) : 0;
        if (k.size() > len || (k.size() == len && d < off)) b = &g, len = k.size(), off = d;
    }
    return b;
}

Gpu LaptopGpu(const std::string& windowsName) {
    // Laptop chips share a name with desktop cards but are slower, by about this much
    static const std::pair<const char*, float> part[] = {
        {"RTX 3050", .76f}, {"RTX 3060", .9f},  {"RTX 3070", .8f},  {"RTX 3080", .75f}, {"RTX 4060", .9f},
        {"RTX 4070", .68f}, {"RTX 4080", .7f},  {"RTX 4090", .68f}, {"RTX 5050", .85f}, {"RTX 5060", .85f},
        {"RTX 5070", .65f}, {"RTX 5080", .75f}, {"RTX 5090", .68f}, {"GTX 1650", .9f},  {"GTX 1660", .85f},
        {"RTX 2060", .85f}, {"RTX 2070", .8f},  {"RTX 2080", .75f}};
    auto n = Plain(windowsName);
    if (HasWord(n, "RTX 4050")) return {"RTX 4050 Laptop", 54, 35};
    std::string clean = n;
    for (auto* cut : {"LAPTOP GPU", "LAPTOP", "MAX-Q", "MOBILE"})
        if (auto i = clean.find(cut); i != clean.npos) clean.erase(i, strlen(cut));
    if (auto* g = FindGpu(clean))
        for (auto& [k, f] : part)
            if (HasWord(Plain(g->name), k)) return {g->name, g->score * f, g->score1440 * f};
    return {"", 0, 0};
}

Cpu LaptopCpu(const std::string& windowsName) {
    auto n = Plain(windowsName);
    auto num = [&](size_t i) { return i < n.size() && isdigit((unsigned char)n[i]) ? atoi(n.c_str() + i) : 0; };
    int score = 0;
    for (auto* k : {"I5-", "I7-", "I9-"})
        if (auto i = n.find(k); i != n.npos) {
            int gen = num(i + 3), digits = gen >= 10000 ? gen / 1000 : gen / 1000 % 10;
            score = digits >= 13 ? 110 : digits == 12 ? 103 : digits == 11 ? 92 : digits >= 8 ? 80 : 0;
            auto end = n.find(' ', i);
            auto model = n.substr(i, end == n.npos ? n.npos : end - i);
            if (model.find('H') == model.npos) score = score * 4 / 5;  // low-power chips
            if (score && k[1] != '5') score += 8;
        }
    if (auto i = n.find("ULTRA "); i != n.npos) score = 112;
    if (auto i = n.find("RYZEN "); i != n.npos) {
        int m = num(i + 8);
        score = m >= 7000 ? 105 : m >= 6000 ? 95 : m >= 5000 ? 90 : m >= 4000 ? 82 : m >= 3000 ? 65 : 0;
    }
    return {"", "", score};
}

Rig ThisPc() {
    Rig r;
    auto trim = [](std::string s) {
        while (!s.empty() && s.back() == ' ') s.pop_back();
        while (!s.empty() && s.front() == ' ') s.erase(0, 1);
        return s;
    };
    r.cpuName = trim(
        U8(RegText(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString")
               .value_or(L"")));
    r.board = trim(
        U8(RegText(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"BaseBoardProduct").value_or(L"")));
    auto h = ReadHardware();
    r.laptop = h.laptop;
    r.sodimm = h.sodimm;
    r.ddr = h.memoryType;
    r.sticks = h.sticks;
    r.slots = h.slots;
    r.hardDrive = WindowsOnHardDrive();
    ULONGLONG kb = 0;
    if (GetPhysicallyInstalledSystemMemory(&kb)) r.memoryGb = int(kb >> 20);

    IDXGIFactory1* f = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) {
        IDXGIAdapter1* a = nullptr;
        for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) {
            DXGI_ADAPTER_DESC1 d;
            a->GetDesc1(&d);
            a->Release();
            if (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
            auto name = trim(U8(d.Description));
            bool lap = LaptopName(Plain(name));
            Gpu g{"", 0, 0};
            if (lap || r.laptop)
                g = LaptopGpu(name);
            else if (auto* x = FindGpu(name, d.DedicatedVideoMemory))
                g = *x;
            if (lap) r.laptop = true;
            if (r.gpuName.empty() || g.score > r.gpu.score) r.gpuName = name, r.gpu = g;
        }
        f->Release();
    }
    if (r.laptop)
        r.cpu = LaptopCpu(r.cpuName);
    else if (auto* c = FindCpu(r.cpuName))
        r.cpu = *c;
    return r;
}

/* How fast games run */

static float Curve(float x, float xa, float ya, float xb, float yb) {
    float p = std::log(yb / ya) / std::log(xb / xa);
    if (x < xa) p = std::max(p, .85f);  // well below the tested parts, speed falls almost in step
    return ya * std::pow(x / xa, p);
}

// A game runs at the speed of whichever part gives up first. When they're close, both hold it back a little.
float Fps(const GameTest& g, float cpuScore, const Gpu& gpu, bool at1440) {
    if (cpuScore <= 0 || gpu.score <= 0) return 0;
    float c = Curve(cpuScore, g.cpuA, g.fpsA, g.cpuB, g.fpsB);
    float v = Curve(gpu.score, g.gpuA, g.fpsC, g.gpuB, g.fpsD);
    if (at1440) v *= gpu.score1440 / gpu.score;
    return std::pow(std::pow(c, -8.f) + std::pow(v, -8.f), -1.f / 8);
}

float AverageGain(const Cpu& c, const Gpu& g, const Cpu& c2, const Gpu& g2, bool at1440) {
    float sum = 0;
    for (auto& t : kGameTests) {
        float a = Fps(t, (float)c.score, g, at1440), b = Fps(t, (float)c2.score, g2, at1440);
        if (a <= 0 || b <= 0) return 0;
        sum += std::log(b / a);
    }
    return std::exp(sum / kGameTests.size()) - 1;
}

/* What fits */

std::vector<const Cpu*> CpuUpgrades(const Cpu& now, const std::string& board) {
    std::vector<const Cpu*> o;
    if (!now.socket[0]) return o;
    auto b = Plain(board);
    // These boards have the same socket as 11th generation chips but can't run them
    bool no11 = b.find("H410") != b.npos || b.find("B460") != b.npos;
    for (auto& c : kCpus)
        if (!strcmp(c.socket, now.socket) && c.score > now.score * 1.04f && !(no11 && strstr(c.name, "-11")))
            o.push_back(&c);
    std::stable_sort(o.begin(), o.end(), [](auto* x, auto* y) { return x->score > y->score; });
    return o;
}

std::vector<const Gpu*> GpuUpgrades(const Gpu& now) {
    std::vector<const Gpu*> o;
    for (auto& g : kGpus)
        if (g.watts && g.score > now.score * 1.1f) o.push_back(&g);
    std::stable_sort(o.begin(), o.end(), [](auto* x, auto* y) { return x->score > y->score; });
    return o;
}

/* Where to buy. Only the part's name goes in the link, and only when it is clicked. */

int PriceFloor(const Cpu& c) { return c.score < 90 ? 30 : c.score < 126 ? 60 : c.score < 160 ? 100 : 180; }

std::vector<ShopLink> ShopLinks(PartKind k, const std::string& part, int floor) {
    std::string q;
    for (unsigned char c : part)
        if (isalnum(c) || c == '-' || c == '.')
            q += (char)c;
        else if (!q.empty() && q.back() != '+')
            q += '+';
    const char* section[] = {"164", "27386", "170083", "175669"};
    // New, buy it now, in the UK, lowest price with postage first
    return {{"eBay, cheapest new",
             std::string("https://www.ebay.co.uk/sch/") + section[(int)k] + "/i.html?_nkw=" + q +
                 "&LH_ItemCondition=1000&LH_BIN=1&LH_PrefLoc=1&_sop=15&_udlo=" + std::to_string(floor)},
            {"Scan", "https://www.scan.co.uk/search?q=" + q},
            {"Ebuyer", "https://www.ebuyer.com/search?q=" + q}};
}
