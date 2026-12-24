#include "Pose.hpp"

namespace Hamburbur::Game {
    const PoseOffsets& PoseLayout() {
        static const PoseOffsets offsets = [] {
            PoseOffsets found;
            const BNM::Class type = Find("NetPlayerInput");
            if (!type.IsValid()) return found;
            const auto find = [&](const char* name) {
                const BNM::FieldBase field = type.GetField(name);
                return field.IsValid() ? static_cast<int>(field.GetOffset()) : -1;
            };
            found.bodyPosition = find("bodyPosition");
            found.bodyRotation = find("bodyRotation");
            found.headPosition = find("headPosition");
            found.headRotation = find("headRotation");
            const char* handPositions[] = {"leftHandPosition", "rightHandPosition"};
            const char* handRotations[] = {"leftHandRotation", "rightHandRotation"};
            const char* controllerPositions[] = {"leftControllerPosition", "rightControllerPosition"};
            const char* controllerRotations[] = {"leftControllerRotation", "rightControllerRotation"};
            for (int side = 0; side < 2; ++side) {
                found.handPositions[side] = find(handPositions[side]);
                found.handRotations[side] = find(handRotations[side]);
                found.controllerPositions[side] = find(controllerPositions[side]);
                found.controllerRotations[side] = find(controllerRotations[side]);
            }
            return found;
        }();
        return offsets;
    }
}
