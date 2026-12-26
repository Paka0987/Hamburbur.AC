#include "MenuUsers.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Labels.hpp"
#include "LinePool.hpp"
#include "Motion.hpp"
#include "Online.hpp"

#include <algorithm>
#include <cstdio>
#include <list>
#include <set>
#include <string>

namespace Hamburbur::MenuUsers {
    using namespace Game;

    namespace {
        constexpr std::uintptr_t kCrownLabel = 2;
        constexpr std::uintptr_t kMyCrownLabel = 3;
        constexpr float kGold[] = {1.0f, 0.8f, 0.15f};

        struct User {
            Ref<NetPlayer> player;
            int role = 0;
        };

        std::list<User> users;
        std::set<std::uint32_t> announced;
        LinePool markers;
        Line crown;
        Line myCrown;

        BNM::Class RunnerType() {
            static BNM::Class type("Fusion", "NetworkRunner");
            return type;
        }

        std::string RoomKey() {
            static BNM::Method<Il2CppObject*> runner = Find("PrefabGenerator").GetMethod("get_runner", 0);
            static BNM::Method<Il2CppObject*> session = RunnerType().GetMethod("get_SessionInfo", 0);
            static BNM::Method<BNM::Structures::Mono::String*> name = BNM::Class("Fusion", "SessionInfo").GetMethod("get_Name", 0);
            Il2CppObject* current = runner();
            if (!current || !reinterpret_cast<UnityObject*>(current)->Alive()) return "";
            Il2CppObject* info = session[current]();
            BNM::Structures::Mono::String* text = info ? name[info]() : nullptr;
            const std::string room = text ? text->str() : "";
            if (room.empty()) return "";
            std::uint64_t hash = 0xcbf29ce484222325ULL;
            for (const char letter : room) hash = (hash ^ static_cast<unsigned char>(letter)) * 0x100000001b3ULL;
            char key[13];
            std::snprintf(key, sizeof key, "%012llX", static_cast<unsigned long long>(hash & 0xFFFFFFFFFFFFULL));
            return key;
        }

        std::uint32_t Id(NetPlayer* other) {
            static BNM::Method<std::uint32_t> method = NetPlayer::Type().GetMethod("get_objectID", 0);
            return method[other]();
        }

        std::uint32_t MyId() {
            static BNM::Method<std::uint32_t> method = NetPlayer::Type().GetMethod("get_localObjectID", 0);
            return method();
        }

        void Greet(std::uint32_t id, const std::string& name, int role) {
            if (!announced.insert(id).second) return;
            if (role == Online::kOwner) Runtime::Notify("Owner", name + " made Hamburbur.AC and is here");
            else Runtime::Notify("Menu User", name + " is using Hamburbur.AC");
        }

        void Exchange(const std::vector<NetPlayer*>& others) {
            const std::uint32_t mine = MyId();
            Online::Tick(mine != 0 && Options::showMenuUser.On() ? RoomKey() : "", mine);
            const auto roles = Online::Room();
            users.clear();
            std::set<std::uint32_t> present;
            for (NetPlayer* other : others) {
                const std::uint32_t id = Id(other);
                const auto found = roles.find(id);
                if (id == 0 || id == mine || found == roles.end()) continue;
                present.insert(id);
                User& user = users.emplace_back();
                user.player.Set(other);
                user.role = found->second;
                Greet(id, other->DisplayName(), user.role);
            }
            std::erase_if(announced, [&](std::uint32_t id) { return !present.contains(id); });
        }

        ::Transform* HeadOf(const User& user) {
            NetPlayer* other = user.player.Get();
            ::Transform* head = other ? other->Part("head") : nullptr;
            return head && head->Alive() ? head : nullptr;
        }

        void DrawCrown(Line& line, std::uintptr_t label, Vector3 middle, Vector3 across, Vector3 tall) {
            const float size = Vector3::Magnitude(tall);
            line.Draw({middle - across, middle - across * 1.2f + tall, middle - across * 0.5f + tall * 0.45f, middle + tall * 1.3f, middle + across * 0.5f + tall * 0.45f,
                       middle + across * 1.2f + tall, middle + across, middle - across}, size * 0.14f, Color(kGold[0], kGold[1], kGold[2], 1.0f), true);
            Labels::Draw(label, "Owner", middle + tall * 2.0f, size * 0.9f, {kGold[0], kGold[1], kGold[2]});
        }

        void DrawTheirs(Vector3 head) {
            const Vector3 eye = player->Head()->GetPosition();
            const float size = std::max(Vector3::Distance(eye, head) * 0.02f, 0.11f);
            DrawCrown(crown, kCrownLabel, head + kUp * (0.45f + size * 0.5f), Vector3::Cross(kUp, Flat(head - eye)) * size, kUp * size);
        }

        void DrawMine() {
            constexpr float kSize = 0.05f;
            ::Transform* head = player->Head();
            const Vector3 right = Flat(head->GetRight());
            const Vector3 toCrown = Vector3::Cross(right, kUp) * 0.35f + kUp * 0.45f;
            DrawCrown(myCrown, kMyCrownLabel, head->GetPosition() + toCrown, right * kSize, Vector3::Cross(Vector3::Normalize(toCrown), right) * kSize);
        }

        void DrawMarkers() {
            markers.Begin();
            constexpr float kLift = 0.55f;
            constexpr float kWide = 0.08f;
            constexpr float kTall = 0.13f;
            for (const User& user : users) {
                ::Transform* head = user.role == Online::kOwner ? nullptr : HeadOf(user);
                if (!head) continue;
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

        bool Supported() {
            return HasMethod("NetPlayer", "get_objectID", 0) && HasMethod("NetPlayer", "get_localObjectID", 0) && HasMethod("PrefabGenerator", "get_runner", 0)
                    && RunnerType().GetMethod("get_SessionInfo", 0).IsValid() && BNM::Class("Fusion", "SessionInfo").GetMethod("get_Name", 0).IsValid();
        }
    }

    void Update(const std::vector<NetPlayer*>& others) {
        constexpr int kMostErrors = 5;
        static const bool supported = Supported();
        static int errors = 0;
        if (!supported || errors >= kMostErrors) return Online::Tick("", 0);
        try {
            Exchange(others);
            errors = 0;
        } catch (...) {
            ++errors;
            users.clear();
            if (errors == kMostErrors) Runtime::Notify("Menu Users", "Stopped after an error");
        }
    }

    void Tick() {
        const auto owner = std::find_if(users.begin(), users.end(), [](const User& user) { return user.role == Online::kOwner; });
        ::Transform* head = owner != users.end() ? HeadOf(*owner) : nullptr;
        if (head) DrawTheirs(head->GetPosition());
        else crown.Hide();
        if (Online::Role() == Online::kOwner && Options::showMyCrown.On()) DrawMine();
        else myCrown.Hide();
    }

    int Role(NetPlayer* other) {
        const auto found = std::find_if(users.begin(), users.end(), [other](const User& user) { return user.player.Get() == other; });
        return found == users.end() ? -1 : found->role;
    }

    void Register() {
        Registry::AddToggle(Category::kOnline, "Menu User Markers", "Draws a diamond over everyone who uses this menu, the owner always has a crown", DrawMarkers, {},
                            [] { markers.Clear(); }).supported = Supported;
    }
}
