#include "Travel.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Game.hpp"
#include "Labels.hpp"
#include "LinePool.hpp"
#include "Mods.hpp"
#include "Motion.hpp"

#include <json.hpp>

#include <algorithm>
#include <deque>
#include <fstream>
#include <limits>
#include <mutex>
#include <optional>

namespace Hamburbur::Travel {
    using namespace Game;

    namespace {
        constexpr float kJump = 5.0f;
        constexpr float kFalling = 6.0f;
        constexpr float kDeepest = 800.0f;
        constexpr double kFallTime = 0.6;
        constexpr std::size_t kMostSteps = 600;
        constexpr std::size_t kMostReturns = 20;
        constexpr std::size_t kMostGround = 12;
        constexpr std::size_t kMostWaypoints = 20;
        constexpr std::size_t kStretchPoints = 200;
        constexpr std::size_t kMostStretches = 6;
        constexpr std::uintptr_t kLabelKey = 100;

        Player* owner = nullptr;
        Vector3 last;
        float lastRise = 0.0f;
        std::deque<Vector3> steps;
        std::deque<Vector3> returns;
        std::deque<Vector3> ground;
        double nextGround = 0.0;
        double quietUntil = 0.0;
        bool rewinding = false;

        Vector3 Vec(const std::array<float, 3>& value) { return {value[0], value[1], value[2]}; }
        std::array<float, 3> Array(Vector3 value) { return {value.x, value.y, value.z}; }

        void Move(Vector3 spot, bool remember) {
            quietUntil = remember ? 0.0 : Runtime::Now() + 1.0;
            player->Teleport(spot + kUp * 0.3f);
        }

        void Jumped() {
            if (Runtime::Now() > quietUntil) {
                returns.push_back(lastRise < -kFalling && !ground.empty() ? ground.back() : last);
                if (returns.size() > kMostReturns) returns.pop_front();
            }
            quietUntil = 0.0;
            steps.clear();
        }

        void NoteGround(Vector3 here, float speed) {
            const double now = Runtime::Now();
            if (now < nextGround) return;
            nextGround = now + 0.25;
            if (Mods::NoclipActive() || speed > 12.0f) return;
            if (!ground.empty() && Vector3::Distance(ground.back(), here) < 2.0f) return;
            RaycastHit hit;
            if (!FindWall(here, kDown, hit, 2.0f) || hit.normal.y < 0.6f) return;
            ground.push_back(here);
            if (ground.size() > kMostGround) ground.pop_front();
        }

        void Track() {
            const Vector3 here = BodyPosition();
            const Vector3 velocity = Velocity();
            if (owner != player) {
                owner = player;
                steps.clear();
                returns.clear();
                ground.clear();
            } else if (Vector3::Distance(here, last) > kJump) {
                Jumped();
            }
            last = here;
            lastRise = velocity.y;
            if (!rewinding && (steps.empty() || Vector3::Distance(steps.back(), here) > 0.25f)) {
                steps.push_back(here);
                if (steps.size() > kMostSteps) steps.pop_front();
            }
            NoteGround(here, velocity.magnitude());
        }

        void GoBack() {
            if (returns.empty()) {
                Runtime::Notify("Go Back", "You have not teleported or died yet");
                return;
            }
            const Vector3 spot = returns.back();
            returns.pop_back();
            Move(spot, false);
        }

        void Unstuck() {
            const Vector3 here = BodyPosition();
            for (auto spot = ground.rbegin(); spot != ground.rend(); ++spot) {
                if (Vector3::Distance(*spot, here) < 2.0f) continue;
                Move(*spot, false);
                return;
            }
            Move(here + kUp * 2.0f, false);
        }

        double fallingSince = 0.0;
        double nextFallCheck = 0.0;
        double lastRescue = -100.0;

        void VoidRescue() {
            const double now = Runtime::Now();
            if (Velocity().y > -kFalling || Mods::NoclipActive() || ground.empty()) {
                fallingSince = 0.0;
                return;
            }
            if (now < nextFallCheck) return;
            nextFallCheck = now + 0.1;
            RaycastHit hit;
            if (FindWall(BodyPosition(), kDown, hit, kDeepest)) {
                fallingSince = 0.0;
                return;
            }
            if (fallingSince == 0.0) fallingSince = now;
            if (now - fallingSince < kFallTime) return;
            fallingSince = 0.0;
            if (now < lastRescue + 10.0 && ground.size() > 1) ground.pop_back();
            lastRescue = now;
            Move(ground.back(), false);
            Runtime::Notify("Void Rescue", "Back on solid ground");
        }

        double nextSkip = 0.0;

