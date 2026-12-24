#include "Loot.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Gun.hpp"
#include "Motion.hpp"
#include "Prefabs.hpp"
#include "Travel.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <list>
#include <unordered_map>
#include <utility>

namespace Hamburbur::Loot {
    using namespace Game;

    namespace {
        constexpr int kMovesPerTick = 2;
        constexpr double kPatience = 4.0;
        constexpr std::size_t kMostAtOnce = 40;
        constexpr float kArrived = 6.0f;
        constexpr double kRetry = 30.0;

        struct Parcel {
            Ref<::Component> item;
            void* key = nullptr;
            bool quiet = false;
            Vector3 spot;
            double expires = 0.0;
            double nextClaim = 0.0;
        };

        std::list<Parcel> parcels;
        std::unordered_map<void*, double> resting;
        double nextAuto = 0.0;
        int moved = 0;
        int stayed = 0;
        Gun gun;

        BNM::Class ItemType() {
            static const BNM::Class type = Find("GrabbableObject");
            return type;
        }

        BNM::Method<void>& Mover() {
            static BNM::Method<void> method = ItemType().GetMethod("RPC_Teleport", {"position"});
            return method;
        }

        bool Fixed(::Component* item) {
            static BNM::Method<bool> fixed = ItemType().GetMethod("get_defaultIsKinematic", 0);
            return fixed.IsValid() && fixed[item]();
        }

        bool SomeoneCloser(Vector3 spot, float distance) {
            const auto players = Runtime::Players();
            return std::any_of(players.begin(), players.end(), [&](const PlayerEntry& other) {
                return Vector3::Distance(Vector3(other.position[0], other.position[1], other.position[2]), spot) < distance;
            });
        }

        Vector3 Pile(int index) {
            const float angle = static_cast<float>(index) * 2.4f;
            const float radius = 0.15f * std::sqrt(static_cast<float>(index));
            return {std::cos(angle) * radius, 0.15f * static_cast<float>(index % 4), std::sin(angle) * radius};
        }

        void Send(::Component* item, Vector3 spot, bool quiet = false) {
            for (const Parcel& parcel : parcels) if (parcel.item.Get() == item) return;
            Parcel& parcel = parcels.emplace_back();
            parcel.item.Set(item);
            parcel.key = item;
            parcel.quiet = quiet;
            parcel.spot = spot;
            parcel.expires = Runtime::Now() + kPatience;
        }

        int SendNearby(Vector3 spot, float arrived, bool quiet) {
            const Vector3 here = player->Head()->GetPosition();
            const double now = Runtime::Now();
            int count = 0;
            for (::Component* item : Loose(here, Options::lootRange.Float())) {
                const Vector3 position = item->GetTransform()->GetPosition();
                if (Vector3::Distance(position, spot) < arrived || SomeoneCloser(position, Vector3::Distance(position, here))) continue;
                const auto rest = resting.find(item);
                if (quiet && rest != resting.end() && now < rest->second) continue;
                Send(item, spot + Pile(count), quiet);
                if (++count == static_cast<int>(kMostAtOnce)) break;
            }
            return count;
        }

        void SendOrExplain(const char* title, Vector3 spot, float arrived) {
            if (SendNearby(spot, arrived, false) == 0) Runtime::Notify(title, "There are no loose items near you");
        }

        void AutoSend() {
            const double now = Runtime::Now();
            if (now < nextAuto || !parcels.empty()) return;
            nextAuto = now + 2.0;
            std::erase_if(resting, [now](const auto& entry) { return now >= entry.second; });
            const auto home = Travel::HomeSpot();
            if (home) SendNearby(Vector3((*home)[0], (*home)[1] + 0.3f, (*home)[2]), kArrived, true);
        }

        bool Home(const char* title, Vector3& spot) {
            const auto home = Travel::HomeSpot();
            if (!home) {
                Runtime::Notify(title, "Save a home in Teleport > Waypoints first");
                return false;
            }
            spot = Vector3((*home)[0], (*home)[1] + 0.3f, (*home)[2]);
            return true;
        }

        void Shoot(const RaycastHit& hit) {
            Vector3 spot;
            if (!Home("Loot Gun", spot)) return;
            auto* collider = static_cast<::Component*>(hit.GetCollider());
            ::Component* item = collider && collider->Alive() ? collider->GetComponentInParent(ItemType().GetMonoType(), true) : nullptr;
            if (!item || !item->Alive() || Attached(item) || Fixed(item)) {
                const auto near = Loose(hit.point, 0.7f);
                item = near.empty() ? nullptr : near.front();
            }
            if (item) Send(item, spot);
            else Runtime::Notify("Loot Gun", "Aim at a loose item");
        }
    }

