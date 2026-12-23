#include "Vision.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Motion.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace Hamburbur::Vision {
    using namespace Game;

    namespace {
        struct Ambient {
            using Native = void (*)(Color*);
            BNM::Method<Color> managedGet;
            BNM::Method<void> managedSet;
            Native nativeGet = nullptr;
            Native nativeSet = nullptr;

            Ambient() {
                const BNM::Class type("UnityEngine", "RenderSettings");
                managedGet = type.GetMethod("get_ambientLight", 0);
                managedSet = type.GetMethod("set_ambientLight", 1);
                const std::string name = "UnityEngine.RenderSettings::";
                if (!managedGet.IsValid()) nativeGet = reinterpret_cast<Native>(BNM::GetExternMethod(name + "get_ambientLight_Injected"));
                if (!managedSet.IsValid()) nativeSet = reinterpret_cast<Native>(BNM::GetExternMethod(name + "set_ambientLight_Injected"));
            }

            bool Usable() const { return (managedGet.IsValid() || nativeGet) && (managedSet.IsValid() || nativeSet); }

            Color Get() {
                if (managedGet.IsValid()) return managedGet();
                Color colour(0.0f, 0.0f, 0.0f, 1.0f);
                nativeGet(&colour);
                return colour;
            }

            void Set(Color colour) {
                if (managedSet.IsValid()) managedSet(colour);
                else nativeSet(&colour);
            }
        };

        Ambient& AmbientLight() {
            static Ambient ambient;
            return ambient;
        }

        const EngineStatic<float()>& FogGetter() {
            static const EngineStatic<float()> call("RenderSettings", "get_fogDensity");
            return call;
        }

        const EngineStatic<void(float)>& FogSetter() {
            static const EngineStatic<void(float)> call("RenderSettings", "set_fogDensity");
            return call;
        }

        bool CanChangeFog() { return FogGetter().Usable() && FogSetter().Usable(); }

        bool visionOn = false;
        Color gameLight;
        float gameFog = 0.0f;
        float ownLevel = -1.0f;

        void NightVision() {
            if (AmbientLight().Usable()) {
                const Color current = AmbientLight().Get();
                const float level = Options::nightBrightness.Float();
                const bool ours = visionOn && std::fabs(current.r - ownLevel) < 0.01f && std::fabs(current.g - ownLevel) < 0.01f && std::fabs(current.b - ownLevel) < 0.01f;
                if (!ours) gameLight = current;
                if (!ours || ownLevel != level) AmbientLight().Set(Color(level, level, level, 1.0f));
                ownLevel = level;
            }
            if (CanChangeFog()) {
                const float current = FogGetter()();
                if (!visionOn || current > 0.0f) gameFog = current;
                if (current > 0.0f) FogSetter()(0.0f);
            }
            visionOn = true;
        }

        void EndNightVision() {
            if (!visionOn) return;
            visionOn = false;
            if (AmbientLight().Usable()) AmbientLight().Set(gameLight);
            if (CanChangeFog()) FogSetter()(gameFog);
        }

        Ref<::GameObject> lamp;

        void HeadLamp() {
            static const EngineCall<void(int)> setType("Light", "set_type");
            static const EngineCall<void(float)> setIntensity("Light", "set_intensity");
            static const EngineCall<void(float)> setRange("Light", "set_range");
            static const EngineCall<void(float)> setAngle("Light", "set_spotAngle");
            constexpr int kSpot = 0;
            ::GameObject* object = lamp.Get();
            if (!object) {
                static const BNM::Class type("UnityEngine", "GameObject");
                object = reinterpret_cast<::GameObject*>(type.CreateNewObjectParameters(BNM::CreateMonoString("HamburburLamp")));
                lamp.Set(object);
                ::Component* light = object->AddComponent(::Light::GetType());
                setType(light, kSpot);
                setAngle(light, 100.0f);
                setRange(light, 60.0f);
            }
            ::Component* light = object->GetComponent(::Light::GetType());
            if (!light || !light->Alive()) return;
            setIntensity(light, Options::lampBrightness.Float());
            ::Transform* head = player->Head();
            ::Transform* transform = object->GetTransform();
            transform->SetPosition(head->GetPosition());
            transform->SetRotation(head->GetRotation());
        }

        const EngineStatic<float()>& DetailGetter() {
            static const EngineStatic<float()> call("QualitySettings", "get_lodBias");
            return call;
        }

        const EngineStatic<void(float)>& DetailSetter() {
            static const EngineStatic<void(float)> call("QualitySettings", "set_lodBias");
            return call;
        }

        const EngineCall<float()>& DistanceGetter() {
            static const EngineCall<float()> call("Camera", "get_farClipPlane");
            return call;
        }

        const EngineCall<void(float)>& DistanceSetter() {
            static const EngineCall<void(float)> call("Camera", "set_farClipPlane");
            return call;
        }

        constexpr float kLowDetail = 0.4f;
        bool faster = false;
        float gameDetail = 1.0f;
        float gameDistance = 0.0f;
        Ref<::Component> camera;
        double nextCheck = 0.0;

        ::Component* MainCamera() {
            static BNM::Method<::Component*> method = BNM::Class("UnityEngine", "Camera").GetMethod("get_main", 0);
            ::Component* found = method.IsValid() ? method() : nullptr;
            return found && found->Alive() ? found : nullptr;
        }

        void RestoreCamera() {
            if (::Component* old = camera.Get()) if (gameDistance > 0.0f) DistanceSetter()(old, gameDistance);
            camera.Set(nullptr);
            gameDistance = 0.0f;
        }

        void PerformanceMode() {
            const double now = Runtime::Now();
            if (now < nextCheck) return;
            nextCheck = now + 0.5;
            if (DetailGetter().Usable() && DetailSetter().Usable()) {
                const float current = DetailGetter()();
                if (!faster || std::fabs(current - kLowDetail) > 0.01f) gameDetail = current;
                DetailSetter()(kLowDetail);
            }
            faster = true;
            ::Component* current = MainCamera();
            if (current != camera.Get()) {
                RestoreCamera();
                camera.Set(current);
                gameDistance = current ? DistanceGetter()(current) : 0.0f;
            }
            if (current && gameDistance > 0.0f) DistanceSetter()(current, std::min(gameDistance, Options::viewDistance.Float()));
        }

        void EndPerformanceMode() {
            if (!faster) return;
            faster = false;
            nextCheck = 0.0;
            if (DetailSetter().Usable()) DetailSetter()(gameDetail);
            RestoreCamera();
        }
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kVisual, "Night Vision", "Lights up dark places and clears fog, only for you", NightVision, {}, EndNightVision)
                .supported = [] { return AmbientLight().Usable() || CanChangeFog(); };
        AddToggle(Category::kVisual, "Head Lamp", "A strong light that points where you look, only you see it", HeadLamp, {}, [] { lamp.Destroy(); })
                .supported = [] { return ::Light::GetClass().IsValid(); };
        AddToggle(Category::kVisual, "Performance Mode", "Lowers far away detail and view distance for a smoother game", PerformanceMode, {}, EndPerformanceMode)
                .supported = [] { return DetailSetter().Usable() || MainCamera(); };
    }
}
