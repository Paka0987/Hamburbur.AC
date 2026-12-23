#include "BurgerBot.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Game.hpp"
#include "ItemMods.hpp"
#include "Monsters.hpp"
#include "RobotVoice.hpp"
#include "Sound.hpp"
#include "SpawnGuard.hpp"
#include "Speech.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace Hamburbur::BurgerBot {
    using namespace Game;
    using BotBrain::Request;
    using BotBrain::Wish;

    namespace {
        constexpr const char* kName = "Burger Bot";
        constexpr double kSpawnGap = 0.15;
        constexpr float kSpeakerRange = 3.0f;
        constexpr float kInFront = 0.9f;

        struct Other {
            Ref<NetPlayer> player;
            std::string name;
        };

        struct Order {
            std::string id;
            Vector3 place;
            int hue = -1;
            float size = 0.0f;
        };

        std::vector<std::unique_ptr<Other>> others;
        std::deque<Order> orders;
        double nextSpawn = 0.0;
        double nextRequest = 0.0;
        Mod* mod = nullptr;
        std::mutex textLock;
        std::string lastHeard;

        std::string Pick(std::initializer_list<const char*> lines) { return *(lines.begin() + std::rand() % static_cast<int>(lines.size())); }

        void Speak(const std::string& text) {
            if (!Options::botVoice.On() || !SoundBoard::FreeFor(kName)) {
                Runtime::Notify(kName, text);
                return;
            }
            std::thread([text] {
                const std::vector<std::int16_t> speech = RobotVoice::Say(text);
                Speech::Deafen(static_cast<double>(speech.size()) / RobotVoice::kRate + 0.5);
                SoundBoard::PlaySamples(kName, speech, RobotVoice::kRate);
            }).detach();
        }

        ::Transform* HeadOf(Other* other) {
            NetPlayer* found = other ? other->player.Get() : nullptr;
            ::Transform* head = found ? found->Part("head") : nullptr;
            return head && head->Alive() ? head : nullptr;
        }

        Other* Speaker(const Speech::Heard& heard) {
            auto* source = heard.source ? static_cast<::Component*>(heard.source->Get()) : nullptr;
            Other* best = nullptr;
            if (source && source->Alive()) {
                const Vector3 place = source->GetTransform()->GetPosition();
                float closest = kSpeakerRange;
                for (const auto& other : others) {
                    ::Transform* head = HeadOf(other.get());
                    const float distance = head ? Vector3::Distance(head->GetPosition(), place) : closest;
                    if (distance >= closest) continue;
                    closest = distance;
                    best = other.get();
                }
            }
            return best || others.size() != 1 ? best : others.front().get();
        }

        Vector3 Before(::Transform* head) {
            Vector3 forward = head->GetForward();
            forward.y = 0.0f;
            forward = forward.sqrMagnitude() > 0.0001f ? Vector3::Normalize(forward) : Vector3(0.0f, 0.0f, 1.0f);
            return head->GetPosition() + forward * kInFront;
        }

        void GoTo(Other* other) {
            ::Transform* head = HeadOf(other);
            if (!head) return Speak("I can not find that player.");
            Speak("Teleporting to " + other->name + ".");
            player->Teleport(head->GetPosition());
        }

        void Serve(const Request& request, ::Transform* head, bool random) {
            const int count = std::min(request.count, Options::botMost.Int());
            const Vector3 centre = Before(head);
            std::string id = request.target;
            for (int i = 0; i < count; ++i) {
                if (random) {
                    for (int tries = 0; tries == 0 || (tries < 20 && SpawnGuard::Blocked(id)); ++tries) id = Data::items[static_cast<std::size_t>(std::rand()) % Data::items.size()];
                }
                const float angle = static_cast<float>(i) * 2.4f;
                const float radius = 0.18f * std::sqrt(static_cast<float>(i));
                orders.push_back({id, centre + Vector3(std::cos(angle) * radius, 0.1f, std::sin(angle) * radius), request.hue, request.size});
            }
            const std::string name = random ? "surprise" : BotBrain::SpokenItem(id);
            if (request.count > count) Speak("I can only make " + BotBrain::Number(count) + " at once.");
            else if (count > 1) Speak(BotBrain::Number(count) + " times " + name + ", coming right up.");
            else Speak(Pick({"One ", "Order up, ", "Here is your "}) + name + ".");
        }

        void Handle(const Speech::Heard& heard) {
            const Request& request = heard.request;
            {
                std::scoped_lock guard(textLock);
                lastHeard = heard.text;
            }
            Other* speaker = heard.mine ? nullptr : Speaker(heard);
            ::Transform* head = speaker ? HeadOf(speaker) : nullptr;
            Runtime::Notify(kName, (heard.mine ? "You" : speaker ? speaker->name : "Someone") + ": " + heard.text);
            if (!head) head = player->Head();

            switch (request.wish) {
                case Wish::Listen: return Speak(Pick({"Yes?", "What can I get you?", "Burger Bot is listening."}));
                case Wish::Hello: return Speak(Pick({"Hello, my friend.", "Hi, are you hungry?"}));
                case Wish::Who: return Speak("I am Burger Bot. I make items, not burgers.");
                case Wish::Help: return Speak("Say Burger Bot, spawn, and an item. Or say, teleport to, and a player.");
                case Wish::Thanks: return Speak(Pick({"You are welcome.", "Come back soon."}));
                case Wish::Joke:
                    return Speak(Pick({"Why did the burger cross the road? Because the chicken was busy.", "What do you call a cold burger? A chili burger.",
                                       "I told a joke about cheese. It was too cheesy."}));
                case Wish::Quiet:
                    orders.clear();
                    return SoundBoard::Stop();
                case Wish::Confused: return Speak(Pick({"I did not understand that.", "Please say that again."}));
                case Wish::UnknownItem: return Speak("Sorry, that is not on the menu.");
                case Wish::UnknownPlayer: return Speak("I do not know that player.");
                default: break;
            }

            const double now = Runtime::Now();
            if (now < nextRequest || !orders.empty()) return Speak("Please wait, the grill is hot.");
            nextRequest = now + Options::botWait.Float();
            switch (request.wish) {
                case Wish::ToSpeaker:
                    if (!Options::botTeleport.On()) return Speak("Teleporting is turned off.");
                    if (heard.mine) return Speak("You are already here.");
                    if (!speaker) return Speak("I can not tell who you are.");
                    return GoTo(speaker);
                case Wish::ToPlayer: {
                    if (!Options::botTeleport.On()) return Speak("Teleporting is turned off.");
                    for (const auto& other : others) if (other->name == request.target) return GoTo(other.get());
                    return Speak("I can not find that player.");
                }
                case Wish::Monster:
                    if (!Options::botMonsters.On() || !Monsters::CanSpawn()) return Speak("Monsters are not on the menu today.");
                    Speak("One " + BotBrain::SpokenMonster(request.target) + ", good luck.");
                    return Monsters::Spawn(request.target, Before(head));
                case Wish::Item:
                    if (SpawnGuard::Blocked(request.target)) return Speak("Sorry, that item is not safe.");
                    return Serve(request, head, false);
                case Wish::RandomItem: return Serve(request, head, true);
                default: return;
            }
        }

        void SpawnNext() {
            const double now = Runtime::Now();
            if (orders.empty() || now < nextSpawn) return;
            nextSpawn = now + kSpawnGap;
            const Order order = std::move(orders.front());
            orders.pop_front();
            const bool styled = order.hue >= 0 || order.size != 0.0f;
            ::Component* item = styled ? ItemMods::SpawnStyled(order.id, order.place, Quaternion(), std::max(order.hue, 0), order.hue >= 0 ? 127 : 0, order.size)
                                       : ItemMods::Spawn(order.id, order.place, Quaternion());
            if (item) ItemMods::Hold(item);
            else orders.clear();
        }

        void Close() {
            Speech::Stop();
            orders.clear();
        }
    }

    void Update(const std::vector<NetPlayer*>& present) {
        others.clear();
        if (!mod || !mod->enabled.load()) return;
        std::vector<std::string> names;
        for (NetPlayer* entry : present) {
            auto other = std::make_unique<Other>();
            other->player.Set(entry);
            other->name = entry->DisplayName();
            names.push_back(other->name);
            others.push_back(std::move(other));
        }
        std::sort(names.begin(), names.end());
        Speech::SetPlayers(names);
    }

    void Tick() {
        if (!mod || !mod->enabled.load()) return;
        try {
            for (const Speech::Heard& heard : Speech::Take()) Handle(heard);
            SpawnNext();
        } catch (const std::exception& error) {
            orders.clear();
            Runtime::Notify(kName, error.what());
        }
    }

    std::string Status() { return Speech::Status(); }

    std::string LastHeard() {
        std::scoped_lock guard(textLock);
        return lastHeard;
    }

    void Register() {
        mod = &Registry::AddToggle(Category::kBurgerBot, kName, "Say \"Burger Bot, spawn a banana\" or \"Burger Bot, TP to me\"", [] {}, [] { Speech::Start(); }, Close);
        mod->supported = [] { return ItemMods::CanSpawn() && Speech::CanHear(); };
        Registry::AddButton(Category::kBurgerBot, "Test Voice", "Burger Bot introduces itself through your mic",
                            [] { Speak("Hello, I am Burger Bot. Say Burger Bot, and then what you want."); });
    }
}
