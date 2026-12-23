#include "Scene.hpp"
#include "Core.hpp"
#include "Game.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <stdexcept>

namespace Hamburbur::Scene {
    namespace {
        using BNM::IL2CPP::Il2CppObject;
        using BNM::Structures::Mono::Array;
        using BNM::Structures::Unity::Color;
        using BNM::Structures::Unity::Vector2;
        using Game::Pin;
        using Game::Ref;

        constexpr int kIgnoreRaycast = 2;
        constexpr int kTransparentQueue = 3000;
        constexpr int kRgba32 = 4;
        constexpr int kClamp = 1;
        constexpr int kTrilinear = 2;

        BNM::Class Unity(const char* name) { return BNM::Class("UnityEngine", name); }

        [[noreturn]] void Missing(const char* what) { throw std::runtime_error(std::string("the game has no ") + what); }

        template <typename... Values>
        bool Call(const BNM::MethodBase& found, void* object, Values... values) {
            if (!found.IsValid()) return false;
            BNM::Method<void> method = found;
            method[object](values...);
            return true;
        }

        template <typename T>
        Array<T>* Copy(BNM::Class type, const std::vector<T>& values) {
            Array<T>* array = type.NewArray<T>(values.size());
            if (array && !values.empty()) array->CopyFrom(values);
            return array;
        }

        bool Linear() {
            static const bool linear = [] {
                const auto get = reinterpret_cast<int (*)()>(BNM::GetExternMethod("UnityEngine.QualitySettings::get_activeColorSpace"));
                return !get || get() == 1;
            }();
            return linear;
        }

        Color Vertex(float r, float g, float b, float a) {
            return Linear() ? Color(Pack::ToLinear(r), Pack::ToLinear(g), Pack::ToLinear(b), a) : Color(r, g, b, a);
        }

        ::GameObject* CreateObject(const std::string& name) {
            auto* object = reinterpret_cast<::GameObject*>(Unity("GameObject").CreateNewObjectParameters(BNM::CreateMonoString(name)));
            if (!object || !object->Alive() || !object->GetTransform()) Missing("game object constructor");
            return object;
        }

        ::Shader* FirstShader(std::initializer_list<const char*> names) {
            for (const char* name : names) {
                ::Shader* shader = ::Shader::Find(name);
                if (shader && shader->Alive()) return shader;
            }
            Missing("usable shader");
        }

        ::Material* CreateMaterial(::Shader* shader) {
            static const BNM::Class type = Unity("Material");
            static const BNM::MethodBase constructor = type.GetMethod(".ctor", {"shader"});
            auto* material = reinterpret_cast<::Material*>(type.CreateNewInstance());
            if (!Call(constructor, material, shader)) Missing("material constructor");
            return material;
        }

        void SetTexture(::Material* material, void* texture) {
            static const BNM::MethodBase method = Unity("Material").GetMethod("set_mainTexture", 1);
            if (!Call(method, material, texture)) Missing("material texture setter");
        }

        void SetQueue(::Material* material, int queue) {
            static const BNM::MethodBase method = Unity("Material").GetMethod("set_renderQueue", 1);
            Call(method, material, queue);
        }

