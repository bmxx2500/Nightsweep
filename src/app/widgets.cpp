#include "widgets.h"
#include <imgui_internal.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace ui {
ImFont *body, *bold, *head, *icon;
float S = 1;
bool animating = false;

static ImFont* Load(std::initializer_list<const char*> names, float size) {
    char win[MAX_PATH]{};
    GetWindowsDirectoryA(win, MAX_PATH);
    for (auto n : names) {
        std::string p = std::string(win) + "\\Fonts\\" + n;
        if (GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES)
            if (auto* f = ImGui::GetIO().Fonts->AddFontFromFileTTF(p.c_str(), size)) return f;
    }
    return ImGui::GetIO().Fonts->AddFontDefault();
}

void LoadFonts() {
    body = Load({"segoeui.ttf"}, 17);
    bold = Load({"seguisb.ttf", "segoeuib.ttf"}, 17);
    head = Load({"bahnschrift.ttf", "seguisb.ttf"}, 30);
    icon = Load({"SegoeIcons.ttf", "segmdl2.ttf"}, 16);
}

void Theme() {
    auto& s = ImGui::GetStyle();
    s = ImGuiStyle();
    s.FontSizeBase = 17;
    s.FontScaleDpi = S;
    s.WindowPadding = {0, 0};
    s.FramePadding = {12, 8};
    s.ItemSpacing = {12, 10};
    s.CellPadding = {10, 9};
    s.ScrollbarSize = 10;
    s.WindowRounding = 0;
    s.ChildRounding = 12;
    s.FrameRounding = 7;
    s.PopupRounding = 12;
    s.ScrollbarRounding = 5;
    s.GrabRounding = 5;
    s.WindowBorderSize = 0;
    s.PopupBorderSize = 1;
    auto c = [&](ImGuiCol i, ImU32 v) { s.Colors[i] = ImGui::ColorConvertU32ToFloat4(v); };
    c(ImGuiCol_Text, kText);
    c(ImGuiCol_TextDisabled, kMuted);
    c(ImGuiCol_WindowBg, kBg);
    c(ImGuiCol_ChildBg, 0);
    c(ImGuiCol_PopupBg, kPanel);
    c(ImGuiCol_Border, kLine);
    c(ImGuiCol_FrameBg, Hex(0x0F0C17));
    c(ImGuiCol_FrameBgHovered, kUp);
    c(ImGuiCol_FrameBgActive, kUp);
    c(ImGuiCol_Button, kUp);
    c(ImGuiCol_ButtonHovered, kLine);
    c(ImGuiCol_ButtonActive, kLine);
    c(ImGuiCol_Header, kUp);
    c(ImGuiCol_HeaderHovered, kUp);
    c(ImGuiCol_HeaderActive, kLine);
    c(ImGuiCol_ScrollbarBg, 0);
    c(ImGuiCol_ScrollbarGrab, kLine);
    c(ImGuiCol_ScrollbarGrabHovered, Hex(0x75698F));
    c(ImGuiCol_ScrollbarGrabActive, kLilac);
    c(ImGuiCol_NavCursor, kLilac);
    c(ImGuiCol_ModalWindowDimBg, Hex(0x050309, 190));
    c(ImGuiCol_TableBorderLight, kLine);
    c(ImGuiCol_TableBorderStrong, kLine);
    c(ImGuiCol_Separator, kLine);
    s.ScaleAllSizes(S);
}

float Ease(ImGuiID id, float target, float speed) {
    static std::unordered_map<ImGuiID, float> v;
    auto [i, fresh] = v.try_emplace(id, target);
    if (fresh) return target;
    i->second += (target - i->second) * (1 - std::exp(-speed * std::min(ImGui::GetIO().DeltaTime, .05f)));
    if (std::abs(target - i->second) < .002f)
        i->second = target;
    else
        animating = true;
    return i->second;
}

ImU32 Mix(ImU32 a, ImU32 b, float t) {
    auto x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(
        {x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t});
}

