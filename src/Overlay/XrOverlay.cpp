#include "XrOverlay.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>

#include <chrono>

#include "XrCommon.hpp"
#include "XrControllerState.hpp"
#include "XrMenuBridge.hpp"
#include "MenuState.hpp"

#include <imgui.h>
#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_vulkan.h>

namespace {
    inline float PanelWidth()  { return 0.54f * MenuState::scale.load(); }
    inline float PanelHeight() { return 0.358f * MenuState::scale.load(); }
    inline float KbWidth()     { return PanelWidth(); }
    inline float KbHeight()    { return PanelWidth() * 330.0f / 1280.0f; }
    constexpr float  kMenuPx           = 850.0f;
    constexpr float  kKbPx             = 330.0f;
    constexpr bool   kForceMenuVisible  = false;
    constexpr bool   kLockMenuInPlace   = false;
    constexpr bool   kEnableGripFallback= false;
    constexpr XrPosef kIdentityPose{{0.0f,0.0f,0.0f,1.0f},{0.0f,0.0f,0.0f}};

    void LogXrFail(const char* where, XrResult rc){ LOGE("%s failed: %d", where, (int)rc); }
    void LogVkFail(const char* where, VkResult rc){ LOGE("%s failed: %d", where, (int)rc); }
    void CheckVkResult(VkResult err){ if(err!=VK_SUCCESS) LogVkFail("ImGui Vulkan",err); }
}

XrOverlay& XrOverlay::Get() { static XrOverlay g; return g; }

void XrOverlay::SetExternalMenuVisible(bool visible, uint32_t hold_ms) {
    std::scoped_lock<std::mutex> lk(lock_);
    external_force_menu_ = visible;
    external_force_until_ = (visible && hold_ms > 0)
                            ? static_cast<XrTime>(hold_ms) * 1'000'000 : 0;
    if (!visible) {
        menu_toggled_ = false;
        menu_visible_ = false;
        menu_pinned_ = false;
        menu_tap_suppressed_ = false;
    }
    LOGI("External menu request: visible=%d hold_ms=%u", visible?1:0, hold_ms);
}

bool XrOverlay::IsImGuiReady() {
    std::scoped_lock<std::mutex> lk(lock_);
    return imgui_ready_;
}

void XrOverlay::OnSessionCreated(
        XrInstance instance, XrSession session, XrSystemId system_id,
        PFN_xrGetInstanceProcAddr gipa, const XrSessionCreateInfo* create_info) {
    std::scoped_lock<std::mutex> lk(lock_);
    instance_             = instance;
    session_              = session;
    system_id_            = system_id;
    xrGetInstanceProcAddr_= gipa;
    LOGI("OnSessionCreated instance=%p session=%p system=%llu",
         (void*)instance_, (void*)session_,
         (unsigned long long)system_id_);
    if (!InitVulkanBinding(create_info)) { LOGE("InitVulkanBinding failed"); return; }
    if (!ResolveXrFns())                 { LOGE("ResolveXrFns failed");      return; }
    if (!InitSpaces())                   { LOGE("InitSpaces failed");         return; }
    if (!InitSwapchain())                { LOGE("InitSwapchain failed");      return; }
    if (!InitImGui())                    { LOGE("InitImGui failed");          return; }
    LOGI("Overlay init ok");
}

bool XrOverlay::InitVulkanBinding(const XrSessionCreateInfo* create_info) {
    if (!create_info) return false;
    const XrBaseInStructure* next =
            reinterpret_cast<const XrBaseInStructure*>(create_info->next);
    while (next) {
        if (next->type == XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR) {
            const auto* vk = reinterpret_cast<const XrGraphicsBindingVulkanKHR*>(next);
            vk_instance_          = vk->instance;
            vk_physical_device_   = vk->physicalDevice;
            vk_device_            = vk->device;
            vk_queue_family_index_= vk->queueFamilyIndex;
            vk_queue_index_       = vk->queueIndex;
            backend_              = GraphicsBackend::Vulkan;
            LOGI("Detected Vulkan binding (KHR)");
            return vk_instance_ != VK_NULL_HANDLE && vk_device_ != VK_NULL_HANDLE;
        }
#ifdef XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR
        if (next->type == XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR) {
            const auto* vk2 = reinterpret_cast<const XrGraphicsBindingVulkan2KHR*>(next);
            vk_instance_          = vk2->instance;
            vk_physical_device_   = vk2->physicalDevice;
            vk_device_            = vk2->device;
            vk_queue_family_index_= vk2->queueFamilyIndex;
            vk_queue_index_       = vk2->queueIndex;
            backend_              = GraphicsBackend::Vulkan;
            LOGI("Detected Vulkan binding (VULKAN2)");
            return vk_instance_ != VK_NULL_HANDLE && vk_device_ != VK_NULL_HANDLE;
        }
#endif
#ifdef XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR
        if (next->type == XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR) {
            backend_ = GraphicsBackend::OpenGLES;
            LOGI("Detected OpenGL ES binding");
            return true;
        }
#endif
        next = next->next;
    }
    LOGE("No recognized graphics binding in xrCreateSession");
    return false;
}

bool XrOverlay::ResolveXrFns() {
    if (!instance_ || !xrGetInstanceProcAddr_) return false;
    auto resolve = [&](const char* name, PFN_xrVoidFunction* fn) -> bool {
        XrResult rc = xrGetInstanceProcAddr_(instance_, name, fn);
        if (rc != XR_SUCCESS || !*fn) { LogXrFail(name, rc); return false; }
        return true;
    };
    const bool ok =
            resolve("xrCreateReferenceSpace",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnCreateReferenceSpace_)) &&
            resolve("xrCreateSwapchain",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnCreateSwapchain_)) &&
            resolve("xrEnumerateSwapchainFormats",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnEnumerateSwapchainFormats_)) &&
            resolve("xrEnumerateSwapchainImages",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnEnumerateSwapchainImages_)) &&
            resolve("xrDestroySwapchain",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnDestroySwapchain_)) &&
            resolve("xrDestroySpace",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnDestroySpace_)) &&
            resolve("xrGetActionStateBoolean",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnGetActionStateBoolean_)) &&
            resolve("xrGetActionStateFloat",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnGetActionStateFloat_)) &&
            resolve("xrGetActionStateVector2f",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnGetActionStateVector2f_)) &&
            resolve("xrLocateSpace",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnLocateSpace_)) &&
            resolve("xrAcquireSwapchainImage",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnAcquireSwapchainImage_)) &&
            resolve("xrWaitSwapchainImage",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnWaitSwapchainImage_)) &&
            resolve("xrReleaseSwapchainImage",
                    reinterpret_cast<PFN_xrVoidFunction*>(&pfnReleaseSwapchainImage_));
    LOGI("ResolveXrFns: %s", ok ? "ok" : "failed");
    return ok;
}

void XrOverlay::OnSessionDestroyed(XrSession session) {
    std::scoped_lock<std::mutex> lk(lock_);
    if (session_ == session) Shutdown();
}

