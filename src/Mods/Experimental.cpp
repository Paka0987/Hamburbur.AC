#include "Experimental.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Game.hpp"
#include "Giveaway.hpp"
#include "ItemMods.hpp"
#include "Kits.hpp"
#include "Loot.hpp"
#include "SpawnGuard.hpp"
#include "Weapons.hpp"

#include <android/log.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace Hamburbur::Experimental {
    using namespace Game;

    namespace {
        constexpr const char* kSell = "Increase Sell Value";
        constexpr const char* kRaising = "Raising a sale";
        constexpr const char* kRemote = "Sell From Anywhere";
        constexpr const char* kPressing = "Pressing the sell button";
        constexpr const char* kCopies = "Bag Of Held Item";
        constexpr const char* kKitBag = "Item Kit Bag";
        constexpr const char* kMachine = "ItemSellingMachineController";
        constexpr double kSaleTime = 20.0;
        constexpr double kSettle = 1.5;
        constexpr double kStale = 0.5;
        constexpr double kLongestTrip = 20.0;
        constexpr float kMachineRange = 12.0f;
        constexpr int kSellButtons = 10;
        constexpr std::int64_t kMostPaid = 1'000'000'000;

        bool raising = false;
        bool wide = true;
        bool worked = false;
        bool warned = false;
        bool awaiting = false;
        double saleUntil = 0.0;
        double reportAt = 0.0;
        double lastSeen = 0.0;
        std::int64_t paid = 0;
        std::int64_t raised = 0;

        bool selling = false;
        int sold = 0;
        double pressAt = 0.0;
        double tripEnds = 0.0;

        BNM::Class MachineType() {
            static BNM::Class type = Find(kMachine);
            return type;
        }

        ::Component* Machine() {
            if (!MachineType().IsValid() || !player) return nullptr;
            const Vector3 here = player->Head()->GetPosition();
            ::Component* closest = nullptr;
            float best = 0.0f;
            for (UnityObject* object : Objects(MachineType())) {
                auto* machine = reinterpret_cast<::Component*>(object);
                if (!machine || !machine->Alive()) continue;
                const float distance = Vector3::Distance(machine->GetTransform()->GetPosition(), here);
                if (closest && distance >= best) continue;
                closest = machine;
                best = distance;
            }
            return closest;
        }

        Vector3 SellSpot(::Component* machine) {
            const Vector3 place = machine->GetTransform()->GetPosition();
            for (const Data::Place& known : Data::places) {
                const Vector3 spot(known.position[0], known.position[1] + 0.3f, known.position[2]);
                if (std::string(known.name) == "Selling Machine" && Vector3::Distance(spot, place) < kMachineRange) return spot;
            }
            return place + Vector3(0.0f, 1.2f, 0.0f);
        }

        bool AtMachine() {
            ::Component* machine = Machine();
            return machine && Vector3::Distance(machine->GetTransform()->GetPosition(), player->Head()->GetPosition()) < kMachineRange;
        }

        void SaleStarted() {
            saleUntil = Runtime::Now() + kSaleTime;
            awaiting = true;
        }

        std::int64_t Raise(std::int64_t amount) {
            if (!raising || givingMoney || amount <= 0) return amount;
            const double now = Runtime::Now();
            if (now >= saleUntil && (now - lastSeen > kStale || !AtMachine())) return amount;
            if (SpawnGuard::Blocked(kRaising) || !SpawnGuard::Begin(kRaising)) return amount;
            const std::int64_t times = Options::sellValue.Int();
            const std::int64_t result = std::max(amount, amount > kMostPaid / times ? kMostPaid : amount * times);
            worked = true;
            awaiting = false;
            paid += amount;
            raised += result;
            reportAt = now + 1.0;
            return result;
        }

        void (*oldPay)(std::int64_t, void*) = nullptr;
        void NewPay(std::int64_t amount, void* method) {
            std::int64_t result = wide ? amount : static_cast<std::int32_t>(amount);
            try {
                result = Raise(result);
            } catch (const std::exception&) {
            }
            oldPay(result, method);
        }

        void (*oldPress)(void*, int, void*) = nullptr;
        void NewPress(void* self, int button, void* method) {
            if (raising) SaleStarted();
            oldPress(self, button, method);
        }

        bool Install() {
            static const bool ready = [] {
                const auto pay = Find("GameManager").GetMethod("AddPlayerMoney", {"amount"});
                if (!pay.IsValid()) return false;
                const auto* info = pay.GetInfo();
                const auto type = info->parameters[0]->type;
                const bool isStatic = (info->flags & 0x0010) != 0;
                wide = type == BNM::IL2CPP::IL2CPP_TYPE_I8;
                if (!isStatic || (!wide && type != BNM::IL2CPP::IL2CPP_TYPE_I4)) return false;
                BNM::BasicHook(pay, NewPay, oldPay);
                const auto press = MachineType().IsValid() ? MachineType().GetMethod("RPC_ButtonPressed", 1) : BNM::MethodBase();
                if (press.IsValid()) BNM::BasicHook(press, NewPress, oldPress);
                __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "sell value: pay hook %d, sell button hook %d", oldPay != nullptr, oldPress != nullptr);
                return oldPay != nullptr;
            }();
            return ready;
        }

        void SaveNames() {
            static bool saved = false;
            if (saved) return;
            saved = true;
            std::ofstream file(Config::Folder() / "sell-names.txt", std::ios::trunc);
            for (const char* name : {kMachine, "GrabbableItem", "GrabbableObject", "GameManager"}) {
                const BNM::Class type = Find(name);
                if (!type.IsValid()) continue;
                file << name << "\n";
                for (const BNM::FieldBase& field : type.GetFields(false)) {
                    const auto kind = field.GetType();
                    file << "  field " << field.GetInfo()->name << " : " << (kind.IsValid() ? kind.GetClass()->name : "unknown") << "\n";
                }
                for (const BNM::MethodBase& method : type.GetMethods(false)) file << "  method " << method.GetInfo()->name << " " << static_cast<int>(method.GetInfo()->parameters_count) << "\n";
            }
        }

        void Refuse(const char* reason) {
            Runtime::Notify(kSell, reason);
            throw std::runtime_error(reason);
        }

        void StartRaising() {
            if (SpawnGuard::Blocked(kRaising) || !SpawnGuard::Begin(kSell)) Refuse("It closed the game before, Unblock Crashed Spawns in Prefabs lets you try again");
            if (!Install()) Refuse("This game version pays in another way");
            SaveNames();
            raising = true;
            saleUntil = 0.0;
            awaiting = false;
            paid = raised = 0;
        }

        void WatchSales() {
            const double now = Runtime::Now();
            lastSeen = now;
            if (paid > 0 && now >= reportAt) {
                Runtime::Notify(kSell, "A sale of " + std::to_string(paid) + " paid you " + std::to_string(raised));
                paid = raised = 0;
            }
            if (!awaiting || now < saleUntil) return;
            awaiting = false;
            if (worked || warned) return;
            warned = true;
            Runtime::Notify(kSell, "No money came in after that sale, so nothing was raised");
        }

        void SellNearby() {
            if (selling) return Runtime::Notify(kRemote, "Still selling the last pile");
            ::Component* machine = Machine();
            if (!machine) return Runtime::Notify(kRemote, "There is no selling machine here");
            if (SpawnGuard::Blocked(kPressing)) return Runtime::Notify(kRemote, "It closed the game before, Unblock Crashed Spawns in Prefabs lets you try again");
            sold = Loot::SendTo(SellSpot(machine));
            if (sold == 0) return Runtime::Notify(kRemote, "There are no loose items near you");
            selling = true;
            pressAt = Runtime::Now() + kSettle;
            tripEnds = Runtime::Now() + kLongestTrip;
        }

        void Pack(const char* title, std::vector<ItemMods::Style> contents, const char* empty) {
            std::erase_if(contents, [](const ItemMods::Style& style) { return !Giveaway::CanPack(style.id) || SpawnGuard::Blocked(style.id); });
            if (contents.empty()) return Runtime::Notify(title, empty);
            Giveaway::SpawnFilled(Giveaway::Spot(), std::move(contents));
        }

        void PackHeld() {
            for (const bool left : {false, true}) {
                ::Component* item = Weapons::HeldItem(left);
                const auto style = item && item->Alive() ? ItemMods::Describe(item) : std::nullopt;
                if (!style) continue;
                Pack(kCopies, std::vector<ItemMods::Style>(static_cast<std::size_t>(Options::giveawayItems.Int()), *style), "Bags and quest items can't go in a bag");
                return;
            }
            Runtime::Notify(kCopies, "Hold the item you want a bag of");
        }

        void PackKit() { Pack(kKitBag, Kits::Items(), "Your kit is empty, fill it in Items > Item Kit first"); }
    }

    void Tick() {
        if (!selling) return;
        const double now = Runtime::Now();
        if (Loot::Busy() && now < tripEnds) {
            pressAt = now + kSettle;
            return;
        }
        if (now < pressAt) return;
        selling = false;
        ::Component* machine = Machine();
        if (!machine || !SpawnGuard::Begin(kPressing)) return;
        static BNM::Method<void> press = MachineType().GetMethod("RPC_ButtonPressed", 1);
        if (raising) SaleStarted();
        for (int button = 0; button < kSellButtons; ++button) press[machine](button);
        Runtime::Notify(kRemote, "Pressed the sell button for " + std::to_string(sold) + " items");
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kExperimental, kSell, "Not tested. Pays you more when items are sold, pick how much in Experimental Settings", WatchSales, StartRaising, [] { raising = false; })
                .supported = [] { return HasMethod("GameManager", "AddPlayerMoney", 1); };
        AddButton(Category::kExperimental, kRemote, "Not tested. Sends loose items around you to the selling machine and presses its button", SellNearby)
                .supported = [] { return Loot::Supported() && HasMethod(kMachine, "RPC_ButtonPressed", 1); };
        AddButton(Category::kExperimental, kCopies, "Not tested. Drops a bag full of copies of the item in your hand, with its color and size", PackHeld)
                .supported = [] { return ItemMods::CanSpawn() && Weapons::CanSeeHeldItems(); };
        AddButton(Category::kExperimental, kKitBag, "Not tested. Drops one bag with everything from your Item Kit in it", PackKit).supported = ItemMods::CanSpawn;
    }
}