void Text(const char* s, ImU32 col, ImFont* f, float size) {
    ImGui::PushFont(f, size);
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::TextUnformatted(s);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void Wrapped(const char* s, ImU32 col) {
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(s);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

void Icon(const char* g, ImU32 col, float size) { Text(g, col, icon, size); }

std::string Fit(const std::string& s, float w) {
    if (ImGui::CalcTextSize(s.c_str()).x <= w) return s;
    auto cont = [](char c) { return (c & 0xC0) == 0x80; };
    for (size_t keep = s.size() * 9 / 10; keep > 8; keep = keep * 9 / 10) {
        size_t a = keep * 4 / 10, b = s.size() - (keep - a);
        while (a && cont(s[a])) a--;
        while (b < s.size() && cont(s[b])) b++;
        auto t = s.substr(0, a) + "…" + s.substr(b);
        if (ImGui::CalcTextSize(t.c_str()).x <= w) return t;
    }
    return s.substr(0, 1) + "…";
}

void Right(float w) {
    ImGui::SetCursorPosX(
        std::max(ImGui::GetCursorPosX(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - w));
}

static bool Btn(const char* label, float width, const char* glyph, ImU32 bg, ImU32 hi, ImU32 line) {
    ImGui::PushFont(bold, 16);
    auto ts = ImGui::CalcTextSize(label, nullptr, true);
    ImGui::PopFont();
    float gw = glyph ? 26 * S : 0;
    ImVec2 sz(width > 0 ? width : ts.x + gw + 36 * S, 38 * S), p = ImGui::GetCursorScreenPos();
    bool hit = ImGui::InvisibleButton(label, sz, ImGuiButtonFlags_EnableNav);
    bool dis = ImGui::GetItemFlags() & ImGuiItemFlags_Disabled;
    float t = Ease(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 18);
    auto* d = ImGui::GetWindowDrawList();
    if (ImGui::IsItemActive()) {
        p.y += S;
    }
    ImU32 fg = dis ? kMuted : kText;
    d->AddRectFilled(p, {p.x + sz.x, p.y + sz.y}, dis ? kUp : Mix(bg, hi, t), 8 * S);
    if (line && !dis) d->AddRect(p, {p.x + sz.x, p.y + sz.y}, line, 8 * S);
    float x = p.x + (sz.x - ts.x - gw) / 2;
    if (glyph) d->AddText(icon, 16 * S, {x, p.y + sz.y / 2 - 8 * S}, fg, glyph);
    d->AddText(bold, 16 * S, {x + gw, p.y + (sz.y - ts.y) / 2}, fg, label, ImGui::FindRenderedTextEnd(label));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return hit;
}

bool Button(const char* l, bool primary, float w, const char* g) {
    return primary ? Btn(l, w, g, kViolet, kVioletHi, 0) : Btn(l, w, g, kPanel, kUp, Hex(0x5C5073));
}

bool Danger(const char* l) { return Btn(l, 0, nullptr, Hex(0xB3263A), Hex(0xCB3048), 0); }

bool Link(const char* label) {
    auto p = ImGui::GetCursorScreenPos();
    auto ts = ImGui::CalcTextSize(label, nullptr, true);
    bool hit = ImGui::InvisibleButton(label, ts, ImGuiButtonFlags_EnableNav);
    bool h = ImGui::IsItemHovered();
    auto* d = ImGui::GetWindowDrawList();
    d->AddText(p, h ? kText : kLilac, label, ImGui::FindRenderedTextEnd(label));
    d->AddLine({p.x, p.y + ts.y}, {p.x + ts.x, p.y + ts.y}, h ? kText : Hex(0xBFA3FF, 110));
    if (h) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return hit;
}

bool Toggle(const char* id, bool on) {
    ImVec2 p = ImGui::GetCursorScreenPos(), sz(46 * S, 26 * S);
    bool hit = ImGui::InvisibleButton(id, sz, ImGuiButtonFlags_EnableNav);
    bool dis = ImGui::GetItemFlags() & ImGuiItemFlags_Disabled;
    float t = Ease(ImGui::GetItemID(), on ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + sz.x, p.y + sz.y}, Mix(Hex(0x3A3150), dis ? Hex(0x553A8F) : kViolet, t), sz.y / 2);
    d->AddCircleFilled({p.x + 13 * S + t * 20 * S, p.y + 13 * S}, 9 * S, dis ? kMuted : IM_COL32_WHITE, 24);
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return hit;
}

bool Check(const char* id, bool* v) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float z = 22 * S;
    bool hit = ImGui::InvisibleButton(id, {z, z}, ImGuiButtonFlags_EnableNav);
    bool dis = ImGui::GetItemFlags() & ImGuiItemFlags_Disabled;
    if (hit) *v = !*v;
    float t = Ease(ImGui::GetItemID(), *v ? 1.f : 0.f, 20);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + z, p.y + z}, Mix(Hex(0x0F0C17), dis ? Hex(0x553A8F) : kViolet, t), 5 * S);
    if (t < .95f) d->AddRect(p, {p.x + z, p.y + z}, ImGui::IsItemHovered() ? kLilac : Hex(0x75698F), 5 * S);
    if (t > .05f) {
        ImVec2 c(p.x + z / 2, p.y + z / 2);
        float k = S * t;
        ImVec2 q[] = {{c.x - 5 * k, c.y}, {c.x - 1.5f * k, c.y + 3.6f * k}, {c.x + 5 * k, c.y - 4 * k}};
        d->AddLine(q[0], q[1], IM_COL32_WHITE, 2.2f * S);
        d->AddLine(q[1], q[2], IM_COL32_WHITE, 2.2f * S);
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return hit;
}

