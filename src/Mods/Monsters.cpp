#include "Monsters.hpp"
#include "Core.hpp"
#include "ItemMods.hpp"
#include "Prefabs.hpp"
#include "SpawnGuard.hpp"

#include <cmath>
#include <list>
#include <optional>
#include <set>

namespace Hamburbur::Monsters {
    using namespace Game;

    namespace {
        constexpr double kSearchTime = 3.0;
        constexpr double kSearchDelay = 0.25;
        constexpr float kSearchRange = 4.0f;
        constexpr int kMostAtOnce = 10;
        constexpr const char* kCrashes = "FakeGorilla";

        struct SpawnOperation {
            void* runner = nullptr;
            void* status = nullptr;
            void* value = nullptr;
        };

        struct Arrival {
            Vector3 position;
            double expires = 0.0;
        };

        std::list<Arrival> arrivals;
        std::set<void*> known;
        double nextSearch = 0.0;

        BNM::Class MobType() {
            static const BNM::Class type = Find("MobController");
            return type;
        }

        BNM::Method<SpawnOperation>& Spawner() {
            static BNM::Method<SpawnOperation> method = Find("PrefabGenerator").GetMethod(
                "SpawnMobAsync", {"mobID", "position", "rotation", "onBeforeSpawned", "onCompleted", "spawnSource"});
            return method;
        }

        std::string Name(const std::string& controller) {
            constexpr std::string_view suffix = "Controller";
            if (controller == "GiantController") return "GiantThrower";
            return controller.ends_with(suffix) ? controller.substr(0, controller.size() - suffix.size()) : controller;
        }

        std::optional<BNM::Types::byte> Id(const std::string& name) {
            static const BNM::Class type = Find("MobID");
            if (!type.IsValid()) return std::nullopt;
            const BNM::Field<BNM::Types::byte> field = type.GetField(name);
            if (!field.IsValid()) return std::nullopt;
            return field.Get();
        }

        void Remember() {
            known.clear();
            for (UnityObject* object : Objects(MobType())) known.insert(object);
        }

        Vector3 Spread(int index) {
            const float angle = static_cast<float>(index) * 2.4f;
            const float radius = std::sqrt(static_cast<float>(index));
            return {std::cos(angle) * radius, 0.0f, std::sin(angle) * radius};
        }
    }

    bool CanSpawn() { return Spawner().IsValid() && Find("MobID").IsValid(); }

    void Spawn(const std::string& controller, Vector3 position) {
        const std::string name = Name(controller);
        const auto id = Id(name);
        if (!id || name == kCrashes) {
            Runtime::Notify("Cannot spawn " + name, "The game has no safe way to spawn this one");
            return;
        }
        if (!SpawnGuard::Begin(name)) return;
        if (arrivals.empty()) Remember();
        void* const none = nullptr;
        for (int i = 0; i < std::min(Options::spawnAmount.Int(), kMostAtOnce); ++i) {
            const Vector3 place = position + Spread(i);
            const SpawnOperation operation = Spawner()(*id, place, Quaternion(0.0f, 0.0f, 0.0f, 1.0f), none, none, none);
            if (!operation.runner && !operation.value) {
                Runtime::Notify("Could not spawn " + name, "The game does not allow it here");
                return;
            }
            arrivals.push_back({place, Runtime::Now() + kSearchTime});
        }
    }

    void Tick() {
        const double now = Runtime::Now();
        if (arrivals.empty() || now < nextSearch) return;
        nextSearch = now + kSearchDelay;
        for (UnityObject* object : Objects(MobType())) {
            auto* monster = reinterpret_cast<::Component*>(object);
            if (!monster || !monster->Alive() || known.contains(monster) || !Prefabs::Mine(monster)) continue;
            const Vector3 position = monster->GetTransform()->GetPosition();
            for (auto arrival = arrivals.begin(); arrival != arrivals.end(); ++arrival) {
                if (Vector3::Distance(arrival->position, position) > kSearchRange) continue;
                known.insert(monster);
                Prefabs::Track(object);
                ItemMods::Hold(monster);
                arrivals.erase(arrival);
                break;
            }
        }
        arrivals.remove_if([now](const Arrival& arrival) { return now >= arrival.expires; });
    }
}
