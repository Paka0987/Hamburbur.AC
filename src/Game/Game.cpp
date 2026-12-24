#include "Game.hpp"
#include "Core.hpp"
#include "Prefabs.hpp"
#include "SpawnGuard.hpp"
#include "SpawnPace.hpp"
#include "Data.hpp"

#include <android/log.h>

#include <BNM/UserSettings/Il2CppAutoNames.hpp>
#include <Internals.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace Hamburbur::Game {
    Player* player = nullptr;
    Input input;

    namespace {
        BNM::Class PlayerType() {
            static BNM::Class type = Find("GorillaLocomotion");
            return type;
        }

        template <typename T>
        BNM::Field<T>& PlayerField(const std::string& name) {
            static std::map<std::string, BNM::Field<T>> cache;
            auto found = cache.find(name);
            if (found == cache.end()) found = cache.emplace(name, BNM::Field<T>(PlayerType().GetField(name))).first;
            return found->second;
        }

        template <typename T>
        BNM::Field<T>& NetField(const std::string& name) {
            static std::map<std::string, BNM::Field<T>> cache;
            auto found = cache.find(name);
            if (found == cache.end()) found = cache.emplace(name, BNM::Field<T>(NetPlayer::Type().GetField(name))).first;
            return found->second;
        }

        struct Handles {
            using Create = std::uintptr_t (*)(void*, bool);
            using Target = void* (*)(std::uintptr_t);
            using Release = void (*)(std::uintptr_t);
            Create create = nullptr;
            Target target = nullptr;
            Release release = nullptr;

            Handles() {
                const auto find = [](const char* name) { return BNM::Internal::GetIl2CppMethod(Il2CppAuto::Name(name)); };
                create = reinterpret_cast<Create>(find("il2cpp_gchandle_new"));
                target = reinterpret_cast<Target>(find("il2cpp_gchandle_get_target"));
                release = reinterpret_cast<Release>(find("il2cpp_gchandle_free"));
                __android_log_print(ANDROID_LOG_INFO, "Hamburbur", Ready() ? "object handles ready" : "object handles missing, spawned objects are not safe");
            }

            bool Ready() const { return create && target && release; }
        };

        const Handles& Api() {
            static const Handles handles;
            return handles;
        }
    }

    Pin::~Pin() { Set(nullptr); }

    void Pin::Set(void* object) {
        if (handle) Api().release(handle);
        handle = 0;
        raw = object;
        if (object && Api().Ready()) handle = Api().create(object, false);
    }

    void* Pin::Get() const {
        return handle ? Api().target(handle) : raw;
    }

    void Input::Read(bool blockTriggers) {
        before = now;
        now.x = XRInput::GetBoolFeature(BoolFeature::PrimaryButton, Controller::CLeft);
        now.y = XRInput::GetBoolFeature(BoolFeature::SecondaryButton, Controller::CLeft);
        now.a = XRInput::GetBoolFeature(BoolFeature::PrimaryButton, Controller::CRight);
        now.b = XRInput::GetBoolFeature(BoolFeature::SecondaryButton, Controller::CRight);
        rawLeftTrigger = XRInput::GetFloatFeature(FloatFeature::Trigger, Controller::CLeft);
        rawRightTrigger = XRInput::GetFloatFeature(FloatFeature::Trigger, Controller::CRight);
        rawRightGrip = XRInput::GetFloatFeature(FloatFeature::Grip, Controller::CRight);
        now.leftGrip = XRInput::GetFloatFeature(FloatFeature::Grip, Controller::CLeft) > 0.5f;
        now.rightGrip = rawRightGrip > 0.5f;
        now.leftTrigger = !blockTriggers && rawLeftTrigger > 0.5f;
        now.rightTrigger = !blockTriggers && rawRightTrigger > 0.5f;
        now.leftStick = XRInput::GetBoolFeature(BoolFeature::Primary2DAxisClick, Controller::CLeft);
        now.rightStick = XRInput::GetBoolFeature(BoolFeature::Primary2DAxisClick, Controller::CRight);
        const auto left = XRInput::GetVector2Feature(Vector2Feature::Primary2DAxis, Controller::CLeft);
        const auto right = XRInput::GetVector2Feature(Vector2Feature::Primary2DAxis, Controller::CRight);
        leftX = left.x;
        leftY = left.y;
        rightX = right.x;
        rightY = right.y;
    }

    ::Transform* Player::Part(const char* field) { return PlayerField<::Transform*>(field)[this].Get(); }
    ::Collider* Player::Body() { return PlayerField<::Collider*>("bodyCollider")[this].Get(); }

    ::Rigidbody* Player::Rigid() {
        static BNM::Method<::Rigidbody*> method = PlayerType().GetMethod("get_playerRigidbody", 0);
        return method[this]();
    }

    float Player::Get(const char* field) { return PlayerField<float>(field)[static_cast<void*>(this)].Get(); }
    void Player::Set(const char* field, float value) { PlayerField<float>(field)[static_cast<void*>(this)].Set(value); }

    bool Player::Contact(bool left, Vector3& normal) {
        ::Transform* hand = left ? LeftHand() : RightHand();
        const Vector3 origin = hand->GetPosition();
        const Vector3 directions[] = {{0, -1, 0}, {0, 1, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
        const void* body = Body();
        float nearest = 0.2f;
        bool found = false;
        for (const Vector3& direction : directions) {
            RaycastHit hit;
            if (!Raycast(origin, direction, hit, nearest, kMapLayers) || hit.GetCollider() == body) continue;
            nearest = hit.distance;
            normal = hit.normal;
            found = true;
        }
        return found;
    }

    Vector3 Player::Gravity() {
        static BNM::Method<Vector3> method = PlayerType().GetMethod("get_currentGravity", 0);
        return method[this]();
    }

    void Player::SetGravity(Vector3 value) {
        static BNM::Method<void> method = PlayerType().GetMethod("set_currentGravity", 1);
        method[this](value);
    }

    float Player::Scale() {
        static BNM::Method<float> method = PlayerType().GetMethod("get_playerScale", 0);
        return method.IsValid() ? method[this]() : 1.0f;
    }

    void Player::SetScale(float value) {
        static BNM::Method<void> method = PlayerType().GetMethod("set_playerScale", 1);
        if (method.IsValid()) method[this](value);
    }

    namespace {
        Il2CppObject* SizeHolder() {
            static BNM::Method<Il2CppObject*> app = Find("App").GetMethod("get_state", 0);
            static BNM::Method<Il2CppObject*> own = Find("AppState").GetMethod("get_player", 0);
            static BNM::Method<Il2CppObject*> size = Find("PlayerState").GetMethod("get_avatarScale", 0);
            if (!app.IsValid() || !own.IsValid() || !size.IsValid()) return nullptr;
            Il2CppObject* state = app();
            Il2CppObject* mine = state ? own[state]() : nullptr;
            return mine ? size[mine]() : nullptr;
        }

        bool Direct(const BNM::MethodBase& method, const BNM::IL2CPP::Il2CppType* type) {
            return method.GetOffset() && !method.GetInfo()->has_full_generic_sharing_signature && type && type->type == BNM::IL2CPP::IL2CPP_TYPE_R4;
        }
    }

    std::optional<float> BodySize() {
        Il2CppObject* holder = SizeHolder();
        if (!holder) return std::nullopt;
        static BNM::Method<float> method = BNM::Class(holder).GetMethod("get_value", 0);
        static const bool usable = method.IsValid() && Direct(method, method.GetInfo()->return_type);
        if (!usable) return std::nullopt;
        return method[holder]();
    }

    bool SetBodySize(float value) {
        Il2CppObject* holder = SizeHolder();
        if (!holder) return false;
        static BNM::Method<void> method = BNM::Class(holder).GetMethod("set_value", 1);
        static const bool usable = method.IsValid() && Direct(method, method.GetInfo()->parameters[0]);
        if (!usable) return false;
        return !BNM::TryInvoke([&] { method[holder](value); }).IsValid();
    }

    void Player::Teleport(Vector3 position) {
        static BNM::Method<void> teleport = NetPlayer::Type().GetMethod("RPC_Teleport", {"position"});
        NetPlayer* local = NetPlayer::Local();
        if (!local) return;
        teleport[local](position);
        Rigid()->SetVelocity(Vector3(0, 0, 0));
    }

    BNM::Class NetPlayer::Type() {
        static BNM::Class type = Game::Find("NetPlayer");
        return type;
    }

    NetPlayer* NetPlayer::Local() {
        static BNM::Method<Il2CppObject*> method = Type().GetMethod("get_localPlayer", 0);
        auto* local = method.IsValid() ? reinterpret_cast<NetPlayer*>(method()) : nullptr;
        return local && local->Alive() && local->IsMine() ? local : nullptr;
    }

    std::optional<float> NetPlayer::Scale() {
        static BNM::Method<float> method = Type().GetMethod("get_playerScale", 0);
        if (!method.IsValid()) return std::nullopt;
        return method[this]();
    }

    void NetPlayer::SetScale(float value) {
        static BNM::Method<void> method = Type().GetMethod("set_playerScale", 1);
        if (method.IsValid()) method[this](value);
    }

    bool NetPlayer::IsMine() {
        static BNM::Method<bool> method = Type().GetMethod("get_IsMine", 0);
        return method[this]();
    }

    std::string NetPlayer::DisplayName() {
        static BNM::Method<BNM::Structures::Mono::String*> method = Type().GetMethod("get_displayName", 0);
        auto* text = method[this]();
        return text ? text->str() : "Unknown";
    }

    ::Transform* NetPlayer::Part(const char* field) { return NetField<::Transform*>(field)[this].Get(); }

    float DeltaTime() { return std::clamp(::Time::GetDeltaTime(), 0.0f, 0.1f); }

    bool Raycast(Vector3 origin, Vector3 direction, RaycastHit& hit, float distance, int layers) {
        static BNM::Method<bool> method = BNM::Class("UnityEngine", "Physics")
                .GetMethod("Raycast", {"origin", "direction", "hitInfo", "maxDistance", "layerMask"});
        return method(origin, direction, &hit, distance, layers);
    }

    bool FindWall(Vector3 origin, Vector3 direction, RaycastHit& hit, float distance) {
        static BNM::Method<bool> solid = BNM::Class("UnityEngine", "Physics")
                .GetMethod("Raycast", {"origin", "direction", "hitInfo", "maxDistance", "layerMask", "queryTriggerInteraction"});
        constexpr int kIgnoreTriggers = 1;
        constexpr int kMostSkips = 12;
        constexpr float kSkip = 0.05f;
        float travelled = 0.0f;
        for (int i = 0; i < kMostSkips && travelled < distance; ++i) {
            const Vector3 start = origin + direction * travelled;
            const float left = distance - travelled;
            const bool found = solid.IsValid() ? solid(start, direction, &hit, left, kMapLayers, kIgnoreTriggers) : Raycast(start, direction, hit, left, kMapLayers);
            if (!found) return false;
            travelled += hit.distance;
            auto* collider = reinterpret_cast<::Collider*>(hit.GetCollider());
            const bool usable = collider && collider->Alive() && (solid.IsValid() || !collider->GetIsTrigger());
            ::Rigidbody* body = usable ? collider->GetAttachedRigidbody() : nullptr;
            if (usable && (!body || !body->Alive())) {
                hit.distance = travelled;
                return true;
            }
            travelled += kSkip;
        }
        return false;
    }

    Color Hue(float hue, float alpha) {
        hue = (hue - std::floor(hue)) * 6.0f;
        const auto channel = [hue](float offset) {
            const float k = std::fmod(offset + hue, 6.0f);
            return 1.0f - std::max(0.0f, std::min({k, 4.0f - k, 1.0f}));
        };
        return Color(channel(5.0f), channel(3.0f), channel(1.0f), alpha);
    }

    Color ThemeColour(float alpha) {
        if (Options::rainbow.On()) return Hue(static_cast<float>(Runtime::Now()) * Options::rainbowSpeed.Float(), alpha);
        float r = Options::mainRed.Float();
        float g = Options::mainGreen.Float();
        float b = Options::mainBlue.Float();
        if (!Options::customColours.On()) {
            const auto& theme = Data::themes[Options::theme.Int()];
            r = theme.main[0];
            g = theme.main[1];
            b = theme.main[2];
        }
        const float peak = std::max({r, g, b});
        if (peak < 0.02f) return Color(0.8f, 0.8f, 0.8f, alpha);
        const float boost = peak < 0.6f ? 0.6f / peak : 1.0f;
        return Color(r * boost, g * boost, b * boost, alpha);
    }

    void Paint(::Renderer* renderer, Color colour, bool throughWalls) {
        ::Material* material = renderer ? renderer->GetMaterial() : nullptr;
        if (!material) return;
        const auto usable = [](::Shader* shader) { return shader && shader->Alive(); };
        ::Shader* shader = throughWalls ? ::Shader::Find("GUI/Text Shader") : nullptr;
        if (!usable(shader)) shader = ::Shader::Find("Universal Render Pipeline/Unlit");
        if (!usable(shader)) shader = ::Shader::Find("Universal Render Pipeline/Lit");
        if (usable(shader)) material->SetShader(shader);
        material->SetColor(colour);
    }

    ::GameObject* Primitive(::PrimitiveType type, Vector3 position, Quaternion rotation, Vector3 scale, Color colour, bool collide) {
        ::GameObject* object = ::GameObject::CreatePrimitive(type);
        if (!object || !object->Alive()) throw std::runtime_error("the game has no primitives");
        ::Transform* transform = object->GetTransform();
        transform->SetLocalScale(scale);
        transform->SetPosition(position);
        transform->SetRotation(rotation);
        if (!collide) {
            auto* collider = reinterpret_cast<::Collider*>(object->GetComponent(::Collider::GetType()));
            if (collider && collider->Alive()) {
                collider->SetEnabled(false);
                ::GameObject::Destroy(collider);
            }
        }
        Paint(reinterpret_cast<::Renderer*>(object->GetComponent(::Renderer::GetType())), colour, false);
        return object;
    }

    void Line::Draw(const std::vector<Vector3>& points, float width, Color colour, bool throughWalls) {
        if (points.size() < 2) return Hide();
        ::GameObject* holder = object.Get();
        const bool fresh = !holder;
        if (fresh) {
            static BNM::Class type("UnityEngine", "GameObject");
            holder = reinterpret_cast<::GameObject*>(type.CreateNewObjectParameters(BNM::CreateMonoString("HamburburLine")));
            object.Set(holder);
            holder->AddComponent(::LineRenderer::GetType());
        }
        auto* line = reinterpret_cast<::LineRenderer*>(holder->GetComponent(::LineRenderer::GetType()));
        if (!line || !line->Alive()) return;
        if (fresh) {
            line->SetUseWorldScape(true);
            Paint(line, colour, throughWalls);
        }
        shown = true;
        line->SetStartWidth(width);
        line->SetEndWidth(width);
        if (::Material* material = line->GetMaterial()) material->SetColor(colour);
        line->SetPositionCount(static_cast<int>(points.size()));
        for (std::size_t i = 0; i < points.size(); ++i) line->SetPosition(static_cast<int>(i), points[i]);
    }

    void Line::Hide() {
        if (!shown) return;
        shown = false;
        object.Destroy();
    }

    bool HasMethod(const char* type, const char* name, int parameters) {
        const BNM::Class owner = Find(type);
        return owner.IsValid() && owner.GetMethod(name, parameters).IsValid();
    }

    bool HasField(const char* type, const char* name) {
        const BNM::Class owner = Find(type);
        return owner.IsValid() && owner.GetField(name).IsValid();
    }

    Il2CppObject* SpawnItem(const std::string& id, Vector3 position, Quaternion rotation) {
        static BNM::Class type = Find("PrefabGenerator");
        static BNM::Method<Il2CppObject*> current = type.GetMethod("SpawnItem", {"itemID", "position", "rotation", "onBeforeSpawned", "source"});
        static BNM::Method<Il2CppObject*> older = type.GetMethod("SpawnItem", {"itemID", "position", "rotation", "onBeforeSpawned"});
        if (!SpawnGuard::Begin(id)) return nullptr;
        SpawnPace::Count();
        Il2CppObject* callback = nullptr;
        Il2CppObject* spawned = current.IsValid() ? current(BNM::CreateMonoString(id), position, rotation, callback, 0)
                                                  : older(BNM::CreateMonoString(id), position, rotation, callback);
        Prefabs::Track(spawned);
        return spawned;
    }

    void PlayEffect(int id, Vector3 position, Quaternion rotation) {
        struct NullableColour {
            bool present = false;
            Color value{0, 0, 0, 0};
        };
        static BNM::Method<int> method = Find("ParticleManager").GetMethod("Play", 5);
        method(static_cast<BNM::Types::byte>(id), position, rotation, NullableColour{}, 1.0f);
    }

    void PlaySound(int id, Vector3 position) {
        static BNM::Method<void> method = Find("SFXManager").GetMethod("PlaySFXNetworked", {"sfxID", "position", "volume", "sectorID"});
        method(static_cast<short>(id), position, 1.0f, 0);
    }

    bool givingMoney = false;

    void AddMoney(std::int64_t amount) {
        static BNM::Method<void> method = Find("GameManager").GetMethod("AddPlayerMoney", {"amount"});
        givingMoney = true;
        method(amount);
        givingMoney = false;
    }

    std::vector<UnityObject*> Objects(BNM::Class type) {
        auto* found = ::GameObject::FindObjectsOfType(type.GetMonoType(), false);
        if (!found) return {};
        const auto list = found->ToVector();
        return {list.begin(), list.end()};
    }
}
