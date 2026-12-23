#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Hamburbur::Pack {
    struct Image {
        int width = 0;
        int height = 0;
        std::vector<std::uint8_t> pixels;
    };

    enum class Effect { Hue = 1, Pulse = 2, Scroll = 3 };

    struct Extra {
        Effect effect = Effect::Scroll;
        bool clamp = false;
        std::array<float, 7> params{};
        Image image;
    };

    struct Mesh {
        std::vector<float> positions;
        std::vector<float> uvs;
        std::vector<std::uint8_t> colours;
        std::vector<std::uint16_t> triangles;
    };

    struct Glyph {
        float advance = 0.0f;
        std::array<float, 4> box{};
        std::array<float, 4> uv{};
    };

    struct Font {
        float ascent = 0.0f;
        float descent = 0.0f;
        float line = 0.0f;
        std::unordered_map<int, Glyph> glyphs;
    };

    struct Text {
        std::string text;
        int font = 0;
        bool autoSize = false;
        int style = 0;
        int horizontal = 0;
        int vertical = 0;
        bool wrap = false;
        float size = 0.0f;
        float smallest = 0.0f;
        float largest = 0.0f;
        float unit = 1.0f;
        std::array<float, 4> rect{};
        std::array<std::array<float, 4>, 4> corners{};
        std::vector<std::array<float, 3>> tints;
    };

    struct Part {
        int mesh = 0;
        int material = 0;
    };

    struct Node {
        std::string name;
        int parent = -1;
        bool active = true;
        std::array<float, 3> position{};
        std::array<float, 4> rotation{};
        std::array<float, 3> scale{};
        std::vector<Part> parts;
        bool touchable = false;
        std::array<float, 3> centre{};
        std::array<float, 3> extents{};
        int text = -1;
    };

    struct Ramp {
        std::string name;
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

    struct Theme {
        std::string name;
        std::array<float, 3> position{};
        std::array<float, 4> rotation{};
        std::array<float, 3> main{};
        std::array<float, 3> second{};
        float keyboardHeight = 0.0f;
        bool canvas = false;
        Image atlas;
        std::vector<Ramp> ramps;
        std::vector<Extra> extras;
        std::vector<Mesh> meshes;
        std::vector<Font> fonts;
        std::vector<Text> texts;
        std::vector<Node> nodes;

        int Find(int parent, const std::string& child) const;
        int Find(const std::string& path) const;
        std::vector<int> Children(int parent) const;
    };

    struct Clip {
        std::string name;
        std::vector<std::int16_t> samples;
    };

    struct EmoteEntry {
        std::string name;
        int motion = 0;
    };

    struct EmotePage {
        std::string title;
        std::vector<EmoteEntry> emotes;
    };

    struct Motion {
        static constexpr int kValues = 25;
        static constexpr float kPositionScale = 8000.0f;
        int frames = 0;
        bool loop = true;
        float rate = 30.0f;
        std::vector<std::int16_t> samples;
    };

    struct EmoteBook {
        std::vector<EmotePage> pages;
        std::vector<Motion> motions;
    };

    struct Quad {
        std::array<float, 4> box;
        std::array<float, 4> uv;
        int letter;
    };

    constexpr int kClipRate = 24000;

    std::string NameFor(const std::string& display);
    std::unique_ptr<Theme> LoadTheme(const std::string& name);
    std::vector<Clip> LoadClips(const std::string& entry = "sounds");
    EmoteBook LoadEmotes();
    std::vector<Quad> Layout(const Text& text, const Font& font, const std::string& value);
    void Recolour(Theme& theme, const std::string& ramp, const std::array<float, 3>& colour);
    float ToLinear(float value);
    float ToGamma(float value);
}
