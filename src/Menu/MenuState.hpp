#pragma once

#include <atomic>

namespace MenuState {
    struct Size {
        bool visible;
        float x;
        float y;
    };

    inline std::atomic<float> scale{1.0f};
    inline std::atomic<bool> rightHanded{false};
    inline std::atomic<bool> cursorOnPanel{false};
    inline std::atomic<bool> holdToOpen{false};
    inline std::atomic<bool> panelAllowed{true};
    inline std::atomic<bool> hudWanted{false};
    inline std::atomic<bool> hudMode{false};
    inline std::atomic<bool> panelOpen{false};

    Size Animate(bool open);
}
