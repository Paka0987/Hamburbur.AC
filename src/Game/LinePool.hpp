#pragma once

#include "Core.hpp"
#include "Game.hpp"

#include <deque>
#include <vector>

namespace Hamburbur::Game {
    struct LinePool {
        std::deque<Line> lines;
        std::size_t used = 0;

        void Begin() { used = 0; }

        void Draw(const std::vector<Vector3>& points, Color colour) {
            if (used == lines.size()) lines.emplace_back();
            lines[used++].Draw(points, Options::espWidth.Float(), colour, true);
        }

        void End() { for (std::size_t i = used; i < lines.size(); ++i) lines[i].Hide(); }

        void Clear() {
            Begin();
            End();
        }
    };

    inline Color EspColour(bool mob) {
        if (Options::espRainbow.On()) return Hue(static_cast<float>(Runtime::Now()) * 0.3f);
        return mob ? Color(1.0f, 0.2f, 0.2f, 1.0f) : ThemeColour();
    }
}
