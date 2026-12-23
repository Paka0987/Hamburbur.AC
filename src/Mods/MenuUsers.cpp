#include "MenuUsers.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Handshake.hpp"
#include "LinePool.hpp"

#include <android/log.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>

namespace Hamburbur::MenuUsers {
    using namespace Game;

    namespace {
        struct Pair {
            std::uint64_t low;
            std::uint64_t high;
        };

        struct Message {
            std::uint32_t from;
            Handshake::Kind kind;
        };

        enum class Data { Unknown, Array, Segment, Span };

        using Packet = std::array<std::uint8_t, 10>;
        using Receiver = void (*)(Il2CppObject*, void*, std::uint32_t, Pair, Pair, void*);
        using ArraySender = void (*)(void*, std::uint32_t, Pair, void*, void*);
        using SpanSender = void (*)(void*, std::uint32_t, Pair, Pair, void*);

        constexpr Pair kKey{0x75627275626D6148ULL, 0x0000000143412E72ULL};
        constexpr std::uint8_t kMark[] = {'H', 'B', 'A', 'C', 1};
        constexpr std::string_view kCallback = "OnReliableDataReceived";
        constexpr std::uint32_t kObjectHeader = 16;

        struct Hook {
            Receiver original = nullptr;
            Data data = Data::Unknown;
        };

        std::map<void*, Hook> hooks;
        std::mutex inboxLock;
        std::vector<Message> inbox;
        Handshake handshake;
        std::vector<std::unique_ptr<Ref<NetPlayer>>> users;
        std::set<std::uint32_t> announced;
        std::uint32_t localPlayer = 0;
        void* lastRunner = nullptr;
        BNM::IL2CPP::MethodInfo* sender = nullptr;
        Data sendData = Data::Unknown;
        std::string problem = "not in a room yet";
        std::string saved;
        int listening = 0;
        int sent = 0;
        int received = 0;
        LinePool markers;

        bool Ends(std::string_view text, std::string_view end) { return text.size() >= end.size() && text.substr(text.size() - end.size()) == end; }

        std::uint32_t SizeOf(BNM::Class type) {
            static const bool trusted = BNM::Class("System", "Int32").GetClass()->instance_size == kObjectHeader + sizeof(std::int32_t);
            if (!trusted || !type.IsValid()) return 0;
            (void) type.GetFields(false);
            const std::uint32_t whole = type.GetClass()->instance_size;
            return whole > kObjectHeader ? whole - kObjectHeader : 0;
        }

        Data KindOf(BNM::Class type) {
            if (!type.IsValid() || !type.GetClass()->name) return Data::Unknown;
            const std::string_view name = type.GetClass()->name;
            if (name == "Byte[]") return Data::Array;
            if (name.starts_with("ArraySegment") && SizeOf(type) == sizeof(Pair)) return Data::Segment;
            if (name.starts_with("ReadOnlySpan") && SizeOf(type) == sizeof(Pair)) return Data::Span;
            return Data::Unknown;
        }

        bool Fits(BNM::Class player, BNM::Class key) { return SizeOf(player) == sizeof(std::uint32_t) && SizeOf(key) == sizeof(Pair); }

        const std::uint8_t* Bytes(Data kind, const Pair& data, int& size) {
            if (kind == Data::Span) {
                size = static_cast<std::int32_t>(data.high);
                return reinterpret_cast<const std::uint8_t*>(data.low);
            }
            auto* array = reinterpret_cast<BNM::Structures::Mono::Array<std::uint8_t>*>(data.low);
            size = static_cast<std::int32_t>(data.high >> 32);
            return array ? array->GetData() + static_cast<std::int32_t>(data.high) : nullptr;
        }