    bool Supported() { return HasMethod("GrabbableObject", "get_isAttached", 0) && HasMethod("GrabbableObject", "RPC_Teleport", 1) && Prefabs::CanDelete(); }

    bool Busy() { return !parcels.empty(); }

    void Bring(::Component* item, Vector3 spot) { Send(item, spot); }

    int SendTo(Vector3 spot) { return SendNearby(spot, 0.0f, false); }

    bool Attached(::Component* item) {
        static BNM::Method<bool> attached = ItemType().GetMethod("get_isAttached", 0);
        static BNM::Method<bool> stuck = ItemType().GetMethod("get_isStuck", 0);
        return attached[item]() || (stuck.IsValid() && stuck[item]());
    }

    std::string Name(::Component* item) {
        static const BNM::Class type = Find("GrabbableItem");
        static BNM::Method<BNM::Structures::Mono::String*> getId = type.GetMethod("get_itemID", 0);
        ::Component* described = item->GetComponent(type.GetMonoType());
        BNM::Structures::Mono::String* id = described && described->Alive() ? getId[described]() : nullptr;
        return id ? Readable(id->str()) : std::string();
    }

    std::string Readable(std::string name) {
        if (name.starts_with("item_")) name.erase(0, 5);
        bool start = true;
        for (char& letter : name) {
            if (letter == '_') letter = ' ';
            else if (start) letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
            start = letter == ' ';
        }
        return name;
    }

    std::vector<::Component*> Loose(Vector3 centre, float range) {
        std::vector<std::pair<float, ::Component*>> near;
        for (UnityObject* object : Objects(ItemType())) {
            auto* item = reinterpret_cast<::Component*>(object);
            if (!item || !item->Alive()) continue;
            const float distance = Vector3::Distance(item->GetTransform()->GetPosition(), centre);
            if (distance <= range && !Attached(item) && !Fixed(item)) near.emplace_back(distance, item);
        }
        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<::Component*> items;
        for (const auto& [distance, item] : near) items.push_back(item);
        return items;
    }

    void Tick() {
        if (parcels.empty()) return;
        const double now = Runtime::Now();
        int moves = 0;
        for (auto parcel = parcels.begin(); parcel != parcels.end() && moves < kMovesPerTick;) {
            ::Component* item = parcel->item.Get();
            bool done = !item || Attached(item) || now > parcel->expires;
            if (done) {
                resting[parcel->key] = now + kRetry;
                stayed += !parcel->quiet;
            } else if (Prefabs::Mine(item)) {
                Mover()[item](parcel->spot);
                moved += !parcel->quiet;
                ++moves;
                done = true;
            } else if (now >= parcel->nextClaim) {
                parcel->nextClaim = now + 0.3;
                Prefabs::Reclaim(item);
            }
            parcel = done ? parcels.erase(parcel) : std::next(parcel);
        }
        if (!parcels.empty() || moved + stayed == 0) return;
        Runtime::Notify("Loot moved", std::to_string(moved) + " items" + (stayed > 0 ? ", " + std::to_string(stayed) + " could not be moved" : ""));
        moved = 0;
        stayed = 0;
    }

    void Register() {
        using namespace Registry;
        AddButton(Category::kItems, "Send Nearby Loot", "Sends loose items around you to your Home Trip place, like the selling machine", [] {
            Vector3 spot;
            if (Home("Send Nearby Loot", spot)) SendOrExplain("Send Nearby Loot", spot, kArrived);
        }).supported = Supported;
        AddButton(Category::kItems, "Gather Loot", "Brings loose items around you into one pile in front of you", [] {
            SendOrExplain("Gather Loot", player->Head()->GetPosition() + Flat(player->Head()->GetForward()) * 1.0f, 0.0f);
        }).supported = Supported;
        AddToggle(Category::kItems, "Auto Send Loot", "Keeps sending every loose item you walk past to your Home Trip place, also ones you drop", AutoSend,
                  [] {
                      Vector3 spot;
                      Home("Auto Send Loot", spot);
                  },
                  [] { resting.clear(); }).supported = Supported;
        AddToggle(Category::kItems, "Loot Gun", "Grip to aim, trigger sends that item to your Home Trip place", [] { gun.Tick(0.25f, Shoot); }, {},
                  [] { gun.Hide(); }, kGunNames).supported = Supported;
    }
}
