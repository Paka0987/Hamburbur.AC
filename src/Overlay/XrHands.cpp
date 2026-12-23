#include "XrHands.hpp"
#include "XrCommon.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>

namespace {
    struct HandSpace {
        XrSpace space;
        int side;
        bool grip;
        bool aim;
    };

    struct PoseAction {
        XrAction action;
        int side;
        bool aim;
    };

    PFN_xrLocateSpace g_locate = nullptr;
    XrSpace g_view = XR_NULL_HANDLE;
    XrPath g_hands[2] = {XR_NULL_PATH, XR_NULL_PATH};
    XrPath g_grips[2] = {XR_NULL_PATH, XR_NULL_PATH};
    XrPath g_aims[2] = {XR_NULL_PATH, XR_NULL_PATH};
    std::vector<PoseAction> g_actions;
    std::vector<HandSpace> g_spaces;
    std::mutex g_lock;

    XrQuaternionf Multiply(const XrQuaternionf& a, const XrQuaternionf& b) {
        return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
                a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
    }

    XrQuaternionf Inverse(const XrQuaternionf& q) { return {-q.x, -q.y, -q.z, q.w}; }

    XrVector3f Rotate(const XrQuaternionf& q, const XrVector3f& v) {
        const XrQuaternionf r = Multiply(Multiply(q, {v.x, v.y, v.z, 0.0f}), Inverse(q));
        return {r.x, r.y, r.z};
    }

    XrQuaternionf Blend(const XrQuaternionf& a, const XrQuaternionf& b, float t) {
        const float side = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f ? -1.0f : 1.0f;
        const XrQuaternionf q{a.x + (b.x * side - a.x) * t, a.y + (b.y * side - a.y) * t, a.z + (b.z * side - a.z) * t, a.w + (b.w * side - a.w) * t};
        const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        if (length < 0.0001f) return b;
        return {q.x / length, q.y / length, q.z / length, q.w / length};
    }

    bool Locate(XrSpace space, XrSpace base, XrTime time, XrPosef& pose) {
        XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
        constexpr XrSpaceLocationFlags kValid = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if (space == XR_NULL_HANDLE || g_locate(space, base, time, &location) != XR_SUCCESS || (location.locationFlags & kValid) != kValid) return false;
        pose = location.pose;
        return true;
    }

    bool Reference(const std::vector<HandSpace>& spaces, int side, bool aim, XrSpace base, XrTime time, XrPosef& pose) {
        for (const HandSpace& entry : spaces) {
            if (entry.side == side && (aim ? entry.aim : entry.grip) && Locate(entry.space, base, time, pose)) return true;
        }
        return false;
    }

    XrResult XRAPI_PTR HookedLocateSpace(XrSpace space, XrSpace base, XrTime time, XrSpaceLocation* location) {
        const XrResult result = g_locate(space, base, time, location);
        const XrHands::Solver solver = XrHands::solver.load();
        constexpr XrSpaceLocationFlags kValid = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if (!solver || result != XR_SUCCESS || !location || (location->locationFlags & kValid) != kValid) return result;
        std::vector<HandSpace> spaces;
        XrSpace view = XR_NULL_HANDLE;
        {
            std::scoped_lock guard(g_lock);
            spaces = g_spaces;
            view = g_view;
        }
        const auto found = std::find_if(spaces.begin(), spaces.end(), [&](const HandSpace& entry) { return entry.space == space; });
        XrPosef head;
        if (found == spaces.end() || base == view || !Locate(view, base, time, head)) return result;
        XrPosef grip = location->pose;
        Reference(spaces, found->side, false, base, time, grip);
        XrPosef aim = grip;
        Reference(spaces, found->side, true, base, time, aim);
        XrPosef target;
        float weight = 0.0f;
        if (!solver(found->side, head, target, weight) || weight <= 0.0f) return result;
        const XrQuaternionf turn = Multiply(Blend(aim.orientation, target.orientation, weight), Inverse(aim.orientation));
        const XrVector3f offset = Rotate(turn, {location->pose.position.x - grip.position.x, location->pose.position.y - grip.position.y,
                                                location->pose.position.z - grip.position.z});
        const auto mix = [weight](float from, float to) { return from + (to - from) * weight; };
        location->pose.position = {mix(grip.position.x, target.position.x) + offset.x, mix(grip.position.y, target.position.y) + offset.y,
                                   mix(grip.position.z, target.position.z) + offset.z};
        location->pose.orientation = Multiply(turn, location->pose.orientation);
        ++XrHands::moved;
        return result;
    }
}

namespace XrHands {
    void OnBindings(XrInstance instance, const XrInteractionProfileSuggestedBinding* info, PFN_xrStringToPath toPath) {
        if (!info || !toPath) return;
        std::scoped_lock guard(g_lock);
        if (g_hands[0] == XR_NULL_PATH) {
            toPath(instance, "/user/hand/left", &g_hands[0]);
            toPath(instance, "/user/hand/right", &g_hands[1]);
            toPath(instance, "/user/hand/left/input/grip/pose", &g_grips[0]);
            toPath(instance, "/user/hand/right/input/grip/pose", &g_grips[1]);
            toPath(instance, "/user/hand/left/input/aim/pose", &g_aims[0]);
            toPath(instance, "/user/hand/right/input/aim/pose", &g_aims[1]);
        }
        for (std::uint32_t i = 0; i < info->countSuggestedBindings; ++i) {
            const XrActionSuggestedBinding& binding = info->suggestedBindings[i];
            for (int side = 0; side < 2; ++side) {
                if (binding.binding == g_grips[side]) g_actions.push_back({binding.action, side, false});
                if (binding.binding == g_aims[side]) g_actions.push_back({binding.action, side, true});
            }
        }
    }

    void OnSession(XrInstance instance, XrSession session, PFN_xrGetInstanceProcAddr resolve) {
        PFN_xrVoidFunction create = nullptr;
        if (!resolve || resolve(instance, "xrCreateReferenceSpace", &create) != XR_SUCCESS || !create) return;
        XrReferenceSpaceCreateInfo info{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
        info.poseInReferenceSpace.orientation.w = 1.0f;
        XrSpace view = XR_NULL_HANDLE;
        if (reinterpret_cast<PFN_xrCreateReferenceSpace>(create)(session, &info, &view) != XR_SUCCESS) return;
        std::scoped_lock guard(g_lock);
        g_view = view;
    }

    void OnSessionEnd() {
        std::scoped_lock guard(g_lock);
        g_view = XR_NULL_HANDLE;
        g_spaces.clear();
        spaces = 0;
    }

    void OnSpace(const XrActionSpaceCreateInfo* info, XrSpace space) {
        std::scoped_lock guard(g_lock);
        int side = -1;
        for (int i = 0; i < 2; ++i) if (info->subactionPath != XR_NULL_PATH && info->subactionPath == g_hands[i]) side = i;
        HandSpace entry{space, side, false, false};
        for (const PoseAction& pose : g_actions) {
            if (pose.action != info->action) continue;
            if (entry.side < 0) entry.side = pose.side;
            if (pose.side == entry.side) (pose.aim ? entry.aim : entry.grip) = true;
        }
        if (entry.side < 0) return;
        g_spaces.push_back(entry);
        spaces = static_cast<int>(g_spaces.size());
        LOGI("hand space side=%d grip=%d aim=%d", entry.side, entry.grip, entry.aim);
    }

    PFN_xrLocateSpace Wrap(PFN_xrLocateSpace original) {
        g_locate = original;
        return HookedLocateSpace;
    }
}
