#include "XrHook.hpp"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>

#include <dobby.h>
#include "XrCommon.hpp"
#include "XrHands.hpp"
#include "XrOverlay.hpp"

namespace {
    PFN_xrGetInstanceProcAddr g_originalGetInstanceProcAddr = nullptr;

    PFN_xrCreateSession g_originalCreateSession = nullptr;
    PFN_xrDestroySession g_originalDestroySession = nullptr;
    PFN_xrEndFrame g_originalEndFrame = nullptr;
    PFN_xrSuggestInteractionProfileBindings g_originalSuggestBindings = nullptr;
    PFN_xrCreateActionSpace g_originalCreateActionSpace = nullptr;
    PFN_xrStringToPath g_originalStringToPath = nullptr;

    bool g_installed = false;
    bool g_attempted = false;

    void* ResolveLoaderSymbol() {
        void* target = DobbySymbolResolver(nullptr, "xrGetInstanceProcAddr");
        if (target) return target;

        target = DobbySymbolResolver("libopenxr_loader.so", "xrGetInstanceProcAddr");
        if (target) return target;

        void* handle = dlopen("libopenxr_loader.so", RTLD_NOW | RTLD_NOLOAD);
        if (!handle) handle = dlopen("libopenxr_loader.so", RTLD_NOW);
        if (handle) {
            target = dlsym(handle, "xrGetInstanceProcAddr");
            if (target) return target;
        }

        return dlsym(RTLD_DEFAULT, "xrGetInstanceProcAddr");
    }

    XrResult XRAPI_PTR HookedCreateSession(
        XrInstance instance,
        const XrSessionCreateInfo* create_info,
        XrSession* session) {
        if (!g_originalCreateSession) return XR_ERROR_FUNCTION_UNSUPPORTED;
        const XrResult rc = g_originalCreateSession(instance, create_info, session);
        if (rc == XR_SUCCESS && session && *session) {
            const XrSystemId system_id = create_info ? create_info->systemId : XR_NULL_SYSTEM_ID;
            XrOverlay::Get().OnSessionCreated(instance, *session, system_id, g_originalGetInstanceProcAddr, create_info);
            XrHands::OnSession(instance, *session, g_originalGetInstanceProcAddr);
        }
        return rc;
    }

    XrResult XRAPI_PTR HookedDestroySession(XrSession session) {
        XrOverlay::Get().OnSessionDestroyed(session);
        XrHands::OnSessionEnd();
        if (!g_originalDestroySession) return XR_ERROR_FUNCTION_UNSUPPORTED;
        return g_originalDestroySession(session);
    }

    void ReportCost(std::chrono::steady_clock::time_point start) {
        using Milliseconds = std::chrono::duration<double, std::milli>;
        static double total = 0.0;
        static int frames = 0;
        static auto since = start;
        const auto end = std::chrono::steady_clock::now();
        total += Milliseconds(end - start).count();
        ++frames;
        const double elapsed = Milliseconds(end - since).count();
        if (elapsed < 5000.0) return;
        LOGI("overlay cost: %.2f ms a frame at %.0f fps", total / frames, frames * 1000.0 / elapsed);
        total = 0.0;
        frames = 0;
        since = end;
    }

    XrResult XRAPI_PTR HookedEndFrame(XrSession session, const XrFrameEndInfo* frame_end_info) {
        if (!g_originalEndFrame || !frame_end_info) return XR_ERROR_FUNCTION_UNSUPPORTED;
        XrFrameEndInfo patched = *frame_end_info;
        const auto start = std::chrono::steady_clock::now();
        XrOverlay::Get().OnFrame(frame_end_info->displayTime, frame_end_info, &patched);
        ReportCost(start);
        return g_originalEndFrame(session, &patched);
    }

    XrResult XRAPI_PTR HookedSuggestBindings(
        XrInstance instance,
        const XrInteractionProfileSuggestedBinding* suggested_bindings) {
        if (!g_originalSuggestBindings) return XR_ERROR_FUNCTION_UNSUPPORTED;
        if (g_originalGetInstanceProcAddr && !g_originalStringToPath && instance != XR_NULL_HANDLE) {
            PFN_xrVoidFunction fn = nullptr;
            if (g_originalGetInstanceProcAddr(instance, "xrStringToPath", &fn) == XR_SUCCESS) {
                g_originalStringToPath = reinterpret_cast<PFN_xrStringToPath>(fn);
            }
        }
        if (g_originalStringToPath) {
            XrOverlay::Get().OnSuggestBindings(instance, suggested_bindings, g_originalStringToPath);
            XrHands::OnBindings(instance, suggested_bindings, g_originalStringToPath);
        }
        return g_originalSuggestBindings(instance, suggested_bindings);
    }