        void Rewind() {
            if (!input.now.leftStick) {
                rewinding = false;
                return;
            }
            const double now = Runtime::Now();
            if (!rewinding) nextSkip = now + 1.0;
            rewinding = true;
            const Vector3 here = BodyPosition();
            while (!steps.empty() && (Vector3::Distance(steps.back(), here) < 0.3f || now > nextSkip)) {
                steps.pop_back();
                nextSkip = now + 1.0;
            }
            if (steps.empty()) {
                SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
                return;
            }
            const Vector3 path = steps.back() - here;
            const float distance = path.magnitude();
            SetVelocity(path * (std::min(Options::rewindSpeed.Float(), distance / std::max(DeltaTime(), 0.005f)) / distance));
        }

        std::mutex lock;
        std::vector<Waypoint> waypoints;
        std::optional<std::array<float, 3>> home;
        bool loaded = false;

        std::filesystem::path File() { return Config::Folder() / "waypoints.json"; }

        std::optional<std::array<float, 3>> ReadPosition(const nlohmann::json& value) {
            if (!value.is_array() || value.size() != 3) return std::nullopt;
            std::array<float, 3> position{};
            for (int i = 0; i < 3; ++i) {
                if (!value[i].is_number()) return std::nullopt;
                position[i] = value[i].get<float>();
            }
            return position;
        }

        void Load() {
            loaded = true;
            std::ifstream stream(File());
            if (!stream) return;
            const auto root = nlohmann::json::parse(stream, nullptr, false);
            if (!root.is_object()) return;
            std::scoped_lock guard(lock);
            if (root.contains("home")) home = ReadPosition(root["home"]);
            if (!root.contains("spots") || !root["spots"].is_array()) return;
            for (const auto& spot : root["spots"]) {
                if (!spot.is_object() || !spot.contains("name") || !spot["name"].is_string() || !spot.contains("position")) continue;
                const auto position = ReadPosition(spot["position"]);
                if (position && waypoints.size() < kMostWaypoints) waypoints.push_back({spot["name"].get<std::string>(), *position});
            }
        }

        void Save() {
            nlohmann::json root;
            root["spots"] = nlohmann::json::array();
            {
                std::scoped_lock guard(lock);
                if (home) root["home"] = *home;
                for (const Waypoint& spot : waypoints) root["spots"].push_back({{"name", spot.name}, {"position", spot.position}});
            }
            std::ofstream stream(File(), std::ios::trunc);
            stream << root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
            stream.flush();
            if (!stream.good()) Runtime::Notify("Waypoints", "Could not save");
        }

        std::string NameFor(Vector3 spot) {
            const Data::Place* nearest = nullptr;
            float best = 40.0f;
            for (const Data::Place& place : Data::places) {
                const float distance = Vector3::Distance(spot, Vector3(place.position[0], place.position[1], place.position[2]));
                if (distance >= best) continue;
                best = distance;
                nearest = &place;
            }
            const std::string base = nearest ? std::string("Near ") + nearest->name : "Spot";
            for (int number = 1;; ++number) {
                const std::string name = base + " " + std::to_string(number);
                if (std::none_of(waypoints.begin(), waypoints.end(), [&](const Waypoint& other) { return other.name == name; })) return name;
            }
        }

        bool away = false;
        Vector3 tripStart;

        void HomeTrip() {
            if (!input.Pressed(&Buttons::rightStick)) return;
            if (away) {
                away = false;
                Move(tripStart, false);
                return;
            }
            const auto target = HomeSpot();
            if (!target) {
                Runtime::Notify("Home Trip", "Save a home in Teleport > Waypoints first");
                return;
            }
            tripStart = BodyPosition();
            away = true;
            Move(Vec(*target), false);
            Runtime::Notify("Home Trip", "Click the right stick again to go back");
        }

        LinePool beams;

        void ShowWaypoints() {
            const std::vector<Waypoint> spots = Waypoints();
            std::optional<std::array<float, 3>> base;
            {
                std::scoped_lock guard(lock);
                base = home;
            }
            beams.Begin();
            std::uintptr_t key = kLabelKey;
            const auto beam = [&key](const std::string& name, const std::array<float, 3>& spot, Color colour) {
                const Vector3 foot = Vec(spot) - kUp * 0.5f;
                beams.Draw({foot, foot + kUp * 25.0f}, colour);
                const float distance = Vector3::Distance(last, foot);
                Labels::Draw(key++, name, foot + kUp * 1.5f, std::max(distance * 0.03f, 0.08f), {colour.r, colour.g, colour.b});
            };
            for (const Waypoint& spot : spots) beam(spot.name, spot.position, ThemeColour());
            if (base) beam("Home", *base, Color(0.2f, 1.0f, 0.3f, 1.0f));
            beams.End();
        }