void XrOverlay::Shutdown() {
    if (imgui_ready_) {
        if (backend_ == GraphicsBackend::Vulkan)      ImGui_ImplVulkan_Shutdown();
        else if (backend_ == GraphicsBackend::OpenGLES) ImGui_ImplOpenGL3_Shutdown();
        ImGui::DestroyContext();
        imgui_ready_ = false;
    }
    if (panel_fbo_) { glDeleteFramebuffers(1, &panel_fbo_); panel_fbo_ = 0; }

    if (!fences_.empty() && vk_device_) {
        vkWaitForFences(vk_device_, (uint32_t)fences_.size(), fences_.data(), VK_TRUE, 1'000'000'000ull);
        for (VkFence fence : fences_) vkDestroyFence(vk_device_, fence, nullptr);
    }
    fences_.clear();
    panel_drawn_ = false;
    for (auto fb   : framebuffers_)          if (fb   && vk_device_) vkDestroyFramebuffer(vk_device_, fb, nullptr);
    for (auto view : swapchain_image_views_) if (view && vk_device_) vkDestroyImageView(vk_device_, view, nullptr);
    framebuffers_.clear();
    swapchain_image_views_.clear();
    command_buffers_.clear();

    if (vk_render_pass_     && vk_device_) { vkDestroyRenderPass(vk_device_, vk_render_pass_, nullptr);         vk_render_pass_     = VK_NULL_HANDLE; }
    if (vk_command_pool_    && vk_device_) { vkDestroyCommandPool(vk_device_, vk_command_pool_, nullptr);       vk_command_pool_    = VK_NULL_HANDLE; }
    if (vk_descriptor_pool_ && vk_device_) { vkDestroyDescriptorPool(vk_device_, vk_descriptor_pool_, nullptr); vk_descriptor_pool_ = VK_NULL_HANDLE; }

    if (swapchain_ != XR_NULL_HANDLE) { pfnDestroySwapchain_(swapchain_); swapchain_ = XR_NULL_HANDLE; }
    left_space_  = XR_NULL_HANDLE;
    right_space_ = XR_NULL_HANDLE;
    if (view_space_ != XR_NULL_HANDLE) { pfnDestroySpace_(view_space_); view_space_ = XR_NULL_HANDLE; }
    if (app_space_  != XR_NULL_HANDLE) { pfnDestroySpace_(app_space_);  app_space_  = XR_NULL_HANDLE; }

    swapchain_images_.clear();
    swapchain_images_gles_.clear();
    instance_  = XR_NULL_HANDLE;
    session_   = XR_NULL_HANDLE;
    system_id_ = XR_NULL_SYSTEM_ID;
    menu_visible_            = false;
    menu_pinned_             = false;
    menu_tap_suppressed_     = false;
    a_button_prev_           = false;
    right_trigger_value_     = 0.0f;
    left_trigger_value_      = 0.0f;
    right_trigger_down_      = false;
    left_trigger_down_       = false;
    right_grip_              = 0.0f;
    cursor_on_panel_         = false;
    cursor_hand_             = ActiveHand::Right;
    game_trigger_            = XR_NULL_HANDLE;
    game_grip_               = XR_NULL_HANDLE;
    game_menu_               = XR_NULL_HANDLE;
    game_left_pose_          = XR_NULL_HANDLE;
    game_right_pose_         = XR_NULL_HANDLE;
    game_right_thumbstick_   = XR_NULL_HANDLE;
    right_thumbstick_y_      = 0.0f;
    XRControllerState::right_valid = false;
    backend_                 = GraphicsBackend::Unknown;
}

bool XrOverlay::InitSpaces() {
    XrReferenceSpaceCreateInfo ref{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    ref.referenceSpaceType   = XR_REFERENCE_SPACE_TYPE_LOCAL;
    ref.poseInReferenceSpace = kIdentityPose;
    XrResult rc = pfnCreateReferenceSpace_(session_, &ref, &app_space_);
    if (rc != XR_SUCCESS) { LogXrFail("xrCreateReferenceSpace(LOCAL)", rc); return false; }

    XrReferenceSpaceCreateInfo vref{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    vref.referenceSpaceType   = XR_REFERENCE_SPACE_TYPE_VIEW;
    vref.poseInReferenceSpace = kIdentityPose;
    rc = pfnCreateReferenceSpace_(session_, &vref, &view_space_);
    if (rc != XR_SUCCESS) {
        LOGW("VIEW space unavailable");
        view_space_ = XR_NULL_HANDLE;
    }
    LOGI("InitSpaces ok");
    return true;
}

bool XrOverlay::InitSwapchain() {
    if (backend_ == GraphicsBackend::OpenGLES) {
        uint32_t fmt_count = 0;
        XrResult rc = pfnEnumerateSwapchainFormats_(session_, 0, &fmt_count, nullptr);
        if (rc != XR_SUCCESS || fmt_count == 0) return false;
        std::vector<int64_t> fmts(fmt_count);
        pfnEnumerateSwapchainFormats_(session_, fmt_count, &fmt_count, fmts.data());
        const int64_t pref[] = {(int64_t)GL_SRGB8_ALPHA8,(int64_t)GL_RGBA8,(int64_t)GL_RGBA16F};
        int64_t chosen = 0;
        for (int64_t f : pref) if (std::find(fmts.begin(),fmts.end(),f)!=fmts.end()){chosen=f;break;}
        if (!chosen) { LOGE("OpenGLES: no format"); return false; }
        XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        sci.usageFlags  = XR_SWAPCHAIN_USAGE_SAMPLED_BIT|XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        sci.format      = chosen; sci.sampleCount = 1;
        sci.width       = swapchain_w_; sci.height = swapchain_h_;
        sci.faceCount   = 1; sci.arraySize = 1; sci.mipCount = 1;
        rc = pfnCreateSwapchain_(session_, &sci, &swapchain_);
        if (rc != XR_SUCCESS) return false;
        uint32_t count = 0;
        pfnEnumerateSwapchainImages_(swapchain_, 0, &count, nullptr);
        swapchain_images_gles_.resize(count, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
        rc = pfnEnumerateSwapchainImages_(swapchain_, count, &count,
                                          reinterpret_cast<XrSwapchainImageBaseHeader*>(swapchain_images_gles_.data()));
        return rc == XR_SUCCESS;
    }

    uint32_t fmt_count = 0;
    XrResult rc = pfnEnumerateSwapchainFormats_(session_, 0, &fmt_count, nullptr);
    if (rc != XR_SUCCESS || fmt_count == 0) return false;
    std::vector<int64_t> fmts(fmt_count);
    pfnEnumerateSwapchainFormats_(session_, fmt_count, &fmt_count, fmts.data());
    const VkFormat pref[] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM,
                              VK_FORMAT_R8G8B8A8_SRGB,  VK_FORMAT_B8G8R8A8_SRGB};
    for (VkFormat f : pref)
        if (std::find(fmts.begin(),fmts.end(),(int64_t)f)!=fmts.end()){swapchain_format_=f;break;}
    if (swapchain_format_ == VK_FORMAT_UNDEFINED){ LOGE("Vulkan: no format"); return false; }
    XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    sci.usageFlags  = (XrSwapchainUsageFlags)(XR_SWAPCHAIN_USAGE_SAMPLED_BIT|XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT);
    sci.format      = (int64_t)swapchain_format_; sci.sampleCount = 1;
    sci.width       = swapchain_w_; sci.height = swapchain_h_;
    sci.faceCount   = 1; sci.arraySize = 1; sci.mipCount = 1;
    rc = pfnCreateSwapchain_(session_, &sci, &swapchain_);
    if (rc != XR_SUCCESS) return false;
    uint32_t count = 0;
    pfnEnumerateSwapchainImages_(swapchain_, 0, &count, nullptr);
    swapchain_images_.resize(count, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
    rc = pfnEnumerateSwapchainImages_(swapchain_, count, &count,
                                      reinterpret_cast<XrSwapchainImageBaseHeader*>(swapchain_images_.data()));
    if (rc != XR_SUCCESS) return false;
    return InitVulkanRenderer();
}

bool XrOverlay::InitVulkanRenderer() {
    vkGetDeviceQueue(vk_device_, vk_queue_family_index_, vk_queue_index_, &vk_queue_);
    if (!vk_queue_) return false;

    VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpi.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpi.queueFamilyIndex = vk_queue_family_index_;
    if (vkCreateCommandPool(vk_device_, &cpi, nullptr, &vk_command_pool_) != VK_SUCCESS) return false;

    command_buffers_.resize(swapchain_images_.size());
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool        = vk_command_pool_;
    ai.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = (uint32_t)command_buffers_.size();
    if (vkAllocateCommandBuffers(vk_device_, &ai, command_buffers_.data()) != VK_SUCCESS) return false;

    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (size_t i = 0; i < swapchain_images_.size(); ++i) {
        VkFence fence = VK_NULL_HANDLE;
        if (vkCreateFence(vk_device_, &fi, nullptr, &fence) != VK_SUCCESS) return false;
        fences_.push_back(fence);
    }

    VkAttachmentDescription att{};
    att.format         = swapchain_format_; att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR; att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout    = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference ar{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint    = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1; sub.pColorAttachments = &ar;
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount = 1; rp.pAttachments = &att; rp.subpassCount = 1; rp.pSubpasses = &sub;
    if (vkCreateRenderPass(vk_device_, &rp, nullptr, &vk_render_pass_) != VK_SUCCESS) return false;

    VkDescriptorPoolSize ps[] = {
        {VK_DESCRIPTOR_TYPE_SAMPLER,1000},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1000},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1000},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1000},
        {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,1000},{VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,1000},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1000},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1000},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,1000},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC,1000},
        {VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,1000},
    };
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.flags         = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    dp.maxSets       = 1000*(uint32_t)(sizeof(ps)/sizeof(ps[0]));
    dp.poolSizeCount = (uint32_t)(sizeof(ps)/sizeof(ps[0])); dp.pPoolSizes = ps;
    if (vkCreateDescriptorPool(vk_device_, &dp, nullptr, &vk_descriptor_pool_) != VK_SUCCESS) return false;

    swapchain_image_views_.resize(swapchain_images_.size(), VK_NULL_HANDLE);
    framebuffers_.resize(swapchain_images_.size(), VK_NULL_HANDLE);
    for (size_t i = 0; i < swapchain_images_.size(); ++i) {
        VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        iv.image                           = swapchain_images_[i].image;
        iv.viewType                        = VK_IMAGE_VIEW_TYPE_2D;
        iv.format                          = swapchain_format_;
        iv.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
        iv.subresourceRange.levelCount     = 1;
        iv.subresourceRange.layerCount     = 1;
        if (vkCreateImageView(vk_device_, &iv, nullptr, &swapchain_image_views_[i]) != VK_SUCCESS) return false;
        VkImageView att2[] = {swapchain_image_views_[i]};
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass      = vk_render_pass_; fb.attachmentCount = 1; fb.pAttachments = att2;
        fb.width           = (uint32_t)swapchain_w_; fb.height = (uint32_t)swapchain_h_; fb.layers = 1;
        if (vkCreateFramebuffer(vk_device_, &fb, nullptr, &framebuffers_[i]) != VK_SUCCESS) return false;
    }
    return true;
}

