#include "AirStrike.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Gun.hpp"
#include "ItemMods.hpp"
#include "Prefabs.hpp"
#include "Projectiles.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <string>
#include <vector>

namespace Hamburbur::AirStrike {
    using namespace Game;

    namespace {
        constexpr float kHeight = 25.0f;
        constexpr float kLowest = 4.0f;
        constexpr float kSpacing = 2.0f;
        constexpr float kSpread = 4.0f;
        constexpr float kSpeed = 40.0f;
        constexpr float kMarkRange = 8.0f;
        constexpr float kDropRange = 5.0f;
        constexpr double kDropGap = 0.15;
        const std::string kTitle = "Air Strike";
        const Vector3 kUp(0.0f, 1.0f, 0.0f);

        Gun gun;
        Line ring;
        Line beam;
        bool active = false;
        Vector3 target;
        Vector3 path;
        float sky = kHeight;
        double called = 0.0;
        double nextDrop = 0.0;
        int dropped = 0;

        bool SomeoneNear(Vector3 position, float range) {
            for (const PlayerEntry& entry : Runtime::Players()) {
                if (Vector3::Distance(Vector3(entry.position[0], entry.position[1], entry.position[2]), position) < range) return true;
            }
            return false;
        }

        bool Near(Vector3 position, float range) {
            return Vector3::Distance(player->Head()->GetPosition(), position) < range || SomeoneNear(position, range);
        }

        void Stop() {
            active = false;
            ring.Hide();
            beam.Hide();
        }

        void Call(const RaycastHit& hit) {
            if (active) {
                Runtime::Notify(kTitle, "Wait for the last one to finish");
                return;
            }
            if (Near(hit.point, kMarkRange)) {
                Runtime::Notify(kTitle, "Too close to you or another player");
                return;
            }
            RaycastHit ceiling;
            sky = FindWall(hit.point + kUp * 0.3f, kUp, ceiling, kHeight) ? ceiling.distance - 0.7f : kHeight;
            if (sky < kLowest) {
                Runtime::Notify(kTitle, "There is a roof over that spot");
                return;
            }
            target = hit.point;
            path = target - player->Head()->GetPosition();
            path.y = 0.0f;
            path = path.sqrMagnitude() > 0.0001f ? Vector3::Normalize(path) : Vector3(0.0f, 0.0f, 1.0f);
            called = Runtime::Now();
            nextDrop = called + Options::strikeDelay.Float();
            dropped = 0;
            active = true;
        }

        Vector3 Landing() {
            if (Options::strikePattern.Int() == 0) {
                return target + path * ((static_cast<float>(dropped) - static_cast<float>(Options::strikeCount.Int() - 1) * 0.5f) * kSpacing);
            }
            const auto share = [] { return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); };
            const float angle = share() * 6.2831853f;
            const float distance = std::sqrt(share()) * kSpread;
            return target + Vector3(std::cos(angle) * distance, 0.0f, std::sin(angle) * distance);
        }

        void Mark() {
            const float left = std::clamp(static_cast<float>(nextDrop - Runtime::Now()) / Options::strikeDelay.Float(), 0.0f, 1.0f);
            const float radius = dropped > 0 ? 0.6f : 0.6f + left * 2.4f;
            const Color red(1.0f, 0.1f, 0.05f, 1.0f);
            std::vector<Vector3> points;
            for (int i = 0; i <= 32; ++i) {
                const float angle = static_cast<float>(i) * 0.19634954f;
                points.push_back(target + Vector3(std::cos(angle) * radius, 0.08f, std::sin(angle) * radius));
            }
            ring.Draw(points, 0.06f, red, true);
            beam.Draw({target, target + kUp * sky}, 0.04f, red, true);
        }

        void Drop() {
            const double now = Runtime::Now();
            if (now < nextDrop) return;
            nextDrop = now + kDropGap;
            const Vector3 landing = Landing();
            ++dropped;
            if (!Near(landing, kDropRange)) {
                const Vector3 start = landing + kUp * sky - path * (sky * 0.25f);
                if (!Projectiles::Launch(Options::strikeAmmo.Int(), start, Vector3::Normalize(landing - start), kSpeed)) {
                    Stop();
                    return;
                }
            }
            if (dropped >= Options::strikeCount.Int()) Stop();
        }
    }

    void Tick() {
        if (!active) return;
        try {
            Mark();
            Drop();
        } catch (const std::exception& error) {
            Stop();
            Runtime::Notify("Air Strike stopped", error.what());
        }
    }

    void Register() {
        Registry::AddToggle(Category::kProjectiles, kTitle, "Grip to aim, trigger marks a spot, then rockets rain down on it", [] { gun.Tick(-1.0f, Call); },
                            {}, [] { gun.Hide(); }, kGunNames).supported = Prefabs::CanSpawn;
    }
}