        bool Read(Data kind, const Pair& data, std::uint32_t player) {
            int size = 0;
            const std::uint8_t* bytes = Bytes(kind, data, size);
            if (!bytes || size < static_cast<int>(sizeof(Packet)) || std::memcmp(bytes, kMark, sizeof kMark) != 0) return false;
            const std::uint8_t type = bytes[sizeof kMark];
            std::uint32_t claimed = 0;
            std::memcpy(&claimed, bytes + sizeof kMark + 1, sizeof claimed);
            const std::uint32_t from = player == 0 || player == localPlayer ? claimed : player;
            if (type < 1 || type > 3 || from == 0 || from == localPlayer) return true;
            std::scoped_lock guard(inboxLock);
            if (inbox.size() < 64) inbox.push_back({from, static_cast<Handshake::Kind>(type)});
            return true;
        }

        void Receive(Il2CppObject* self, void* runner, std::uint32_t player, Pair key, Pair data, void* method) {
            const auto found = hooks.find(self->klass);
            if (found == hooks.end()) return;
            if (key.low == kKey.low && key.high == kKey.high && Read(found->second.data, data, player)) return;
            found->second.original(self, runner, player, key, data, method);
        }

        void Listen(Il2CppObject* target) {
            if (!target || !target->klass || hooks.contains(target->klass)) return;
            Hook& hook = hooks[target->klass];
            const BNM::Class type(target);
            for (const BNM::MethodBase& method : type.GetMethods()) {
                const auto* info = method.GetInfo();
                if (!info || !info->name || info->parameters_count != 4 || !Ends(info->name, kCallback)) continue;
                hook.data = KindOf(BNM::Class(info->parameters[3]));
                if (hook.data == Data::Unknown || hook.data == Data::Array || !Fits(BNM::Class(info->parameters[1]), BNM::Class(info->parameters[2]))) {
                    problem = "the receive call has an unknown layout";
                    continue;
                }
                auto* owner = target->klass;
                for (int i = 0; i < owner->vtable_count; ++i) {
                    auto& slot = owner->vtable[i];
                    if (slot.method != info || !slot.methodPtr) continue;
                    if (!hook.original) hook.original = reinterpret_cast<Receiver>(slot.methodPtr);
                    slot.methodPtr = reinterpret_cast<decltype(slot.methodPtr)>(Receive);
                }
                if (hook.original) {
                    ++listening;
                    return;
                }
            }
        }

        void ListenAll(Il2CppObject* runner) {
            using Objects = BNM::Structures::Mono::Array<Il2CppObject*>;
            static const std::vector<BNM::FieldBase> fields = BNM::Class("Fusion", "NetworkRunner").GetFields(false);
            constexpr int kStatic = 0x10;
            for (const BNM::FieldBase& field : fields) {
                const auto* info = field.GetInfo();
                if (!info || !info->type || !info->name || info->type->attrs & kStatic || info->offset <= 0) continue;
                const BNM::Class type(info->type);
                if (!type.IsValid() || !type.GetClass()->name) continue;
                const std::string_view name = type.GetClass()->name;
                const bool list = name == "List`1";
                if (!list && name != "INetworkRunnerCallbacks[]") continue;
                if (list) {
                    const auto item = type.GetMethod("get_Item", 1);
                    if (!item.IsValid() || BNM::Class(item.GetInfo()->return_type).GetClass() != BNM::Class("Fusion", "INetworkRunnerCallbacks").GetClass()) continue;
                }
                auto* value = *reinterpret_cast<Il2CppObject**>(reinterpret_cast<std::uint8_t*>(runner) + info->offset);
                if (!value) continue;
                auto* items = list ? reinterpret_cast<BNM::Structures::Mono::List<Il2CppObject*>*>(value)->items : reinterpret_cast<Objects*>(value);
                const int count = list ? reinterpret_cast<BNM::Structures::Mono::List<Il2CppObject*>*>(value)->size : static_cast<int>(items->GetCapacity());
                for (int i = 0; items && i < std::min(count, static_cast<int>(items->GetCapacity())); ++i) Listen(items->GetData()[i]);
            }
        }