bool XrOverlay::InitImGui() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename     = nullptr;
    io.LogFilename     = nullptr;
    io.MouseDrawCursor = true;
    io.DisplaySize     = ImVec2((float)swapchain_w_, (float)swapchain_h_);
    XrMenuBridge::SetupImGui();

    if (backend_ == GraphicsBackend::OpenGLES) {
        if (!ImGui_ImplOpenGL3_Init("#version 300 es")) { LOGE("ImGui_ImplOpenGL3_Init failed"); return false; }
        glGenFramebuffers(1, &panel_fbo_);
        imgui_ready_ = panel_fbo_ != 0;
        LOGI("ImGui OpenGL ES init %s (fbo=%u)", imgui_ready_?"ok":"failed", panel_fbo_);
        return imgui_ready_;
    }

    ImGui_ImplVulkan_InitInfo vii{};
    vii.Instance                    = vk_instance_;
    vii.PhysicalDevice              = vk_physical_device_;
    vii.Device                      = vk_device_;
    vii.QueueFamily                 = vk_queue_family_index_;
    vii.Queue                       = vk_queue_;
    vii.DescriptorPool              = vk_descriptor_pool_;
    vii.DescriptorPoolSize          = 0;
    vii.MinImageCount               = 2;
    vii.ImageCount                  = (uint32_t)swapchain_images_.size();
    vii.PipelineInfoMain.RenderPass = vk_render_pass_;
    vii.PipelineInfoMain.Subpass    = 0;
    vii.PipelineInfoMain.MSAASamples= VK_SAMPLE_COUNT_1_BIT;
    vii.CheckVkResultFn             = CheckVkResult;
    vii.UseDynamicRendering         = false;
    if (!ImGui_ImplVulkan_Init(&vii)) { LOGE("ImGui_ImplVulkan_Init failed"); return false; }
    imgui_ready_ = true;
    LOGI("ImGui Vulkan init ok (images=%u)", (unsigned)swapchain_images_.size());
    return true;
}

