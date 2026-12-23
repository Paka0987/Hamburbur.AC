#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Hamburbur::RobotVoice {
    inline constexpr int kRate = 16000;

    std::vector<std::int16_t> Say(const std::string& text);
}
