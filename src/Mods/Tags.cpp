#include "Tags.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Labels.hpp"
#include "Loot.hpp"
#include "Mods.hpp"
#include "Motion.hpp"
#include "Online.hpp"
#include "Survival.hpp"
#include "Travel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <deque>
#include <string>
#include <unordered_map>

namespace Hamburbur::Tags {
    using namespace Game;

    namespace {
        constexpr double kTextGap = 0.4;
        constexpr std::size_t kMostLoot = 20;
        constexpr float kWristReach = 0.75f;
        constexpr float kWristView = 0.75f;
        constexpr float kRadarSize = 0.12f;
        constexpr std::size_t kMostScanned = 14;
        constexpr std::uintptr_t kRadarKey = 1000;

        struct Known {
            std::string name;
            std::string text;
            double named = -100.0;
            double written = -100.0;
            double seen = 0.0;
        };
        std::unordered_map<void*, Known> known;

        std::array<float, 3> Colour(const Color& colour) { return {colour.r, colour.g, colour.b}; }

        template <typename Namer>
        void Tag(void* owner, Vector3 spot, float range, const std::array<float, 3>& colour, Namer namer) {
            const float distance = Vector3::Distance(player->Head()->GetPosition(), spot);
            if (distance > range) return;
            const double now = Runtime::Now();
            Known& entry = known[owner];
            entry.seen = now;
            if (now - entry.named > 5.0) {
                entry.named = now;
                entry.name = namer();
            }
            if (now - entry.written > kTextGap) {
                entry.written = now;
                char text[16];
                std::snprintf(text, sizeof text, " %.0f m", distance);
                entry.text = entry.name.empty() ? "" : entry.name + text;
            }
            Labels::Draw(reinterpret_cast<std::uintptr_t>(owner), entry.text, spot, std::max(distance * 0.03f, 0.05f), colour);
        }

        void Forget() {
            static double next = 0.0;
            const double now = Runtime::Now();
            if (now < next) return;
            next = now + 5.0;
            std::erase_if(known, [now](const auto& entry) { return now - entry.second.seen > 5.0; });
        }

        void PlayerNames() {
            Forget();
            const auto colour = Colour(ThemeColour());
            for (NetPlayer* other : Mods::OtherPlayers()) {
                ::Transform* head = other->Part("head");
                if (!head || !head->Alive()) continue;
                Tag(other, head->GetPosition() + kUp * 0.45f, Options::espRange.Float(), colour, [other] { return other->DisplayName(); });
            }
        }

        void MonsterNames() {
            Forget();
            for (::Component* mob : Mods::Creatures()) {
                Tag(mob, mob->GetTransform()->GetPosition() + kUp * 1.5f, Options::espRange.Float(), {1.0f, 0.35f, 0.3f}, [mob] { return Survival::MobName(mob); });
            }
        }

        struct NearLoot {
            std::deque<Ref<::Component>> items;
            double next = 0.0;

            void Forget() {
                for (auto& item : items) item.Set(nullptr);
                items.clear();
                next = 0.0;
            }

            void Refresh(float range, std::size_t most) {
                const double now = Runtime::Now();
                if (now < next) return;
                Forget();
                next = now + 1.0;
                for (::Component* item : Loot::Loose(player->Head()->GetPosition(), range)) {
                    items.emplace_back().Set(item);
                    if (items.size() == most) break;
                }
            }
        };

        NearLoot named;
        NearLoot scanned;

        void LootNames() {
            Forget();
            named.Refresh(Options::lootNameRange.Float(), kMostLoot);
            for (const auto& entry : named.items) {
                ::Component* item = entry.Get();
                if (item) Tag(item, item->GetTransform()->GetPosition() + kUp * 0.2f, Options::lootNameRange.Float() * 1.5f, {1.0f, 0.85f, 0.3f}, [item] { return Loot::Name(item); });
            }
        }

        bool Readable() { return HasMethod("GrabbableItem", "get_itemID", 0) && HasMethod("GrabbableObject", "get_isAttached", 0); }

        bool LookingAtHand(Vector3& wrist) {
            ::Transform* head = player->Head();
            wrist = Hand(Options::rightHanded.On())->GetPosition();
            const Vector3 path = wrist - head->GetPosition();
            const float distance = path.magnitude();
            if (distance < 0.05f || distance > kWristReach * std::max(player->Scale(), 1.0f)) return false;
            return Vector3::Dot(path / distance, head->GetForward()) >= kWristView;
        }

        std::string wristText;
        double nextWrist = 0.0;
        int lastFrame = 0;
        double lastTime = 0.0;

