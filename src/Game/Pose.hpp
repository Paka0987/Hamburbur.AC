#pragma once

#include "Game.hpp"

#include <cstdint>

namespace Hamburbur::Game {
    struct PoseOffsets {
        int bodyPosition = -1;
        int bodyRotation = -1;
        int headPosition = -1;
        int headRotation = -1;
        int handPositions[2] = {-1, -1};
        int handRotations[2] = {-1, -1};
        int controllerPositions[2] = {-1, -1};
        int controllerRotations[2] = {-1, -1};

        bool Ready() const {
            return headPosition >= 0 && headRotation >= 0 && handPositions[0] >= 0 && handPositions[1] >= 0 &&
                   handRotations[0] >= 0 && handRotations[1] >= 0;
        }
    };

    const PoseOffsets& PoseLayout();

    template <typename T>
    T& At(std::uint8_t* data, int offset) { return *reinterpret_cast<T*>(data + offset); }
}
