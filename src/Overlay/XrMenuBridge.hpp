#pragma once
#include <string>
namespace XrMenuBridge {
    void SetupImGui();
    void DrawOnRenderThread(float w, float h);
    void SetOverlayVisible(bool visible);

    bool Ready();
    void EnableImGuiMode();
    void ShowImGui(bool show);
    void OpenTextKeyboard();
    void Notify(const std::string& title, const std::string& msg);
    void Publish();
}
