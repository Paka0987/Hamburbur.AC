#pragma once

#include <BNMResolve.hpp>
#include <XRInput.hpp>

#include <cstdint>
#include <optional>

namespace Hamburbur::Game {
    using BNM::IL2CPP::Il2CppObject;
    using BNM::Structures::Unity::Color;
    using BNM::Structures::Unity::Quaternion;
    using BNM::Structures::Unity::RaycastHit;
    using BNM::Structures::Unity::Vector3;
    using UnityObject = BNM::UnityEngine::Object;

    inline BNM::Class Find(const char* name) {
        return BNM::Class("AnimalCompany", name, BNM::Image("AnimalCompany.dll"));
    }

    struct Buttons {
        bool x = false;
        bool y = false;
        bool a = false;
        bool b = false;
        bool leftGrip = false;
        bool rightGrip = false;
        bool leftTrigger = false;
        bool rightTrigger = false;
        bool leftStick = false;
        bool rightStick = false;
    };

    struct Input {
        Buttons now;
        Buttons before;
        float leftX = 0.0f;
        float leftY = 0.0f;
        float rightX = 0.0f;
        float rightY = 0.0f;
        float rawLeftTrigger = 0.0f;
        float rawRightTrigger = 0.0f;
        float rawRightGrip = 0.0f;

        bool Pressed(bool Buttons::*button) const { return now.*button && !(before.*button); }
        void Read(bool blockTriggers);
    };

    struct Player : ::Component {
        ::Transform* Part(const char* field);
        ::Transform* LeftHand() { return Part("leftHandFollower"); }
        ::Transform* RightHand() { return Part("rightHandFollower"); }
        ::Transform* Head() { return Part("headFollower"); }
        ::Collider* Body();
        ::Rigidbody* Rigid();
        float Get(const char* field);
        void Set(const char* field, float value);
        bool Contact(bool left, Vector3& normal);
        Vector3 Gravity();
        void SetGravity(Vector3 value);
        float Scale();
        void SetScale(float value);
        void Teleport(Vector3 position);
    };

    struct NetPlayer : ::Component {
        static BNM::Class Type();
        bool IsMine();
        std::string DisplayName();
        ::Transform* Part(const char* field);
        std::optional<float> Scale();
        void SetScale(float value);
        static NetPlayer* Local();
    };

    struct Pin {
        Pin() = default;
        Pin(const Pin&) = delete;
        Pin& operator=(const Pin&) = delete;
        ~Pin();

        void Set(void* object);
        void* Get() const;

    private:
        std::uintptr_t handle = 0;
        void* raw = nullptr;
    };

    template <typename T>
    struct Ref {
        void Set(T* object) { pin.Set(object); }

        T* Get() const {
            T* object = static_cast<T*>(pin.Get());
            return object && object->Alive() ? object : nullptr;
        }

        void Destroy() {
            if (T* object = Get()) ::GameObject::Destroy(object);
            pin.Set(nullptr);
        }

    private:
        Pin pin;
    };

    inline constexpr int kMapLayers = ~(1 << 15);

    extern Player* player;
    extern Input input;

    float DeltaTime();
    std::optional<float> BodySize();
    bool SetBodySize(float value);
    bool Raycast(Vector3 origin, Vector3 direction, RaycastHit& hit, float distance, int layers);
    bool FindWall(Vector3 origin, Vector3 direction, RaycastHit& hit, float distance);
    Color Hue(float hue, float alpha = 1.0f);
    Color ThemeColour(float alpha = 1.0f);
    ::GameObject* Primitive(::PrimitiveType type, Vector3 position, Quaternion rotation, Vector3 scale, Color colour, bool collide);
    void Paint(::Renderer* renderer, Color colour, bool throughWalls);

    struct Line {
        void Draw(const std::vector<Vector3>& points, float width, Color colour, bool throughWalls);
        void Hide();

    private:
        Ref<::GameObject> object;
        bool shown = false;
    };

    bool HasMethod(const char* type, const char* name, int parameters);
    bool HasField(const char* type, const char* name);
    Il2CppObject* SpawnItem(const std::string& path, Vector3 position, Quaternion rotation);
    void PlayEffect(int id, Vector3 position, Quaternion rotation);
    void PlaySound(int id, Vector3 position);
    extern bool givingMoney;
    void AddMoney(std::int64_t amount);
    std::vector<UnityObject*> Objects(BNM::Class type);
}