        std::vector<std::uint8_t> WithMipmaps(const Pack::Image& image) {
            std::vector<std::uint8_t> chain = image.pixels;
            int width = image.width;
            int height = image.height;
            std::size_t source = 0;
            while (width > 1 || height > 1) {
                const int nextWidth = std::max(width / 2, 1);
                const int nextHeight = std::max(height / 2, 1);
                const std::size_t target = chain.size();
                chain.resize(target + static_cast<std::size_t>(nextWidth) * nextHeight * 4);
                for (int y = 0; y < nextHeight; ++y) {
                    for (int x = 0; x < nextWidth; ++x) {
                        int sum[4] = {0, 0, 0, 0};
                        int plain[3] = {0, 0, 0};
                        for (int corner = 0; corner < 4; ++corner) {
                            const int fromX = std::min(x * 2 + corner % 2, width - 1);
                            const int fromY = std::min(y * 2 + corner / 2, height - 1);
                            const std::uint8_t* pixel = &chain[source + 4 * (static_cast<std::size_t>(fromY) * width + fromX)];
                            for (int c = 0; c < 3; ++c) {
                                sum[c] += pixel[c] * pixel[3];
                                plain[c] += pixel[c];
                            }
                            sum[3] += pixel[3];
                        }
                        std::uint8_t* out = &chain[target + 4 * (static_cast<std::size_t>(y) * nextWidth + x)];
                        for (int c = 0; c < 3; ++c) out[c] = static_cast<std::uint8_t>(sum[3] ? sum[c] / sum[3] : plain[c] / 4);
                        out[3] = static_cast<std::uint8_t>(sum[3] / 4);
                    }
                }
                source = target;
                width = nextWidth;
                height = nextHeight;
            }
            return chain;
        }

        void Upload(Il2CppObject* texture, std::vector<std::uint8_t>& data) {
            static const BNM::Class type = Unity("Texture2D");
            static const BNM::MethodBase fromPointer = type.GetMethod("LoadRawTextureData", 2);
            if (fromPointer.IsValid()) {
                Call(fromPointer, texture, static_cast<void*>(data.data()), static_cast<int>(data.size()));
                return;
            }
            const auto native = reinterpret_cast<bool (*)(BNM_INT_PTR, void*, std::uint64_t)>(
                    BNM::GetExternMethod("UnityEngine.Texture2D::LoadRawTextureDataImpl_Injected"));
            if (!native) Missing("texture upload");
            native(reinterpret_cast<BNM::UnityEngine::Object*>(texture)->m_CachedPtr, data.data(), data.size());
        }

        Il2CppObject* CreateTexture(const Pack::Image& image, bool clamp) {
            static const BNM::Class type = Unity("Texture2D");
            static const BNM::MethodBase constructor = type.GetMethod(".ctor", {"width", "height", "textureFormat", "mipChain"});
            static const BNM::MethodBase apply = type.GetMethod("Apply", 2);
            static const BNM::MethodBase wrap = Unity("Texture").GetMethod("set_wrapMode", 1);
            static const BNM::MethodBase filter = Unity("Texture").GetMethod("set_filterMode", 1);
            Il2CppObject* texture = type.CreateNewInstance();
            if (!Call(constructor, texture, image.width, image.height, kRgba32, true)) {
                static const BNM::MethodBase simple = type.GetMethod(".ctor", {"width", "height"});
                if (!Call(simple, texture, image.width, image.height)) Missing("texture constructor");
            }
            if (clamp) Call(wrap, texture, kClamp);
            Call(filter, texture, kTrilinear);
            std::vector<std::uint8_t> data = WithMipmaps(image);
            Upload(texture, data);
            if (!Call(apply, texture, false, false)) {
                static const BNM::MethodBase plain = type.GetMethod("Apply", 0);
                if (!Call(plain, texture)) Missing("texture apply");
            }
            return texture;
        }

        BNM_INT_PTR Native(void* object) { return reinterpret_cast<BNM::UnityEngine::Object*>(object)->m_CachedPtr; }

        bool SetChannel(Il2CppObject* mesh, int channel, int size, void* values, int count) {
            using Setter = void (*)(BNM_INT_PTR, int, int, int, void*, int, int, int, int);
            static const auto set = reinterpret_cast<Setter>(BNM::GetExternMethod("UnityEngine.Mesh::SetArrayForChannelImpl_Injected"));
            constexpr int kFloat32 = 0;
            if (set) set(Native(mesh), channel, kFloat32, size, values, count, 0, count, 0);
            return set != nullptr;
        }

