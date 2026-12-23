#pragma once

#include <atomic>
#include <openxr/openxr.h>

namespace XrHands {
    using Solver = bool (*)(int side, const XrPosef& head, XrPosef& target, float& weight);

    inline std::atomic<Solver> solver{nullptr};
    inline std::atomic<int> moved{0};
    inline std::atomic<int> spaces{0};

    void OnBindings(XrInstance instance, const XrInteractionProfileSuggestedBinding* info, PFN_xrStringToPath toPath);
    void OnSession(XrInstance instance, XrSession session, PFN_xrGetInstanceProcAddr resolve);
    void OnSessionEnd();
    void OnSpace(const XrActionSpaceCreateInfo* info, XrSpace space);
    PFN_xrLocateSpace Wrap(PFN_xrLocateSpace original);
}
