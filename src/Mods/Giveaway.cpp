#include "Giveaway.hpp"
#include "BotBrain.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "ItemMods.hpp"
#include "SpawnGuard.hpp"

#include <BNM/Exceptions.hpp>
#include <android/log.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <list>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace Hamburbur::Giveaway {
    using namespace Game;

    namespace {
        using Text = BNM::Structures::Mono::String;
        template <typename T>
        using Array = BNM::Structures::Mono::Array<T>;

        constexpr const char* kTitle = "Giveaway Bags";
        constexpr const char* kMoneyTitle = "Money Bags";
        constexpr const char* kProblem = "Bags";
        constexpr const char* kBackpack = "item_backpack_large_base";
        constexpr const char* kFilling = "Filling a Giveaway Bag";
        constexpr const char* kPricing = "Raising a Money Bag";
        constexpr const char* kGoldBar = "item_goldbar";
        constexpr int kWorth[] = {10000, 50000, 100000, 500000, 1000000, 5000000};
        constexpr float kBagsPerSecond = 5.0f;
        constexpr int kFramesBefore = 3;
        constexpr double kPatience = 5.0;
        constexpr std::size_t kLooseItems = 5;
        constexpr std::size_t kMostInside = 30;
        constexpr int kMoneyHue = 85;
        constexpr int kBagStrength = 110;
        constexpr float kFullSize = 127.0f;

        constexpr const char* kRare[] = {
                "item_rare_card", "item_hookshot", "item_hookshot_gold", "item_hookshot_galaxy", "item_goldbar", "item_goldcoin", "item_ruby", "item_four_leaf_clover_gold",
                "item_revolver_gold", "item_crowbar_gold", "item_keycard", "item_shadowboss_key", "item_mountain_key", "item_moonhorror_key", "item_canopycard_momboss",
                "item_canopycard_shadowboss", "item_canopycard_hell", "item_ampbattery_mega", "item_flashlight_galaxy", "item_drill_galaxy", "item_teleport_gun_galaxy",
                "item_tele_pearl", "item_dna_vial", "item_bloodlust_vial", "item_token_circus", "item_squishy_gold_cutie", "item_squishy_gold_smiley",
                "item_fish_diamond_jade_koi", "item_fish_gold_fish", "item_hot_cocoa"};

        constexpr const char* kMoney[] = {"item_goldbar", "item_goldcoin", "item_ruby", "item_ore_gold_l", "item_trophy"};
        constexpr const char* kMoneyGun = "item_moneygun";

        struct SavedItem {
            Text* id = nullptr;
            Text* data = nullptr;
            std::int32_t stashPosition = 0;
            Array<SavedItem>* children = nullptr;
            Il2CppObject* stuckChildren = nullptr;
            Array<float>* grabPosition = nullptr;
            Array<float>* grabRotation = nullptr;
            std::int32_t state = 0;
            std::int32_t ammo = 0;
            bool blueprint = false;
            std::int32_t size = 0;
            std::uint8_t hue = 0;
            std::int32_t saturation = 0;
            std::uint8_t jelly = 0;
            Text* customState = nullptr;
        };
        static_assert(sizeof(SavedItem) == 0x60 && offsetof(SavedItem, children) == 0x18 && offsetof(SavedItem, ammo) == 0x3c && offsetof(SavedItem, saturation) == 0x4c);

        struct Waiting {
            Ref<::Component> bag;
            std::vector<ItemMods::Style> contents;
            int hue = -1;
            int worth = 0;
            bool filled = false;
            bool spare = false;
            int frame = 0;
            double expires = 0.0;
        };

        std::list<Waiting> waiting;

        BNM::Class SavedType() {
            static BNM::Class type("AnimalCompany.API", "ApiUserLoadoutItem");
            return type;
        }

        BNM::Class StuckType() {
            static BNM::Class type("AnimalCompany.API", "ApiUserLoadoutStuckChild");
            return type;
        }

        BNM::Class StateType() {
            static BNM::Class type = Find("GrabbableItemState");
            return type;
        }

        BNM::Class HolderType() {
            static BNM::Class type = [] {
                const BNM::Class open("SpatialSys.ObservableState", "TempStateRoot`1");
                return open.IsValid() && StateType().IsValid() ? open.GetGeneric({StateType().GetCompileTimeClass()}) : BNM::Class();
            }();
            return type;
        }

        BNM::Class ItemType() {
            static BNM::Class type = Find("GrabbableItem");
            return type;
        }

        bool CanFill() {
            static const bool able = [] {
                const BNM::Class saved = SavedType();
                const int size = saved.IsValid() ? static_cast<int>(saved.GetClass()->instance_size) - static_cast<int>(sizeof(Il2CppObject)) : 0;
                const bool layout = size == static_cast<int>(sizeof(SavedItem));
                const bool state = HasMethod("GrabbableItemState", "FromAPI", 5);
                const bool item = HasMethod("GrabbableItem", "Deserialize", 5);
                const bool holder = HolderType().IsValid();
                __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "giveaway bags: saved item %d bytes, stuck %d, state %d, item %d, holder %d", size, StuckType().IsValid(), state, item, holder);
                return layout && StuckType().IsValid() && state && item && holder;
            }();
            return able;
        }

        int Between(int low, int high) {
            static std::mt19937 engine{std::random_device{}()};
            return std::uniform_int_distribution<int>(low, high)(engine);
        }

        bool Fits(const std::string& id) { return !SpawnGuard::Blocked(id) && !BotBrain::Harmful(id) && CanPack(id); }

        std::string PickMoney() {
            for (int tries = 0; tries < 30; ++tries) {
                const std::string id = kMoney[static_cast<std::size_t>(Between(0, static_cast<int>(std::size(kMoney)) - 1))];
                if (Fits(id)) return id;
            }
            return kMoney[0];
        }

        std::string Pick(int kind) {
            if (kind == 2) return Data::items[Options::item.Int()];
            for (int tries = 0; tries < 30; ++tries) {
                const std::string id = kind == 1 ? Data::items[static_cast<std::size_t>(Between(0, static_cast<int>(Data::items.size()) - 1))]
                                                 : std::string(kRare[static_cast<std::size_t>(Between(0, static_cast<int>(std::size(kRare)) - 1))]);
                if (Fits(id)) return id;
            }
            return "item_goldbar";
        }

        std::vector<ItemMods::Style> Contents(bool gift, Kind bag) {
            const int count = Options::giveawayItems.Int();
            std::vector<ItemMods::Style> contents;
            if (bag == Kind::Money) {
                for (int i = 0; i < count; ++i) contents.push_back({i == 0 && count > 1 && Fits(kMoneyGun) ? kMoneyGun : PickMoney()});
                return contents;
            }
            const int kind = Options::giveawayKind.Int();
            const std::string& picked = Data::items[Options::item.Int()];
            const bool allowed = kind != 2 || Fits(picked) || (!gift && picked.find("backpack") == std::string::npos);
            for (int i = 0; i < count; ++i) contents.push_back({Pick(allowed ? kind : 0)});
            return contents;
        }

        SavedItem Saved(const ItemMods::Style& style, std::size_t children) {
            SavedItem item;
            item.id = BNM::CreateMonoString(style.id);
            item.hue = static_cast<std::uint8_t>(style.hue);
            item.saturation = style.strength;
            item.size = static_cast<std::int32_t>(std::lround(std::clamp(style.size, -1.0f, 1.0f) * kFullSize));
            item.data = BNM::CreateMonoString("");
            item.children = SavedType().NewArray<SavedItem>(children);
            item.stuckChildren = reinterpret_cast<Il2CppObject*>(StuckType().NewArray<void*>(0));
            item.grabPosition = Array<float>::Create(0);
            item.grabRotation = Array<float>::Create(0);
            item.customState = BNM::CreateMonoString("");
            return item;
        }

        ::Component* ItemOf(::Component* object) {
            ::Component* item = object->GetComponent(ItemType().GetMonoType());
            if (!item || !item->Alive()) item = object->GetComponentInChildren(ItemType().GetMonoType(), true);
            return item && item->Alive() ? item : nullptr;
        }

        bool Fill(::Component* bag, const std::vector<ItemMods::Style>& contents, int hue) {
            static BNM::Method<void> hold = HolderType().GetMethod(".ctor", 1);
            static BNM::Method<Il2CppObject*> held = HolderType().GetMethod("get_state", 0);
            static BNM::Method<void> read = StateType().GetMethod("FromAPI", 5);
            static BNM::Method<void> apply = ItemType().GetMethod("Deserialize", 5);
            ::Component* item = ItemOf(bag);
            if (!item || !hold.IsValid() || !held.IsValid() || !read.IsValid() || !apply.IsValid()) return false;
            bool filled = false;
            const std::function<void()> work = [&] {
                std::array<SavedItem, kMostInside> inside;
                const std::size_t count = std::min(contents.size(), inside.size());
                for (std::size_t i = 0; i < count; ++i) inside[i] = Saved(contents[i], 0);
                const SavedItem saved = Saved({kBackpack, std::max(hue, 0), hue >= 0 ? kBagStrength : 0}, count);
                std::copy_n(inside.begin(), count, saved.children->GetData());
                Il2CppObject* holder = HolderType().CreateNewInstance();
                if (!holder) return;
                hold[holder](static_cast<Il2CppObject*>(nullptr));
                Il2CppObject* state = held[holder]();
                if (!state) return;
                read[state](saved, 1, false, false, true);
                apply[item](state, false, false, false, false);
                filled = true;
            };
            const BNM::Exception problem = BNM::TryInvoke(work);
            if (problem.IsValid()) __android_log_print(ANDROID_LOG_WARN, "Hamburbur", "giveaway bag: %s: %s", problem.ClassName().c_str(), problem.Message().c_str());
            return filled && !problem.IsValid();
        }

        void Warn(const char* text) {
            static double next = 0.0;
            const double now = Runtime::Now();
            if (now < next) return;
            next = now + 5.0;
            Runtime::Notify(kProblem, text);
        }

        Waiting& Queue(::Component* object, int worth, bool filled) {
            Waiting& entry = waiting.emplace_back();
            entry.bag.Set(object);
            entry.worth = worth;
            entry.filled = filled;
            entry.frame = ::Time::GetFrameCount();
            entry.expires = Runtime::Now() + kPatience;
            return entry;
        }

        bool Price(::Component* object, int worth) {
            static BNM::Method<void> raise = ItemType().GetMethod("SetAdditionalSellValue", 1);
            static BNM::Method<int> extra = ItemType().GetMethod("get_additionalSellValue", 0);
            static BNM::Method<int> value = ItemType().GetMethod("get_sellValue", 0);
            static BNM::Method<bool> sellable = ItemType().GetMethod("get_isSellable", 0);
            ::Component* item = ItemOf(object);
            if (!item || !raise.IsValid() || !extra.IsValid()) return false;
            bool worked = false;
            const std::function<void()> work = [&] {
                raise[item](worth);
                const int added = extra[item]();
                const int total = value.IsValid() ? value[item]() : 0;
                const bool sells = !sellable.IsValid() || sellable[item]();
                __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "money bag: asked %d, added %d, total %d, sellable %d", worth, added, total, sells);
                worked = added >= worth && sells;
            };
            const BNM::Exception problem = BNM::TryInvoke(work);
            if (problem.IsValid()) __android_log_print(ANDROID_LOG_WARN, "Hamburbur", "money bag: %s: %s", problem.ClassName().c_str(), problem.Message().c_str());
            return worked && !problem.IsValid();
        }

        void Raise(::Component* object, int worth, bool spare) {
            if (!SpawnGuard::Begin(kPricing) || Price(object, worth)) return;
            if (spare) return Warn("This game version does not let me raise prices, so only the items inside count");
            ::Component* bar = ItemMods::Spawn(kGoldBar, object->GetTransform()->GetPosition() + Vector3(0.0f, 0.5f, 0.0f), Quaternion());
            if (!bar) return;
            ItemMods::Hold(bar, true);
            Queue(bar, worth, true).spare = true;
            Warn("The machine won't buy that bag, so sell the gold bar next to it");
        }

        bool Scatter(Vector3 position, const std::vector<ItemMods::Style>& contents) {
            bool any = false;
            for (std::size_t i = 0; i < std::min(contents.size(), kLooseItems); ++i) {
                const ItemMods::Style& style = contents[i];
                const Vector3 spot = position + ItemMods::Pile(Between(1, 9));
                const bool plain = style.strength == 0 && style.size == 0.0f;
                ::Component* item = plain ? ItemMods::Spawn(style.id, spot, Quaternion())
                                          : ItemMods::SpawnStyled(style.id, spot, Quaternion(), style.hue, style.strength, style.size);
                if (!item) continue;
                ItemMods::Hold(item, true);
                any = true;
            }
            return any;
        }

        void Give(Kind kind) {
            const Vector3 centre = Spot();
            ItemMods::SpawnInTurn(Options::giveawayBags.Int(), [centre, kind](int index) {
                const Vector3 offset = ItemMods::Pile(index);
                return Spawn(centre + Vector3(offset.x * 2.5f, offset.y, offset.z * 2.5f), false, kind) != nullptr;
            }, kBagsPerSecond, 1);
        }
    }

    bool CanPack(const std::string& id) { return id.find("backpack") == std::string::npos && id.find("quest") == std::string::npos; }

    Vector3 Spot() {
        const Vector3 forward = player->Head()->GetForward();
        const float length = std::sqrt(forward.x * forward.x + forward.z * forward.z);
        const Vector3 way = length > 0.01f ? Vector3(forward.x / length, 0.0f, forward.z / length) : Vector3(0.0f, 0.0f, 1.0f);
        return player->Head()->GetPosition() + way * 1.3f;
    }

    ::Component* Spawn(Vector3 position, bool gift, Kind kind) {
        const bool money = kind == Kind::Money;
        return SpawnFilled(position, Contents(gift, kind), money ? kMoneyHue : -1, money ? kWorth[Options::moneyWorth.Int()] : 0);
    }

    ::Component* SpawnFilled(Vector3 position, std::vector<ItemMods::Style> contents, int hue, int worth) {
        const bool fill = CanFill() && !SpawnGuard::Blocked(kFilling);
        if (!fill) {
            Warn("Bags can't be filled in this game version, dropping loose items");
            if (!Scatter(position, contents)) return nullptr;
        }
        ::Component* bag = reinterpret_cast<::Component*>(SpawnItem(kBackpack, position, Quaternion()));
        if (!bag || !bag->Alive()) {
            Warn("Join a room first");
            return nullptr;
        }
        ItemMods::Hold(bag, true);
        if (!fill && worth <= 0) return bag;
        Waiting& entry = Queue(bag, worth, !fill);
        entry.contents = std::move(contents);
        entry.hue = hue;
        return bag;
    }

    void Tick() {
        if (waiting.empty() || ::Time::GetFrameCount() - waiting.front().frame < kFramesBefore) return;
        Waiting& entry = waiting.front();
        ::Component* bag = entry.bag.Get();
        if (bag && Runtime::Now() < entry.expires) {
            if (!entry.filled) {
                if (SpawnGuard::Begin(kFilling) && !Fill(bag, entry.contents, entry.hue)) Warn("The game did not let me fill the bag");
                entry.filled = true;
                entry.frame = ::Time::GetFrameCount();
                if (entry.worth > 0) return;
            } else {
                Raise(bag, entry.worth, entry.spare);
            }
        }
        entry.bag.Set(nullptr);
        waiting.pop_front();
    }

    void Register() {
        Registry::AddButton(Category::kSpawnItems, kTitle, "Drops big bags full of rare items in front of you, pick how many in Bag Settings", [] { Give(Kind::Giveaway); })
                .supported = ItemMods::CanSpawn;
        Registry::AddButton(Category::kSpawnItems, kMoneyTitle, "Drops green bags that sell for a lot of money, pick how many and how much in Bag Settings", [] { Give(Kind::Money); })
                .supported = ItemMods::CanSpawn;
    }
}
