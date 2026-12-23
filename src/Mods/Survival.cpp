#include "Survival.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Mods.hpp"
#include "Motion.hpp"
#include "Prefabs.hpp"
#include "Scene.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Hamburbur::Survival {
    using namespace Game;

    namespace {
        constexpr double kStillTime = 20.0;
        constexpr double kHitGap = 0.3;
        constexpr double kHitRest = 5.0;
        constexpr int kHitsInRow = 4;

        struct Seen {
            Vector3 position;
            double moved = 0.0;
            bool close = false;
        };
        std::unordered_map<void*, Seen> seen;
        double nextLook = 0.0;
        double nextPulse = 0.0;
        float nearest = 0.0f;
        Vector3 nearestSpot;
        bool danger = false;

        std::string Direction(Vector3 path) {
            const float across = std::sqrt(path.x * path.x + path.z * path.z);
            if (std::fabs(path.y) > across * 1.5f) return path.y > 0.0f ? "above you" : "below you";
            ::Transform* head = player->Head();
            const float ahead = Vector3::Dot(Flat(head->GetForward()), path);
            const float side = Vector3::Dot(Flat(head->GetRight()), path);
            if (std::fabs(ahead) >= std::fabs(side)) return ahead > 0.0f ? "in front of you" : "behind you";
            return side > 0.0f ? "on your right" : "on your left";
        }

        void Look() {
            const double now = Runtime::Now();
            const Vector3 here = player->Head()->GetPosition();
            const float range = Options::alarmRange.Float();
            std::unordered_set<void*> present;
            danger = false;
            nearest = range;
            for (::Component* mob : Mods::Creatures()) {
                const Vector3 spot = mob->GetTransform()->GetPosition();
                const auto [entry, fresh] = seen.try_emplace(mob, Seen{spot, now});
                present.insert(mob);
                Seen& known = entry->second;
                if (!fresh && Vector3::Distance(known.position, spot) > 0.15f) {
                    known.position = spot;
                    known.moved = now;
                }
                const float distance = Vector3::Distance(here, spot);
                const bool close = distance < range && now - known.moved < kStillTime;
                if (close && !known.close) {
                    Runtime::Notify("Monster close", MobName(mob) + ", " + std::to_string(static_cast<int>(distance)) + " m " + Direction(spot - here));
                }
                if (close || distance > range * 1.3f) known.close = close;
                if (!close || distance >= nearest) continue;
                nearest = distance;
                nearestSpot = spot;
                danger = true;
            }
            std::erase_if(seen, [&](const auto& entry) { return !present.count(entry.first); });
        }

        void MonsterAlarm() {
            const double now = Runtime::Now();
            if (now >= nextLook) {
                nextLook = now + 0.2;
                Look();
            }
            if (!danger || now < nextPulse) return;
            const float closeness = 1.0f - std::clamp(nearest / Options::alarmRange.Float(), 0.0f, 1.0f);
            nextPulse = now + 1.2 - closeness;
            ::Transform* head = player->Head();
            const float side = Vector3::Dot(Flat(head->GetRight()), Flat(nearestSpot - head->GetPosition()));
            const float strength = 0.25f + closeness * 0.6f;
            if (side < 0.35f) Scene::Vibrate(true, strength, 0.08f);
            if (side > -0.35f) Scene::Vibrate(false, strength, 0.08f);
        }

        void ForgetMonsters() {
            seen.clear();
            danger = false;
        }

        struct Struck {
            int hits = 0;
            double next = 0.0;
        };
        std::unordered_map<void*, Struck> struck;
        double nextSweep = 0.0;

        void MonsterShield() {
            const double now = Runtime::Now();
            if (now < nextSweep) return;
            nextSweep = now + 0.1;
            const Vector3 here = player->Head()->GetPosition();
            std::unordered_set<void*> present;
            for (::Component* mob : Mods::Creatures()) {
                present.insert(mob);
                Struck& record = struck[mob];
                if (now < record.next || Vector3::Distance(here, mob->GetTransform()->GetPosition()) > Options::shieldRange.Float()) continue;
                Mods::HitMonster(mob);
                record.next = now + (++record.hits % kHitsInRow == 0 ? kHitRest : kHitGap);
            }
            std::erase_if(struck, [&](const auto& entry) { return !present.count(entry.first); });
        }

        std::deque<Ref<::Component>> agents;
        double nextAgents = 0.0;
        bool explained = false;

        void Hold(::Component* agent, bool stop) {
            static const EngineCall<bool()> ready("AI.NavMeshAgent", "get_isOnNavMesh");
            static const EngineCall<void(bool)> hold("AI.NavMeshAgent", "set_isStopped");
            if (ready(agent)) hold(agent, stop);
        }

        void FindAgents() {
            static const BNM::Class type("UnityEngine.AI", "NavMeshAgent");
            for (auto& agent : agents) agent.Set(nullptr);
            agents.clear();
            bool others = false;
            for (::Component* mob : Mods::Creatures()) {
                if (!Prefabs::Mine(mob)) {
                    others = true;
                    continue;
                }
                ::Component* agent = mob->GetComponentInChildren(type.GetMonoType(), true);
                if (agent && agent->Alive()) agents.emplace_back().Set(agent);
            }
            if (!others || !agents.empty() || explained) return;
            explained = true;
            Runtime::Notify("Freeze Monsters", "Another player's game runs these monsters, so they keep walking");
        }

        void FreezeMonsters() {
            const double now = Runtime::Now();
            if (now >= nextAgents) {
                nextAgents = now + 0.5;
                FindAgents();
            }
            for (const auto& entry : agents) if (::Component* agent = entry.Get()) Hold(agent, true);
        }

        void ReleaseMonsters() {
            for (auto& entry : agents) {
                if (::Component* agent = entry.Get()) Hold(agent, false);
                entry.Set(nullptr);
            }
            agents.clear();
            nextAgents = 0.0;
            explained = false;
        }
    }

    std::string MobName(::Component* mob) {
        std::string name = mob->GetGameObject()->GetName();
        for (const std::string ending : {"(Clone)", "Controller"}) {
            const auto at = name.find(ending);
            if (at != std::string::npos) name.erase(at);
        }
        return name.empty() ? "Monster" : name;
    }

    std::string Closest() {
        const Vector3 here = player->Head()->GetPosition();
        ::Component* closest = nullptr;
        float best = Options::espRange.Float();
        for (::Component* mob : Mods::Creatures()) {
            const float distance = Vector3::Distance(here, mob->GetTransform()->GetPosition());
            if (distance >= best) continue;
            best = distance;
            closest = mob;
        }
        if (!closest) return {};
        return MobName(closest) + " " + std::to_string(static_cast<int>(best)) + " m " + Direction(closest->GetTransform()->GetPosition() - here);
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kMonsters, "Monster Alarm", "Your hands buzz on the side a monster is on, faster as it gets closer", MonsterAlarm, {}, ForgetMonsters)
                .supported = [] { return Find("MobController").IsValid(); };
        AddToggle(Category::kMonsters, "Monster Shield", "Kills monsters that come too close to you", MonsterShield, {}, [] { struck.clear(); })
                .supported = [] { return HasMethod("MobController", "RPC_Hit", 2); };
        AddToggle(Category::kMonsters, "Freeze Monsters", "Stops monsters from walking, works on the ones your own game runs", FreezeMonsters, {}, ReleaseMonsters)
                .supported = [] { return Find("MobController").IsValid() && BNM::Class("UnityEngine.AI", "NavMeshAgent").IsValid(); };
    }
}
