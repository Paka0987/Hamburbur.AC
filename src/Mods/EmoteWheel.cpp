#include "EmoteWheel.hpp"
#include "Core.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Hamburbur {
    using Scene::Quaternion;
    using Scene::Vector3;

    namespace {
        constexpr float kPi = 3.14159265f;
        constexpr float kSize = 0.2f;
        constexpr float kInner = 0.36f;
        constexpr float kGap = 0.012f;
        constexpr int kWhiteRows = 8;
        constexpr int kMiddle = 512;

        float SlotAngle(int slot) { return kPi * 0.5f - static_cast<float>(slot) * kPi * 0.25f; }

        std::array<std::uint8_t, 4> Bytes(const std::array<float, 3>& colour, float alpha) {
            const auto part = [](float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); };
            return {part(colour[0]), part(colour[1]), part(colour[2]), part(alpha)};
        }

        float AddWhite(Pack::Theme& theme) {
            Pack::Image& atlas = theme.atlas;
            const float shrink = static_cast<float>(atlas.height) / static_cast<float>(atlas.height + kWhiteRows);
            atlas.height += kWhiteRows;
            atlas.pixels.resize(static_cast<std::size_t>(atlas.width) * atlas.height * 4, 255);
            for (Pack::Font& font : theme.fonts) {
                for (auto& [letter, glyph] : font.glyphs) {
                    glyph.uv[1] *= shrink;
                    glyph.uv[3] *= shrink;
                }
            }
            return (shrink + 1.0f) * 0.5f;
        }

        Pack::Mesh Ring(float from, float to, float inner, float outer, const std::array<std::uint8_t, 4>& colour, float white) {
            const int steps = std::max(static_cast<int>(std::ceil((to - from) / (kPi / 48.0f))), 2);
            Pack::Mesh mesh;
            for (int i = 0; i <= steps; ++i) {
                for (const float radius : {inner, outer}) {
                    const float trim = to - from > kPi ? 0.0f : kGap / radius;
                    const float angle = to - trim - (to - from - trim * 2.0f) * static_cast<float>(i) / static_cast<float>(steps);
                    mesh.positions.insert(mesh.positions.end(), {std::cos(angle) * radius, std::sin(angle) * radius, 0.0f});
                    mesh.uvs.insert(mesh.uvs.end(), {0.5f, white});
                    mesh.colours.insert(mesh.colours.end(), colour.begin(), colour.end());
                }
                if (i == steps) break;
                const int first = i * 2;
                for (const int index : {0, 1, 3, 3, 2, 0}) mesh.triangles.push_back(static_cast<std::uint16_t>(first + index));
            }
            return mesh;
        }

        int AddNode(Pack::Theme& theme, const std::string& name, Vector3 position) {
            Pack::Node node;
            node.name = name;
            node.parent = theme.nodes.empty() ? -1 : 0;
            node.position = {position.x, position.y, position.z};
            node.rotation = {0.0f, 0.0f, 0.0f, 1.0f};
            node.scale = {1.0f, 1.0f, 1.0f};
            theme.nodes.push_back(node);
            return static_cast<int>(theme.nodes.size()) - 1;
        }

        int AddPlate(Pack::Theme& theme, const std::string& name, const Pack::Mesh& mesh, float depth) {
            const int node = AddNode(theme, name, {0.0f, 0.0f, depth});
            theme.meshes.push_back(mesh);
            theme.nodes[node].parts.push_back({static_cast<int>(theme.meshes.size()) - 1, 1});
            return node;
        }

        int AddText(Pack::Theme& theme, const std::string& name, Vector3 position, float width, float height, float largest) {
            const int node = AddNode(theme, name, position);
            Pack::Text text;
            text.autoSize = true;
            text.horizontal = 2;
            text.vertical = kMiddle;
            text.wrap = true;
            const Pack::Font& font = theme.fonts[0];
            text.unit = 1.0f / (font.ascent - font.descent);
            text.smallest = 0.0f;
            text.largest = largest;
            text.rect = {-width * 0.5f, -height * 0.5f, width * 0.5f, height * 0.5f};
            for (auto& corner : text.corners) corner = {1.0f, 1.0f, 1.0f, 1.0f};
            theme.texts.push_back(text);
            theme.nodes[node].text = static_cast<int>(theme.texts.size()) - 1;
            return node;
        }
    }

    EmoteWheel::EmoteWheel(const std::array<float, 3>& colour, std::string nothing) : holder(false), nothing(std::move(nothing)) {
        auto theme = Pack::LoadTheme(Pack::NameFor(Options::theme.Text()));
        theme->ramps.clear();
        theme->extras.clear();
        theme->meshes.clear();
        theme->texts.clear();
        theme->nodes.clear();
        const float white = AddWhite(*theme);
        AddNode(*theme, "EmoteWheel", {0.0f, 0.0f, 0.0f});
        const auto dark = Bytes({0.04f, 0.04f, 0.06f}, 0.82f);
        const auto bright = Bytes(colour, 0.95f);
        for (int i = 0; i < kSlots; ++i) {
            const float angle = SlotAngle(i);
            const float half = kPi / static_cast<float>(kSlots);
            AddPlate(*theme, "Slot", Ring(angle - half, angle + half, kInner, 1.0f, dark, white), 0.0f);
            marks[i] = AddPlate(*theme, "Mark", Ring(angle - half, angle + half, kInner, 1.06f, bright, white), -0.01f);
        }
        AddPlate(*theme, "Middle", Ring(0.0f, kPi * 2.0f, 0.0f, kInner - 0.03f, dark, white), 0.0f);
        AddPlate(*theme, "Banner", Ring(0.0f, kPi * 2.0f, 1.07f, 1.09f, bright, white), 0.0f);
        for (int i = 0; i < kSlots; ++i) {
            const float angle = SlotAngle(i);
            labels[i] = AddText(*theme, "Label", {std::cos(angle) * 0.7f, std::sin(angle) * 0.7f, -0.02f}, 0.46f, 0.3f, 0.12f);
        }
        title = AddText(*theme, "Title", {0.0f, 1.25f, -0.02f}, 2.0f, 0.2f, 0.18f);
        middle = AddText(*theme, "Name", {0.0f, 0.0f, -0.02f}, 0.5f, 0.4f, 0.14f);
        model = std::make_unique<Scene::Model>(std::move(theme), holder, Vector3(0.0f, 0.0f, 0.0f), Quaternion(0.0f, 0.0f, 0.0f, 1.0f), kSize);
        for (const int mark : marks) model->SetShown(mark, false);
    }

    void EmoteWheel::SetPlace(Vector3 position, Quaternion rotation, float scale) {
        holder.SetScale(scale);
        holder.SetWorld(position, rotation);
    }

    void EmoteWheel::SetPage(const std::string& page, const std::array<std::string, kSlots>& entries) {
        names = entries;
        model->SetText(title, page);
        for (int i = 0; i < kSlots; ++i) model->SetText(labels[i], names[i]);
        Select(-1);
    }

    void EmoteWheel::Select(int slot) {
        for (int i = 0; i < kSlots; ++i) model->SetShown(marks[i], i == slot);
        model->SetText(middle, slot < 0 ? nothing : names[slot]);
    }
}