        bool SetIndices(Il2CppObject* mesh, void* values, int count) {
            using Setter = void (*)(BNM_INT_PTR, int, int, int, void*, int, int, bool, int);
            static const auto set = reinterpret_cast<Setter>(BNM::GetExternMethod("UnityEngine.Mesh::SetIndicesImpl_Injected"));
            constexpr int kTriangles = 0;
            constexpr int kInt32 = 1;
            if (set) set(Native(mesh), 0, kTriangles, kInt32, values, 0, count, true, 0);
            return set != nullptr;
        }

        bool SetFilterMesh(void* filter, void* mesh) {
            static const auto set = reinterpret_cast<void (*)(BNM_INT_PTR, BNM_INT_PTR)>(BNM::GetExternMethod("UnityEngine.MeshFilter::set_sharedMesh_Injected"));
            if (set) set(Native(filter), Native(mesh));
            return set != nullptr;
        }

        void SetColours(Il2CppObject* mesh, const std::vector<Color>& colours) {
            static const BNM::Class type = Unity("Mesh");
            static const BNM::MethodBase precise = type.GetMethod("set_colors", 1);
            static const BNM::MethodBase packed = type.GetMethod("set_colors32", 1);
            if (precise.IsValid()) {
                Call(precise, mesh, Copy(Unity("Color"), colours));
                return;
            }
            std::vector<std::uint32_t> bytes;
            for (const Color& colour : colours) {
                std::uint32_t value = 0;
                int shift = 0;
                for (const float part : {colour.r, colour.g, colour.b, colour.a}) {
                    value |= static_cast<std::uint32_t>(std::lround(std::clamp(part, 0.0f, 1.0f) * 255.0f)) << shift;
                    shift += 8;
                }
                bytes.push_back(value);
            }
            if (Call(packed, mesh, Copy(Unity("Color32"), bytes))) return;
            if (!SetChannel(mesh, 3, 4, Copy(Unity("Color"), colours), static_cast<int>(colours.size()))) Missing("mesh color setter");
        }

        void FillMesh(Il2CppObject* mesh, const std::vector<Vector3>& positions, const std::vector<Vector2>& uvs,
                      const std::vector<Color>& colours, const std::vector<int>& triangles) {
            static const BNM::Class type = Unity("Mesh");
            static const BNM::MethodBase clear = type.GetMethod("Clear", 0);
            static const BNM::MethodBase clearKeep = type.GetMethod("Clear", 1);
            static const BNM::MethodBase setVertices = type.GetMethod("set_vertices", 1);
            static const BNM::MethodBase setTriangles = type.GetMethod("set_triangles", 1);
            static const BNM::MethodBase bounds = type.GetMethod("RecalculateBounds", 0);
            static const BNM::Class integer("System", "Int32");
            if (!Call(clear, mesh)) Call(clearKeep, mesh, false);
            if (positions.empty()) return;
            static const BNM::MethodBase setUvs = type.GetMethod("set_uv", 1);
            const int count = static_cast<int>(positions.size());
            auto* corners = Copy(Unity("Vector3"), positions);
            if (!Call(setVertices, mesh, corners) && !SetChannel(mesh, 0, 3, corners, count)) Missing("mesh vertex setter");
            auto* places = Copy(Unity("Vector2"), uvs);
            if (!Call(setUvs, mesh, places) && !SetChannel(mesh, 4, 2, places, count)) Missing("mesh uv setter");
            SetColours(mesh, colours);
            auto* indices = Copy(integer, triangles);
            if (!Call(setTriangles, mesh, indices) && !SetIndices(mesh, indices, static_cast<int>(triangles.size()))) Missing("mesh triangle setter");
            Call(bounds, mesh);
        }

        Il2CppObject* CreateMesh() {
            static const BNM::Class type = Unity("Mesh");
            static const BNM::MethodBase constructor = type.GetMethod(".ctor", 0);
            Il2CppObject* mesh = type.CreateNewInstance();
            if (!Call(constructor, mesh)) Missing("mesh constructor");
            return mesh;
        }