void XrOverlay::SyncInput(XrTime display_time) {
    if (external_force_until_ > 0 && display_time >= external_force_until_) {
        external_force_until_ = 0;
        external_force_menu_  = false;
    }

    // the game binds the same control to several actions (one per interaction
    // profile / hand setup); only the action bound in the ACTIVE profile reports
    // isActive, so read them all and take the live one
    auto readFloatMax = [&](const std::vector<XrAction>& candidates, XrAction fallback, XrPath hand) -> float {
        float best = 0.0f;
        auto tryOne = [&](XrAction a) {
            if (a == XR_NULL_HANDLE) return;
            XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
            get.action        = a;
            get.subactionPath = hand;
            XrActionStateFloat st{XR_TYPE_ACTION_STATE_FLOAT};
            XrResult rc = pfnGetActionStateFloat_(session_,&get,&st);
            if (rc != XR_SUCCESS) {   // action was made without subaction paths
                get.subactionPath = XR_NULL_PATH;
                st = XrActionStateFloat{XR_TYPE_ACTION_STATE_FLOAT};
                rc = pfnGetActionStateFloat_(session_,&get,&st);
            }
            if (rc == XR_SUCCESS && st.isActive && st.currentState > best) best = st.currentState;
        };
        for (XrAction a : candidates) tryOne(a);
        if (std::find(candidates.begin(), candidates.end(), fallback) == candidates.end()) tryOne(fallback);
        return best;
    };

    // the game's OpenXR bindings mislabel hands across controller profiles, so the
    // Unity-side values from the game thread are the only hand-accurate source
    (void)readFloatMax;
    right_trigger_value_ = GameInputState::right_trigger.load();
    right_trigger_down_  = right_trigger_value_ > 0.6f;
    left_trigger_value_  = GameInputState::left_trigger.load();
    left_trigger_down_   = left_trigger_value_ > 0.6f;
    right_grip_          = GameInputState::right_grip.load();

    if (true) {
        bool menu_read_ok = false;
        bool a_down_scan  = false;
        auto tryBool = [&](XrAction a) {
            if (a == XR_NULL_HANDLE) return;
            XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
            get.action        = a;
            get.subactionPath = right_hand_path_;
            XrActionStateBoolean st{XR_TYPE_ACTION_STATE_BOOLEAN};
            XrResult rc = pfnGetActionStateBoolean_(session_,&get,&st);
            if (rc != XR_SUCCESS) {
                get.subactionPath = XR_NULL_PATH;
                st = XrActionStateBoolean{XR_TYPE_ACTION_STATE_BOOLEAN};
                rc = pfnGetActionStateBoolean_(session_,&get,&st);
            }
            if (rc == XR_SUCCESS) { menu_read_ok = true; if (st.isActive && st.currentState) a_down_scan = true; }
        };
        (void)tryBool;
        menu_read_ok = true;
        a_down_scan  = GameInputState::a_button.load();
        if (menu_read_ok) {
            const bool a_down = a_down_scan;

            if (a_down && !a_button_prev_ && a_hold_enabled_) {
                if (menu_visible_) { menu_toggled_ = false; external_force_menu_ = false; }
                else { menu_toggled_ = true; panel_pose_set_ = false; }
            }
            if (!a_hold_enabled_) menu_toggled_ = false;
            if (a_down && !a_button_prev_) {
                if (kLockMenuInPlace && menu_pinned_) {
                    menu_pinned_         = false;
                    menu_visible_        = false;
                    menu_tap_suppressed_ = true;
                }
            }

            if (!a_down && a_button_prev_ && kLockMenuInPlace && menu_visible_ && !menu_tap_suppressed_) {
                menu_pinned_ = true;
            }

            if (!a_down) menu_tap_suppressed_ = false;

            if (!kLockMenuInPlace) {
                menu_pinned_         = false;
                menu_tap_suppressed_ = false;
            }

            a_button_prev_ = a_down;

            if (!MenuState::panelAllowed.load()) {
                menu_toggled_ = false;
                external_force_menu_ = false;
            }
            const bool held_open = a_hold_enabled_ && (MenuState::holdToOpen.load() ? a_down : menu_toggled_);
            const bool grip_fb   = kEnableGripFallback && (right_grip_ > 0.35f);
            menu_visible_ = kForceMenuVisible || external_force_menu_ || held_open
                            || grip_fb || (kLockMenuInPlace && menu_pinned_);
        }
    } else {
        const bool grip_fb = kEnableGripFallback && (right_grip_ > 0.35f);
        menu_visible_ = kForceMenuVisible || external_force_menu_ || grip_fb
                        || (kLockMenuInPlace && menu_pinned_);
    }

    last_display_time_ = display_time;
    auto locateBest = [&](const std::vector<XrSpace>& spaces, XrSpace fallback, XrPosef& outPose) -> bool {
        auto tryOne = [&](XrSpace s) -> bool {
            if (!s || !app_space_) return false;
            XrSpaceLocation l{XR_TYPE_SPACE_LOCATION};
            if (pfnLocateSpace_(s, app_space_, display_time, &l) != XR_SUCCESS) return false;
            if (!(l.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
                !(l.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) return false;
            outPose = l.pose;
            return true;
        };
        for (XrSpace s : spaces) if (tryOne(s)) return true;
        if (std::find(spaces.begin(), spaces.end(), fallback) == spaces.end() && tryOne(fallback)) return true;
        return false;
    };
    // aim-pose spaces point where the player points; grip spaces are tilted along
    // the handle, so only use them when no aim space tracks
    left_pose_valid_  = locateBest(left_aim_spaces_,  XR_NULL_HANDLE, left_pose_)
                     || locateBest(left_spaces_,  left_space_,  left_pose_);
    right_pose_valid_ = locateBest(right_aim_spaces_, XR_NULL_HANDLE, right_pose_)
                     || locateBest(right_spaces_, right_space_, right_pose_);

    right_thumbstick_y_ = 0.0f;
    if (pfnGetActionStateVector2f_) {
        auto tryStick = [&](XrAction a) {
            if (a == XR_NULL_HANDLE || right_thumbstick_y_ != 0.0f) return;
            XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
            get.action        = a;
            get.subactionPath = right_hand_path_;
            XrActionStateVector2f st{XR_TYPE_ACTION_STATE_VECTOR2F};
            XrResult rc = pfnGetActionStateVector2f_(session_,&get,&st);
            if (rc != XR_SUCCESS) {
                get.subactionPath = XR_NULL_PATH;
                st = XrActionStateVector2f{XR_TYPE_ACTION_STATE_VECTOR2F};
                rc = pfnGetActionStateVector2f_(session_,&get,&st);
            }
            if (rc == XR_SUCCESS && st.isActive) right_thumbstick_y_ = st.currentState.y;
        };
        for (XrAction a : thumbstick_actions_) tryStick(a);
        if (std::find(thumbstick_actions_.begin(), thumbstick_actions_.end(), game_right_thumbstick_) == thumbstick_actions_.end()) tryStick(game_right_thumbstick_);
    }

    if (right_pose_valid_) {
        auto fwd = RotateVec(right_pose_.orientation, {0.f, 0.f, -1.f});
        XRControllerState::right_pos[0]  = right_pose_.position.x;
        XRControllerState::right_pos[1]  = right_pose_.position.y;
        XRControllerState::right_pos[2]  = right_pose_.position.z;
        XRControllerState::right_dir[0]  = fwd[0];
        XRControllerState::right_dir[1]  = fwd[1];
        XRControllerState::right_dir[2]  = fwd[2];
        XRControllerState::right_grip    = right_grip_;
        XRControllerState::right_trigger = right_trigger_value_;
        XRControllerState::right_valid   = true;
    } else {
        XRControllerState::right_valid   = false;
    }

    static bool logged_first = false;
    if (!logged_first) {
        LOGI("SyncInput first: R-trig=%.2f L-trig=%.2f grip=%.2f menu=%d left=%d right=%d",
             right_trigger_value_, left_trigger_value_, right_grip_,
             menu_visible_?1:0, left_pose_valid_?1:0, right_pose_valid_?1:0);
        logged_first = true;
    }
}

XrPosef XrOverlay::KeyboardOffset() const {
    const float ang = -0.75f;
    XrPosef off{{std::sin(ang * 0.5f), 0.0f, 0.0f, std::cos(ang * 0.5f)}, {0.0f, -(PanelHeight() * 0.5f + KbHeight() * 0.5f + 0.012f), 0.05f}};
    return off;
}

void XrOverlay::UpdatePanelPose() {
    UpdateMenuPose();
    kb_pose_ = PoseMul(panel_pose_, KeyboardOffset());
}

void XrOverlay::UpdateMenuPose() {
    { static int pc = 0; if ((pc++ % 60) == 0) LOGD("POSE docked=%d set=%d vis=%d", docked_.load()?1:0, panel_pose_set_?1:0, menu_visible_?1:0); }
    if (!menu_visible_) return;
    if (kLockMenuInPlace && menu_pinned_) return;
    if (!docked_ && panel_pose_set_) return;
    panel_pose_set_ = true;

    const bool dock_right = MenuState::rightHanded.load();
    const bool dock_valid = dock_right ? right_pose_valid_ : left_pose_valid_;
    const XrPosef dock_pose = dock_right ? right_pose_ : left_pose_;
    if (dock_valid) {
        XrSpaceLocation hl{XR_TYPE_SPACE_LOCATION};
        const bool headOk = view_space_ && app_space_ &&
            pfnLocateSpace_(view_space_, app_space_, last_display_time_, &hl) == XR_SUCCESS &&
            (hl.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
        if (headOk) {
            const XrVector3f hand = dock_pose.position, head = hl.pose.position;
            auto norm = [](float v[3]) { float l = std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]); if (l < 1e-5f) l = 1.0f; v[0] /= l; v[1] /= l; v[2] /= l; };
            float d[3] = {head.x - hand.x, head.y - hand.y, head.z - hand.z};
            norm(d);
            const float dist = -0.05f;
            XrVector3f pos{hand.x + d[0]*dist, hand.y + d[1]*dist + 0.03f, hand.z + d[2]*dist};
            float n[3] = {head.x - pos.x, 0.0f, head.z - pos.z};
            norm(n);
            { const float tilt = 0.45f; n[0] *= std::cos(tilt); n[2] *= std::cos(tilt); n[1] = std::sin(tilt); }
            float r[3] = {n[2], 0.0f, -n[0]};
            norm(r);
            float u[3] = {n[1]*r[2] - n[2]*r[1], n[2]*r[0] - n[0]*r[2], n[0]*r[1] - n[1]*r[0]};
            const float m00 = r[0], m01 = u[0], m02 = n[0], m10 = r[1], m11 = u[1], m12 = n[1], m20 = r[2], m21 = u[2], m22 = n[2];
            XrQuaternionf q;
            const float tr = m00 + m11 + m22;
            if (tr > 0.0f) { float s = std::sqrt(tr + 1.0f) * 2.0f; q.w = 0.25f*s; q.x = (m21 - m12)/s; q.y = (m02 - m20)/s; q.z = (m10 - m01)/s; }
            else if (m00 > m11 && m00 > m22) { float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f; q.w = (m21 - m12)/s; q.x = 0.25f*s; q.y = (m01 + m10)/s; q.z = (m02 + m20)/s; }
            else if (m11 > m22) { float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f; q.w = (m02 - m20)/s; q.x = (m01 + m10)/s; q.y = 0.25f*s; q.z = (m12 + m21)/s; }
            else { float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f; q.w = (m10 - m01)/s; q.x = (m02 + m20)/s; q.y = (m12 + m21)/s; q.z = 0.25f*s; }
            {
                const auto fwd = RotateVec(hl.pose.orientation, {0.0f, 0.0f, -1.0f});
                float vx = pos.x - head.x, vy = pos.y - head.y, vz = pos.z - head.z;
                float dist3 = std::sqrt(vx*vx + vy*vy + vz*vz);
                float horiz = std::sqrt(vx*vx + vz*vz);
                float fl = std::sqrt(fwd[0]*fwd[0] + fwd[2]*fwd[2]);
                if (dist3 > 0.05f && horiz > 0.01f && fl > 0.01f) {
                    float yawV = std::atan2(vx, -vz), yawF = std::atan2(fwd[0], -fwd[2]);
                    float d = yawV - yawF;
                    while (d > 3.14159265f) d -= 6.2831853f;
                    while (d < -3.14159265f) d += 6.2831853f;
                    const float maxYaw = 0.30f;
                    d = std::max(-maxYaw, std::min(maxYaw, d));
                    float yaw = yawF + d;
                    float pitch = std::atan2(vy, horiz);
                    pitch = std::max(-0.55f, std::min(0.12f, pitch));
                    float h2 = dist3 * std::cos(pitch);
                    pos.x = head.x + std::sin(yaw) * h2;
                    pos.z = head.z - std::cos(yaw) * h2;
                    pos.y = head.y + dist3 * std::sin(pitch);
                    float n2[3] = {head.x - pos.x, 0.0f, head.z - pos.z};
                    norm(n2);
                    { const float tilt = 0.45f; n2[0] *= std::cos(tilt); n2[2] *= std::cos(tilt); n2[1] = std::sin(tilt); }
                    float r2[3] = {n2[2], 0.0f, -n2[0]};
                    norm(r2);
                    float u2[3] = {n2[1]*r2[2] - n2[2]*r2[1], n2[2]*r2[0] - n2[0]*r2[2], n2[0]*r2[1] - n2[1]*r2[0]};
                    const float a00 = r2[0], a01 = u2[0], a02 = n2[0], a10 = r2[1], a11 = u2[1], a12 = n2[1], a20 = r2[2], a21 = u2[2], a22 = n2[2];
                    const float t2 = a00 + a11 + a22;
                    if (t2 > 0.0f) { float s = std::sqrt(t2 + 1.0f) * 2.0f; q.w = 0.25f*s; q.x = (a21 - a12)/s; q.y = (a02 - a20)/s; q.z = (a10 - a01)/s; }
                    else if (a00 > a11 && a00 > a22) { float s = std::sqrt(1.0f + a00 - a11 - a22) * 2.0f; q.w = (a21 - a12)/s; q.x = 0.25f*s; q.y = (a01 + a10)/s; q.z = (a02 + a20)/s; }
                    else if (a11 > a22) { float s = std::sqrt(1.0f + a11 - a00 - a22) * 2.0f; q.w = (a02 - a20)/s; q.x = (a01 + a10)/s; q.y = 0.25f*s; q.z = (a12 + a21)/s; }
                    else { float s = std::sqrt(1.0f + a22 - a00 - a11) * 2.0f; q.w = (a10 - a01)/s; q.x = (a02 + a20)/s; q.y = (a12 + a21)/s; q.z = 0.25f*s; }
                }
            }
            panel_pose_.position = pos;
            panel_pose_.orientation = q;
        } else {
            XrPosef off{{0.0f,0.0f,0.0f,1.0f},{0.10f, 0.08f,-0.36f}};
            panel_pose_ = PoseMul(dock_pose, off);
        }
    } else if (right_pose_valid_) {
        XrPosef off{{0.0f,0.0f,0.0f,1.0f},{0.020f,0.02f,-0.22f}};
        panel_pose_ = PoseMul(right_pose_, off);
    } else {
        XrSpaceLocation hl{XR_TYPE_SPACE_LOCATION};
        if (view_space_ && app_space_ &&
            pfnLocateSpace_(view_space_, app_space_, last_display_time_, &hl) == XR_SUCCESS &&
            (hl.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
            const auto fwd = RotateVec(hl.pose.orientation, {0.0f, 0.0f, -1.0f});
            panel_pose_.position = {hl.pose.position.x + fwd[0]*0.6f,
                                    hl.pose.position.y + fwd[1]*0.6f - 0.08f,
                                    hl.pose.position.z + fwd[2]*0.6f};
            panel_pose_.orientation = hl.pose.orientation;
        } else {
            panel_pose_            = kIdentityPose;
            panel_pose_.position.z = -0.6f;
        }
    }
}

XrOverlay::RayHit XrOverlay::IntersectPanel(const XrPosef& pose, const XrPosef& panel, float widthM, float heightM) const {
    RayHit out{};
    const auto origin  = std::array<float,3>{pose.position.x, pose.position.y, pose.position.z};
    const auto ray_dir = RotateVec(pose.orientation, {0.0f,0.0f,-1.0f});

    const auto pr = RotateVec(panel.orientation, {1.0f,0.0f,0.0f});
    const auto pu = RotateVec(panel.orientation, {0.0f,1.0f,0.0f});
    const auto pn = RotateVec(panel.orientation, {0.0f,0.0f,1.0f});
    const auto pc = std::array<float,3>{panel.position.x, panel.position.y, panel.position.z};

    const float denom = ray_dir[0]*pn[0]+ray_dir[1]*pn[1]+ray_dir[2]*pn[2];
    if (std::abs(denom) < 1e-5f) return out;

    const auto tp = std::array<float,3>{pc[0]-origin[0], pc[1]-origin[1], pc[2]-origin[2]};
    const float t  = (tp[0]*pn[0]+tp[1]*pn[1]+tp[2]*pn[2]) / denom;
    if (t <= 0.0f) return out;

    const auto hit = std::array<float,3>{origin[0]+ray_dir[0]*t, origin[1]+ray_dir[1]*t, origin[2]+ray_dir[2]*t};
    const auto d   = std::array<float,3>{hit[0]-pc[0], hit[1]-pc[1], hit[2]-pc[2]};
    const float x  = d[0]*pr[0]+d[1]*pr[1]+d[2]*pr[2];
    const float y  = d[0]*pu[0]+d[1]*pu[1]+d[2]*pu[2];

    const float hw = widthM*0.5f, hh = heightM*0.5f;
    if (x<-hw||x>hw||y<-hh||y>hh) return out;

    out.hit = true;
    out.u   = (x+hw)/widthM;
    out.v   = 1.0f - ((y+hh)/heightM);
    out.t   = t;
    return out;
}

XrOverlay::RayHit XrOverlay::IntersectPoseWithPanel(const XrPosef& pose) const {
    RayHit best = IntersectPanel(pose, panel_pose_, PanelWidth(), PanelHeight());
    best.panel = 0;
    if (keyboard_visible_) {
        RayHit k = IntersectPanel(pose, kb_pose_, KbWidth(), KbHeight());
        k.panel = 1;
        if (k.hit && (!best.hit || k.t < best.t)) return k;
    }
    return best;
}

void XrOverlay::UpdateImGuiIO() {
    ImGuiIO& io = ImGui::GetIO();
    {
        static auto last = std::chrono::steady_clock::now();
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        io.DeltaTime = dt < 0.0005f ? 0.0005f : (dt > 0.1f ? 0.1f : dt);
    }
    io.DisplaySize = ImVec2((float)swapchain_w_, (float)swapchain_h_);
    if (std::fabs(right_thumbstick_y_) > 0.2f) io.AddMouseWheelEvent(0.0f, right_thumbstick_y_ * io.DeltaTime * 22.0f);

    RayHit right_hit = right_pose_valid_ ? IntersectPoseWithPanel(right_pose_) : RayHit{};
    RayHit left_hit  = left_pose_valid_  ? IntersectPoseWithPanel(left_pose_)  : RayHit{};

    {
        static auto lastLog = std::chrono::steady_clock::now();
        auto nowLog = std::chrono::steady_clock::now();
        if (std::chrono::duration<float>(nowLog - lastLog).count() > 1.0f) {
            lastLog = nowLog;
            LOGI("CursorState owner=%s lv=%d rv=%d LT=%.2f RT=%.2f lhit=%d rhit=%d spacesL=%d spacesR=%d",
                 cursor_hand_ == ActiveHand::Right ? "R" : "L",
                 left_pose_valid_ ? 1 : 0, right_pose_valid_ ? 1 : 0,
                 left_trigger_value_, right_trigger_value_,
                 left_hit.hit ? 1 : 0, right_hit.hit ? 1 : 0,
                 (int)left_spaces_.size(), (int)right_spaces_.size());
        }
    }

    if (cursor_hand_ == ActiveHand::Right) {
        if (left_trigger_down_ && left_hit.hit) {
            cursor_hand_ = ActiveHand::Left;
            LOGI("Cursor ownership -> LEFT (trigger steal)");
        }
    } else {
        if (right_trigger_down_ && right_hit.hit) {
            cursor_hand_ = ActiveHand::Right;
            LOGI("Cursor ownership -> RIGHT (trigger steal)");
        }
    }

    const bool    use_right    = (cursor_hand_ == ActiveHand::Right);
    const RayHit& active_hit   = use_right ? right_hit : left_hit;
    const bool    active_trigger = use_right ? right_trigger_down_ : left_trigger_down_;

    cursor_on_panel_ = active_hit.hit;
    active_click_    = active_trigger && cursor_on_panel_ && menu_visible_;
    MenuState::cursorOnPanel = cursor_on_panel_ && menu_visible_;

    if (cursor_on_panel_) {
        cursor_px_  = active_hit.u * (float)swapchain_w_;
        cursor_py_  = active_hit.panel == 0 ? active_hit.v * kMenuPx : kMenuPx + active_hit.v * kKbPx;
        io.MousePos = ImVec2(cursor_px_, cursor_py_);
    } else {
        io.MousePos = ImVec2(-FLT_MAX, -FLT_MAX);
    }

    io.MouseDown[0] = active_click_;
}

void XrOverlay::DrawImGuiContent() {
    XrMenuBridge::DrawOnRenderThread((float)swapchain_w_, (float)swapchain_h_);
}

bool XrOverlay::IsMenuVisible() { return menu_visible_; }

void XrOverlay::RenderPanel() {
    if (backend_ == GraphicsBackend::OpenGLES) {
        static bool logged = false;
        if (!logged) { LOGI("RenderPanel: OpenGLES path"); logged=true; }

        uint32_t idx=0;
        XrSwapchainImageAcquireInfo acq{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XrResult rc = pfnAcquireSwapchainImage_(swapchain_,&acq,&idx);
        if (rc!=XR_SUCCESS){ LogXrFail("Acquire(GLES)",rc); return; }
        XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wi.timeout = XR_INFINITE_DURATION;
        rc = pfnWaitSwapchainImage_(swapchain_,&wi);
        if (rc!=XR_SUCCESS){ LogXrFail("Wait(GLES)",rc); return; }

        const GLuint tex = swapchain_images_gles_[idx].image;
        glBindFramebuffer(GL_FRAMEBUFFER, panel_fbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
        glViewport(0,0,swapchain_w_,swapchain_h_);
        glDisable(GL_DEPTH_TEST);
        glClearColor(menu_bg_color_[0],menu_bg_color_[1],menu_bg_color_[2],menu_bg_color_[3]);
        glClear(GL_COLOR_BUFFER_BIT);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui::NewFrame();
        DrawImGuiContent();
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glBindFramebuffer(GL_FRAMEBUFFER,0);
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        rc = pfnReleaseSwapchainImage_(swapchain_,&rel);
        if (rc!=XR_SUCCESS) LogXrFail("Release(GLES)",rc);
        return;
    }

    static bool logged_vk = false;
    if (!logged_vk){ LOGI("RenderPanel: Vulkan path"); logged_vk=true; }

    uint32_t idx=0;
    XrSwapchainImageAcquireInfo acq{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrResult rc = pfnAcquireSwapchainImage_(swapchain_,&acq,&idx);
    if (rc!=XR_SUCCESS){ LogXrFail("Acquire(VK)",rc); return; }
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout = XR_INFINITE_DURATION;
    rc = pfnWaitSwapchainImage_(swapchain_,&wi);
    if (rc!=XR_SUCCESS){ LogXrFail("Wait(VK)",rc); return; }

    VkCommandBuffer cmd = command_buffers_[idx];
    vkWaitForFences(vk_device_,1,&fences_[idx],VK_TRUE,UINT64_MAX);
    vkResetCommandBuffer(cmd,0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd,&bi)!=VK_SUCCESS){ LOGE("vkBeginCommandBuffer failed"); return; }

    VkClearValue cv{};
    cv.color.float32[0]=menu_bg_color_[0]; cv.color.float32[1]=menu_bg_color_[1];
    cv.color.float32[2]=menu_bg_color_[2]; cv.color.float32[3]=menu_bg_color_[3];
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rp.renderPass=vk_render_pass_; rp.framebuffer=framebuffers_[idx];
    rp.renderArea.offset={0,0};
    rp.renderArea.extent={(uint32_t)swapchain_w_,(uint32_t)swapchain_h_};
    rp.clearValueCount=1; rp.pClearValues=&cv;
    vkCmdBeginRenderPass(cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);

    ImGui_ImplVulkan_NewFrame();
    ImGui::NewFrame();
    DrawImGuiContent();
    ImGui::Render();
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),cmd);

    vkCmdEndRenderPass(cmd);
    if (vkEndCommandBuffer(cmd)!=VK_SUCCESS){ LOGE("vkEndCommandBuffer failed"); return; }
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount=1; si.pCommandBuffers=&cmd;
    vkResetFences(vk_device_,1,&fences_[idx]);
    if (vkQueueSubmit(vk_queue_,1,&si,fences_[idx])!=VK_SUCCESS){ LOGE("vkQueueSubmit failed"); return; }

    XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    rc = pfnReleaseSwapchainImage_(swapchain_,&rel);
    if (rc!=XR_SUCCESS) LogXrFail("Release(VK)",rc);
}

void XrOverlay::OnFrame(XrTime display_time,
                        const XrFrameEndInfo* src, XrFrameEndInfo* dst) {
    std::scoped_lock<std::mutex> lk(lock_);
    static int skip_budget = 24;
    if (!src||!dst)    { if(skip_budget-->0) LOGE("OnFrame: null frame info"); return; }
    if (!session_)     { if(skip_budget-->0) LOGE("OnFrame: no session");      return; }
    if (!imgui_ready_) { if(skip_budget-->0) LOGE("OnFrame: imgui not ready"); return; }

    static bool lf=false;
    if (!lf){ LOGI("OnFrame active: dt=%lld layers=%u",(long long)display_time,src->layerCount); lf=true; }

    SyncInput(display_time);

    static int fl=120;
    if (fl-->0) LOGD("OnFrame menu=%d R-trig=%.2f grip=%.2f lv=%d rv=%d",
                     menu_visible_?1:0, right_trigger_value_, right_grip_,
                     left_pose_valid_?1:0, right_pose_valid_?1:0);

    XrMenuBridge::SetOverlayVisible(menu_visible_);
    MenuState::panelOpen = menu_visible_;
    if (!menu_visible_) MenuState::cursorOnPanel = false;
    const MenuState::Size anim = MenuState::Animate(menu_visible_);
    const bool hud = !anim.visible && MenuState::hudWanted.load();
    MenuState::hudMode = hud;
    if (!anim.visible && !hud) {
        hud_before_ = false;
        return;
    }

    UpdatePanelPose();
    const auto frame_time = std::chrono::steady_clock::now();
    if (!hud || !hud_before_ || !panel_drawn_ || frame_time >= next_hud_draw_) {
        next_hud_draw_ = frame_time + std::chrono::milliseconds(80);
        UpdateImGuiIO();
        ImGui::GetIO().MouseDrawCursor = !hud;
        if (hud) ImGui::GetIO().MousePos = ImVec2(-FLT_MAX, -FLT_MAX);
        RenderPanel();
        panel_drawn_ = true;
    }
    hud_before_ = hud;

    quad_layer_ = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad_layer_.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    if (!docked_ && panel_pose_set_) {
        quad_layer_.space = app_space_;
        quad_layer_.pose  = panel_pose_;
    } else if (!left_pose_valid_ && !right_pose_valid_ && view_space_) {
        quad_layer_.space     = view_space_;
        quad_layer_.pose      = kIdentityPose;
        quad_layer_.pose.position.z = -0.55f;
    } else {
        quad_layer_.space = app_space_;
        quad_layer_.pose  = panel_pose_;
    }
    quad_layer_.eyeVisibility               = XR_EYE_VISIBILITY_BOTH;
    quad_layer_.subImage.swapchain          = swapchain_;
    quad_layer_.subImage.imageRect.offset   = {0,0};
    quad_layer_.subImage.imageRect.extent   = {swapchain_w_,(int32_t)kMenuPx};
    quad_layer_.subImage.imageArrayIndex    = 0;
    quad_layer_.size = {PanelWidth() * anim.x, PanelHeight() * anim.y};
    if (hud && view_space_) {
        quad_layer_.space = view_space_;
        quad_layer_.pose = kIdentityPose;
        quad_layer_.pose.position.z = -1.0f;
        quad_layer_.size = {0.9f, 0.9f * kMenuPx / 1280.0f};
    }

    // while the physical holdable menu is out, the overlay quads stay hidden
    const bool holdable_hidden = g_holdableMenu.load(std::memory_order_relaxed);
    layers_cache_.clear();
    for (uint32_t i=0;i<src->layerCount;++i) layers_cache_.push_back(src->layers[i]);
    if (!holdable_hidden) layers_cache_.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad_layer_));
    keyboard_visible_ = keyboard_wanted_.load() && menu_visible_ && !holdable_hidden;
    if (keyboard_visible_) {
        kb_layer_ = quad_layer_;
        kb_layer_.pose = (quad_layer_.space == app_space_) ? kb_pose_ : PoseMul(quad_layer_.pose, KeyboardOffset());
        kb_layer_.subImage.imageRect.offset = {0,(int32_t)kMenuPx};
        kb_layer_.subImage.imageRect.extent = {swapchain_w_,(int32_t)kKbPx};
        kb_layer_.size = {KbWidth(),KbHeight()};
        layers_cache_.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader*>(&kb_layer_));
    }
    dst->layerCount = (uint32_t)layers_cache_.size();
    dst->layers     = layers_cache_.data();
}