        bool FindSender() {
            static const bool found = [] {
                for (const BNM::MethodBase& method : BNM::Class("Fusion", "NetworkRunner").GetMethods(false)) {
                    auto* info = method.GetInfo();
                    if (!info || !info->name || std::string_view(info->name) != "SendReliableDataToPlayer" || info->parameters_count != 3) continue;
                    sendData = KindOf(BNM::Class(info->parameters[2]));
                    if ((sendData != Data::Array && sendData != Data::Span) || !Fits(BNM::Class(info->parameters[0]), BNM::Class(info->parameters[1]))) continue;
                    sender = info;
                    return true;
                }
                return false;
            }();
            return found;
        }

        void Send(std::uint32_t player, Handshake::Kind kind) {
            Packet packet{};
            std::memcpy(packet.data(), kMark, sizeof kMark);
            packet[sizeof kMark] = static_cast<std::uint8_t>(kind);
            std::memcpy(packet.data() + sizeof kMark + 1, &localPlayer, sizeof localPlayer);
            if (sendData == Data::Span) {
                const Pair span{reinterpret_cast<std::uint64_t>(packet.data()), packet.size()};
                reinterpret_cast<SpanSender>(sender->methodPointer)(lastRunner, player, kKey, span, sender);
            } else {
                auto* array = BNM::Structures::Mono::Array<std::uint8_t>::Create(packet.size());
                std::copy(packet.begin(), packet.end(), array->GetData());
                reinterpret_cast<ArraySender>(sender->methodPointer)(lastRunner, player, kKey, array, sender);
            }
            ++sent;
        }

        std::uint32_t Owner(NetPlayer* other) {
            static BNM::Class type("Fusion", "NetworkObject");
            static BNM::Method<std::uint32_t> authority = type.GetMethod("get_StateAuthority", 0);
            if (!authority.IsValid()) return 0;
            ::GameObject* object = other->GetGameObject();
            auto* network = object && object->Alive() ? object->GetComponent(type.GetMonoType()) : nullptr;
            return network && reinterpret_cast<UnityObject*>(network)->Alive() ? authority[static_cast<void*>(network)]() : 0;
        }

        Il2CppObject* Runner() {
            static BNM::Method<Il2CppObject*> method = Find("PrefabGenerator").GetMethod("get_runner", 0);
            static BNM::Method<Il2CppObject*> local = NetPlayer::Type().GetMethod("get_localPlayer", 0);
            auto* mine = local.IsValid() ? reinterpret_cast<NetPlayer*>(local()) : nullptr;
            if (!mine || !mine->Alive()) return nullptr;
            auto* runner = method.IsValid() ? method() : nullptr;
            return runner && reinterpret_cast<UnityObject*>(runner)->Alive() ? runner : nullptr;
        }

        void SaveReport() {
            std::string text = "status: " + problem + "\nlistening on " + std::to_string(listening) + " of " + std::to_string(hooks.size()) +
                               "\nsent " + std::to_string(sent) + "\nreceived " + std::to_string(received) + "\nmenu users " + std::to_string(users.size()) + "\n";
            if (text == saved) return;
            saved = text;
            std::ofstream(Config::Folder() / "menu-users.txt") << text;
            __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "menu users: %s, listening %d, sent %d, received %d", problem.c_str(), listening, sent, received);
        }

        void Forget() {
            handshake.Clear();
            announced.clear();
            users.clear();
            std::scoped_lock guard(inboxLock);
            inbox.clear();
        }