        ::Renderer* AddRenderer(::GameObject* object, void* mesh, ::Material* material) {
            static const BNM::Class filterType = Unity("MeshFilter");
            static const BNM::MethodBase shared = filterType.GetMethod("set_sharedMesh", 1);
            static const BNM::MethodBase own = filterType.GetMethod("set_mesh", 1);
            static const BNM::MethodBase setMaterial = Unity("Renderer").GetMethod("set_sharedMaterial", 1);
            static const BNM::MethodBase shadows = Unity("Renderer").GetMethod("set_shadowCastingMode", 1);
            static const BNM::MethodBase receive = Unity("Renderer").GetMethod("set_receiveShadows", 1);
            ::Component* filter = object->AddComponent(filterType.GetMonoType());
            if (!filter) Missing("mesh filter");
            if (!Call(shared, filter, mesh) && !Call(own, filter, mesh) && !SetFilterMesh(filter, mesh)) Missing("mesh filter setter");
            auto* renderer = reinterpret_cast<::Renderer*>(object->AddComponent(::MeshRenderer::GetType()));
            if (!renderer) Missing("mesh renderer");
            if (!Call(setMaterial, renderer, material)) renderer->SetMaterial(material);
            Call(shadows, renderer, 0);
            Call(receive, renderer, false);
            return renderer;
        }

        ::Transform* TrackedHand(bool left) {
            static const bool known = Game::HasField("GorillaLocomotion", "leftHandTransform") && Game::HasField("GorillaLocomotion", "rightHandTransform");
            ::Transform* hand = known ? Game::player->Part(left ? "leftHandTransform" : "rightHandTransform") : nullptr;
            return hand && hand->Alive() ? hand : nullptr;
        }

        ::Transform* HandTransform(bool left) {
            static const EngineCall<bool()> shown("GameObject", "get_activeInHierarchy");
            ::Transform* hand = left ? Game::player->LeftHand() : Game::player->RightHand();
            ::Transform* tracked = TrackedHand(left);
            return tracked && !(hand && hand->Alive() && shown(hand->GetGameObject())) ? tracked : hand;
        }

        Pose Read(::Transform* transform) {
            static const BNM::MethodBase lossy = ::Transform::GetClass().GetMethod("get_lossyScale", 0);
            Pose pose{transform->GetPosition(), transform->GetRotation(), 1.0f};
            if (lossy.IsValid()) {
                BNM::Method<Vector3> method = lossy;
                pose.scale = std::fabs(method[transform]().x);
            }
            return pose;
        }

        void Remove(Pin& pin) {
            auto* object = static_cast<BNM::UnityEngine::Object*>(pin.Get());
            if (object && object->Alive()) ::GameObject::Destroy(object);
            pin.Set(nullptr);
        }
    }

    Pose HandPose(bool left) {
        Pose pose = Read(HandTransform(left));
        if (::Transform* tracked = TrackedHand(left)) {
            const Pose real = Read(tracked);
            pose.rotation = real.rotation;
            pose.scale = real.scale;
        }
        return pose;
    }

    Pose BodyPose() { return Read(Game::player->Body()->GetTransform()); }

    void Vibrate(bool left, float strength, float seconds) {
        if (strength > 0.0f) XRInput::SendHapticImpulse(left ? Controller::CLeft : Controller::CRight, strength, seconds);
    }

    void Disconnect() {
        Runtime::Post([] {
            const BNM::Class type = Game::Find("NetworkSessionManager");
            const auto managers = type.IsValid() ? Game::Objects(type) : std::vector<Game::UnityObject*>{};
            if (managers.empty()) {
                Runtime::Notify("Disconnect", "You are not in a room");
                return;
            }
            const BNM::MethodBase command = type.GetMethod("ShutdownCommand", 0);
            const BNM::MethodBase execute = Game::Find("App").GetMethod("ExecuteCommand", 2);
            if (command.IsValid() && execute.IsValid()) {
                BNM::Method<Il2CppObject*> create = command;
                BNM::Method<Il2CppObject*> run = execute;
                run(create[managers.front()](), false);
                return;
            }
            if (!Call(type.GetMethod("Shutdown", 0), managers.front())) Runtime::Notify("Disconnect", "Not in this game version");
        });
    }

