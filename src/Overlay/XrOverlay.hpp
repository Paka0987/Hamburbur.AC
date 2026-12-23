#pragma once

#include <array>
#include <chrono>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <vulkan/vulkan.h>

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

class XrOverlay {
private:
    double last_player_check_time_ = 0.0;
    double last_ui_poll_time_ = 0.0;
    bool initial_setup_done_ = false;
public:
    enum class GraphicsBackend {
        Unknown,
        OpenGLES,
        Vulkan
    };

    enum class ActiveHand {
        Left,
        Right
    };

    struct RayHit {
        bool hit = false;
        float u = 0.0f;
        float v = 0.0f;
        float t = 0.0f;
        int panel = 0;
    };

    static XrOverlay& Get();

    void SetExternalMenuVisible(bool visible, uint32_t hold_ms = 0);
    bool IsImGuiReady();
    bool IsMenuVisible();
    void SetKeyboardWanted(bool wanted) { keyboard_wanted_ = wanted; }
    void SetAHoldEnabled(bool e) { a_hold_enabled_ = e; }
    void SetDocked(bool docked) { docked_ = docked; }
    bool IsDocked() const { return docked_; }

    void OnSessionCreated(
        XrInstance instance,
        XrSession session,
        XrSystemId system_id,
        PFN_xrGetInstanceProcAddr gipa,
        const XrSessionCreateInfo* create_info);
    void OnSessionDestroyed(XrSession session);
    void OnFrame(XrTime display_time, const XrFrameEndInfo* src, XrFrameEndInfo* dst);
    void OnSuggestBindings(
        XrInstance instance,
        const XrInteractionProfileSuggestedBinding* info,
        PFN_xrStringToPath stringToPath);
    void OnActionSpaceCreated(const XrActionSpaceCreateInfo* info, XrSpace space);
    void Shutdown();

private:
    bool InitVulkanBinding(const XrSessionCreateInfo* create_info);
    bool ResolveXrFns();
    bool InitSpaces();
    bool InitSwapchain();
    bool InitVulkanRenderer();
    bool InitImGui();

    void SyncInput(XrTime display_time);
    void UpdatePanelPose();
    RayHit IntersectPoseWithPanel(const XrPosef& pose) const;
    RayHit IntersectPanel(const XrPosef& ray, const XrPosef& panel, float widthM, float heightM) const;
    void UpdateMenuPose();
    XrPosef KeyboardOffset() const;
    void UpdateImGuiIO();
    void DrawImGuiContent();
    void RenderPanel();

    static std::array<float, 3> RotateVec(const XrQuaternionf& q, const std::array<float, 3>& v);
    static XrQuaternionf QuatMul(const XrQuaternionf& a, const XrQuaternionf& b);
    static XrPosef PoseMul(const XrPosef& a, const XrPosef& b);

    std::mutex lock_;

    XrInstance instance_ = XR_NULL_HANDLE;
    XrSession session_ = XR_NULL_HANDLE;
    XrSystemId system_id_ = XR_NULL_SYSTEM_ID;
    PFN_xrGetInstanceProcAddr xrGetInstanceProcAddr_ = nullptr;

    GraphicsBackend backend_ = GraphicsBackend::Unknown;

    VkInstance vk_instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice vk_physical_device_ = VK_NULL_HANDLE;
    VkDevice vk_device_ = VK_NULL_HANDLE;
    VkQueue vk_queue_ = VK_NULL_HANDLE;
    uint32_t vk_queue_family_index_ = 0;
    uint32_t vk_queue_index_ = 0;
    VkCommandPool vk_command_pool_ = VK_NULL_HANDLE;
    VkDescriptorPool vk_descriptor_pool_ = VK_NULL_HANDLE;
    VkRenderPass vk_render_pass_ = VK_NULL_HANDLE;
    VkFormat swapchain_format_ = VK_FORMAT_UNDEFINED;

    XrSwapchain swapchain_ = XR_NULL_HANDLE;
    int32_t swapchain_w_ = 1280;
    int32_t swapchain_h_ = 1180;
    std::vector<XrSwapchainImageVulkanKHR> swapchain_images_;
    std::vector<XrSwapchainImageOpenGLESKHR> swapchain_images_gles_;
    std::vector<VkImageView> swapchain_image_views_;
    std::vector<VkFramebuffer> framebuffers_;
    std::vector<VkCommandBuffer> command_buffers_;
    std::vector<VkFence> fences_;
    bool panel_drawn_ = false;
    bool hud_before_ = false;
    std::chrono::steady_clock::time_point next_hud_draw_{};
    GLuint panel_fbo_ = 0;

    XrSpace app_space_ = XR_NULL_HANDLE;
    XrSpace view_space_ = XR_NULL_HANDLE;
    XrSpace left_space_ = XR_NULL_HANDLE;
    XrSpace right_space_ = XR_NULL_HANDLE;