        void Exchange(const std::vector<NetPlayer*>& others) {
            static BNM::Method<std::uint32_t> local = BNM::Class("Fusion", "NetworkRunner").GetMethod("get_LocalPlayer", 0);
            Il2CppObject* runner = Runner();
            const std::uint32_t mine = runner && local.IsValid() ? local[static_cast<void*>(runner)]() : 0;
            if (runner != lastRunner || mine != localPlayer) Forget();
            lastRunner = runner;
            localPlayer = mine;
            if (!runner || mine == 0) {
                problem = "not in a room yet";
                return;
            }
            if (!FindSender()) {
                problem = "this game version has no known way to send";
                return;
            }
            if (hooks.empty()) problem = "the game has nothing to listen on";
            ListenAll(runner);
            if (listening == 0) return;
            problem = "working";

            std::vector<Message> messages;
            {
                std::scoped_lock guard(inboxLock);
                messages.swap(inbox);
            }
            const double now = Runtime::Now();
            for (const Message& message : messages) {
                ++received;
                handshake.Receive(message.from, message.kind, now);
            }

            std::map<std::uint32_t, NetPlayer*> present;
            for (NetPlayer* other : others) {
                const std::uint32_t owner = Owner(other);
                if (owner != 0 && owner != mine) present.try_emplace(owner, other);
            }
            std::vector<std::uint32_t> ids;
            for (const auto& [id, other] : present) ids.push_back(id);
            handshake.Scan(ids, Options::showMenuUser.On(), now);

            users.clear();
            for (const auto& [id, other] : present) {
                if (!handshake.Uses(id)) {
                    announced.erase(id);
                    continue;
                }
                auto entry = std::make_unique<Ref<NetPlayer>>();
                entry->Set(other);
                users.push_back(std::move(entry));
                if (announced.insert(id).second) Runtime::Notify("Menu User", other->DisplayName() + " is using Hamburbur.AC");
            }
            std::erase_if(announced, [&](std::uint32_t id) { return !present.contains(id); });
        }

        void DrawMarkers() {
            markers.Begin();
            constexpr float kLift = 0.55f;
            constexpr float kWide = 0.08f;
            constexpr float kTall = 0.13f;
            for (const auto& entry : users) {
                NetPlayer* other = entry->Get();
                ::Transform* head = other ? other->Part("head") : nullptr;
                if (!head || !head->Alive()) continue;
                const Vector3 centre = head->GetPosition() + Vector3(0.0f, kLift, 0.0f);
                const Vector3 top = centre + Vector3(0.0f, kTall, 0.0f);
                const Vector3 bottom = centre - Vector3(0.0f, kTall, 0.0f);
                const Vector3 sides[] = {centre + Vector3(kWide, 0.0f, 0.0f), centre + Vector3(0.0f, 0.0f, kWide),
                                         centre - Vector3(kWide, 0.0f, 0.0f), centre - Vector3(0.0f, 0.0f, kWide)};
                markers.Draw({top, sides[0], bottom, sides[2], top, sides[1], bottom, sides[3], top}, ThemeColour());
                markers.Draw({sides[0], sides[1], sides[2], sides[3], sides[0]}, ThemeColour());
            }
            markers.End();
        }
    }

    void Update(const std::vector<NetPlayer*>& others) {
        constexpr int kMostErrors = 5;
        static int errors = 0;
        if (errors >= kMostErrors) return;
        try {
            Exchange(others);
            errors = 0;
        } catch (...) {
            ++errors;
            Forget();
            problem = "the game reported an error";
            if (errors < kMostErrors) return SaveReport();
            problem = "stopped after errors";
            Runtime::Notify("Menu Users", "Stopped after an error");
        }
        SaveReport();
    }

    bool Has(NetPlayer* other) {
        return std::any_of(users.begin(), users.end(), [other](const auto& entry) { return entry->Get() == other; });
    }

    void Register() {
        handshake.send = Send;
        Mod& mod = Registry::AddToggle(Category::kMenuUsers, "Menu User Markers", "Draws a diamond over everyone who uses this menu", DrawMarkers, {}, [] { markers.Clear(); });
        mod.supported = [] { return BNM::Class("Fusion", "NetworkRunner").IsValid() && FindSender(); };
    }
}