    struct Holder::Body {
        Ref<::GameObject> object;
        Ref<::Transform> transform;
        Ref<::Renderer> renderer;
        Vector3 position{0, 0, 0};
        Quaternion rotation{0, 0, 0, 1};
        float scale = 1.0f;
        float size = 1.0f;
        float grip = 1.0f;
        ::Transform* hand = nullptr;
        bool left = false;
        bool active = true;
        bool placed = false;
    };

    Holder::Holder(bool sphere) : body(std::make_unique<Body>()) {
        ::GameObject* object = sphere ? Game::Primitive(::PrimitiveType::Sphere, {0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1}, Color(1, 1, 1, 1), false)
                                      : CreateObject("HamburburMenu");
        object->SetLayer(kIgnoreRaycast);
        body->object.Set(object);
        body->transform.Set(object->GetTransform());
        if (sphere) body->renderer.Set(reinterpret_cast<::Renderer*>(object->GetComponent(::Renderer::GetType())));
    }

    Holder::~Holder() { body->object.Destroy(); }

    bool Holder::Alive() const { return body->object.Get() != nullptr; }

    void Holder::Attach(bool left) {
        body->hand = HandTransform(left);
        body->left = left;
        body->transform.Get()->SetParent(body->hand, false);
        body->scale = -1.0f;
        body->placed = false;
    }

    void Holder::Detach() {
        body->transform.Get()->SetParent(static_cast<::Transform*>(nullptr), true);
        body->hand = nullptr;
        body->scale = body->size;
        body->placed = false;
    }

    void Holder::SetLocal(Vector3 position, Quaternion rotation) {
        if (body->hand) {
            if (body->hand != HandTransform(body->left)) Attach(body->left);
            ::Transform* tracked = TrackedHand(body->left);
            const Grip grip = tracked && tracked != body->hand ? Grip::Between(Read(body->hand), Read(tracked)) : Grip();
            position = grip.Place(position);
            rotation = grip.turn * rotation;
            body->grip = grip.size;
            SetScale(body->size);
        }
        const Quaternion& old = body->rotation;
        const bool same = old.x == rotation.x && old.y == rotation.y && old.z == rotation.z && old.w == rotation.w;
        if (body->placed && same && body->position == position) return;
        body->placed = true;
        body->position = position;
        body->rotation = rotation;
        body->transform.Get()->SetLocalPosition(position);
        body->transform.Get()->SetLocalRotation(rotation);
    }

    void Holder::SetScale(float scale) {
        body->size = scale;
        if (body->hand) scale *= body->grip;
        if (body->scale == scale) return;
        body->scale = scale;
        body->transform.Get()->SetLocalScale({scale, scale, scale});
    }

    void Holder::SetWorld(Vector3 position, Quaternion rotation) {
        body->transform.Get()->SetPosition(position);
        body->transform.Get()->SetRotation(rotation);
    }

    void Holder::SetActive(bool active) {
        if (body->active == active) return;
        body->active = active;
        body->object.Get()->SetActive(active);
    }

    void Holder::SetColour(const std::array<float, 3>& colour) {
        ::Renderer* renderer = body->renderer.Get();
        ::Material* material = renderer ? renderer->GetMaterial() : nullptr;
        if (material) material->SetColor(Color(colour[0], colour[1], colour[2], 1.0f));
    }

    Pose Holder::World() const { return Read(body->transform.Get()); }

    struct Model::Body {
        struct Object {
            Ref<::GameObject> object;
            Ref<::Transform> transform;
            Ref<::Renderer> renderer;
            Ref<::GameObject> textObject;
            Pin textMesh;
            Pin textMaterial;
        };

        struct Moving {
            Pin material;
            const Pack::Extra* extra = nullptr;
        };

