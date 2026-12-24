#include "Domain.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Frozen.hpp"
#include "Game.hpp"
#include "ItemMods.hpp"
#include "Prefabs.hpp"
#include "SpawnPace.hpp"

#include <android/log.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <exception>
#include <string>

namespace Hamburbur::Domain {
    using namespace Game;

    namespace {
        constexpr float kPi = 3.14159265f;
        constexpr int kTileColumns = 14;
        constexpr int kTileRows = 6;
        constexpr int kChecksPerTick = 8;
        constexpr float kLeaveDistance = 80.0f;
        constexpr float kSmallestShare = 0.6f;
        constexpr float kSmallestRadius = 2.0f;
        const Vector3 kUp(0.0f, 1.0f, 0.0f);

        enum class Phase { Off, Open, Closing };

        struct Slot {
            Ref<::Component> object;
            Ref<::Rigidbody> body;
            Vector3 direction;
            float distance = 0.0f;
            int hue = 0;
            double stolen = 0.0;
            double nextClaim = 0.0;
            bool filled = false;
            bool mine = false;
        };

        std::deque<Slot> slots;
        std::deque<Ref<::GameObject>> tiles;
        Phase phase = Phase::Off;
        Vector3 centre;
        float turn = 0.0f;
        int replacements = 0;
        std::size_t cursor = 0;
        double nextSpawn = 0.0;
        double nextClean = 0.0;
        double deadline = 0.0;

        void Release(Slot& slot) {
            slot.object.Set(nullptr);
            slot.body.Set(nullptr);
            slot.filled = false;
            slot.mine = false;
            slot.stolen = 0.0;
            slot.nextClaim = 0.0;
        }

        void Forget() {
            for (Slot& slot : slots) Release(slot);
            slots.clear();
            for (auto& tile : tiles) tile.Destroy();
            tiles.clear();
            phase = Phase::Off;
        }

        void Close() {
            for (auto& tile : tiles) tile.Destroy();
            tiles.clear();
            phase = Phase::Closing;
            nextClean = 0.0;
            deadline = Runtime::Now() + 5.0;
        }

        Vector3 Place(const Slot& slot) {
            const float cosine = std::cos(turn);
            const float sine = std::sin(turn);
            const Vector3 direction(slot.direction.x * cosine + slot.direction.z * sine, slot.direction.y,
                                    slot.direction.z * cosine - slot.direction.x * sine);
            return centre + direction * slot.distance;
        }

        int SlotHue(float share) {
            switch (Options::domainColour.Int()) {
                case 0: return 200;
                case 1: return 0;
                case 2: return 170;
                case 3: return static_cast<int>(share * 255.0f);
                default: return Options::itemHue.Int();
            }
        }

        void Open() {
            Forget();
            ::Transform* head = player->Head();
            const Vector3 eyes = head->GetPosition();
            RaycastHit hit;
            centre = FindWall(eyes, kUp * -1.0f, hit, 4.0f) ? hit.point : eyes - kUp;
            Vector3 back = head->GetForward() * -1.0f;
            back.y = 0.0f;
            back = back.sqrMagnitude() > 0.0001f ? Vector3::Normalize(back) : Vector3(0.0f, 0.0f, -1.0f);
            const int count = Options::domainCount.Int();
            const float radius = Options::domainRadius.Float();
            const float smallest = std::max(radius * kSmallestShare, kSmallestRadius);
            int moved = 0;
            for (int i = 0; i < count; ++i) {
                const float share = (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
                const float height = 0.05f + 0.92f * share;
                const float width = std::sqrt(1.0f - height * height);
                const float angle = static_cast<float>(i) * 2.3999632f;
                const Vector3 flat(std::cos(angle), 0.0f, std::sin(angle));
                if (height < 0.45f && Vector3::Dot(flat, back) > 0.9f) continue;
                Slot& slot = slots.emplace_back();
                slot.direction = Vector3(flat.x * width, height, flat.z * width);
                slot.distance = radius;
                slot.hue = SlotHue(share);
                const Vector3 path = centre + slot.direction * radius - eyes;
                const float length = path.magnitude();
                if (length > 0.1f && FindWall(eyes, path / length, hit, length)) {
                    slot.distance = std::clamp(Vector3::Distance(centre, hit.point) - 0.4f, smallest, radius);
                    ++moved;
                }
            }
            __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "domain: %d items, %d moved in by walls, floor %.2f m below your eyes",
                                static_cast<int>(slots.size()), moved, eyes.y - centre.y);
            turn = 0.0f;
            replacements = 0;
            cursor = 0;
            nextSpawn = 0.0;
            phase = Phase::Open;
        }