void XrOverlay::OnSuggestBindings(XrInstance instance,
                                  const XrInteractionProfileSuggestedBinding* info,
                                  PFN_xrStringToPath stringToPath) {
    std::scoped_lock<std::mutex> lk(lock_);
    if (!info||!stringToPath) return;

    if (match_trigger_ == XR_NULL_PATH) {
        stringToPath(instance,"/user/hand/right/input/trigger/value",&match_trigger_);
        stringToPath(instance,"/user/hand/left/input/trigger/value", &match_trigger_left_);
        stringToPath(instance,"/user/hand/right/input/squeeze/value",&match_grip_);
        stringToPath(instance,"/user/hand/right/input/a/click",      &match_menu_);
        stringToPath(instance,"/user/hand/left/input/grip/pose",     &match_left_grip_pose_);
        stringToPath(instance,"/user/hand/left/input/aim/pose",      &match_left_aim_pose_);
        stringToPath(instance,"/user/hand/right/input/grip/pose",    &match_right_grip_pose_);
        stringToPath(instance,"/user/hand/right/input/aim/pose",     &match_right_aim_pose_);
        stringToPath(instance,"/user/hand/right/input/thumbstick",   &match_right_thumbstick_);
        stringToPath(instance,"/user/hand/left",                     &left_hand_path_);
        stringToPath(instance,"/user/hand/right",                    &right_hand_path_);
        LOGI("OnSuggestBindings: paths resolved");
    }

    auto remember = [](std::vector<XrAction>& list, XrAction a) {
        if (a && std::find(list.begin(), list.end(), a) == list.end()) list.push_back(a);
    };
    for (uint32_t i=0;i<info->countSuggestedBindings;++i) {
        const XrPath   path   = info->suggestedBindings[i].binding;
        const XrAction action = info->suggestedBindings[i].action;
        if      (path==match_trigger_)      { remember(trigger_right_actions_, action); if (!game_trigger_) { game_trigger_=action; LOGI("found trigger"); } }
        else if (path==match_trigger_left_) { remember(trigger_left_actions_,  action); }
        else if (path==match_grip_)         { remember(grip_right_actions_,    action); if (!game_grip_)    { game_grip_   =action; LOGI("found grip"); } }
        else if (path==match_menu_)         { remember(menu_actions_,          action); if (!game_menu_)    { game_menu_   =action; LOGI("found menu(A)"); } }
        else if (path==match_left_grip_pose_||path==match_left_aim_pose_)
        { remember(pose_left_actions_, action); if (path==match_left_aim_pose_) remember(pose_left_aim_actions_, action);
          if (!game_left_pose_) { game_left_pose_=action; LOGI("found left pose"); } }
        else if (path==match_right_grip_pose_||path==match_right_aim_pose_)
        { remember(pose_right_actions_, action); if (path==match_right_aim_pose_) remember(pose_right_aim_actions_, action);
          if (!game_right_pose_) { game_right_pose_=action; LOGI("found right pose"); } }
        else if (path==match_right_thumbstick_)
        { remember(thumbstick_actions_, action); if (!game_right_thumbstick_) { game_right_thumbstick_=action; LOGI("found right thumbstick"); } }
    }
}