        std::deque<Object> objects;
        std::deque<Pin> assets;
        std::deque<Moving> moving;
        std::vector<Pin*> meshes;
        std::vector<Pin*> extras;
        Pin* atlas = nullptr;
        Pin* solid = nullptr;
        ::Shader* blended = nullptr;
        int queue = kTransparentQueue;

        Pin* Keep(void* asset) {
            assets.emplace_back().Set(asset);
            return &assets.back();
        }

        ::Material* Blended() {
            ::Material* material = CreateMaterial(blended);
            Keep(material);
            SetTexture(material, atlas->Get());
            SetQueue(material, ++queue);
            return material;
        }

        ::GameObject* Child(::Transform* parent, const char* name) {
            ::GameObject* child = CreateObject(name);
            child->SetLayer(kIgnoreRaycast);
            child->GetTransform()->SetParent(parent, false);
            return child;
        }
    };

    void Model::Build(Holder& parent) {
        body = std::make_shared<Body>();
        try {
            body->blended = FirstShader({"Sprites/Default", "UI/Default"});
            ::Shader* unlit = FirstShader({"Universal Render Pipeline/Unlit", "Unlit/Texture", "Sprites/Default"});
            body->atlas = body->Keep(CreateTexture(theme->atlas, true));
            ::Material* solid = CreateMaterial(unlit);
            body->solid = body->Keep(solid);
            SetTexture(solid, body->atlas->Get());
            for (const Pack::Extra& extra : theme->extras) {
                ::Material* material = CreateMaterial(unlit);
                body->extras.push_back(body->Keep(material));
                if (extra.image.width > 0) SetTexture(material, body->Keep(CreateTexture(extra.image, extra.clamp))->Get());
                auto& moving = body->moving.emplace_back();
                moving.material.Set(material);
                moving.extra = &extra;
            }
            for (const Pack::Mesh& source : theme->meshes) {
                std::vector<Vector3> positions;
                std::vector<Vector2> uvs;
                std::vector<Color> colours;
                for (std::size_t i = 0; i * 3 < source.positions.size(); ++i) {
                    positions.emplace_back(source.positions[i * 3], source.positions[i * 3 + 1], source.positions[i * 3 + 2]);
                    uvs.emplace_back(source.uvs[i * 2], source.uvs[i * 2 + 1]);
                    const std::uint8_t* c = &source.colours[i * 4];
                    colours.push_back(Vertex(static_cast<float>(c[0]) / 255.0f, static_cast<float>(c[1]) / 255.0f, static_cast<float>(c[2]) / 255.0f, static_cast<float>(c[3]) / 255.0f));
                }
                Il2CppObject* mesh = CreateMesh();
                body->meshes.push_back(body->Keep(mesh));
                FillMesh(mesh, positions, uvs, colours, std::vector<int>(source.triangles.begin(), source.triangles.end()));
            }
            for (std::size_t i = 0; i < theme->nodes.size(); ++i) {
                const Pack::Node& node = theme->nodes[i];
                auto& target = body->objects.emplace_back();
                ::GameObject* object = CreateObject(node.name);
                target.object.Set(object);
                ::Transform* transform = object->GetTransform();
                target.transform.Set(transform);
                object->SetLayer(kIgnoreRaycast);
                transform->SetParent(node.parent < 0 ? parent.body->transform.Get() : body->objects[node.parent].transform.Get(), false);
                transform->SetLocalRotation({node.rotation[0], node.rotation[1], node.rotation[2], node.rotation[3]});
                PushLocal(static_cast<int>(i));
                bool used = false;
                for (const Pack::Part& part : node.parts) {
                    ::Material* material = part.material == 0   ? static_cast<::Material*>(body->solid->Get())
                                           : part.material == 1 ? body->Blended()
                                                                : static_cast<::Material*>(body->extras[part.material - 2]->Get());
                    ::GameObject* owner = used ? body->Child(transform, "Part") : object;
                    ::Renderer* renderer = AddRenderer(owner, body->meshes[part.mesh]->Get(), material);
                    if (!used) target.renderer.Set(renderer);
                    used = true;
                }
                if (node.text >= 0) {
                    Il2CppObject* mesh = CreateMesh();
                    body->Keep(mesh);
                    target.textMesh.Set(mesh);
                    ::Material* material = body->Blended();
                    target.textMaterial.Set(material);
                    AddRenderer(used ? body->Child(transform, "Text") : object, mesh, material);
                    PushText(static_cast<int>(i));
                }
                if (!node.active) object->SetActive(false);
            }
        } catch (...) {
            if (!body->objects.empty()) body->objects.front().object.Destroy();
            for (Pin& asset : body->assets) Remove(asset);
            throw;
        }
    }

