#include "XrMenuBridge.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <vector>

#include <imgui.h>

#include "XrOverlay.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "MenuState.hpp"
#include "Pages.hpp"
#include "XRInput.hpp"

using namespace Hamburbur;

namespace {
    constexpr float kMenuHeight = 850.0f;
    constexpr float kKeyboardHeight = 330.0f;
    constexpr float kPi = 3.14159265f;

    enum class Typing { None, Search, Name };

    using Pages::Row;

    struct Look {
        ImVec4 main;
        ImVec4 second;
        ImVec4 accent;
        ImVec4 text;
    };

    Look look;
    std::string current = Pages::kMain;
    std::string aside;
    std::string asideFrom;
    int listPage = 0;
    double pageOpened = 0.0;
    double menuOpened = 0.0;
    bool wasVisible = false;
    std::string search;
    std::string nameDraft;
    Pages::Ask asking;
    Typing typing = Typing::None;
    ImGuiID pressedId = 0;
    double pressedAt = -10.0;
    std::string hoveredTip;

    ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
    }

    ImVec4 Alpha(ImVec4 colour, float alpha) {
        colour.w *= alpha;
        return colour;
    }

    float Luminance(const ImVec4& c) { return c.x * 0.299f + c.y * 0.587f + c.z * 0.114f; }

    ImVec4 Readable(const ImVec4& on) {
        return Luminance(on) > 0.55f ? ImVec4(0.05f, 0.05f, 0.05f, 1.0f) : ImVec4(0.97f, 0.96f, 1.0f, 1.0f);
    }

    void UpdateLook() {
        if (Options::customColours.On()) {
            look.main = {Options::mainRed.Float(), Options::mainGreen.Float(), Options::mainBlue.Float(), 1.0f};
            look.second = {Options::secondRed.Float(), Options::secondGreen.Float(), Options::secondBlue.Float(), 1.0f};
        } else {
            const auto& theme = Data::themes[Options::theme.Int()];
            look.main = {theme.main[0], theme.main[1], theme.main[2], 1.0f};
            look.second = {theme.secondary[0], theme.secondary[1], theme.secondary[2], 1.0f};
        }
        if (Options::rainbow.On()) {
            const float hue = static_cast<float>(std::fmod(Runtime::Now() * Options::rainbowSpeed.Float(), 1.0));
            ImGui::ColorConvertHSVtoRGB(hue, 0.75f, 0.9f, look.main.x, look.main.y, look.main.z);
        }
        const bool close = std::fabs(Luminance(look.main) - Luminance(look.second)) < 0.12f;
        look.accent = close ? Mix(look.main, Luminance(look.main) > 0.5f ? ImVec4(0, 0, 0, 1) : ImVec4(1, 1, 1, 1), 0.35f) : look.main;
        look.text = Readable(look.second);

        ImGuiStyle& style = ImGui::GetStyle();
        const float round = Options::rounding.Float();
        style.WindowRounding = round;
        style.ChildRounding = round;
        style.FrameRounding = round * 0.6f;
        style.PopupRounding = round * 0.6f;
        style.GrabRounding = round * 0.5f;
        style.TabRounding = round * 0.5f;
        style.ScrollbarRounding = round;
        style.WindowBorderSize = Options::border.Float();
        style.FontSizeBase = 28.0f;
        style.FontScaleMain = Options::fontScale.Float();

        ImVec4* c = style.Colors;
        c[ImGuiCol_Text] = look.text;
        c[ImGuiCol_TextDisabled] = Alpha(look.text, 0.6f);
        c[ImGuiCol_WindowBg] = Alpha(look.second, Options::opacity.Float());
        c[ImGuiCol_PopupBg] = Alpha(look.second, 0.98f);
        c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_Border] = Alpha(look.accent, 0.8f);
        c[ImGuiCol_Button] = Alpha(look.accent, 0.45f);
        c[ImGuiCol_ButtonHovered] = Alpha(look.accent, 0.7f);
        c[ImGuiCol_ButtonActive] = look.accent;
        c[ImGuiCol_FrameBg] = Alpha(look.accent, 0.35f);
        c[ImGuiCol_FrameBgHovered] = Alpha(look.accent, 0.55f);
        c[ImGuiCol_FrameBgActive] = Alpha(look.accent, 0.75f);
        c[ImGuiCol_Header] = Alpha(look.accent, 0.45f);
        c[ImGuiCol_HeaderHovered] = Alpha(look.accent, 0.65f);
        c[ImGuiCol_HeaderActive] = look.accent;
        c[ImGuiCol_Tab] = Alpha(look.accent, 0.3f);
        c[ImGuiCol_TabHovered] = Alpha(look.accent, 0.8f);
        c[ImGuiCol_TabSelected] = Alpha(look.accent, 0.7f);
        c[ImGuiCol_CheckMark] = ImVec4(0.32f, 1.0f, 0.48f, 1.0f);
        c[ImGuiCol_SliderGrab] = Mix(look.accent, ImVec4(1, 1, 1, 1), 0.35f);
        c[ImGuiCol_SliderGrabActive] = ImVec4(1, 1, 1, 1);
        c[ImGuiCol_Separator] = Alpha(look.accent, 0.6f);
        c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab] = Alpha(look.accent, 0.7f);
    }

    void Feedback(ImGuiID id) {
        pressedId = id;
        pressedAt = ImGui::GetTime();
        const float strength = Options::haptics.Float();
        if (strength <= 0.0f) return;
        const Controller hand = MenuState::rightHanded.load() ? Controller::CLeft : Controller::CRight;
        Runtime::Post([hand, strength] { XRInput::SendHapticImpulse(hand, strength, 0.05f); });
    }

    void Open(const std::string& category) {
        if (category == aside && Pages::Parent(category) == current) aside.clear();
        current = category;
        listPage = 0;
        pageOpened = ImGui::GetTime();
        Pages::Remember(category);
    }

    void AskName(const Pages::Ask& ask) {
        asking = ask;
        nameDraft = ask.text;
        typing = Typing::Name;
    }

    void OpenAside(const std::string& category) {
        aside = category;
        asideFrom = current;
        Open(category);
    }

    std::string Back() { return current == aside ? asideFrom : Pages::Parent(current); }

    void Prepare(std::vector<Row>& rows) {
        for (Row& row : rows) {
            if (row.aside) row.click = [target = row.target] { OpenAside(target); };
            else if (!row.target.empty()) row.click = [target = row.target] { Open(target); };
            else if (row.ask) row.click = [ask = *row.ask] { AskName(ask); };
        }
    }

    std::vector<Row> CurrentRows() {
        std::vector<Row> rows = search.empty() ? Pages::Rows(current) : Pages::Search(search);
        if (search.empty() && Back() != Pages::kMain) {
            Row back;
            back.label = "< " + Pages::Label(Back());
            back.target = Back();
            rows.insert(rows.begin(), std::move(back));
        }
        Prepare(rows);
        return rows;
    }

    std::string PageTitle() {
        if (!search.empty()) return "Search: " + search;
        return current == Pages::kMain ? "Home" : Pages::Label(current);
    }

    std::string Tab() { return Pages::Top(current); }

    std::string Title() {
        if (Options::themeNameTitle.On()) return Options::customColours.On() ? "Custom" : Options::theme.Text();
        return Config::MenuName();
    }

    std::size_t Utf8Cut(const std::string& text, std::size_t count) {
        count = std::min(count, text.size());
        while (count < text.size() && (static_cast<unsigned char>(text[count]) & 0xC0) == 0x80) ++count;
        return count;
    }

    void DrawTitle(ImDrawList* draw, ImVec2 centre, float size, float maxWidth) {
        const std::string title = Title();
        const float elapsed = static_cast<float>(ImGui::GetTime() - menuOpened);
        float alpha = 1.0f;
        float shown = 1.0f;
        std::string visible = title;
        switch (Options::titleAnimation.Int()) {
            case 1: {
                const float cycle = std::fmod(elapsed, 4.0f + title.size() * 0.18f);
                visible = title.substr(0, Utf8Cut(title, static_cast<std::size_t>(cycle / 0.09f)));
                if (std::fmod(elapsed, 0.8f) < 0.4f) visible += "|";
                break;
            }
            case 2: alpha = 0.35f + 0.65f * (0.5f + 0.5f * std::cos(elapsed * 2.0f)); break;
            case 3: shown = std::clamp(std::fmod(elapsed, 4.0f) / 0.8f, 0.0f, 1.0f); break;
            case 4: size *= 1.0f + 0.05f * std::sin(elapsed * 4.0f); break;
            default: break;
        }
        ImFont* font = ImGui::GetFont();
        const float natural = font->CalcTextSizeA(size, FLT_MAX, 0.0f, title.c_str()).x;
        if (natural > maxWidth) size *= maxWidth / natural;
        const ImVec2 full = font->CalcTextSizeA(size, FLT_MAX, 0.0f, title.c_str());
        const ImVec2 start(centre.x - full.x * 0.5f, centre.y - full.y * 0.5f);
        draw->PushClipRect(ImVec2(start.x - 20.0f, start.y - 10.0f), ImVec2(start.x + (full.x + 30.0f) * shown, start.y + full.y + 10.0f), true);
        draw->AddText(font, size, start, ImGui::GetColorU32(Alpha(look.text, alpha)), visible.c_str());
        draw->PopClipRect();
    }

    void DrawBackground(ImDrawList* draw, ImVec2 low, ImVec2 high) {
        const int effect = Options::background.Int();
        if (effect == 0) return;
        const float time = static_cast<float>(ImGui::GetTime());
        const ImVec2 size(high.x - low.x, high.y - low.y);
        const ImVec4 tint = Mix(look.accent, ImVec4(1, 1, 1, 1), 0.3f);
        draw->PushClipRect(low, high, true);
        if (effect == 1) {
            ImVec2 centre((low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f);
            if (ImGui::IsMouseHoveringRect(low, high)) centre = ImGui::GetMousePos();
            for (int arm = 0; arm < 3; ++arm) {
                ImVec2 previous = centre;
                for (int i = 1; i <= 150; ++i) {
                    const float f = i / 150.0f;
                    const float angle = f * 9.0f * kPi + time * 0.5f + arm * (2.0f * kPi / 3.0f);
                    const ImVec2 next(centre.x + std::cos(angle) * f * size.y * 0.6f, centre.y + std::sin(angle) * f * size.y * 0.6f);
                    draw->AddLine(previous, next, ImGui::GetColorU32(Alpha(tint, 0.25f * (1.0f - f))), 2.5f);
                    previous = next;
                }
            }
        } else if (effect == 2) {
            for (int i = 0; i < 70; ++i) {
                const float seed = i * 12.9898f;
                const float random = std::fabs(std::sin(seed) * 43758.5453f);
                const float x = random - std::floor(random);
                const float speed = 40.0f + (i % 7) * 14.0f;
                const float y = std::fmod(time * speed + x * 977.0f + i * 61.0f, size.y + 20.0f) - 10.0f;
                const ImVec2 at(low.x + x * size.x + std::sin(time + i) * 12.0f, low.y + y);
                draw->AddCircleFilled(at, 2.0f + (i % 3), IM_COL32(255, 255, 255, 110));
            }
        } else {
            for (float y = 20.0f; y < size.y; y += 40.0f) {
                for (float x = 20.0f; x < size.x; x += 40.0f) {
                    const float wave = 0.5f + 0.5f * std::sin(time * 2.0f + (x + y) * 0.012f);
                    draw->AddCircleFilled(ImVec2(low.x + x, low.y + y), 1.5f + 2.5f * wave, ImGui::GetColorU32(Alpha(tint, 0.1f + 0.2f * wave)));
                }
            }
        }
        draw->PopClipRect();
    }

    void ShadowText(ImDrawList* draw, ImVec2 low, ImVec2 high, const std::string& text, ImVec4 colour, bool centred) {
        ImFont* font = ImGui::GetFont();
        float size = ImGui::GetFontSize();
        const float room = std::max(high.x - low.x, 1.0f);
        const float width = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
        if (width > room) size *= std::max(room / width, 0.55f);
        const ImVec2 area = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
        const float x = centred ? low.x + std::max((room - area.x) * 0.5f, 0.0f) : low.x;
        draw->PushClipRect(low, high, true);
        draw->AddText(font, size, ImVec2(x, (low.y + high.y - area.y) * 0.5f), ImGui::GetColorU32(colour), text.c_str());
        draw->PopClipRect();
    }

    float PressScale(ImGuiID id) {
        const float t = static_cast<float>(ImGui::GetTime() - pressedAt) / 0.22f;
        if (id != pressedId || t >= 1.0f) return 1.0f;
        const float swell = std::sin(t * kPi);
        switch (Options::pressAnimation.Int()) {
            case 0: return 1.0f + 0.05f * swell;
            case 1: return 1.0f - 0.08f * swell;
            case 2: return 1.0f + 0.06f * std::sin(t * 3.0f * kPi) * (1.0f - t);
            default: return 1.0f + 0.03f * std::fabs(std::sin(t * 2.0f * kPi));
        }
    }

    struct Entrance {
        float alpha = 1.0f;
        float scale = 1.0f;
        float slide = 0.0f;
        bool visible = true;
    };

    Entrance Enter(int index) {
        Entrance result;
        const int style = Options::transition.Int();
        if (style == 4) return result;
        constexpr float durations[] = {0.18f, 0.12f, 0.075f};
        constexpr float staggers[] = {0.075f, 0.045f, 0.025f};
        const int speed = Options::transitionSpeed.Int();
        const float elapsed = static_cast<float>(ImGui::GetTime() - pageOpened) - index * staggers[speed];
        const float t = std::clamp(elapsed / durations[speed], 0.0f, 1.0f);
        const float ease = 1.0f - (1.0f - t) * (1.0f - t);
        result.visible = t > 0.0f;
        result.alpha = ease;
        if (style == 1 || style == 3) result.slide = (1.0f - ease) * -80.0f;
        if (style == 2 || style == 3) result.scale = 0.3f + 0.7f * ease;
        return result;
    }

    bool Hit(const char* id, ImVec2 low, ImVec2 high, bool repeat, bool& hovered) {
        ImGui::SetCursorScreenPos(low);
        ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, repeat);
        const bool pressed = ImGui::InvisibleButton(id, ImVec2(std::max(high.x - low.x, 1.0f), std::max(high.y - low.y, 1.0f)));
        ImGui::PopItemFlag();
        hovered = ImGui::IsItemHovered();
        if (pressed) Feedback(ImGui::GetItemID());
        return pressed;
    }

    bool DrawButton(const char* id, ImVec2 low, ImVec2 high, const std::string& label, bool active, float alpha, bool repeat) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        bool hovered = false;
        const bool pressed = Hit(id, low, high, repeat, hovered);
        const float scale = PressScale(ImGui::GetItemID());
        const ImVec2 centre((low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f);
        const ImVec2 half((high.x - low.x) * 0.5f * scale, (high.y - low.y) * 0.5f * scale);
        const ImVec2 a(centre.x - half.x, centre.y - half.y);
        const ImVec2 b(centre.x + half.x, centre.y + half.y);
        ImVec4 fill = active ? look.accent : Mix(look.second, look.accent, hovered ? 0.55f : 0.3f);
        fill.w = active ? 1.0f : 0.85f;
        const float round = std::min(Options::rounding.Float() * 0.7f, half.y);
        draw->AddRectFilled(a, b, ImGui::GetColorU32(Alpha(fill, alpha)), round);
        if (hovered) draw->AddRect(a, b, ImGui::GetColorU32(Alpha(look.text, 0.6f * alpha)), round, 0, 2.0f);
        ShadowText(draw, ImVec2(a.x + 14.0f, a.y), ImVec2(b.x - 14.0f, b.y), label, Alpha(Readable(fill), alpha), true);
        return pressed;
    }

    void DrawStar(ImVec2 centre, float radius, bool filled, float alpha) {
        ImVec2 points[10];
        for (int i = 0; i < 10; ++i) {
            const float angle = -kPi * 0.5f + i * kPi / 5.0f;
            const float r = i % 2 == 0 ? radius : radius * 0.45f;
            points[i] = ImVec2(centre.x + std::cos(angle) * r, centre.y + std::sin(angle) * r);
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        if (filled) draw->AddConcavePolyFilled(points, 10, ImGui::GetColorU32(ImVec4(1.0f, 0.8f, 0.2f, alpha)));
        else draw->AddPolyline(points, 10, ImGui::GetColorU32(Alpha(look.text, 0.6f * alpha)), ImDrawFlags_Closed, 2.0f);
    }

    void ToggleFavourite(Mod& mod) {
        mod.favourite = !mod.favourite.load();
        Config::MarkDirty();
    }

    void DrawRow(Row& row, int index, ImVec2 low, ImVec2 high) {
        const Entrance entrance = Enter(index);
        if (!entrance.visible) return;
        const ImVec2 centre((low.x + high.x) * 0.5f + entrance.slide, (low.y + high.y) * 0.5f);
        const ImVec2 half((high.x - low.x) * 0.5f * entrance.scale, (high.y - low.y) * 0.5f * entrance.scale);
        const ImVec2 a(centre.x - half.x, centre.y - half.y);
        const ImVec2 b(centre.x + half.x, centre.y + half.y);
        const float height = b.y - a.y;
        ImGui::PushID(index);
        if (row.Steps()) {
            const bool repeat = Options::holdRepeat.On();
            if (DrawButton("-", a, ImVec2(a.x + height, b.y), "-", false, entrance.alpha, repeat)) row.setting->Step(-1);
            if (DrawButton("+", ImVec2(b.x - height, a.y), b, "+", false, entrance.alpha, repeat)) row.setting->Step(1);
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec2 inner(a.x + height + 6.0f, a.y);
            const ImVec2 outer(b.x - height - 6.0f, b.y);
            draw->AddRectFilled(inner, outer, ImGui::GetColorU32(Alpha(Mix(look.second, look.accent, 0.2f), 0.85f * entrance.alpha)), std::min(Options::rounding.Float() * 0.7f, height * 0.5f));
            ShadowText(draw, ImVec2(inner.x + 8.0f, inner.y), ImVec2(outer.x - 8.0f, outer.y), row.label + ": " + row.setting->Text(), Alpha(look.text, entrance.alpha), true);
        } else {
            const float side = row.mod ? height + 6.0f : 0.0f;
            if (DrawButton("row", a, ImVec2(b.x - side, b.y), row.label, row.active, entrance.alpha, false) && row.click) row.click();
            if (ImGui::IsItemHovered() && !row.tooltip.empty()) hoveredTip = row.tooltip;
            if (row.mod) {
                bool hovered = false;
                const ImVec2 corner(b.x - height, a.y);
                if (Hit("star", corner, b, false, hovered)) ToggleFavourite(*row.mod);
                DrawStar(ImVec2(corner.x + height * 0.5f, centre.y), height * (hovered ? 0.36f : 0.3f), row.mod->favourite.load(), entrance.alpha);
            }
        }
        ImGui::PopID();
    }

    void OpenSearch() {
        typing = typing == Typing::Search ? Typing::None : Typing::Search;
    }

    void DrawTip(ImVec2 low, ImVec2 high) {
        std::string text;
        if (typing == Typing::Name) text = asking.title + ": " + nameDraft + "_";
        else if (typing == Typing::Search) text = "Search: " + search + "_";
        else if (Options::tooltips.On()) text = hoveredTip;
        if (text.empty() && Options::showFps.On()) {
            char fps[24];
            std::snprintf(fps, sizeof fps, "%.0f FPS", ImGui::GetIO().Framerate);
            text = fps;
        }
        if (!text.empty()) ShadowText(ImGui::GetWindowDrawList(), low, high, text, Alpha(look.text, 0.8f), true);
    }

    constexpr ImGuiWindowFlags kPanelFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse;

    void BeginPanel(float width, float screenWidth) {
        ImGui::SetNextWindowPos(ImVec2((screenWidth - width) * 0.5f, 10.0f));
        ImGui::SetNextWindowSize(ImVec2(width, kMenuHeight - 20.0f));
        ImGui::Begin("Hamburbur", nullptr, kPanelFlags);
        const ImVec2 low = ImGui::GetWindowPos();
        DrawBackground(ImGui::GetWindowDrawList(), low, ImVec2(low.x + ImGui::GetWindowWidth(), low.y + ImGui::GetWindowHeight()));
    }

    void DrawPagesLayout(float width) {
        BeginPanel(620.0f, width);
        const ImVec2 origin = ImGui::GetWindowPos();
        const float left = origin.x + 22.0f;
        const float right = origin.x + ImGui::GetWindowWidth() - 22.0f;
        const float bottom = origin.y + ImGui::GetWindowHeight() - 18.0f;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        DrawTitle(draw, ImVec2((left + right) * 0.5f, origin.y + 42.0f), 46.0f, right - left);

        std::vector<Row> rows = CurrentRows();
        const int perPage = Options::buttonsPerPage.Int();
        const int count = std::max(1, (static_cast<int>(rows.size()) + perPage - 1) / perPage);
        listPage = std::clamp(listPage, 0, count - 1);
        const std::string heading = PageTitle() + "  " + std::to_string(listPage + 1) + "/" + std::to_string(count);
        ShadowText(draw, ImVec2(left, origin.y + 72.0f), ImVec2(right, origin.y + 112.0f), heading, Alpha(look.text, 0.75f), true);

        const float top = origin.y + 118.0f;
        const float navTop = bottom - 104.0f;
        const float pitch = (navTop - 10.0f - top) / perPage;
        if (rows.empty()) ShadowText(draw, ImVec2(left, top), ImVec2(right, top + pitch), "Nothing here yet", Alpha(look.text, 0.6f), true);
        for (int i = 0; i < perPage; ++i) {
            const int index = listPage * perPage + i;
            if (index >= static_cast<int>(rows.size())) break;
            DrawRow(rows[index], i, ImVec2(left, top + pitch * i), ImVec2(right, top + pitch * i + pitch - 8.0f));
        }

        const float cell = (right - left - 24.0f) / 4.0f;
        const auto nav = [&](int slot, const char* label, bool active) {
            const float x = left + slot * (cell + 8.0f);
            return DrawButton(label, ImVec2(x, navTop), ImVec2(x + cell, navTop + 58.0f), label, active, 1.0f, false);
        };
        const auto turn = [&](int step) {
            listPage = (listPage + step + count) % count;
            pageOpened = ImGui::GetTime();
        };
        if (nav(0, "<", false)) turn(-1);
        if (nav(1, "Home", false)) {
            search.clear();
            typing = Typing::None;
            Open(Pages::kMain);
        }
        if (nav(2, "Search", typing == Typing::Search)) OpenSearch();
        if (nav(3, ">", false)) turn(1);
        DrawTip(ImVec2(left, navTop + 62.0f), ImVec2(right, bottom));
        ImGui::End();
    }

    void DrawWidget(Row& row, int index) {
        ImGui::PushID(index);
        if (row.Steps()) {
            Setting& setting = *row.setting;
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
            if (setting.kind == SettingKind::Choice) {
                if (ImGui::BeginCombo(row.label.c_str(), setting.Text().c_str())) {
                    for (int i = 0; i < static_cast<int>(setting.options.size()); ++i) {
                        ImGui::PushID(i);
                        if (ImGui::Selectable(setting.options[i].c_str(), i == setting.Int())) {
                            setting.Set(static_cast<float>(i));
                            Feedback(ImGui::GetItemID());
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
            } else {
                float value = setting.Float();
                const char* format = setting.kind == SettingKind::Integer ? "%.0f" : setting.step < 0.01f ? "%.3f" : "%.2f";
                if (ImGui::SliderFloat(row.label.c_str(), &value, setting.minimum, setting.maximum, format)) setting.Set(value);
            }
        } else if (!row.fixed) {
            bool value = row.active;
            if (ImGui::Checkbox(row.label.c_str(), &value)) {
                Feedback(ImGui::GetItemID());
                row.click();
            }
        } else if (ImGui::Button(row.label.c_str(), ImVec2(ImGui::GetContentRegionAvail().x - 60.0f, 0.0f)) && row.click) {
            Feedback(ImGui::GetItemID());
            row.click();
        }
        if (ImGui::IsItemHovered() && !row.tooltip.empty()) hoveredTip = row.tooltip;
        if (row.mod) {
            const float height = ImGui::GetFrameHeight();
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - height);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("star", ImVec2(height, height))) ToggleFavourite(*row.mod);
            DrawStar(ImVec2(at.x + height * 0.5f, at.y + height * 0.5f), height * 0.35f, row.mod->favourite.load(), 1.0f);
        }
        ImGui::PopID();
    }

    void DrawHeader() {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        DrawTitle(ImGui::GetWindowDrawList(), ImVec2(at.x + width * 0.5f, at.y + 26.0f), 42.0f, width - 340.0f);
        if (DrawButton("find", ImVec2(at.x + width - 150.0f, at.y), ImVec2(at.x + width, at.y + 52.0f), "Search", typing == Typing::Search, 1.0f, false)) OpenSearch();
        ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + 60.0f));
        ImGui::Dummy(ImVec2(1.0f, 1.0f));
        ImGui::Separator();
    }

    void DrawFooter() {
        const ImVec2 origin = ImGui::GetWindowPos();
        const float bottom = origin.y + ImGui::GetWindowHeight() - 10.0f;
        DrawTip(ImVec2(origin.x + 20.0f, bottom - 40.0f), ImVec2(origin.x + ImGui::GetWindowWidth() - 20.0f, bottom));
    }

    void DrawTabsLayout(float width) {
        BeginPanel(1160.0f, width);
        DrawHeader();
        const std::vector<std::string> pages = Pages::Categories();
        const auto body = [&] {
            ImGui::BeginChild("list", ImVec2(0.0f, -46.0f));
            std::vector<Row> rows = CurrentRows();
            for (int i = 0; i < static_cast<int>(rows.size()); ++i) DrawWidget(rows[i], i);
            if (rows.empty()) ImGui::TextDisabled("Nothing here yet");
            ImGui::EndChild();
        };
        if (!search.empty()) {
            body();
        } else if (ImGui::BeginTabBar("tabs", ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_TabListPopupButton)) {
            static std::string selected;
            const std::string tab = Tab();
            const std::string wanted = tab == Pages::kMain ? pages.front() : tab;
            for (const std::string& page : pages) {
                const bool force = selected != wanted && page == wanted;
                if (!ImGui::BeginTabItem(page.c_str(), nullptr, force ? ImGuiTabItemFlags_SetSelected : 0)) continue;
                if (selected == wanted && page != tab) {
                    Open(page);
                    selected = page;
                } else if (page == wanted) {
                    selected = wanted;
                    if (tab != wanted) Open(wanted);
                }
                body();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        DrawFooter();
        ImGui::End();
    }

    void DrawSidebarLayout(float width) {
        BeginPanel(1160.0f, width);
        DrawHeader();
        const std::vector<std::string> pages = Pages::Categories();
        if (current == Pages::kMain) Open(pages.front());
        ImGui::BeginChild("side", ImVec2(330.0f, -46.0f));
        for (int i = 0; i < static_cast<int>(pages.size()); ++i) {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (DrawButton("side", at, ImVec2(at.x + ImGui::GetContentRegionAvail().x, at.y + 50.0f), pages[i], search.empty() && pages[i] == Tab(), 1.0f, false)) {
                search.clear();
                Open(pages[i]);
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("rows", ImVec2(0.0f, -46.0f));
        std::vector<Row> rows = CurrentRows();
        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float rowWidth = ImGui::GetContentRegionAvail().x;
            DrawRow(rows[i], std::min(i, 12), at, ImVec2(at.x + rowWidth, at.y + 58.0f));
            ImGui::SetCursorScreenPos(at);
            ImGui::Dummy(ImVec2(rowWidth, 58.0f));
        }
        if (rows.empty()) ImGui::TextDisabled("Nothing here yet");
        ImGui::EndChild();
        DrawFooter();
        ImGui::End();
    }

    void Type(char key) {
        std::string& target = typing == Typing::Name ? nameDraft : search;
        if (target.size() < 32) target += key;
        if (typing == Typing::Search) listPage = 0;
    }

    void DrawKeyboard(float width) {
        ImGui::SetNextWindowPos(ImVec2(0.0f, kMenuHeight));
        ImGui::SetNextWindowSize(ImVec2(width, kKeyboardHeight));
        ImGui::Begin("Keyboard", nullptr, kPanelFlags);
        const ImVec2 origin = ImGui::GetWindowPos();
        static bool upper = false;
        const char* lines[] = {"1234567890", "qwertyuiop", "asdfghjkl.", "zxcvbnm-_!"};
        const float pitchX = (width - 240.0f) / 10.0f;
        const float pitchY = (kKeyboardHeight - 24.0f) / 5.0f;
        for (int line = 0; line < 4; ++line) {
            for (int i = 0; i < 10; ++i) {
                char key = lines[line][i];
                if (upper) key = static_cast<char>(std::toupper(static_cast<unsigned char>(key)));
                const ImVec2 low(origin.x + 14.0f + i * pitchX, origin.y + 12.0f + line * pitchY);
                const std::string label(1, key);
                ImGui::PushID(line * 10 + i);
                if (DrawButton("key", low, ImVec2(low.x + pitchX - 6.0f, low.y + pitchY - 6.0f), label, false, 1.0f, false)) Type(key);
                ImGui::PopID();
            }
        }
        const float spaceTop = origin.y + 12.0f + 4.0f * pitchY;
        if (DrawButton("Space", ImVec2(origin.x + 14.0f, spaceTop), ImVec2(origin.x + 8.0f + 10.0f * pitchX, spaceTop + pitchY - 6.0f), "Space", false, 1.0f, false)) Type(' ');
        const float side = origin.x + 20.0f + 10.0f * pitchX;
        const float edge = origin.x + width - 14.0f;
        const float tall = (kKeyboardHeight - 24.0f) / 4.0f;
        const auto special = [&](int slot, const char* label, bool active, bool repeat) {
            const float y = origin.y + 12.0f + slot * tall;
            return DrawButton(label, ImVec2(side, y), ImVec2(edge, y + tall - 6.0f), label, active, 1.0f, repeat);
        };
        std::string& target = typing == Typing::Name ? nameDraft : search;
        if (special(0, "Delete", false, true) && !target.empty()) target.pop_back();
        if (special(1, "Shift", upper, false)) upper = !upper;
        if (special(2, "Clear", false, false)) target.clear();
        if (special(3, "Done", false, false)) {
            if (typing == Typing::Name) asking.done(nameDraft);
            typing = Typing::None;
        }
        ImGui::End();
    }

    void DrawToasts(float width) {
        const auto toasts = Runtime::Toasts();
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        const double now = Runtime::Now();
        const float life = Options::notificationTime.Float();
        float y = kMenuHeight - 20.0f;
        for (auto toast = toasts.rbegin(); toast != toasts.rend(); ++toast) {
            const float age = static_cast<float>(now - toast->created);
            const float alpha = std::clamp(std::min(age / 0.15f, (life - age) / 0.3f), 0.0f, 1.0f);
            const std::string text = toast->title + ": " + toast->message;
            const ImVec2 size = ImGui::CalcTextSize(text.c_str());
            const float x = (width - size.x) * 0.5f;
            const float top = y - size.y - 20.0f;
            draw->AddRectFilled(ImVec2(x - 18.0f, top), ImVec2(x + size.x + 18.0f, y), ImGui::GetColorU32(Alpha(look.second, 0.92f * alpha)), 10.0f);
            draw->AddRect(ImVec2(x - 18.0f, top), ImVec2(x + size.x + 18.0f, y), ImGui::GetColorU32(Alpha(look.accent, alpha)), 10.0f, 0, 2.0f);
            draw->AddText(ImVec2(x, top + 10.0f), ImGui::GetColorU32(Alpha(look.text, alpha)), text.c_str());
            y = top - 8.0f;
        }
    }

    void DrawArrayList(float width) {
        if (!Options::arrayList.On()) return;
        std::vector<std::pair<float, const std::string*>> names;
        for (const auto& mod : Registry::Mods()) {
            if (mod->enabled.load()) names.push_back({ImGui::CalcTextSize(mod->name.c_str()).x, &mod->name});
        }
        std::sort(names.begin(), names.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        float y = 60.0f;
        for (const auto& [length, name] : names) {
            const float height = ImGui::GetFontSize() + 8.0f;
            const float x = width - 60.0f - length;
            draw->AddRectFilled(ImVec2(x - 10.0f, y), ImVec2(width - 50.0f, y + height), ImGui::GetColorU32(Alpha(look.second, 0.7f)));
            draw->AddRectFilled(ImVec2(width - 50.0f, y), ImVec2(width - 45.0f, y + height), ImGui::GetColorU32(look.accent));
            draw->AddText(ImVec2(x, y + 4.0f), ImGui::GetColorU32(look.text), name->c_str());
            y += height;
            if (y > kMenuHeight - 200.0f) break;
        }
    }
}

namespace MenuState {
    Size Animate(bool open) {
        static double last = Runtime::Now();
        static float progress = 0.0f;
        const double now = Runtime::Now();
        const float step = static_cast<float>(std::min(now - last, 0.05)) / 0.22f;
        last = now;
        const int style = Options::openAnimation.Int();
        if (style == 0) progress = open ? 1.0f : 0.0f;
        else progress = std::clamp(progress + (open ? step : -step), 0.0f, 1.0f);
        if (progress <= 0.0f) return {false, 0.0f, 0.0f};

        const float ease = std::max(1.0f - std::pow(1.0f - progress, 3.0f), 0.02f);
        const float back = progress - 1.0f;
        const float pop = std::max(1.0f + 2.7f * back * back * back + 1.7f * back * back, 0.02f);
        const float wide = 1.0f + 0.5f * (1.0f - ease);
        switch (style) {
            case 2: return {true, pop, pop};
            case 3: return {true, ease, 1.0f};
            case 4: return {true, 1.0f, ease};
            case 5: return {true, wide, ease};
            case 6: return {true, ease, wide};
            default: return {true, ease, ease};
        }
    }
}

namespace XrMenuBridge {
    void SetupImGui() {
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.KeyRepeatDelay = 0.4f;
        io.KeyRepeatRate = 0.08f;
        io.ConfigErrorRecovery = true;
        io.ConfigErrorRecoveryEnableAssert = false;
        io.ConfigErrorRecoveryEnableDebugLog = false;
        io.ConfigErrorRecoveryEnableTooltip = false;

        std::error_code error;
        const char* path = "/system/fonts/Roboto-Regular.ttf";
        if (!std::filesystem::exists(path, error) || !io.Fonts->AddFontFromFileTTF(path)) io.Fonts->AddFontDefaultVector();

        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(20.0f, 16.0f);
        style.FramePadding = ImVec2(12.0f, 8.0f);
        style.ItemSpacing = ImVec2(10.0f, 9.0f);
        style.ScrollbarSize = 22.0f;
        XrOverlay::Get().SetAHoldEnabled(true);
    }

    void DrawOnRenderThread(float width, float) {
        UpdateLook();
        hoveredTip.clear();
        if (MenuState::hudMode.load()) {
            DrawArrayList(width);
            DrawToasts(width);
            return;
        }
        XrOverlay::Get().SetDocked(Options::docked.On());
        switch (Options::layout.Int()) {
            case 1: DrawTabsLayout(width); break;
            case 2: DrawSidebarLayout(width); break;
            default: DrawPagesLayout(width); break;
        }
        XrOverlay::Get().SetKeyboardWanted(typing != Typing::None);
        if (typing != Typing::None) DrawKeyboard(width);
        DrawToasts(width);
    }

    void SetOverlayVisible(bool visible) {
        if (visible && !wasVisible) {
            menuOpened = ImGui::GetTime();
            current = Pages::Remembered();
            pageOpened = menuOpened;
        }
        if (!visible && wasVisible) typing = Typing::None;
        wasVisible = visible;
    }

    bool Ready() { return XrOverlay::Get().IsImGuiReady(); }
    void EnableImGuiMode() { XrOverlay::Get().SetAHoldEnabled(true); }
    void ShowImGui(bool show) { XrOverlay::Get().SetExternalMenuVisible(show); }
    void OpenTextKeyboard() { typing = Typing::Search; }
    void Notify(const std::string& title, const std::string& message) { Runtime::Notify(title, message); }
    void Publish() { Config::MarkDirty(); }
}
