#pragma once
#include "util.h"

struct Cpu {
    const char* name;    // as it appears in Windows, without the brand
    const char* socket;  // empty for laptops, where the processor is built in
    int score;           // average gaming FPS in TechSpot's tests, or scaled to match
};

struct Gpu {
    const char* name;
    float score, score1440;  // average FPS at 1080p and 1440p in Tom's Hardware's tests, or scaled to match
    int watts = 0;           // suggested power supply. 0 means it is no longer a current model.
    int floor = 0;           // listings below this price are usually only a box or a cooler
};

extern const std::vector<Cpu> kCpus;
extern const std::vector<Gpu> kGpus;

struct GameTest {
    const char *name, *settings;
    // Two measured results on each side: what a processor can manage, and what a graphics card can manage.
    float cpuA, fpsA, cpuB, fpsB;
    float gpuA, fpsC, gpuB, fpsD;
};

extern const std::vector<GameTest> kGameTests;

struct Rig {
    std::string cpuName, gpuName, board, ddr;
    Cpu cpu{"", "", 0};  // score 0 if it isn't one we know
    Gpu gpu{"", 0, 0};
    bool laptop = false, sodimm = false, hardDrive = false;
    int memoryGb = 0, sticks = 0, slots = 0;
};

Rig ThisPc();
const Cpu* FindCpu(const std::string& windowsName);
const Gpu* FindGpu(const std::string& windowsName, uint64_t memory = 0);
Cpu LaptopCpu(const std::string& windowsName);
Gpu LaptopGpu(const std::string& windowsName);

float Fps(const GameTest& g, float cpuScore, const Gpu& gpu, bool at1440);
float AverageGain(const Cpu& c, const Gpu& g, const Cpu& c2, const Gpu& g2, bool at1440);  // 0.25 is 25% faster
std::vector<const Cpu*> CpuUpgrades(const Cpu& now, const std::string& board);             // fastest first
std::vector<const Gpu*> GpuUpgrades(const Gpu& now);

enum class PartKind { Processor, Graphics, Memory, Drive };

struct ShopLink {
    const char* shop;
    std::string url;
};

std::vector<ShopLink> ShopLinks(PartKind k, const std::string& part, int floor);
int PriceFloor(const Cpu& c);