bool NavItem(const char* g, const char* label, bool active, const char* badge) {
    ImVec2 p = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x, 44 * S);
    bool hit = ImGui::InvisibleButton(label, sz, ImGuiButtonFlags_EnableNav);
    float h = Ease(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 18),
          a = Ease(ImGui::GetItemID() + 1, active ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + sz.x, p.y + sz.y}, Mix(Mix(kSide, kUp, h), Hex(0x2C1A58), a), 9 * S);
    ImU32 fg = Mix(Mix(kMuted, kText, h), kText, a);
    d->AddText(icon, 18 * S, {p.x + 14 * S, p.y + 13 * S}, Mix(fg, kLilac, a), g);
    d->AddText(active ? bold : body, 17 * S, {p.x + 46 * S, p.y + (sz.y - 17 * S * 1.33f) / 2}, fg, label);
    if (badge) {
        float w = body->CalcTextSizeA(14 * S, FLT_MAX, 0, badge).x;
        d->AddText(body, 14 * S, {p.x + sz.x - w - 12 * S, p.y + (sz.y - 14 * S * 1.33f) / 2}, active ? kLilac : kMuted,
                   badge);
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return hit;
}

bool Tabs(const char* const* names, int n, int* cur) {
    auto* d = ImGui::GetWindowDrawList();
    int was = *cur;
    for (int i = 0; i < n; i++) {
        if (i) ImGui::SameLine(0, 26 * S);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushFont(bold, 17);
        auto ts = ImGui::CalcTextSize(names[i]);
        ImGui::PopFont();
        if (ImGui::InvisibleButton(names[i], {ts.x, 34 * S}, ImGuiButtonFlags_EnableNav)) *cur = i;
        float a = Ease(ImGui::GetItemID(), *cur == i ? 1.f : 0.f);
        d->AddText(bold, 17 * S, p, Mix(ImGui::IsItemHovered() ? kText : kMuted, kText, a), names[i]);
        if (a > .01f)
            d->AddRectFilled({p.x + ts.x * (1 - a) / 2, p.y + 31 * S}, {p.x + ts.x * (1 + a) / 2, p.y + 34 * S},
                             kViolet, 2 * S);
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    return was != *cur;
}

void Tag(const char* t, ImU32 col) {
    float f = 14 * S;
    auto ts = bold->CalcTextSizeA(f, FLT_MAX, 0, t);
    ImVec2 p = ImGui::GetCursorScreenPos(), sz(ts.x + 16 * S, 24 * S);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + sz.x, p.y + sz.y}, (col & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 38), 6 * S);
    d->AddText(bold, f, {p.x + 8 * S, p.y + (sz.y - ts.y) / 2}, col, t);
    ImGui::Dummy(sz);
}