    Model::~Model() {
        if (!body->objects.empty()) body->objects.front().object.Destroy();
        for (Pin& asset : body->assets) Remove(asset);
    }

    bool Model::Alive() const { return body->objects.front().object.Get() != nullptr; }

    void Model::PushLocal(int node) {
        ::Transform* transform = body->objects[node].transform.Get();
        transform->SetLocalPosition(locals[node].position);
        transform->SetLocalScale(locals[node].scale);
    }

    void Model::PushActive(int node) { body->objects[node].object.Get()->SetActive(locals[node].active); }

    void Model::PushShown(int node) {
        if (::Renderer* renderer = body->objects[node].renderer.Get()) renderer->SetEnabled(locals[node].shown);
    }

    void Model::PushText(int node) {
        const TextMesh text = BuildText(node);
        std::vector<Vector2> uvs;
        std::vector<Color> colours;
        for (const auto& uv : text.uvs) uvs.emplace_back(uv[0], uv[1]);
        for (const auto& c : text.colours) colours.push_back(Vertex(c[0], c[1], c[2], c[3]));
        FillMesh(static_cast<Il2CppObject*>(body->objects[node].textMesh.Get()), text.positions, uvs, colours, text.triangles);
    }

    void Model::PushAlpha(int node) {
        auto* material = static_cast<::Material*>(body->objects[node].textMaterial.Get());
        if (material) material->SetColor(Color(1, 1, 1, locals[node].alpha));
    }

    void Model::SetTint(int node, const std::array<float, 3>& colour) {
        auto* material = static_cast<::Material*>(body->objects[node].textMaterial.Get());
        if (material) material->SetColor(Color(colour[0], colour[1], colour[2], locals[node].alpha));
    }

    void Model::ShowThroughWalls() {
        ::Shader* shader = ::Shader::Find("GUI/Text Shader");
        if (!shader || !shader->Alive()) return;
        for (Body::Object& object : body->objects) {
            auto* material = static_cast<::Material*>(object.textMaterial.Get());
            if (material) material->SetShader(shader);
        }
    }

    void Model::Animate(double time) {
        static const BNM::MethodBase offset = Unity("Material").GetMethod("set_mainTextureOffset", 1);
        for (Body::Moving& moving : body->moving) {
            auto* material = static_cast<::Material*>(moving.material.Get());
            const auto& params = moving.extra->params;
            if (moving.extra->effect == Pack::Effect::Scroll) {
                const auto move = [&](float speed) { return static_cast<float>(std::fmod(time * speed, 1.0)); };
                if (!moving.extra->clamp) Call(offset, material, Vector2(move(params[0]), move(params[1])));
            } else if (moving.extra->effect == Pack::Effect::Hue) {
                const Color hue = Game::Hue(static_cast<float>(std::fmod(time * params[0], 1.0)));
                material->SetColor(Color(Pack::ToGamma(hue.r), Pack::ToGamma(hue.g), Pack::ToGamma(hue.b), 1.0f));
            } else {
                const float wave = 1.0f + static_cast<float>(std::sin(time * params[0]));
                const auto channel = [&](int c) { return Pack::ToGamma(std::clamp(wave * params[1 + c] + params[4 + c], 0.0f, 1.0f)); };
                material->SetColor(Color(channel(0), channel(1), channel(2), 1.0f));
            }
        }
    }
}
