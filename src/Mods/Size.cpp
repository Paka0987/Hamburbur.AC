#include "Size.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "SpawnGuard.hpp"

#include <android/log.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace Hamburbur::Size {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Size Changer";
        constexpr const char* kChanging = "Changing size";
        constexpr float kDeadZone = 0.5f;
        constexpr float kSame = 0.005f;
        constexpr float kFirstSize = 0.5f;
        constexpr double kStepGap = 0.2;
        constexpr double kCheckGap = 0.25;
        constexpr double kSettle = 1.5;

        Player* owner = nullptr;
        Vector3 body;
        float stood = 1.0f;
        float before = 1.0f;
        float asked = 1.0f;
        bool works = false;
        bool manual = false;
        double nextStep = 0.0;
        double nextCheck = 0.0;
        double settled = 0.0;

        bool Differs(float left, float right) { return std::fabs(left - right) > kSame; }

        void Steer(double now) {
            Setting& size = Options::playerSize;
            if (!input.now.leftGrip) return;
            if (input.Pressed(&Buttons::leftStick)) return size.Set(1.0f);
            if (std::fabs(input.leftY) < kDeadZone || now < nextStep) return;
            nextStep = now + kStepGap;
            size.Set(std::round((size.Float() + std::copysign(size.step, input.leftY)) / size.step) * size.step);
        }

        void Wear(float size) {
            if (Differs(player->Scale(), size)) player->SetScale(size);
            player->GetTransform()->SetLocalScale(body * (size / stood));
        }

        void Share(float size) {
            NetPlayer* local = NetPlayer::Local();
            const std::optional<float> seen = local ? local->Scale() : std::nullopt;
            if (seen && Differs(*seen, size)) local->SetScale(size);
        }

        void Report(float size) {
            NetPlayer* local = NetPlayer::Local();
            __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "size: asked %.2f, player %.2f, body %.2f, others see %.2f, %s", size, player->Scale(),
                                player->GetTransform()->GetLocalScale().y, local ? local->Scale().value_or(-1.0f) : -1.0f, manual ? "by hand" : "by the game");
        }

        void Change(float size, double now) {
            const std::optional<float> current = BodySize();
            if (!current || SpawnGuard::Blocked(kChanging)) {
                manual = true;
                return;
            }
            if (Differs(*current, asked)) before = *current;
            if (Differs(*current, size)) {
                asked = size;
                settled = now + kSettle;
                if (!SpawnGuard::Begin(kChanging) || !SetBodySize(size)) manual = true;
                return;
            }
            if (works || settled == 0.0 || now < settled) return;
            works = !Differs(player->Scale(), size);
            manual = !works;
            Report(size);
        }

        void Update() {
            const double now = Runtime::Now();
            if (owner != player) {
                owner = player;
                stood = std::max(player->Scale(), 0.01f);
                body = player->GetTransform()->GetLocalScale();
                before = asked = BodySize().value_or(stood);
                settled = 0.0;
            }
            Steer(now);
            const float size = Options::playerSize.Float();
            const bool check = now >= nextCheck;
            if (check) nextCheck = now + kCheckGap;
            if (!manual) {
                if (check || Differs(size, asked)) Change(size, now);
                return;
            }
            Wear(size);
            if (check) Share(size);
        }

        void Start() {
            works = manual = false;
            if (!Differs(Options::playerSize.Float(), 1.0f)) Options::playerSize.Set(kFirstSize);
            Runtime::Notify(kTitle, "Hold left grip and push the left stick up or down, click it for normal size");
        }

        void Restore() {
            if (owner && owner == player) {
                if (BodySize() && !SpawnGuard::Blocked(kChanging)) SetBodySize(before);
                if (manual) {
                    Wear(stood);
                    Share(stood);
                }
            }
            owner = nullptr;
        }
    }

    void Register() {
        Registry::AddToggle(Category::kSelf, kTitle, "Makes you small or big. Hold left grip and use the left stick, or set Player Size in Yourself Settings",
                            Update, Start, Restore, {"Long Arms"});
    }
}