void Bar(float part, ImU32 col, float height) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = height * S;
    ImGui::Dummy({w, h});
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + w, p.y + h}, kLine, h / 2);
    part = std::clamp(part, 0.f, 1.f);
    if (part > 0) d->AddRectFilled(p, {p.x + std::max(h, w * part), p.y + h}, col, h / 2);
}

void Segments(const std::vector<std::pair<double, ImU32>>& v, float height) {
    double sum = 0;
    for (auto& x : v) sum += x.first;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = height * S, x = p.x;
    ImGui::Dummy({w, h});
    auto* d = ImGui::GetWindowDrawList();
    if (sum <= 0) {
        d->AddRectFilled(p, {p.x + w, p.y + h}, kLine, 4 * S);
        return;
    }
    for (auto& [n, c] : v) {
        float k = float(n / sum) * w;
        if (k > 2 * S) d->AddRectFilled({x, p.y}, {x + k - 2 * S, p.y + h}, c, 3 * S);
        x += k;
    }
}

void Ring(const char* id, float r, float part, bool spin, const char* big, const char* small) {
    r *= S;
    ImVec2 p = ImGui::GetCursorScreenPos(), c(p.x + r, p.y + r);
    ImGui::Dummy({r * 2, r * 2});
    auto* d = ImGui::GetWindowDrawList();
    float w = 13 * S, a0 = -IM_PI / 2;
    d->PathArcTo(c, r - w, 0, IM_PI * 2, 96);
    d->PathStroke(kLine, ImDrawFlags_Closed, w);
    if (spin) {
        animating = true;
        float t = (float)ImGui::GetTime() * 3.2f, len = 1.5f + .7f * std::sin(t * .7f);
        d->PathArcTo(c, r - w, t, t + len, 48);
        d->PathStroke(kViolet, 0, w);
    } else if (float v = Ease(ImGui::GetID(id), part, 5); v > .004f) {
        d->PathArcTo(c, r - w, a0, a0 + v * IM_PI * 2, 96);
        d->PathStroke(kViolet, 0, w);
    }
    float bs = 34 * S;
    auto b = head->CalcTextSizeA(bs, FLT_MAX, 0, big), s = body->CalcTextSizeA(15 * S, FLT_MAX, 0, small);
    float top = c.y - (b.y + s.y) / 2;
    d->AddText(head, bs, {c.x - b.x / 2, top}, kText, big);
    d->AddText(body, 15 * S, {c.x - s.x / 2, top + b.y}, kMuted, small);
}

void Graph(const float* v, int n, int first, ImVec2 sz, ImU32 col) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(sz);
    auto* d = ImGui::GetWindowDrawList();
    ImU32 fill = (col & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 40);
    auto at = [&](int i) {
        return ImVec2(p.x + sz.x * i / (n - 1),
                      p.y + sz.y - 2 * S - (sz.y - 4 * S) * std::clamp(v[(first + i) % n], 0.f, 1.f));
    };
    for (int i = 0; i + 1 < n; i++) {
        auto a = at(i), b = at(i + 1);
        d->AddQuadFilled(a, b, {b.x, p.y + sz.y}, {a.x, p.y + sz.y}, fill);
        d->AddLine(a, b, col, 1.8f * S);
    }
}

bool BeginCard(const char* id, float w, float h) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kPanel);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20 * S, 18 * S));
    bool r = ImGui::BeginChild(
        id, {w, h},
        ImGuiChildFlags_Borders | (h == 0 ? ImGuiChildFlags_AutoResizeY : 0) | ImGuiChildFlags_AlwaysUseWindowPadding,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    return r;
}

void EndCard() { ImGui::EndChild(); }
}  // namespace ui