    XrResult XRAPI_PTR HookedCreateActionSpace(
        XrSession session,
        const XrActionSpaceCreateInfo* create_info,
        XrSpace* space) {
        if (!g_originalCreateActionSpace) return XR_ERROR_FUNCTION_UNSUPPORTED;
        const XrResult rc = g_originalCreateActionSpace(session, create_info, space);
        if (rc == XR_SUCCESS && create_info && space && *space != XR_NULL_HANDLE) {
            XrOverlay::Get().OnActionSpaceCreated(create_info, *space);
            XrHands::OnSpace(create_info, *space);
        }
        return rc;
    }

    XrResult XRAPI_PTR HookedGetInstanceProcAddr(
        XrInstance instance,
        const char* name,
        PFN_xrVoidFunction* function) {
        if (!g_originalGetInstanceProcAddr) return XR_ERROR_FUNCTION_UNSUPPORTED;
        const XrResult rc = g_originalGetInstanceProcAddr(instance, name, function);
        if (rc != XR_SUCCESS || !function || !name) return rc;

        if (std::strcmp(name, "xrCreateSession") == 0) {
            g_originalCreateSession = reinterpret_cast<PFN_xrCreateSession>(*function);
            *function = reinterpret_cast<PFN_xrVoidFunction>(HookedCreateSession);
        } else if (std::strcmp(name, "xrDestroySession") == 0) {
            g_originalDestroySession = reinterpret_cast<PFN_xrDestroySession>(*function);
            *function = reinterpret_cast<PFN_xrVoidFunction>(HookedDestroySession);
        } else if (std::strcmp(name, "xrEndFrame") == 0) {
            g_originalEndFrame = reinterpret_cast<PFN_xrEndFrame>(*function);
            *function = reinterpret_cast<PFN_xrVoidFunction>(HookedEndFrame);
        } else if (std::strcmp(name, "xrSuggestInteractionProfileBindings") == 0) {
            g_originalSuggestBindings = reinterpret_cast<PFN_xrSuggestInteractionProfileBindings>(*function);
            *function = reinterpret_cast<PFN_xrVoidFunction>(HookedSuggestBindings);
        } else if (std::strcmp(name, "xrCreateActionSpace") == 0) {
            g_originalCreateActionSpace = reinterpret_cast<PFN_xrCreateActionSpace>(*function);
            *function = reinterpret_cast<PFN_xrVoidFunction>(HookedCreateActionSpace);
        } else if (std::strcmp(name, "xrLocateSpace") == 0) {
            *function = reinterpret_cast<PFN_xrVoidFunction>(XrHands::Wrap(reinterpret_cast<PFN_xrLocateSpace>(*function)));
        } else if (std::strcmp(name, "xrStringToPath") == 0) {
            g_originalStringToPath = reinterpret_cast<PFN_xrStringToPath>(*function);
        }

        return rc;
    }
}

void XrHook::EnsureInstalled() {
    if (g_installed || g_attempted) return;
    g_attempted = true;

    void* target = ResolveLoaderSymbol();
    if (!target) {
        g_attempted = false;
        LOGE("XrHook::EnsureInstalled failed: xrGetInstanceProcAddr not found");
        return;
    }

    if (DobbyHook(
            target,
            reinterpret_cast<dobby_dummy_func_t>(HookedGetInstanceProcAddr),
            reinterpret_cast<dobby_dummy_func_t*>(&g_originalGetInstanceProcAddr)) != 0) {
        g_attempted = false;
        LOGE("XrHook::EnsureInstalled failed: inline hook install failed");
        return;
    }

    if (!g_originalGetInstanceProcAddr) {
        g_attempted = false;
        LOGE("XrHook::EnsureInstalled failed: original gipa missing");
        return;
    }

    g_installed = true;
    LOGI("XrHook::EnsureInstalled success target=%p original=%p", target, (void*)g_originalGetInstanceProcAddr);
}

bool XrHook::IsInstalled() {
    return g_installed;
}
