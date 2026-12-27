#pragma once
#include <imgui.h>
#include <string>
#include <vector>

namespace ui {
constexpr ImU32 Hex(unsigned rgb, int a = 255) { return IM_COL32(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, a); }

constexpr ImU32 kBg = Hex(0x0B0910), kSide = Hex(0x100D18), kPanel = Hex(0x15121E), kUp = Hex(0x211B2E),
                kLine = Hex(0x2E273C), kText = Hex(0xF4F1FB), kMuted = Hex(0xA9A0BD), kViolet = Hex(0x8A4DFF),
                kVioletHi = Hex(0x9C68FF), kLilac = Hex(0xBFA3FF), kGreen = Hex(0x5FD9A4), kAmber = Hex(0xF2BD55),
                kRed = Hex(0xFF8585);
extern ImFont *body, *bold, *head, *icon;
extern float S;         // screen scale
extern bool animating;  // set by any widget that is still moving

void LoadFonts();
void Theme();
float Ease(ImGuiID id, float target, float speed = 14);
ImU32 Mix(ImU32 a, ImU32 b, float t);

void Text(const char* s, ImU32 col = kText, ImFont* f = nullptr, float size = 0);
void Wrapped(const char* s, ImU32 col = kMuted);
void Icon(const char* glyph, ImU32 col, float size = 16);
std::string Fit(const std::string& s, float width);  // shortens in the middle, so file names keep their ending
bool Button(const char* label, bool primary = true, float width = 0, const char* glyph = nullptr);
bool Danger(const char* label);
bool Link(const char* label);
bool Toggle(const char* id, bool on);  // true when clicked
bool Check(const char* id, bool* v);
bool NavItem(const char* glyph, const char* label, bool active, const char* badge = nullptr);
bool Tabs(const char* const* names, int n, int* current);
void Tag(const char* text, ImU32 col);
void Bar(float part, ImU32 col, float height = 8);
void Segments(const std::vector<std::pair<double, ImU32>>& parts, float height = 14);
void Ring(const char* id, float radius, float part, bool spinning, const char* big, const char* under);
void Graph(const float* v, int n, int first, ImVec2 size, ImU32 col);
bool BeginCard(const char* id, float width = 0, float height = 0);
void EndCard();
void Right(float width);  // moves the cursor so something this wide ends at the right edge
}  // namespace ui