        void AddTile() {
            const auto index = static_cast<int>(tiles.size());
            const float radius = Options::domainRadius.Float() + 1.5f;
            const float step = kPi * 0.5f / static_cast<float>(kTileRows);
            const float low = static_cast<float>(index / kTileColumns) * step;
            const float angle = static_cast<float>(index % kTileColumns) * 2.0f * kPi / static_cast<float>(kTileColumns);
            const float middle = low + step * 0.5f;
            const Vector3 direction(std::cos(angle) * std::cos(middle), std::sin(middle), std::sin(angle) * std::cos(middle));
            const float width = 2.0f * kPi * radius * std::cos(low) / static_cast<float>(kTileColumns) * 1.08f;
            tiles.emplace_back().Set(Primitive(::PrimitiveType::Cube, centre + direction * radius, Quaternion::LookRotation(direction * -1.0f),
                                               Vector3(width, radius * step * 1.12f, 0.03f), Color(0.02f, 0.0f, 0.04f, 1.0f), false));
        }

        void DisableColliders(::Component* object) {
            ::GameObject* holder = object->GetGameObject();
            auto* colliders = holder ? holder->GetComponentsInChildren(::Collider::GetType()) : nullptr;
            if (!colliders) return;
            for (::Component* component : colliders->ToVector()) {
                auto* collider = reinterpret_cast<::Collider*>(component);
                if (collider && collider->Alive() && collider->GetEnabled()) collider->SetEnabled(false);
            }
        }

        void Move(Slot& slot, Vector3 position) {
            static BNM::Method<void> method = ::Rigidbody::GetClass().GetMethod("set_position", 1);
            ::Rigidbody* body = slot.body.Get();
            if (body && method.IsValid()) method[body](position);
            else if (::Component* object = slot.object.Get()) object->GetTransform()->SetPosition(position);
        }

        std::string ItemId() {
            switch (Options::domainItem.Int()) {
                case 0: return "item_metal_ball";
                case 1: return Data::items[Options::item.Int()];
                default: return Data::items[static_cast<std::size_t>(std::rand()) % Data::items.size()];
            }
        }

        bool Fill(Slot& slot) {
            const Vector3 position = Place(slot);
            const int strength = Options::domainColour.Int() == 4 ? Options::itemSaturation.Int() * 127 / 100 : 127;
            ::Component* object = ItemMods::SpawnStyled(ItemId(), position, Quaternion::LookRotation(Vector3::Normalize(centre + kUp - position)),
                                                        slot.hue, strength, Options::domainSize.Float() / 100.0f);
            if (!object) return false;
            slot.object.Set(object);
            auto* body = reinterpret_cast<::Rigidbody*>(object->GetComponentInChildren(::Rigidbody::GetType(), true));
            if (body && body->Alive()) slot.body.Set(body);
            slot.filled = true;
            return true;
        }