        struct Stretch {
            Line line;
            std::vector<Vector3> points;
        };
        std::deque<Stretch> stretches;

        void ClearTrail() {
            for (Stretch& stretch : stretches) stretch.line.Hide();
            stretches.clear();
        }

        void BreadcrumbTrail() {
            const Vector3 here = BodyPosition() - kUp * 0.3f;
            const float moved = stretches.empty() ? kJump * 2.0f : Vector3::Distance(stretches.back().points.back(), here);
            if (moved < 1.0f) return;
            const bool joined = moved <= kJump;
            if (!joined || stretches.back().points.size() >= kStretchPoints) {
                std::vector<Vector3> start;
                if (joined) start.push_back(stretches.back().points.back());
                stretches.emplace_back().points = std::move(start);
                if (stretches.size() > kMostStretches) {
                    stretches.front().line.Hide();
                    stretches.pop_front();
                }
            }
            Stretch& stretch = stretches.back();
            stretch.points.push_back(here);
            stretch.line.Draw(stretch.points, 0.03f, ThemeColour(), true);
        }
    }

    std::vector<Waypoint> Waypoints() {
        std::scoped_lock guard(lock);
        return waypoints;
    }

    std::optional<std::array<float, 3>> HomeSpot() {
        const std::string picked = Options::homeTarget.Text();
        for (const Data::Place& place : Data::places) {
            if (picked == place.name) return std::array<float, 3>{place.position[0], place.position[1], place.position[2]};
        }
        std::scoped_lock guard(lock);
        return home;
    }

    void GoTo(const Waypoint& waypoint) { Move(Vec(waypoint.position), true); }

    void SaveHere() {
        const Vector3 here = BodyPosition();
        std::string name;
        {
            std::scoped_lock guard(lock);
            if (waypoints.size() < kMostWaypoints) {
                name = NameFor(here);
                waypoints.push_back({name, Array(here)});
            }
        }
        if (name.empty()) {
            Runtime::Notify("Waypoints", "All " + std::to_string(kMostWaypoints) + " are used, remove one first");
            return;
        }
        Save();
        Runtime::Notify("Waypoint saved", name);
    }

    void SaveHome() {
        {
            std::scoped_lock guard(lock);
            home = Array(BodyPosition());
        }
        Save();
        Runtime::Notify("Home saved", "Home Trip can bring you here");
    }

    void RemoveNearest() {
        std::string name;
        {
            std::scoped_lock guard(lock);
            const Vector3 here = BodyPosition();
            const auto nearest = std::min_element(waypoints.begin(), waypoints.end(), [&](const Waypoint& a, const Waypoint& b) {
                return Vector3::Distance(Vec(a.position), here) < Vector3::Distance(Vec(b.position), here);
            });
            if (nearest != waypoints.end()) {
                name = nearest->name;
                waypoints.erase(nearest);
            }
        }
        if (name.empty()) return;
        Save();
        Runtime::Notify("Waypoint removed", name);
    }

    void RemoveAll() {
        {
            std::scoped_lock guard(lock);
            waypoints.clear();
        }
        Save();
        Runtime::Notify("Waypoints", "All removed");
    }

    void Tick() {
        if (!loaded) Load();
        Track();
        static double nextDistance = 0.0;
        const double now = Runtime::Now();
        if (now < nextDistance) return;
        nextDistance = now + 0.5;
        std::scoped_lock guard(lock);
        for (Waypoint& spot : waypoints) spot.distance = Vector3::Distance(Vec(spot.position), last);
    }

    void Register() {
        using namespace Registry;
        AddButton(Category::kTeleport, "Go Back", "Returns you to where you were before your last teleport or death, press again to go further back", GoBack);
        AddButton(Category::kTeleport, "Unstuck", "Puts you back on the last safe ground you stood on", Unstuck);
        AddToggle(Category::kTeleport, "Home Trip", "Click the right stick to go sell or drop off loot, click it again to come back", HomeTrip, {}, [] { away = false; });
        AddToggle(Category::kTeleport, "Rewind", "Hold the left stick in to fly back the way you came", Rewind, {}, [] { rewinding = false; });
        AddToggle(Category::kTeleport, "Void Rescue", "Brings you back if you fall out of the map", VoidRescue, {}, [] { fallingSince = 0.0; });
        AddToggle(Category::kWaypoints, "Show Waypoints", "Tall beams at your saved spots, seen through walls", ShowWaypoints, {}, [] { beams.Clear(); });
        AddToggle(Category::kVisual, "Breadcrumb Trail", "Draws the path you took so you can find your way out", BreadcrumbTrail, {}, ClearTrail);
    }
}
