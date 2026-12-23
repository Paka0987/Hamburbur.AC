#include "Gun.hpp"
#include "Core.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Hamburbur {
    using namespace Game;

    namespace {
        constexpr float kPi = 3.14159265f;
        constexpr int kPoints = 40;
        constexpr float kRange = 500.0f;

        enum Style { Straight, Rope, Static, Bezier, Wave, Helix, Zigzag, Lightning, Arc, Ribbon, Sawtooth, SquareWave, Pulse, Petals, Heartbeat };

        float Noise() { return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX) * 2.0f - 1.0f; }

        float Beat(float phase) {
            constexpr float times[] = {0.0f, 0.3f, 0.38f, 0.46f, 0.54f, 0.64f, 0.74f, 1.0f};
            constexpr float values[] = {0.0f, 0.0f, -0.25f, 1.0f, -0.65f, 0.2f, 0.0f, 0.0f};
            for (int i = 1; i < 8; ++i) {
                if (phase > times[i]) continue;
                const float t = (phase - times[i - 1]) / (times[i] - times[i - 1]);
                return values[i - 1] + (values[i] - values[i - 1]) * t;
            }
            return 0.0f;
        }

        Color Shade(float time) {
            const float wave = 0.5f + 0.5f * std::sin(time * 3.0f);
            switch (Options::gunColour.Int()) {
                case 1: {
                    const Color base = ThemeColour();
                    const float level = 0.4f + 0.6f * wave;
                    return Color(base.r * level, base.g * level, base.b * level, 1.0f);
                }
                case 2: return Hue(time * 0.3f);
                case 3: return Color(1.0f, 0.15f + 0.55f * wave, 0.0f, 1.0f);
                case 4: return Color(0.0f, 0.3f + 0.5f * wave, 1.0f, 1.0f);
                case 5: return Color(wave, 1.0f - wave, 1.0f, 1.0f);
                case 6: return Color(1.0f, 1.0f, 1.0f, 1.0f);
                case 7: return Color(1.0f, 0.1f, 0.1f, 1.0f);
                case 8: return Color(0.1f, 1.0f, 0.2f, 1.0f);
                case 9: return Color(0.1f, 0.3f, 1.0f, 1.0f);
                case 10: return Color(0.6f, 0.15f, 1.0f, 1.0f);
                case 11: return Color(1.0f, 0.4f, 0.8f, 1.0f);
                case 12: return Color(0.0f, 0.0f, 0.0f, 1.0f);
                default: return ThemeColour();
            }
        }

        Vector3 Angled(::Transform* hand, float degrees) {
            const float radians = degrees * kPi / 180.0f;
            return hand->GetForward() * std::cos(radians) + hand->GetUp() * std::sin(radians);
        }

        Vector3 Direction(::Transform* hand, bool left) {
            switch (Options::gunDirection.Int()) {
                case 1: return hand->GetForward();
                case 2: return hand->GetRight() * (left ? 1.0f : -1.0f);
                case 3: return hand->GetRight() * (left ? -1.0f : 1.0f);
                case 4: return Angled(hand, 10.0f);
                case 5: return Angled(hand, 20.0f);
                case 6: return Angled(hand, 35.0f);
                case 7: return Angled(hand, -10.0f);
                case 8: return Angled(hand, -20.0f);
                case 9: return Angled(hand, -35.0f);
                default: {
                    ::Transform* source = player->Part(left ? "leftHandTransform" : "rightHandTransform");
                    return source && source->Alive() ? source->GetForward() : hand->GetForward();
                }
            }
        }

        Vector3 Origin(::Transform* hand) {
            switch (Options::gunOrigin.Int()) {
                case 1: return player->Head()->GetPosition() + Vector3(0.0f, 0.2f, 0.0f);
                case 2: return player->Body()->GetTransform()->GetPosition() - Vector3(0.0f, 0.3f, 0.0f);
                default: return hand->GetPosition();
            }
        }

        std::vector<Vector3> Shape(Vector3 from, Vector3 to, bool animate) {
            const int style = Options::gunStyle.Int();
            const Vector3 path = to - from;
            const float length = path.magnitude();
            if (style == Straight || !animate || length < 0.05f) return {from, to};

            const Vector3 forward = path / length;
            const Vector3 helper = std::fabs(forward.y) > 0.95f ? Vector3(1.0f, 0.0f, 0.0f) : Vector3(0.0f, 1.0f, 0.0f);
            const Vector3 right = Vector3::Normalize(Vector3::Cross(helper, forward));
            const Vector3 up = Vector3::Cross(forward, right);
            const float time = static_cast<float>(Runtime::Now());
            const float size = std::min(0.15f, length * 0.08f);

            std::vector<Vector3> points;
            points.reserve(kPoints);
            for (int i = 0; i < kPoints; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kPoints - 1);
                const float envelope = std::sin(t * kPi);
                const float cycle = t * 6.0f - time * 1.5f;
                const float phase = cycle - std::floor(cycle);
                const float angle = cycle * 2.0f * kPi;
                float x = 0.0f;
                float y = 0.0f;
                switch (style) {
                    case Rope: y = -envelope * (2.0f + 0.4f * std::sin(time * 2.0f)); break;
                    case Static: x = Noise() * 0.35f; y = Noise() * 0.35f; break;
                    case Bezier: x = envelope * 2.0f * std::sin(time); y = envelope * 2.0f * std::cos(time * 0.8f); break;
                    case Wave: y = std::sin(angle); break;
                    case Helix: x = std::cos(angle); y = std::sin(angle); break;
                    case Zigzag: y = std::fabs(phase * 4.0f - 2.0f) - 1.0f; break;
                    case Lightning: if (i % 3 == 0) { x = Noise(); y = Noise(); } else { x = Noise() * 0.4f; y = Noise() * 0.4f; } break;
                    case Arc: y = envelope * 3.0f; break;
                    case Ribbon: x = std::sin(angle); y = std::sin(angle * 0.5f) * 0.6f; break;
                    case Sawtooth: y = phase * 2.0f - 1.0f; break;
                    case SquareWave: y = phase < 0.5f ? 1.0f : -1.0f; break;
                    case Pulse: y = std::exp(-std::pow((phase - 0.5f) * 8.0f, 2.0f)); break;
                    case Petals: { const float petal = std::cos(angle * 2.0f); x = petal * std::cos(angle); y = petal * std::sin(angle); break; }
                    case Heartbeat: y = Beat(phase); break;
                    default: break;
                }
                points.push_back(from + path * t + (right * x + up * y) * (size * envelope));
            }
            return points;
        }
    }

    void Gun::Tick(float repeatDelay, const Action& action, bool needsHit) {
        const bool left = Options::gunHand.Int() == 1;
        const bool aiming = left ? input.now.leftGrip : input.now.rightGrip;
        const bool firing = left ? input.now.leftTrigger : input.now.rightTrigger;
        ::Transform* hand = left ? player->LeftHand() : player->RightHand();
        if (!aiming || !hand) {
            Hide();
            wasFiring = firing;
            return;
        }

        const Vector3 direction = Vector3::Normalize(Direction(hand, left));
        const Vector3 origin = Origin(hand) + direction * Options::gunOffset.Float();
        RaycastHit hit;
        const bool found = Raycast(origin, direction, hit, kRange, kMapLayers);
        aimed = found;
        target = hit;
        const Vector3 end = found ? hit.point : origin + direction * 50.0f;
        const float time = static_cast<float>(Runtime::Now());
        const Color colour = Shade(time);

        line.Draw(Shape(origin, end, firing || Options::gunAnimate.On()), Options::gunWidth.Float(), colour, true);
        const float size = Options::gunPointer.Float() * (firing ? 1.3f : 1.0f);
        ::GameObject* sphere = pointer.Get();
        if (!sphere) {
            sphere = Primitive(::PrimitiveType::Sphere, end, Quaternion(), Vector3(size, size, size), colour, false);
            pointer.Set(sphere);
        }
        sphere->GetTransform()->SetPosition(end);
        sphere->GetTransform()->SetLocalScale(Vector3(size, size, size));
        reinterpret_cast<::Renderer*>(sphere->GetComponent(::Renderer::GetType()))->GetMaterial()->SetColor(colour);

        const double now = Runtime::Now();
        const bool ready = !wasFiring || (repeatDelay >= 0.0f && now >= nextShot);
        wasFiring = firing;
        if (!found) hit.point = end;
        if ((!found && needsHit) || !firing || !ready || now < nextShot) return;
        nextShot = now + std::max(repeatDelay, 0.0f);
        action(hit);
    }

    void Gun::Hide() {
        aimed = false;
        line.Hide();
        pointer.Destroy();
    }
}
