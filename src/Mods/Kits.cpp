#include "Kits.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "ItemMods.hpp"
#include "Loot.hpp"
#include "Motion.hpp"
#include "SpawnGuard.hpp"
#include "SpawnPace.hpp"
#include "Weapons.hpp"

#include <json.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <fstream>
#include <list>
#include <mutex>

namespace Hamburbur::Kits {
    using namespace Game;

    namespace {
        constexpr std::size_t kMostItems = 12;
        constexpr std::size_t kMostDropped = 6;
        constexpr double kSpawnGap = 0.15;
        constexpr float kNearEnough = 2.5f;
        const std::string kTitle = "Item Kit";

        std::mutex lock;
        std::vector<ItemMods::Style> kit;
        bool loaded = false;

        std::deque<ItemMods::Style> queue;
        double nextSpawn = 0.0;
        int placed = 0;

        Ref<::Component> held[2];
        std::list<Ref<::Component>> dropped;
        double nextCheck = 0.0;

        std::filesystem::path File() { return Config::Folder() / "kit.json"; }

        void Load() {
            loaded = true;
            std::ifstream stream(File());
            if (!stream) return;
            const auto root = nlohmann::json::parse(stream, nullptr, false);
            if (!root.is_array()) return;
            std::scoped_lock guard(lock);
            for (const auto& entry : root) {
                if (!entry.is_object() || !entry.contains("id") || !entry["id"].is_string() || kit.size() >= kMostItems) continue;
                const auto number = [&](const char* key) { return entry.contains(key) && entry[key].is_number() ? entry[key].get<float>() : 0.0f; };
                kit.push_back({entry["id"].get<std::string>(), std::clamp(static_cast<int>(number("hue")), 0, 255),
                               std::clamp(static_cast<int>(number("strength")), -127, 127), std::clamp(number("size"), -1.0f, 1.0f)});
            }
        }

        void Save() {
            nlohmann::json root = nlohmann::json::array();
            {
                std::scoped_lock guard(lock);
                for (const ItemMods::Style& item : kit) root.push_back({{"id", item.id}, {"hue", item.hue}, {"strength", item.strength}, {"size", item.size}});
            }
            std::ofstream stream(File(), std::ios::trunc);
            stream << root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
            stream.flush();
            if (!stream.good()) Runtime::Notify(kTitle, "Could not save");
        }

        void Forget(::Component* item) {
            for (auto entry = dropped.begin(); entry != dropped.end();) {
                ::Component* known = entry->Get();
                if (known && known != item) {
                    ++entry;
                    continue;
                }
                entry->Set(nullptr);
                entry = dropped.erase(entry);
            }
        }

        void Watch() {
            const double now = Runtime::Now();
            if (now < nextCheck) return;
            nextCheck = now + 0.2;
            for (int side = 0; side < 2; ++side) {
                ::Component* current = Weapons::HeldItem(side == 0);
                if (current && !current->Alive()) current = nullptr;
                ::Component* last = held[side].Get();
                if (current == last) continue;
                held[side].Set(current);
                Forget(current);
                if (!last || last == held[1 - side].Get()) continue;
                Forget(last);
                dropped.emplace_front().Set(last);
                if (dropped.size() <= kMostDropped) continue;
                dropped.back().Set(nullptr);
                dropped.pop_back();
            }
        }

        void Recall() {
            ::Transform* head = player->Head();
            const Vector3 here = head->GetPosition();
            for (const auto& entry : dropped) {
                ::Component* item = entry.Get();
                if (!item || Loot::Attached(item) || Vector3::Distance(item->GetTransform()->GetPosition(), here) < kNearEnough) continue;
                Loot::Bring(item, here + Flat(head->GetForward()) * 0.6f);
                return;
            }
            Runtime::Notify("Recall Item", "Nothing you dropped is out there");
        }
    }

    std::vector<std::string> Names() {
        std::scoped_lock guard(lock);
        std::vector<std::string> names;
        for (const ItemMods::Style& item : kit) names.push_back(Loot::Readable(item.id));
        return names;
    }

    std::vector<ItemMods::Style> Items() {
        std::scoped_lock guard(lock);
        return kit;
    }

    void AddHeld() {
        int added = 0;
        for (const bool left : {true, false}) {
            ::Component* item = Weapons::CanSeeHeldItems() ? Weapons::HeldItem(left) : nullptr;
            const auto style = item && item->Alive() ? ItemMods::Describe(item) : std::nullopt;
            if (!style) continue;
            {
                std::scoped_lock guard(lock);
                if (kit.size() >= kMostItems) {
                    Runtime::Notify(kTitle, "The kit is full, it holds " + std::to_string(kMostItems) + " items");
                    break;
                }
                kit.push_back(*style);
            }
            ++added;
            Runtime::Notify(kTitle, "Added " + Loot::Readable(style->id));
        }
        if (added > 0) Save();
        else if (Names().size() < kMostItems) Runtime::Notify(kTitle, "Hold the item you want to add");
    }

    void Spawn() {
        std::scoped_lock guard(lock);
        if (kit.empty()) Runtime::Notify(kTitle, "Your kit is empty, hold an item and add it first");
        if (!queue.empty()) return;
        queue.assign(kit.begin(), kit.end());
        placed = 0;
    }

    void Remove(std::size_t index, const std::string& name) {
        {
            std::scoped_lock guard(lock);
            if (index >= kit.size() || Loot::Readable(kit[index].id) != name) return;
            kit.erase(kit.begin() + static_cast<std::ptrdiff_t>(index));
        }
        Save();
        Runtime::Notify(kTitle, "Removed " + name);
    }

    void Clear() {
        {
            std::scoped_lock guard(lock);
            kit.clear();
        }
        Save();
    }

    void Tick() {
        if (!loaded) Load();
        if (Weapons::CanSeeHeldItems()) Watch();
        const double now = Runtime::Now();
        if (queue.empty() || now < nextSpawn || !SpawnPace::Ready()) return;
        nextSpawn = now + kSpawnGap;
        const ItemMods::Style item = queue.front();
        queue.pop_front();
        ::Transform* head = player->Head();
        const float side = (static_cast<float>(placed % 4) - 1.5f) * 0.3f;
        const Vector3 ahead = Flat(head->GetForward()) * (0.7f + 0.3f * static_cast<float>(placed / 4));
        ++placed;
        const Vector3 spot = head->GetPosition() + ahead + Flat(head->GetRight()) * side;
        if (!ItemMods::SpawnStyled(item.id, spot, Quaternion(), item.hue, item.strength, item.size) && !SpawnGuard::Blocked(item.id)) queue.clear();
    }

    void Register() {
        Registry::AddButton(Category::kItems, "Recall Item", "Brings back the last item you dropped or lost, press again for the one before", Recall)
                .supported = [] { return Weapons::CanSeeHeldItems() && Loot::Supported(); };
    }
}