        void Hold(Slot& slot) {
            ::Component* object = slot.object.Get();
            const double now = Runtime::Now();
            DisableColliders(object);
            slot.mine = Prefabs::Mine(object);
            if (!slot.mine) {
                if (slot.stolen == 0.0) slot.stolen = now;
                if (now >= slot.nextClaim) {
                    slot.nextClaim = now + 0.2;
                    Prefabs::Reclaim(object);
                }
                if (now - slot.stolen < 3.0 || replacements >= static_cast<int>(slots.size())) return;
                ++replacements;
                Release(slot);
                return;
            }
            slot.stolen = 0.0;
            StopFalling(object);
            const Vector3 position = Place(slot);
            if (::Rigidbody* body = slot.body.Get()) {
                body->SetUseGravity(false);
                if (!body->GetIsKinematic()) {
                    body->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
                    body->SetIsKinematic(true);
                }
            }
            if (Vector3::Distance(object->GetTransform()->GetPosition(), position) > 0.05f) Move(slot, position);
        }

        void Run() {
            const double now = Runtime::Now();
            if (Vector3::Distance(player->Head()->GetPosition(), centre) > kLeaveDistance) {
                Close();
                return;
            }
            int filled = 0;
            int gone = 0;
            for (const Slot& slot : slots) {
                if (!slot.filled) continue;
                ++filled;
                if (!slot.object.Get()) ++gone;
            }
            if (filled >= 6 && gone * 2 > filled) {
                Forget();
                Runtime::Notify("Item Domain", "The game removed the items");
                return;
            }
            if (Options::domainBackdrop.On()) {
                for (int i = 0; i < 4 && tiles.size() < static_cast<std::size_t>(kTileColumns * kTileRows); ++i) AddTile();
            }
            if (now >= nextSpawn && SpawnPace::Ready()) {
                nextSpawn = now + 0.05;
                const auto empty = std::find_if(slots.begin(), slots.end(), [](const Slot& slot) { return !slot.filled; });
                if (empty != slots.end() && !Fill(*empty)) {
                    Close();
                    return;
                }
            }
            for (int i = 0; i < kChecksPerTick && !slots.empty(); ++i) {
                cursor = (cursor + 1) % slots.size();
                Slot& slot = slots[cursor];
                if (!slot.filled) continue;
                if (slot.object.Get()) {
                    Hold(slot);
                } else if (replacements < static_cast<int>(slots.size())) {
                    ++replacements;
                    Release(slot);
                }
            }
            if (Options::domainSpin.Int() == 0) return;
            turn = std::fmod(turn + Options::domainSpin.Float() * kPi / 180.0f * DeltaTime(), 2.0f * kPi);
            for (Slot& slot : slots) if (slot.mine && slot.object.Get()) Move(slot, Place(slot));
        }

        void Clean() {
            const double now = Runtime::Now();
            if (now < nextClean) return;
            nextClean = now + 0.25;
            int left = 0;
            for (Slot& slot : slots) {
                ::Component* object = slot.object.Get();
                if (!object) continue;
                if (Prefabs::Mine(object)) {
                    Prefabs::Remove(object);
                    Release(slot);
                } else {
                    Prefabs::Reclaim(object);
                    ++left;
                }
            }
            if (left > 0 && now < deadline) return;
            Forget();
            if (left > 0) Runtime::Notify("Item Domain", std::to_string(left) + " items are held by others, use Delete All Prefabs");
        }

        void Press() {
            if (phase == Phase::Off) Open();
            else if (phase == Phase::Open) Close();
            else Runtime::Notify("Item Domain", "Still cleaning up the last one");
        }
    }

    void Tick() {
        if (phase == Phase::Off) return;
        try {
            if (phase == Phase::Open) Run();
            else Clean();
        } catch (const std::exception& error) {
            Forget();
            Runtime::Notify("Item Domain stopped", error.what());
        }
    }

    void Register() {
        Registry::AddButton(Category::kPowers, "Item Domain", "Builds a dome of items around you, press again to delete it", Press)
                .supported = [] { return ItemMods::CanSpawn() && ItemMods::CanEdit() && Prefabs::CanDelete(); };
    }
}