        std::string WristText() {
            const double now = Runtime::Now();
            const int frame = ::Time::GetFrameCount();
            const double passed = now - lastTime;
            const int rate = passed > 0.1 && passed < 5.0 ? static_cast<int>(std::lround((frame - lastFrame) / passed)) : 0;
            lastFrame = frame;
            lastTime = now;
            const std::time_t clock = std::time(nullptr);
            char line[48];
            std::strftime(line, sizeof line, "%H:%M", std::localtime(&clock));
            std::string text = line;
            if (rate > 0) text += "   " + std::to_string(rate) + " FPS";
            const int others = static_cast<int>(Runtime::Players().size());
            text += "\n" + std::to_string(others) + (others == 1 ? " other player" : " other players");
            if (const int online = Online::Count()) text += "\n" + std::to_string(online) + " on this menu";
            const std::string monster = Survival::Closest();
            text += "\n" + (monster.empty() ? "No monsters near" : monster);
            const auto spots = Travel::Waypoints();
            const auto nearest = std::min_element(spots.begin(), spots.end(), [](const auto& a, const auto& b) { return a.distance < b.distance; });
            if (nearest != spots.end()) {
                std::snprintf(line, sizeof line, " %.0f m", nearest->distance);
                text += "\n" + nearest->name + line;
            }
            return text;
        }

        void WristInfo() {
            const double now = Runtime::Now();
            if (now >= nextWrist) {
                nextWrist = now + 0.5;
                wristText = WristText();
            }
            Vector3 wrist;
            if (LookingAtHand(wrist)) Labels::Draw(1, wristText, wrist + kUp * 0.13f, 0.13f, {1.0f, 1.0f, 1.0f});
        }

        Line edge;

        void Radar() {
            Vector3 wrist;
            if (!LookingAtHand(wrist)) {
                edge.Hide();
                return;
            }
            const Vector3 here = player->Head()->GetPosition();
            const Vector3 centre = wrist + kUp * 0.25f;
            const float range = Options::radarRange.Float();
            std::vector<Vector3> circle;
            for (int i = 0; i <= 32; ++i) {
                const float angle = static_cast<float>(i) * 0.19634954f;
                circle.push_back(centre + Vector3(std::cos(angle), 0.0f, std::sin(angle)) * kRadarSize);
            }
            edge.Draw(circle, 0.002f, ThemeColour(), false);
            std::uintptr_t key = kRadarKey;
            const auto blip = [&](const char* mark, Vector3 spot, const std::array<float, 3>& colour) {
                Vector3 away = spot - here;
                away.y = 0.0f;
                if (away.magnitude() <= range) Labels::Draw(key++, mark, centre + away * (kRadarSize / range), 0.04f, colour);
            };
            const auto first = [&](std::uintptr_t group) { key = kRadarKey + group * 100; };
            blip("+", here, {1.0f, 1.0f, 1.0f});
            first(1);
            for (NetPlayer* other : Mods::OtherPlayers()) {
                ::Transform* head = other->Part("head");
                if (head && head->Alive()) blip("O", head->GetPosition(), Colour(ThemeColour()));
            }
            first(2);
            for (::Component* mob : Mods::Creatures()) blip("X", mob->GetTransform()->GetPosition(), {1.0f, 0.35f, 0.3f});
            first(3);
            if (!Readable()) return;
            scanned.Refresh(range, kMostScanned);
            for (const auto& entry : scanned.items) if (::Component* item = entry.Get()) blip("*", item->GetTransform()->GetPosition(), {1.0f, 0.85f, 0.3f});
        }

        void StopRadar() {
            edge.Hide();
            scanned.Forget();
        }
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kEsp, "Player Names", "Names and distance over every player, seen through walls", PlayerNames);
        AddToggle(Category::kEsp, "Monster Names", "Shows what each monster is and how far away", MonsterNames)
                .supported = [] { return Find("MobController").IsValid(); };
        AddToggle(Category::kEsp, "Loot Names", "Names the loose items around you, seen through walls", LootNames, {}, [] { named.Forget(); }).supported = Readable;
        AddToggle(Category::kVisual, "Wrist Info", "Look at your free hand to see the time, FPS, players, menu users online, closest monster and waypoint", WristInfo)
                .supported = [] { return HasMethod("GorillaLocomotion", "get_playerScale", 0); };
        AddToggle(Category::kEsp, "Radar", "Look at your free hand for a small map: O players, X monsters, * loose items", Radar, {}, StopRadar)
                .supported = [] { return HasMethod("GorillaLocomotion", "get_playerScale", 0); };
    }
}