void XrOverlay::OnActionSpaceCreated(const XrActionSpaceCreateInfo* info, XrSpace space) {
    std::scoped_lock<std::mutex> lk(lock_);
    if (!info || !space) return;
    auto inList = [](const std::vector<XrAction>& v, XrAction a) { return std::find(v.begin(), v.end(), a) != v.end(); };
    const bool leftAct  = info->action && inList(pose_left_actions_,  info->action);
    const bool rightAct = info->action && inList(pose_right_actions_, info->action);
    if (!leftAct && !rightAct) return;
    auto rememberSpace = [](std::vector<XrSpace>& v, XrSpace s) {
        if (std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s);
    };
    const bool leftAim  = leftAct  && inList(pose_left_aim_actions_,  info->action);
    const bool rightAim = rightAct && inList(pose_right_aim_actions_, info->action);
    if (info->subactionPath==left_hand_path_ && left_hand_path_) {
        rememberSpace(left_spaces_, space);
        if (leftAim) rememberSpace(left_aim_spaces_, space);
        if (!left_space_) { left_space_=space; LOGI("left hand space=%p aim=%d",(void*)space,leftAim?1:0); }
    } else if (info->subactionPath==right_hand_path_ && right_hand_path_) {
        rememberSpace(right_spaces_, space);
        if (rightAim) rememberSpace(right_aim_spaces_, space);
        if (!right_space_) { right_space_=space; LOGI("right hand space=%p aim=%d",(void*)space,rightAim?1:0); }
    } else if (info->subactionPath==XR_NULL_PATH) {
        if (leftAct)  { rememberSpace(left_spaces_, space);  if (leftAim)  rememberSpace(left_aim_spaces_, space);
                        if (!left_space_)  { left_space_ =space; LOGI("left space (no subaction)"); } }
        if (rightAct) { rememberSpace(right_spaces_, space); if (rightAim) rememberSpace(right_aim_spaces_, space);
                        if (!right_space_) { right_space_=space; LOGI("right space (no subaction)"); } }
    }
}

std::array<float,3> XrOverlay::RotateVec(const XrQuaternionf& q, const std::array<float,3>& v) {
    const XrQuaternionf p{v[0],v[1],v[2],0.0f};
    const XrQuaternionf qi{-q.x,-q.y,-q.z,q.w};
    const XrQuaternionf r = QuatMul(QuatMul(q,p),qi);
    return {r.x, r.y, r.z};
}

XrQuaternionf XrOverlay::QuatMul(const XrQuaternionf& a, const XrQuaternionf& b) {
    return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
            a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
            a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,
            a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}

XrPosef XrOverlay::PoseMul(const XrPosef& a, const XrPosef& b) {
    const auto p = RotateVec(a.orientation,{b.position.x,b.position.y,b.position.z});
    XrPosef out{};
    out.orientation = QuatMul(a.orientation,b.orientation);
    out.position    = {a.position.x+p[0], a.position.y+p[1], a.position.z+p[2]};
    return out;
}