    std::atomic<bool> docked_{true};
    std::atomic<bool> a_hold_enabled_{false};
    bool panel_pose_set_ = false;
    bool imgui_ready_ = false;
    bool menu_visible_ = false;
    bool menu_pinned_ = false;
    bool menu_tap_suppressed_ = false;
    bool a_button_prev_ = false;
    float right_trigger_value_ = 0.0f;
    float left_trigger_value_ = 0.0f;
    bool right_trigger_down_ = false;
    bool left_trigger_down_ = false;
    float right_grip_ = 0.0f;
    float right_thumbstick_y_ = 0.0f;

    XrTime last_display_time_ = 0;
    XrPosef left_pose_ {};
    XrPosef right_pose_ {};
    bool left_pose_valid_ = false;
    bool right_pose_valid_ = false;
    XrPosef panel_pose_ {};
    XrPosef kb_pose_ {};
    std::atomic<bool> keyboard_wanted_{false};
    bool keyboard_visible_ = false;
    XrCompositionLayerQuad kb_layer_ {XR_TYPE_COMPOSITION_LAYER_QUAD};

    bool cursor_on_panel_ = false;
    ActiveHand cursor_hand_ = ActiveHand::Right;
    bool active_click_ = false;
    float cursor_px_ = 0.0f;
    float cursor_py_ = 0.0f;

    bool external_force_menu_ = false;
    bool menu_toggled_ = false;
    XrTime external_force_until_ = 0;
    float menu_bg_color_[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    XrPath match_trigger_ = XR_NULL_PATH;
    XrPath match_trigger_left_ = XR_NULL_PATH;
    XrPath match_grip_ = XR_NULL_PATH;
    XrPath match_menu_ = XR_NULL_PATH;
    XrPath match_left_grip_pose_ = XR_NULL_PATH;
    XrPath match_left_aim_pose_ = XR_NULL_PATH;
    XrPath match_right_grip_pose_ = XR_NULL_PATH;
    XrPath match_right_aim_pose_ = XR_NULL_PATH;
    XrPath match_right_thumbstick_ = XR_NULL_PATH;
    XrPath left_hand_path_ = XR_NULL_PATH;
    XrPath right_hand_path_ = XR_NULL_PATH;

    XrAction game_trigger_ = XR_NULL_HANDLE;
    XrAction game_grip_ = XR_NULL_HANDLE;
    XrAction game_menu_ = XR_NULL_HANDLE;
    XrAction game_left_pose_ = XR_NULL_HANDLE;
    XrAction game_right_pose_ = XR_NULL_HANDLE;
    XrAction game_right_thumbstick_ = XR_NULL_HANDLE;
    // every action the game ever bound to each input: the one bound in the ACTIVE
    // interaction profile reports isActive, the rest read dead
    std::vector<XrAction> trigger_right_actions_;
    std::vector<XrAction> trigger_left_actions_;
    std::vector<XrAction> grip_right_actions_;
    std::vector<XrAction> menu_actions_;
    std::vector<XrAction> thumbstick_actions_;
    std::vector<XrAction> pose_left_actions_;
    std::vector<XrAction> pose_right_actions_;
    std::vector<XrAction> pose_left_aim_actions_;
    std::vector<XrAction> pose_right_aim_actions_;
    std::vector<XrSpace> left_spaces_;
    std::vector<XrSpace> right_spaces_;
    std::vector<XrSpace> left_aim_spaces_;
    std::vector<XrSpace> right_aim_spaces_;

    XrCompositionLayerQuad quad_layer_ {XR_TYPE_COMPOSITION_LAYER_QUAD};
    std::vector<const XrCompositionLayerBaseHeader*> layers_cache_;

    PFN_xrCreateReferenceSpace pfnCreateReferenceSpace_ = nullptr;
    PFN_xrCreateSwapchain pfnCreateSwapchain_ = nullptr;
    PFN_xrEnumerateSwapchainFormats pfnEnumerateSwapchainFormats_ = nullptr;
    PFN_xrEnumerateSwapchainImages pfnEnumerateSwapchainImages_ = nullptr;
    PFN_xrDestroySwapchain pfnDestroySwapchain_ = nullptr;
    PFN_xrDestroySpace pfnDestroySpace_ = nullptr;
    PFN_xrGetActionStateBoolean pfnGetActionStateBoolean_ = nullptr;
    PFN_xrGetActionStateFloat pfnGetActionStateFloat_ = nullptr;
    PFN_xrGetActionStateVector2f pfnGetActionStateVector2f_ = nullptr;
    PFN_xrLocateSpace pfnLocateSpace_ = nullptr;
    PFN_xrAcquireSwapchainImage pfnAcquireSwapchainImage_ = nullptr;
    PFN_xrWaitSwapchainImage pfnWaitSwapchainImage_ = nullptr;
    PFN_xrReleaseSwapchainImage pfnReleaseSwapchainImage_ = nullptr;
};
