#include "Protection.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"

#include <android/log.h>

#include <Internals.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace Hamburbur::Protection {
    using namespace Game;

    namespace {
        struct Call {
            const char* name;
            const char* label;
            int parameters;
            bool onlyWhenOn = false;
            bool isHit = false;
        };

        constexpr Call kCalls[] = {
                {"RPC_AddForce", "Push", 1},
                {"RPC_AddForce", "Push", 2},
                {"RPC_Teleport", "Teleport", 1},
                {"RPC_DoPlayerDie", "Kill", 2},
                {"RPC_PlayerHit", "Hit", 5, false, true},
                {"RPC_PlayerHit", "Hit", 3},
                {"RPC_PlayerStun", "Stun", 4},
                {"RPC_PlayerStun", "Stun", 1},
                {"RPC_AwardKill", "Fake kill", 0},
                {"RPC_AttachToGiantHand", "Giant hand", 4, true},
                {"RPC_AttachTo", "Grab", 4, true},
                {"RPC_AttachToAttachable", "Grab", 4, true},
                {"RPC_TagAsStinky", "Stinky", 0},
                {"RPC_TagAsStinky", "Stinky", 1, true},
                {"RPC_ShakeScreen", "Screen shake", 5},
                {"RPC_SetJellyEffect", "Jelly", 2},
                {"RPC_SetRadioActive", "Radioactive", 3},
                {"RPC_SetRadioActive", "Radioactive", 1},
                {"RPC_SetHide", "Hide", 1, true},
                {"RPC_LaunchGhost", "Ghost launch", 1},
                {"RPC_SetWetActive", "Wet", 1},
                {"RPC_SetMuffledVoiceEnabled", "Muffled voice", 1, true},
                {"RPC_SetSqueakyVoiceEnabled", "Squeaky voice", 1, true},
                {"RPC_SetColorHSV", "Color change", 4},
        };
        constexpr std::size_t kCount = std::size(kCalls);

        using Handler = void (*)(void*, void*, void*, void*, void*, void*, void*, void*,
                                 double, double, double, double, double, double, double, double);

        Handler originals[kCount] = {};
        Mod* blocker = nullptr;
        BNM::Field<bool> fromNetwork{};
        double nextNotice = 0.0;
        int installed = 0;

        std::map<std::string, int> blocked;
        bool reportWanted = true;
        double nextReport = 0.0;

        void Note(const char* name, const char* label) {
            ++blocked[name];
            reportWanted = true;
            __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "blocked %s", name);
            const double now = Runtime::Now();
            if (now < nextNotice) return;
            nextNotice = now + 2.0;
            Runtime::Notify("RPC Blocker", std::string("Blocked: ") + label);
        }

        int Damage(void* argument) { return static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(argument)); }

        bool IsOn(void* argument) { return (reinterpret_cast<std::uintptr_t>(argument) & 0xFF) != 0; }

        bool Block(const Call& call, void* self, void* first, void* third) {
            if (!blocker || !blocker->enabled.load() || !self || !fromNetwork.Get()) return false;
            if (call.onlyWhenOn && !IsOn(first)) return false;
            if (call.isHit && Options::allowPushes.On() && Damage(first) <= 0 && !IsOn(third)) return false;
            if (!static_cast<NetPlayer*>(self)->IsMine()) return false;
            fromNetwork.Set(false);
            Note(call.name, call.label);
            return true;
        }

        constexpr const char* kKillers[] = {"PlayerDie", "PlayerHit", "PlayerHitInternal", "SubtractPlayerHealth", "SubtractPlayerHealthButNotDie"};
        constexpr std::size_t kSlots = 10;

        struct Local {
            std::string name;
            int parameters = 0;
            Handler original = nullptr;
            int killTrigger = -1;
            bool hasDamage = false;
        };

        std::array<Local, kSlots> locals;
        int allowed = 0;

        bool InSafeZone() {
            static BNM::Method<bool> method = Find("PlayerController").GetMethod("IsInSafeZone", 1);
            static BNM::Method<Il2CppObject*> instance = Find("PlayerController").GetMethod("get_instance", 0);
            if (!method.IsValid() || !instance.IsValid() || !player || !player->Alive()) return false;
            ::Transform* head = player->Head();
            auto* controller = reinterpret_cast<::Component*>(instance());
            if (!head || !head->Alive() || !controller || !controller->Alive()) return false;
            return method[controller](head->GetPosition());
        }

        bool StopsKills() { return blocker && blocker->enabled.load() && Options::blockKills.Int() > 0; }

        template <std::size_t Slot>
        void LocalReplacement(void* self, void* a, void* b, void* c, void* d, void* e, void* f, void* g,
                              double s, double t, double u, double v, double w, double x, double y, double z) {
            const Local& local = locals[Slot];
            const bool stops = StopsKills() && allowed == 0;
            const bool safe = stops && InSafeZone();
            void* const arguments[] = {a, b, c, d, e, f, g};
            const bool fell = local.killTrigger >= 0 && IsOn(arguments[local.killTrigger]);
            const bool harmless = local.hasDamage && Damage(a) <= 0;
            if (stops && !harmless && (safe || (Options::blockKills.Int() == 2 && !fell))) {
                Note(local.name.c_str(), local.name == "PlayerDie" ? "Kill" : "Damage");
                return;
            }
            if (fell) ++allowed;
            local.original(self, a, b, c, d, e, f, g, s, t, u, v, w, x, y, z);
            if (fell) --allowed;
        }

        std::string_view ParameterName(const BNM::IL2CPP::MethodInfo* info, int index) {
            const char* name = BNM::Internal::il2cppMethods.il2cpp_method_get_param_name(info, static_cast<std::uint32_t>(index));
            return name ? name : "";
        }

        void Describe(std::ofstream& file, const char* title, BNM::Class type, std::string_view prefix) {
            file << "\n" << title;
            for (const BNM::MethodBase& method : type.GetMethods(false)) {
                const auto* info = method.GetInfo();
                if (!info || !info->name || !std::string_view(info->name).starts_with(prefix)) continue;
                file << " " << info->name << "(";
                for (int i = 0; i < info->parameters_count; ++i) file << (i ? "," : "") << ParameterName(info, i);
                file << ")";
            }
        }

        template <std::size_t... Slot>
        void InstallLocals(std::index_sequence<Slot...>) {
            constexpr Handler replacements[] = {LocalReplacement<Slot>...};
            const BNM::Class controller = Find("PlayerController");
            if (!controller.IsValid()) return;
            std::size_t used = 0;
            for (const BNM::MethodBase& method : controller.GetMethods(false)) {
                const auto* info = method.GetInfo();
                if (!info || !info->return_type || info->return_type->type != BNM::IL2CPP::IL2CPP_TYPE_VOID || used == kSlots) continue;
                for (const char* name : kKillers) {
                    if (std::string_view(info->name) != name) continue;
                    Local& local = locals[used];
                    local.name = name;
                    local.parameters = info->parameters_count;
                    local.killTrigger = -1;
                    local.hasDamage = local.parameters > 0 && ParameterName(info, 0) == "damage";
                    for (int i = 0; i < std::min(local.parameters, 7); ++i) {
                        if (ParameterName(info, i) == "fromKillTrigger") local.killTrigger = i;
                    }
                    BNM::BasicHook(method, replacements[used], local.original);
                    if (local.original) ++used;
                }
            }
        }

        void SaveReport() {
            const double now = Runtime::Now();
            if (!reportWanted || now < nextReport) return;
            reportWanted = false;
            nextReport = now + 5.0;
            std::ofstream file(Config::Folder() / "protection.txt");
            file << "network hooks " << installed << " of " << kCount << "\nlocal hooks";
            for (const Local& local : locals) if (local.original) file << " " << local.name << "/" << local.parameters;
            file << "\nsafe zone now " << InSafeZone() << "\nblocked";
            for (const auto& [name, count] : blocked) file << " " << name << "=" << count;
            Describe(file, "deaths", Find("PlayerController"), "PlayerDie");
            Describe(file, "spawners", Find("PrefabGenerator"), "Spawn");
            file << "\nplayer calls";
            for (const BNM::MethodBase& method : NetPlayer::Type().GetMethods(false)) {
                const auto* info = method.GetInfo();
                if (!info || !info->name) continue;
                const std::string_view name = info->name;
                if (name.starts_with("RPC_") && name.find('@') == std::string_view::npos) file << " " << name << "/" << static_cast<int>(info->parameters_count);
            }
            file << "\n";
        }

        template <std::size_t Index>
        void Replacement(void* self, void* a, void* b, void* c, void* d, void* e, void* f, void* g,
                         double s, double t, double u, double v, double w, double x, double y, double z) {
            if (Block(kCalls[Index], self, a, c)) return;
            originals[Index](self, a, b, c, d, e, f, g, s, t, u, v, w, x, y, z);
        }

        template <std::size_t Index>
        void Install() {
            const auto method = NetPlayer::Type().GetMethod(kCalls[Index].name, kCalls[Index].parameters);
            if (!method.IsValid()) return;
            BNM::BasicHook(method, Replacement<Index>, originals[Index]);
            if (originals[Index]) ++installed;
        }
    }

    void Register() {
        Mod& mod = Registry::AddToggle(Category::kSelf, "RPC Blocker", "Stops others pushing, teleporting, killing or stunning you", SaveReport);
        mod.supported = [] { return installed > 0 || locals[0].original; };
        blocker = &mod;
    }

    void InstallHooks() {
        InstallLocals(std::make_index_sequence<kSlots>());
        const BNM::Class utils("Fusion", "NetworkBehaviourUtils");
        if (!utils.IsValid() || !NetPlayer::Type().IsValid() || !NetPlayer::Type().GetMethod("get_IsMine", 0).IsValid()) return;
        fromNetwork = BNM::Field<bool>(utils.GetField("InvokeRpc"));
        if (!fromNetwork.IsValid()) return;
        [&]<std::size_t... Index>(std::index_sequence<Index...>) { (Install<Index>(), ...); }(std::make_index_sequence<kCount>());
        __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "rpc blocker hooks: %d of %d", installed, static_cast<int>(kCount));
    }
}
