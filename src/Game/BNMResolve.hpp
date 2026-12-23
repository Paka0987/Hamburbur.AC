#pragma once
#include "BNMIncludes.hpp" // Add your bnm includes here
#include <type_traits>

using namespace BNM;
using namespace Structures::Unity;
using namespace Structures::Mono;
using namespace UnityEngine;

template <typename>
struct EngineCall;

template <typename Ret, typename... Args>
struct EngineCall<Ret(Args...)> {
    Method<Ret> managed;
    void* native = nullptr;

    EngineCall(const char* type, const char* name) {
        managed = Class("UnityEngine", type).GetMethod(name, static_cast<int>(sizeof...(Args)));
        if (!managed.IsValid()) native = GetExternMethod(std::string("UnityEngine.") + type + "::" + name + "_Injected");
    }

    Ret operator()(void* object, Args... args) const {
        if (object && managed.IsValid()) {
            Method<Ret> method = managed;
            return method[object](args...);
        }
        if constexpr ((std::is_void_v<Ret> || std::is_arithmetic_v<Ret> || std::is_enum_v<Ret>) && ((std::is_arithmetic_v<Args> || std::is_enum_v<Args>) && ...)) {
            const auto pointer = object ? reinterpret_cast<BNM::UnityEngine::Object*>(object)->m_CachedPtr : 0;
            if (pointer && native) return reinterpret_cast<Ret (*)(BNM_INT_PTR, Args...)>(native)(pointer, args...);
        }
        if constexpr (!std::is_void_v<Ret>) return Ret{};
    }
};

template <typename>
struct EngineStatic;

template <typename Ret, typename... Args>
struct EngineStatic<Ret(Args...)> {
    Method<Ret> managed;
    void* native = nullptr;

    EngineStatic(const char* type, const char* name) {
        managed = Class("UnityEngine", type).GetMethod(name, static_cast<int>(sizeof...(Args)));
        if (!managed.IsValid()) native = GetExternMethod(std::string("UnityEngine.") + type + "::" + name);
    }

    bool Usable() const { return managed.IsValid() || native; }

    Ret operator()(Args... args) const {
        if (managed.IsValid()) {
            Method<Ret> method = managed;
            return method(args...);
        }
        if (native) return reinterpret_cast<Ret (*)(Args...)>(native)(args...);
        if constexpr (!std::is_void_v<Ret>) return Ret{};
    }
};

struct NamedObject;
struct Component;
struct GameObject;
struct Transform;
struct Behaviour;
struct Canvas;
struct CanvasScaler;
struct Camera;
struct UIBehavior;
struct BaseRaycaster;
struct GraphicRaycaster;
struct Shader;
struct Renderer;
struct Material;
struct RectTransform;
struct Graphic;
struct MaskableGraphic;
struct Text;
struct UnityWebRequest;
struct Font;
struct LineRenderer;
struct Rigidbody;
struct Time;
struct Collider;
struct SphereCollider;
struct BoxCollider;
struct MeshRenderer;
struct Resources;
struct AssetBundle;
struct Physics;
struct LightmapData;
struct LightmapSettings;
struct Texture2D;
struct GradientColorKey;
struct GradientAlphaKey;
struct Gradient;
struct Skybox;
struct Sprite;
struct QualitySettings;
struct ParticleSystem;
struct EmissionModule;
struct Light;
struct AudioClip;
struct AudioSource;
struct LODGroup;
struct Matrix4x4;
struct Animator;
struct MonoBehaviour;
struct Application;
struct SkinnedMeshRenderer;
struct DownloadHandlerTexture;
struct GL;
struct TextMeshPro;
struct TMP_Text;

//enums
enum GradientMode
{
    Blend,
    Fixed,
    PerceptualBlend
};
enum RenderMode
{
    ScreenSpaceOverlay,
    ScreenSpaceCamera,
    WorldSpace
};
enum PrimitiveType{
    Sphere,
    Capsule,
    Cylinder,
    Cube,
    Plane,
    Quad
};
enum TextAnchor
{
    UpperLeft,
    UpperCenter,
    UpperRight,
    MiddleLeft,
    MiddleCenter,
    MiddleRight,
    LowerLeft,
    LowerCenter,
    LowerRight
};

enum TextAlignmentOptions
{
    TopLeft = 257,
    Top = 258,
    TopRight = 260,
    TopJustified = 264,
    TopFlush = 272,
    TopGeoAligned = 288,
    Left = 513,
    Center = 514,
    Right = 516,
    Justified = 520,
    Flush = 528,
    CenterGeoAligned = 544,
    BottomLeft = 1025,
    Bottom = 1026,
    BottomRight = 1028,
    BottomJustified = 1032,
    BottomFlush = 1040,
    BottomGeoAligned = 1056,
    BaselineLeft = 2049,
    Baseline = 2050,
    BaselineRight = 2052,
    BaselineJustified = 2056,
    BaselineFlush = 2064,
    BaselineGeoAligned = 2080,
    MidlineLeft = 4097,
    Midline = 4098,
    MidlineRight = 4100,
    MidlineJustified = 4104,
    MidlineFlush = 4112,
    MidlineGeoAligned = 4128,
    CaplineLeft = 8193,
    Capline = 8194,
    CaplineRight = 8196,
    CaplineJustified = 8200,
    CaplineFlush = 8208,
    CaplineGeoAligned = 8224,
    Converted = 65535
};

enum ForceMode
{
    Force = 0,
    Acceleration = 5,
    Impulse = 1,
    VelocityChange = 2
};

enum FontStyle
{
    Normal,
    Bold,
    Italic,
    BoldAndItalic
};

enum SpriteMeshType
{
    FullRect,
    Tight
};

// idk if this is correct or not
enum TextureFormat
{
    Alpha8 = 1,
    ARGB4444 = 2,
    RGB24 = 3,
    RGBA32 = 4,
    ARGB32 = 5,
    RGB565 = 7,
    R16 = 9,
    DXT1 = 10,
    DXT5 = 12,
    RGBA4444 = 13,
    BGRA32 = 14,
    RHalf = 15,
    RGHalf = 16,
    RGBAHalf = 17,
    RFloat = 18,
    RGFloat = 19,
    RGBAFloat = 20,
    YUY2 = 21,
    RGB9e5Float = 22,
    BC4 = 26,
    BC5 = 27,
    BC6H = 24,
    BC7 = 25,
    DXT1Crunched = 28,
    DXT5Crunched = 29,
    PVRTC_RGB2 = 30,
    PVRTC_RGBA2 = 31,
    PVRTC_RGB4 = 32,
    PVRTC_RGBA4 = 33,
    ETC_RGB4 = 34,
    ATC_RGB4 = 35,
    ATC_RGBA8 = 36,
    EAC_R = 41,
    EAC_R_SIGNED = 42,
    EAC_RG = 43,
    EAC_RG_SIGNED = 44,
    ETC2_RGB4 = 45,
    ETC2_RGB4_PUNCHTHROUGH_ALPHA = 46,
    ETC2_RGBA8 = 47,
    ASTC_4x4 = 48,
    ASTC_5x5 = 49,
    ASTC_6x6 = 50,
    ASTC_8x8 = 51,
    ASTC_10x10 = 52,
    ASTC_12x12 = 53,
    ETC_RGB4_3DS = 60,
    ETC_RGBA8_3DS = 61,
    RG16 = 62,
    R8 = 63,
    ETC_RGB4Crunched = 64,
    ETC2_RGBA8Crunched = 65,
    ASTC_HDR_4x4 = 66,
    ASTC_HDR_5x5 = 67,
    ASTC_HDR_6x6 = 68,
    ASTC_HDR_8x8 = 69,
    ASTC_HDR_10x10 = 70,
    ASTC_HDR_12x12 = 71,
    EAC_R_UNSIGNED = 72,
    EAC_RG_UNSIGNED = 74,
    ETC2_RGB4_UNSIGNED = 76,
    ETC2_RGB4_SIGNED = 77,
    ETC2_RGBA8_UNSIGNED = 78,
    ETC2_RGBA8_SIGNED = 79,
    ETC2_RGB4_PUNCHTHROUGH_ALPHA_UNSIGNED = 80,
    ETC2_RGB4_PUNCHTHROUGH_ALPHA_SIGNED = 81,
    ETC2_RGBA8_PUNCHTHROUGH_ALPHA_UNSIGNED = 82,
    ETC2_RGBA8_PUNCHTHROUGH_ALPHA_SIGNED = 83,
    PBGRA32 = 84,
    PVRTC_2BPP_RGB = 96,
    PVRTC_2BPP_RGBA = 97,
    PVRTC_4BPP_RGB = 98,
    PVRTC_4BPP_RGBA = 99,
    ATC_RGB4_3DS = 100,
    ATC_RGBA8_3DS = 101,
    ETC_RGB4Crunched_3DS = 102,
    ETC_RGBA8Crunched_3DS = 103,
    ETC2_RGB4_3DS = 104,
    ETC2_RGBA8_3DS = 105,
    ETC2_RGB4_PUNCHTHROUGH_ALPHA_3DS = 106,
    ETC2_RGBA8_PUNCHTHROUGH_ALPHA_3DS = 107,
    EAC_R_3DS = 108,
    EAC_R_SIGNED_3DS = 109,
    EAC_RG_3DS = 110,
    EAC_RG_SIGNED_3DS = 111,
    ETC2_RGB4_UNSIGNED_3DS = 112,
    ETC2_RGB4_SIGNED_3DS = 113,
    ETC2_RGBA8_UNSIGNED_3DS = 114,
    ETC2_RGBA8_SIGNED_3DS = 115,
    ETC2_RGB4_PUNCHTHROUGH_ALPHA_UNSIGNED_3DS = 116,
    ETC2_RGB4_PUNCHTHROUGH_ALPHA_SIGNED_3DS = 117,
    ETC2_RGBA8_PUNCHTHROUGH_ALPHA_UNSIGNED_3DS = 118,
    ETC2_RGBA8_PUNCHTHROUGH_ALPHA_SIGNED_3DS = 119,
    RGBA5551 = 123,
};

//structs
struct GradientColorKey {
    Color color;
    float time;
};

struct GradientAlphaKey {
    float alpha;
    float time;
};
struct Gradient : BNM::IL2CPP::Il2CppObject {
    static Class GetClass() {
        static Class gradient = Class("UnityEngine", "Gradient");
        return gradient;
    }
    static MonoType* GetType() {
        static MonoType* type = GetClass().GetMonoType();
        return type;
    }

    void SetColorKeys(std::vector<GradientColorKey> keys) {
        static const EngineCall<void(Array<GradientColorKey>*)> set_colorKeys("Gradient", "set_colorKeys");
        Array<GradientColorKey>* keyArr = Array<GradientColorKey>::Create(keys);
        set_colorKeys(this, keyArr);
    }

    void SetAlphaKeys(std::vector<GradientAlphaKey> keys) {
        static const EngineCall<void(Array<GradientAlphaKey>*)> set_alphaKeys("Gradient", "set_alphaKeys");
        Array<GradientAlphaKey>* keyArr = Array<GradientAlphaKey>::Create(keys);
        set_alphaKeys(this, keyArr);
    }

    void SetKeys(std::vector<GradientColorKey> colorKeys, std::vector<GradientAlphaKey> alphaKeys) {
        static const EngineCall<void(Array<GradientColorKey>*, Array<GradientAlphaKey>*)> SetKeysMethod("Gradient", "SetKeys");
        Array<GradientColorKey>* colorKeyArray = Array<GradientColorKey>::Create(colorKeys);
        Array<GradientAlphaKey>* alphaKeyArray = Array<GradientAlphaKey>::Create(alphaKeys);
        SetKeysMethod(this, colorKeyArray, alphaKeyArray);
    }

    Array<GradientColorKey>* GetColorKeys() {
        static const EngineCall<Array<GradientColorKey>*()> get_colorKeys("Gradient", "get_colorKeys");
        return get_colorKeys(this);
    }

    Array<GradientAlphaKey>* GetAlphaKeys() {
        static const EngineCall<Array<GradientAlphaKey>*()> get_alphaKeys("Gradient", "get_alphaKeys");
        return get_alphaKeys(this);
    }

    Color Evaluate(float time) {
        static const EngineCall<Color(float)> evaluate("Gradient", "Evaluate");
        return evaluate(this, time);
    }

    void SetMode(GradientMode mode) {
        static const EngineCall<void(int)> set_mode("Gradient", "set_mode");
        set_mode(this, (int)mode);
    }

    GradientMode GetMode() {
        static const EngineCall<int()> get_mode("Gradient", "get_mode");
        return (GradientMode)get_mode(this);
    }
};
struct NamedObject : Object{ // pretty much Object but for some reason BNMDev didn't add .name for it
    static Class GetClass() {
        static Class mclass = Class("UnityEngine", "Object");
        return mclass;
    }
    static MonoType* GetType() {
        static MonoType* type = GetClass().GetMonoType();
        return type;
    }

    std::string GetName() {
        static Method<String*> get_name = GetClass().GetMethod("get_name");
        String* name = get_name[this]();
        return name->str();
    }
    void SetName(std::string name) {
        static Method<void> set_name = GetClass().GetMethod("set_name", 1);
        set_name[this](CreateMonoString(name));
    }
};

struct Component : NamedObject{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Component").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Component");
        return mclass;
    }

    Transform* GetTransform(){
        static Method<Transform*> get_transform = GetClass().GetMethod("get_transform");
        return get_transform[this]();
    }
    GameObject* GetGameObject(){
        static Method<GameObject*> get_gameObject = GetClass().GetMethod("get_gameObject");
        return get_gameObject[this]();
    }
    std::string GetTag(){
        static Method<String*> get_tag = GetClass().GetMethod("get_tag");
        auto tag = get_tag[this]();
        return tag->str();
    }
    void SetTag(std::string tag){
        static Method<void> set_tag = GetClass().GetMethod("set_tag");
        set_tag[this](CreateMonoString(tag));
    }
    Transform* Find(std::string n) {
        static Method<Transform*> Find = GetClass().GetMethod("Find", { "n" });
        Transform* found = Find[this](CreateMonoString(n));
        return found;
    }
    Transform* FindChild(int index) {
        static const EngineCall<Transform*(int)> FindChild("Transform", "FindChild");
        Transform* found = FindChild(this, index);
        return found;
    }
    std::string GetName(){
        static Method<String*> get_name = GetClass().GetMethod("get_name");
        auto tag = get_name[this]();
        return tag->str();
    }
    void SetName(std::string tag){
        static Method<void> set_name = GetClass().GetMethod("set_name");
        set_name[this](CreateMonoString(tag));
    }

    Component* GetComponent(MonoType* type) {
        static Method<Component*> GetComponent = GetClass().GetMethod("GetComponent", 1);
        GetComponent.SetInstance(this);
        return GetComponent(type);
    }
    Component* GetComponentInChildren(MonoType* type, bool includeInactive) {
        static Method<Component*> GetComponentInChildren = GetClass().GetMethod("GetComponentInChildren", 2);
        GetComponentInChildren.SetInstance(this);
        return GetComponentInChildren(type, includeInactive);
    }
    Component* GetComponentInParent(MonoType* type, bool includeInactive) {
        static Method<Component*> GetComponentInParent = GetClass().GetMethod("GetComponentInParent", 2);
        GetComponentInParent.SetInstance(this);
        return GetComponentInParent(type, includeInactive);
    }
};
struct GameObject : NamedObject{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "GameObject").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "GameObject");
        return mclass;
    }
    static void Destroy(Object* obj){
        static Method<void> Destroy = Class("UnityEngine", "Object").GetMethod("Destroy", 1);
        Destroy(obj);
    }
    static void Destroy(Object* obj, float t) {
        static Method<void> Destroy = Class("UnityEngine", "Object").GetMethod("Destroy", 2);
        Destroy(obj, t);
    }
    static GameObject *CreatePrimitive(PrimitiveType primitiveType){
        static Method<GameObject*> CreatePrimitive = GetClass().GetMethod("CreatePrimitive");
        return CreatePrimitive(primitiveType);
    }

    static Object *Instantiate(Object* original, Vector3 position, Quaternion rotation) {
        static Method<Object*> Instantiate = GetClass().GetMethod("Instantiate", { "original", "position", "rotation" });
        return Instantiate(original, position, rotation);
    }
    static Object* Instantiate(Object* original) {
        static Method<Object*> Instantiate = GetClass().GetMethod("Instantiate", { "original" });
        return Instantiate(original);
    }
    static Object* Instantiate(Object* original, Transform* parent, bool instantiateInWorldSpace) {
        static Method<Object*> Instantiate = GetClass().GetMethod("Instantiate", { "original", "parent", "instantiateInWorldSpace" });
        return Instantiate(original, parent, instantiateInWorldSpace);
    }

    static void DontDestroyOnLoad(Object* object){
        static Method<void> DontDestroyOnLoad = GetClass().GetMethod("DontDestroyOnLoad");
        DontDestroyOnLoad(object);
    }

    Array<Component*>* GetComponentsInChildren(MonoType* type){
        static Method<Array<Component*>*> GetComponentsInChildren = GetClass().GetMethod("GetComponentsInChildren");
        return GetComponentsInChildren[this](type);
    }

    Array<Component*>* GetComponentsInParent(MonoType* type){
        static Method<Array<Component*>*> GetComponentsInParent = GetClass().GetMethod("GetComponentsInParent");
        return GetComponentsInParent[this](type);
    }
    Array<Component*>* GetComponents(MonoType* type){
        static Method<Array<Component*>*> GetComponents = GetClass().GetMethod("GetComponents");
        return GetComponents[this](type);
    }
    Component* GetComponentInParent(MonoType* type, bool includeInactive){
        static const EngineCall<Component*(MonoType*, bool)> GetComponentInParent("GameObject", "GetComponentInParent"); // consistently extern :(
        return GetComponentInParent(this, type, includeInactive);
    }
    static Array<Object*>* FindObjectsOfType(MonoType * type, bool a){
        static Method<Array<Object*>*> FindObjectsOfType = GetClass().GetMethod("FindObjectsOfType", {"type", "includeInactive"});
        return FindObjectsOfType(type, a);
    }
    static Object* FindObjectOfType(MonoType* type){
        static Method<Object*> FindObjectOfType = GetClass().GetMethod("FindObjectOfType", {"type", "includeInactive"});
        return FindObjectOfType(type, false);
    }
    Component* GetComponent(MonoType* type){
        static Method<Component*> GetComponent = GetClass().GetMethod("GetComponent", {"type"});
        return GetComponent[this](type);
    }
    Component* AddComponent(MonoType* type){
        static Method<Component*> AddComponent = GetClass().GetMethod("AddComponent", 1);
        return AddComponent[this](type);
    }
    Transform* GetTransform(){
        static Method<Transform*> get_transform = GetClass().GetMethod("get_transform");
        return get_transform[this]();
    }
    std::string GetTag(){
        static const EngineCall<String*()> get_tag("GameObject", "get_tag");
        auto tag = get_tag(this);
        return tag->str();
    }
    void SetTag(std::string str){
        static const EngineCall<void(String*)> set_tag("GameObject", "set_tag");
        set_tag(this, CreateMonoString(str));
    }
    static GameObject* Find(std::string str){
        static Method<GameObject*> Find = GetClass().GetMethod("Find");
        return Find(CreateMonoString(str));
    }
    void SetActive(bool active){
        static Method<bool> SetActive = GetClass().GetMethod("SetActive", 1);
        SetActive[this](active);
    }
    bool GetActiveSelf(){
        static const EngineCall<bool()> get_activeSelf("GameObject", "get_activeSelf");
        return get_activeSelf(this);
    }
    void SetLayer(int layer) {
        static const EngineCall<void(int)> set_layer("GameObject", "set_layer");
        set_layer(this, layer);
    }
    int GetLayer() {
        static Method<int> get_layer = GetClass().GetMethod("get_layer");
        return get_layer[this]();
    }

    std::string GetName(){
        static Method<String*> get_name = GetClass().GetMethod("get_name");
        auto tag = get_name[this]();
        return tag->str();
    }
    void SetName(std::string name){
        static Method<void> set_name = GetClass().GetMethod("set_name");
        set_name[this](CreateMonoString(name));
    }
};
struct Transform : Component{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Transform").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Transform");
        return mclass;
    }

    Vector3 GetPosition(){
        static Method<Vector3> get_position = GetClass().GetMethod("get_position");
        return get_position[this]();
    }
    void SetPosition(Vector3 position){
        static Method<void> set_position = GetClass().GetMethod("set_position");
        set_position[this](position);
    }
    Vector3 GetLocalPosition(){
        static Method<Vector3> get_position = GetClass().GetMethod("get_localPosition");
        return get_position[this]();
    }
    void SetLocalPosition(Vector3 position){
        static Method<void> set_position = GetClass().GetMethod("set_localPosition");
        set_position[this](position);
    }
    void LookAt(Transform* target){
        static Method<void> LookAt = GetClass().GetMethod("LookAt", {"target"});
        LookAt[this](target);
    }
    void LookAt(Vector3 worldPosition){
        static Method<void> LookAt = GetClass().GetMethod("LookAt", {"worldPosition"});
        LookAt[this](worldPosition);
    }
    void* GetParent(){
        static Method<void*> get_parent = GetClass().GetMethod("get_parent");
        return get_parent[this]();
    }
    void SetParent(Transform* parent){
        static Method<void> set_parent = GetClass().GetMethod("set_parent");
        set_parent[this](parent);
    }
    void SetParent(Transform* parent, bool worldPositionStays){
        static Method<void*> set_parent = GetClass().GetMethod("SetParent", 2);
        set_parent[this](parent, worldPositionStays);
    }
    Vector3 GetForward(){
        static Method<Vector3> get_forward = GetClass().GetMethod("get_forward");
        return get_forward[this]();
    }
    void SetForward(Vector3 forward){
        static Method<void> set_forward = GetClass().GetMethod("set_forward");
        set_forward[this](forward);
    }
    Vector3 GetRight(){
        static Method<Vector3> get_right = GetClass().GetMethod("get_right");
        return get_right[this]();
    }
    Vector3 GetUp() {
        static Method<Vector3> get_up = GetClass().GetMethod("get_up");
        return get_up[this]();
    }
    Vector3 GetLocalScale(){
        static Method<Vector3> get_localScale = GetClass().GetMethod("get_localScale");
        return get_localScale[this]();
    }
    void SetLocalScale(Vector3 scale){
        static Method<void> set_localScale = GetClass().GetMethod("set_localScale");
        set_localScale[this](scale);
    }
    Quaternion GetRotation(){
        static Method<Quaternion> get_rotation = GetClass().GetMethod("get_rotation");
        return get_rotation[this]();
    }
    void SetRotation(Quaternion rotation){
        static Method<void> set_rotation = GetClass().GetMethod("set_rotation");
        set_rotation[this](rotation);
    }
    Quaternion GetLocalRotation(){
        static Method<Quaternion> get_rotation = GetClass().GetMethod("get_localRotation");
        return get_rotation[this]();
    }
    void SetLocalRotation(Quaternion rotation){
        static Method<void> set_rotation = GetClass().GetMethod("set_localRotation");
        set_rotation[this](rotation);
    }
    Vector3 GetLocalEulerAngles() {
        static Method<Vector3> get_localEulerAngles = GetClass().GetMethod("get_localEulerAngles");
        return get_localEulerAngles[this]();
    }
    void SetLocalEulerAngles(Vector3 val) {
        static Method<void> set_localEulerAngles = GetClass().GetMethod("set_localEulerAngles");
        set_localEulerAngles[this](val);
    }
    Vector3 GetEulerAngles() {
        static Method<Vector3> get_eulerAngles = GetClass().GetMethod("get_eulerAngles");
        return get_eulerAngles[this]();
    }
    void SetEulerAngles(Vector3 val) {
        static Method<void> set_eulerAngles = GetClass().GetMethod("set_eulerAngles");
        set_eulerAngles[this](val);
    }
};
struct Behaviour : Component{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Behaviour").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Behaviour");
        return mclass;
    }
    void SetEnabled(bool enabled){
        static const EngineCall<void(bool)> set_enabled("Behaviour", "set_enabled");
        set_enabled(this, enabled);
    }
    bool GetEnabled(){
        static const EngineCall<bool()> get_enabled("Behaviour", "get_enabled");
        return get_enabled(this);
    }
};
struct Camera : Behaviour{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Camera").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Camera");
        return mclass;
    }

    static Camera* GetMain(){
        static Method<Camera*> get_main = GetClass().GetMethod("get_main");
        return get_main();
    }

    float GetFarClipPlane() {
        static Method<float> get_farClipPlane = GetClass().GetMethod("get_farClipPlane");
        return get_farClipPlane[this]();
    }

    void SetFarClipPlane(float value) {
        static Method<void> set_farClipPlane = GetClass().GetMethod("set_farClipPlane");
        set_farClipPlane[this](value);
    }
};
struct Canvas : Behaviour{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Canvas").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Canvas");
        return mclass;
    }
    void SetRenderMode(RenderMode mode){
        static Method<void> set_renderMode = GetClass().GetMethod("set_renderMode");
        set_renderMode[this](mode);
    }
    RenderMode GetRenderMode(){
        static const EngineCall<RenderMode()> get_renderMode("Canvas", "get_renderMode");
        return get_renderMode(this);
    }
    void SetWorldCamera(Camera* camera){
        static const EngineCall<void(Camera*)> set_worldCamera("Canvas", "set_worldCamera");
        set_worldCamera(this, camera);
    }
    Camera GetWorldCamera(){
        static const EngineCall<Camera()> get_worldCamera("Canvas", "get_worldCamera");
        return get_worldCamera(this);
    }
};
struct UIBehavior : Behaviour{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine.EventSystems", "UIBehavior").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine.EventSystems", "UIBehavior");
        return mclass;
    }
};
struct CanvasScaler : UIBehavior{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine.UI", "CanvasScaler").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine.UI", "CanvasScaler");
        return mclass;
    }
    float GetDynamicPixelsPerUnit() {
        static Method<float> get_dynamicPixelsPerUnit = GetClass().GetMethod("get_dynamicPixelsPerUnit");
        return get_dynamicPixelsPerUnit[this]();
    }
    void SetDynamicPixelsPerUnit(float canvasScaleFloat){
        static Method<void> set_dynamicPixelsPerUnit = GetClass().GetMethod("set_dynamicPixelsPerUnit");
        set_dynamicPixelsPerUnit[this](canvasScaleFloat);
    }
    float GetReferencePixelsPerUnit() {
        static Method<float> get_referencePixelsPerUnit = GetClass().GetMethod("get_referencePixelsPerUnit");
        return get_referencePixelsPerUnit[this]();
    }
    void SetReferencePixelsPerUnit(float canvasScaleFloat){
        static Method<void> set_referencePixelsPerUnit = GetClass().GetMethod("set_referencePixelsPerUnit");
        set_referencePixelsPerUnit[this](canvasScaleFloat);
    }
};
struct BaseRaycaster : UIBehavior{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine.EventSystems", "BaseRaycaster").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine.EventSystems", "BaseRaycaster");
        return mclass;
    }
};
struct GraphicRaycaster : BaseRaycaster{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine.UI", "GraphicRaycaster").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine.UI", "GraphicRaycaster");
        return mclass;
    }
};
struct Shader : NamedObject{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Shader").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Shader");
        return mclass;
    }
    static Shader* Find(std::string shaderName){
        static Method<Shader*> Find = GetClass().GetMethod("Find");
        return Find(CreateMonoString(shaderName));
    }
    std::string GetName(){
        static Method<String*> get_name = GetClass().GetMethod("get_name");
        auto tag = get_name[this]();
        return tag->str();
    }
    void SetName(std::string name){
        static Method<void> set_name = GetClass().GetMethod("set_name");
        set_name[this](CreateMonoString(name));
    }

};
struct Material : NamedObject{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Material").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Material");
        return mclass;
    }
    Shader* GetShader(){
        static const EngineCall<Shader*()> getShader("Material", "get_shader");
        return getShader(this);
    }
    void SetShader(Shader* shader){
        static Method<void> setShader = GetClass().GetMethod("set_shader");
        setShader[this](shader);
    }
    Color GetColor(){
        static Method<Color> get_color = GetClass().GetMethod("get_color");
        return get_color[this]();
    }
    void SetColor(Color color){
        static Method<void> set_color = GetClass().GetMethod("set_color");
        set_color[this](color);
    }
};
struct Renderer : Component{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Renderer").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Renderer");
        return mclass;
    }

    void SetEnabled(bool value) {
        static Method<void> set_enabled = GetClass().GetMethod("set_enabled");
        set_enabled[this](value);
    }
    bool GetEnabled() {
        static Method<bool> get_enabled = GetClass().GetMethod("get_enabled");
        return get_enabled[this]();
    }

    Material* GetMaterial(){
        static Method<Material*> getMaterial = GetClass().GetMethod("GetMaterial", 0);
        return getMaterial[this]();
    }
    void SetMaterial(Material* material){
        static Method<void> setMaterial = GetClass().GetMethod("SetMaterial", 1);
        setMaterial[this](material);
    }
    Array<Material*>* GetMaterialArray() {
        static Method<Array<Material*>*> GetMaterialArray = GetClass().GetMethod("GetMaterialArray");
        return GetMaterialArray[this]();
    }

};
struct SkinnedMeshRenderer : Renderer {
    static Class GetClass() {
        static Class mclass = Class("UnityEngine", "SkinnedMeshRenderer");
        return mclass;
    }
    static MonoType* GetMonoType() {
        return GetClass().GetMonoType();
    }

    Array<Transform*>* GetBones() {
        static const EngineCall<Array<Transform*>*()> get_bones("SkinnedMeshRenderer", "get_bones");
        return get_bones(this);
    }
    void SetBones(Array<Transform*>* bones) {
        static const EngineCall<void(Array<Transform*>*)> set_bones("SkinnedMeshRenderer", "set_bones");
        return set_bones(this, bones);
    }
    Transform* GetRootBone() {
        static const EngineCall<Transform*()> get_rootBone("SkinnedMeshRenderer", "get_rootBone");
        return get_rootBone(this);
    }
    bool GetUpdateWhenOffscreen() {
        static const EngineCall<bool()> get_updateWhenOffscreen("SkinnedMeshRenderer", "get_updateWhenOffscreen");
        return get_updateWhenOffscreen(this);
    }
    void SetUpdateWhenOffscreen(bool value) {
        static const EngineCall<void(bool)> set_updateWhenOffscreen("SkinnedMeshRenderer", "set_updateWhenOffscreen");
        set_updateWhenOffscreen(this, value);
    }
};
struct RectTransform : Transform{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "RectTransform").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "RectTransform");
        return mclass;
    }

    void SetSizeDelta(Vector2 sizeDelta){
        static Method<void> set_sizeDelta = GetClass().GetMethod("set_sizeDelta");
        set_sizeDelta[this](sizeDelta);
    }
    Vector2 GetSizeDelta(){
        static Method<Vector2> get_sizeDelta = GetClass().GetMethod("get_sizeDelta");
        return get_sizeDelta[this]();
    }
};
struct Graphic : UIBehavior{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine.UI", "Graphic").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine.UI", "Graphic");
        return mclass;
    }
    Color GetColor(){
        static Method<Color> get_color = GetClass().GetMethod("get_color");
        return get_color[this]();
    }
    void SetColor(Color color){
        static Method<void> set_color = GetClass().GetMethod("set_color");
        set_color[this](color);
    }
    Canvas* GetCanvas(){
        static Method<Canvas*> get_canvas = GetClass().GetMethod("get_canvas");
        return get_canvas[this]();
    }
    Material* GetMaterial(){
        static Method<Material*> get_material = GetClass().GetMethod("get_material");
        return get_material[this]();
    }
    void SetMaterial(Material* material){
        static Method<void> set_material = GetClass().GetMethod("set_material");
        set_material[this](material);
    }
    RectTransform* GetRectTransform() {
        static Method<RectTransform*> get_rectTransform = GetClass().GetMethod("get_rectTransform");
        return get_rectTransform[this]();
    }
};
struct MaskableGraphic : Graphic{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine.UI", "MaskableGraphic").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine.UI", "MaskableGraphic");
        return mclass;
    }
};
struct Font : NamedObject{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Font").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Font");
        return mclass;
    }
};
struct Text : MaskableGraphic{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine.UI", "Text").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine.UI", "Text");
        return mclass;
    }
    TextAnchor GetAlignment(){
        static Method<TextAnchor> get_alignment = GetClass().GetMethod("get_alignment");
        return get_alignment[this]();
    }
    void SetAlignment(TextAnchor alignment){
        static Method<TextAnchor> set_alignment = GetClass().GetMethod("set_alignment");
        set_alignment[this](alignment);
    }
    Font* GetFont(){
        static Method<Font*> get_font = GetClass().GetMethod("get_font");
        return get_font[this]();
    }
    void SetFont(Font* font){
        static Method<void> set_font = GetClass().GetMethod("set_font");
        return set_font[this](font);
    }
    int GetFontSize(){
        static Method<int> get_fontSize = GetClass().GetMethod("get_fontSize");
        return get_fontSize[this]();
    }
    void SetFontSize(int size){
        static Method<void> set_fontSize = GetClass().GetMethod("set_fontSize");
        set_fontSize[this](size);
    }
    std::string GetText(){
        static Method<String*> get_text = GetClass().GetMethod("get_text");
        auto text = get_text[this]();
        return text->str();
    }
    void SetText(std::string text){
        static Method<void> set_text = GetClass().GetMethod("set_text");
        set_text[this](CreateMonoString(text));
    }
    bool GetTextResizeForBestFit(){
        static Method<bool> get_resizeTextForBestFit = GetClass().GetMethod("get_resizeTextForBestFit");
        return get_resizeTextForBestFit[this]();
    }
    void SetTextResizeForBestFit(bool val){
        static Method<void> set_resizeTextForBestFit = GetClass().GetMethod("set_resizeTextForBestFit");
        set_resizeTextForBestFit[this](val);
    }

    int GetResizeTextMaxSize(){
        static Method<int> get_resizeTextMaxSize = GetClass().GetMethod("get_resizeTextMaxSize");
        return get_resizeTextMaxSize[this]();
    }
    void SetResizeTextMaxSize(int val){
        static Method<void> set_resizeTextMaxSize = GetClass().GetMethod("set_resizeTextMaxSize");
        set_resizeTextMaxSize[this](val);
    }
    int GetResizeTextMinSize(){
        static Method<int> get_resizeTextMinSize = GetClass().GetMethod("get_resizeTextMinSize");
        return get_resizeTextMinSize[this]();
    }
    void SetResizeTextMinSize(int val){
        static Method<void> set_resizeTextMinSize = GetClass().GetMethod("set_resizeTextMinSize");
        set_resizeTextMinSize[this](val);
    }
    bool GetSupportRichText() {
        static Method<bool> get_supportRichText = GetClass().GetMethod("get_supportRichText");
        return get_supportRichText[this]();
    }
    void SetSupportRichText(bool val) {
        static Method<void> set_supportRichText = GetClass().GetMethod("set_supportRichText");
        set_supportRichText[this](val);
    }

    FontStyle GetFontStyle() {
        static Method<FontStyle> get_fontStyle = GetClass().GetMethod("get_fontStyle");
        return get_fontStyle[this]();
    }
    void SetFontStyle(FontStyle val) {
        static Method<void> set_fontStyle = GetClass().GetMethod("set_fontStyle");
        set_fontStyle[this](val);
    }
};
struct LineRenderer : Renderer {
    static MonoType* GetType() {
        static MonoType* type = Class("UnityEngine", "LineRenderer").GetMonoType();
        return type;
    }

    static Class GetClass() {
        static Class mclass = Class("UnityEngine", "LineRenderer");
        return mclass;
    }

    void SetUseWorldScape(bool val) {
        static Method<void> set_useWorldSpace = GetClass().GetMethod("set_useWorldSpace");
        set_useWorldSpace[this](val);
    }

    bool GetUseWorldScape() {
        static Method<bool> get_useWorldSpace = GetClass().GetMethod("get_useWorldSpace");
        return get_useWorldSpace(this);
    }

    void SetStartWidth(float val) {
        static Method<void> set_startWidth = GetClass().GetMethod("set_startWidth");
        set_startWidth[this](val);
    }

    float GetStartWidth() {
        static Method<float> get_startWidth = GetClass().GetMethod("get_startWidth");
        return get_startWidth[this]();
    }

    void SetEndWidth(float val) {
        static Method<void> set_endWidth = GetClass().GetMethod("set_endWidth");
        set_endWidth[this](val);
    }

    void SetStartColor(Color val) {
        static Method<void> set_startColor = GetClass().GetMethod("set_startColor");
        set_startColor[this](val);
    }

    Color GetStartColor() {
        static Method<Color> get_startColor = GetClass().GetMethod("get_startColor");
        return get_startColor[this]();
    }

    void SetEndColor(Color val) {
        static Method<void> set_endColor = GetClass().GetMethod("set_endColor");
        set_endColor[this](val);
    }

    Color GetEndColor() {
        static Method<Color> get_endColor = GetClass().GetMethod("get_endColor");
        return get_endColor[this]();
    }

    void SetPosition(int index, Vector3 position) {
        static Method<void> SetPosition = GetClass().GetMethod("SetPosition");
        SetPosition[this](index, position);
    }

    void SetColorGradient(Gradient* gradient) {
        static Method<void> SetColorGradient = GetClass().GetMethod("SetColorGradient");
        SetColorGradient[this](gradient);
    }

    void SetPositionCount(int positionCount) {
        static Method<void> set_positionCount = GetClass().GetMethod("set_positionCount");
        set_positionCount[this](positionCount);
    }
};


struct Rigidbody : Component{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Rigidbody").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Rigidbody");
        return mclass;
    }
    void SetUseGravity(bool useGravity){
        static const EngineCall<void(bool)> set_useGravity("Rigidbody", "set_useGravity");
        set_useGravity(this, useGravity);
    }
    bool GetUseGravity(){
        static const EngineCall<bool()> get_useGravity("Rigidbody", "get_useGravity");
        return get_useGravity(this);
    }
    void SetVelocity(Vector3 velocity){
        static Method<void> set_velocity = GetClass().GetMethod("set_linearVelocity");
        set_velocity[this](velocity);
    }
    Vector3 GetVelocity(){
        static Method<Vector3> get_velocity = GetClass().GetMethod("get_linearVelocity");
        return get_velocity[this]();
    }
    void AddForce(Vector3 force, ForceMode mode){
        static Method<void> AddForce = GetClass().GetMethod("AddForce", {"force", "mode"});
        AddForce[this](force, mode);
    }
    void SetIsKinematic(bool kinematic) {
        static const EngineCall<void(bool)> set_isKinematic("Rigidbody", "set_isKinematic");
        set_isKinematic(this, kinematic);
    }
    bool GetIsKinematic() {
        static const EngineCall<bool()> get_isKinematic("Rigidbody", "get_isKinematic");
        return get_isKinematic(this);
    }
};
struct Time{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Time").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Time");
        return mclass;
    }
    static float GetDeltaTime(){
        static const EngineStatic<float()> get_deltaTime("Time", "get_deltaTime");
        return get_deltaTime();
    }
    static float GetTimeScale(){
        static const EngineStatic<float()> get_timeScale("Time", "get_timeScale");
        return get_timeScale();
    }
    static const EngineStatic<void(float)>& TimeScaleSetter() {
        static const EngineStatic<void(float)> set_timeScale("Time", "set_timeScale");
        return set_timeScale;
    }
    static void SetTimeScale(float scale){
        TimeScaleSetter()(scale);
    }
    static int GetFrameCount(){
        static const EngineStatic<int()> get_frameCount("Time", "get_frameCount");
        return get_frameCount();
    }
    static float GetTime() {
        static const EngineStatic<float()> get_time("Time", "get_time");
        return get_time();
    }
    static float GetUnscaledDeltaTime() {
        static const EngineStatic<float()> get_time("Time", "get_unscaledDeltaTime");
        return get_time();
    }

    static float GetFixedDeltaTime() {
        static const EngineStatic<float()> get_fixedDeltaTime("Time", "get_fixedDeltaTime");
        return get_fixedDeltaTime();
    }

    static void SetFixedDeltaTime(float value) {
        static const EngineStatic<void(float)> set_fixedDeltaTime("Time", "set_fixedDeltaTime");
        set_fixedDeltaTime(value);
    }
};
struct Collider : Component{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Collider").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Collider");
        return mclass;
    }

    bool GetIsTrigger(){
        static const EngineCall<bool()> get_isTrigger("Collider", "get_isTrigger");
        return get_isTrigger(this);
    }
    void SetIsTrigger(bool val){
        static const EngineCall<void(bool)> set_isTrigger("Collider", "set_isTrigger");
        set_isTrigger(this, val);
    }
    Rigidbody* GetAttachedRigidbody(){
        static const EngineCall<Rigidbody*()> get_attachedRigidbody("Collider", "get_attachedRigidbody");
        return get_attachedRigidbody(this);
    }
    void SetEnabled(bool val){
        static Method<void> set_enabled = GetClass().GetMethod("set_enabled");
        set_enabled[this](val);
    }
    bool GetEnabled(){
        static Method<bool> get_enabled = GetClass().GetMethod("get_enabled");
        return get_enabled[this]();
    }
};
struct SphereCollider : Collider{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "SphereCollider").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "SphereCollider");
        return mclass;
    }
    Vector3 GetCenter(){
        static Method<Vector3> get_center = GetClass().GetMethod("get_center");
        return get_center[this]();
    }
    float GetRadius(){
        static const EngineCall<float()> get_radius("SphereCollider", "get_radius");
        return get_radius(this);
    }
    void SetRadius(float val){
        static const EngineCall<void(float)> set_radius("SphereCollider", "set_radius");
        set_radius(this, val);
    }
};
struct BoxCollider : Collider{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "BoxCollider").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "BoxCollider");
        return mclass;
    }
    Vector3 GetCenter(){
        static Method<Vector3> get_center = GetClass().GetMethod("get_center");
        return get_center[this]();
    }
    Vector3 GetSize(){
        static Method<Vector3> get_size = GetClass().GetMethod("get_size");
        return get_size[this]();
    }
    void SetSize(Vector3 val){
        static Method<void> set_size = GetClass().GetMethod("set_size");
        return set_size[this](val);
    }
};
struct MeshCollider : Collider{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "MeshCollider").GetMonoType();
        return type;
    }
    static Class GetClass() {
        static Class mclass = Class("UnityEngine", "MeshCollider");
        return mclass;
    }
};
struct MeshRenderer : Renderer{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "MeshRenderer").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "MeshRenderer");
        return mclass;
    }
};
struct Resources{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Resources").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Resources");
        return mclass;
    }
    static Object* Load(std::string path){
        static Method<Object*> Load = GetClass().GetMethod("Load", 1);
        return Load(path);
    }
    static Object* Load(std::string path, MonoType* systemTypeInstance){
        static Method<Object*> Load = GetClass().GetMethod("Load", 2);
        return Load(CreateMonoString(path), systemTypeInstance);
    }
    static Array<Object*>* LoadAll(std::string path, MonoType* systemTypeInstance){
        static Method<Array<Object*>*> LoadAll = GetClass().GetMethod("LoadAll", 2);
        return LoadAll(CreateMonoString(path), systemTypeInstance);
    }
    static Array<Object*>* FindObjectsOfTypeAll(MonoType* type) {
        static Method<Array<Object*>*> FindObjectsOfTypeAll = GetClass().GetMethod("FindObjectsOfTypeAll", 1);
        return FindObjectsOfTypeAll(type);
    }
    static Object* GetBuiltinResource(MonoType* type, std::string path){
        static Method<Object*> GetBuiltinResource = GetClass().GetMethod("GetBuiltinResource", 2);
        return GetBuiltinResource(type, CreateMonoString(path));
    }
};
struct AssetBundle : NamedObject{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "AssetBundle").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "AssetBundle");
        return mclass;
    }
    static AssetBundle* LoadFromFile(std::string path){
        static Method<AssetBundle*> LoadFromFile = GetClass().GetMethod("LoadFromFile", 1);
        return LoadFromFile(CreateMonoString(path));
    }

    static AssetBundle* LoadFromMemory(Array<uint8_t>* binary) {
        static Method<AssetBundle*> LoadFromMemory = GetClass().GetMethod("LoadFromMemory", 1);
        return LoadFromMemory(binary);
    }

    void Unload(bool unloadAllLoadedObjects){
        static const EngineCall<void(bool)> Unload("AssetBundle", "Unload");
        Unload(this, unloadAllLoadedObjects);
    }

    Object* LoadAsset(std::string name){
        static Method<Object*> LoadAsset = GetClass().GetMethod("LoadAsset", 1);
        return LoadAsset[this](CreateMonoString(name));
    }

    Object* LoadAsset(std::string name, MonoType* type){
        static Method<Object*> LoadAsset = GetClass().GetMethod("LoadAsset", 2);
        return LoadAsset[this](CreateMonoString(name), type);
    }

    Array<Object*>* LoadAllAssets() {
        static Method<Array<Object*>*> LoadAllAssets = GetClass().GetMethod("LoadAllAssets");
        return LoadAllAssets[this]();
    }

    Array<Object*>* LoadAllAssets(MonoType* type) {
        static Method<Array<Object*>*> LoadAllAssets = GetClass().GetMethod("LoadAllAssets", 1);
        return LoadAllAssets[this](type);
    }

    Array<String*>* GetAllAssetNames() {
        static Method<Array<String*>*> GetAllAssetNames = GetClass().GetMethod("GetAllAssetNames");
        return GetAllAssetNames[this]();
    }

    std::string GetName() {
        static Method<String*> get_name = GetClass().GetMethod("get_name");
        auto name = get_name[this]();
        return name->str();
    }

    void SetName(std::string name) {
        static Method<void> set_name = GetClass().GetMethod("set_name");
        set_name[this](CreateMonoString(name));
    }

    bool GetIsStreamedSceneAssetBundle() {
        static Method<bool> get_isStreamedSceneAssetBundle = GetClass().GetMethod("get_isStreamedSceneAssetBundle");
        return get_isStreamedSceneAssetBundle[this]();
    }

    static void UnloadAllAssetBundles(bool unloadAllObjects) {
        static Method<void> UnloadAllAssetBundles = GetClass().GetMethod("UnloadAllAssetBundles", 1);
        UnloadAllAssetBundles(unloadAllObjects);
    }
};
struct Physics{
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Physics").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Physics");
        return mclass;
    }
    static bool Raycast(Vector3 origin, Vector3 direction, RaycastHit& hitInfo){
        static Method<bool> Raycast = GetClass().GetMethod("Raycast", {"origin","direction","hitInfo"});
        return Raycast(origin, direction, &hitInfo);
    }
    static bool Raycast(Vector3 origin, Vector3 direction, RaycastHit& hitInfo, float maxDistance){
        static Method<bool> Raycast = GetClass().GetMethod("Raycast", {"origin","direction","hitInfo", "maxDistance"});
        return Raycast(origin, direction, &hitInfo, maxDistance);
    }
    static bool Raycast(Vector3 origin, Vector3 direction, RaycastHit& hitInfo, float maxDistance, int layerMask){
        static Method<bool> Raycast = GetClass().GetMethod("Raycast", {"origin","direction","hitInfo", "maxDistance", "layerMask"});
        return Raycast(origin, direction, &hitInfo, maxDistance, layerMask);
    }

    static void SetGravity(Vector3 gravity){
        static Method<void> set_gravity = GetClass().GetMethod("set_gravity");
        set_gravity(gravity);
    }
    static Vector3 GetGravity(){
        static Method<Vector3> get_gravity = GetClass().GetMethod("get_gravity");
        return get_gravity();
    }
};

struct Texture2D : NamedObject {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Texture2D").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Texture2D");
        return mclass;
    }

    static Texture2D* Create(int width, int height) {
        static Method<Texture2D*> Create = GetClass().GetMethod("Create", 2);
        return Create(width, height);
    }

    static Texture2D* Create(int width, int height, TextureFormat format) {
        static Method<Texture2D*> Create = GetClass().GetMethod("Create", 3);
        return Create(width, height, format);
    }
};

struct LightmapData : Object {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "LightmapData").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "LightmapData");
        return mclass;
    }

    Texture2D* GetLightmapColor() {
        static Method<Texture2D*> get_lightmapColor = GetClass().GetMethod("get_lightmapColor");
        return get_lightmapColor[this]();
    }

    void SetLightmapColor(Texture2D* texture) {
        static Method<void> set_lightmapColor = GetClass().GetMethod("set_lightmapColor");
        set_lightmapColor[this](texture);
    }

    Texture2D* GetLightmapDir() {
        static Method<Texture2D*> get_lightmapDir = GetClass().GetMethod("get_lightmapDir");
        return get_lightmapDir[this]();
    }

    void SetLightmapDir(Texture2D* texture) {
        static Method<void> set_lightmapDir = GetClass().GetMethod("set_lightmapDir");
        set_lightmapDir[this](texture);
    }

    Texture2D* GetShadowMask() {
        static Method<Texture2D*> get_shadowMask = GetClass().GetMethod("get_shadowMask");
        return get_shadowMask[this]();
    }

    void SetShadowMask(Texture2D* texture) {
        static Method<void> set_shadowMask = GetClass().GetMethod("set_shadowMask");
        set_shadowMask[this](texture);
    }
};

struct LightmapSettings {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "LightmapSettings").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "LightmapSettings");
        return mclass;
    }

    static Array<LightmapData*>* GetLightmaps() {
        static Method<Array<LightmapData*>*> get_lightmaps = GetClass().GetMethod("get_lightmaps");
        return get_lightmaps();
    }

    static void SetLightmaps(Array<LightmapData*>* lightmaps) {
        static Method<void> set_lightmaps = GetClass().GetMethod("set_lightmaps");
        set_lightmaps(lightmaps);
    }
};

// Structs
struct LayerMask{
    int m_Mask;

    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "LayerMask").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "LayerMask");
        return mclass;
    }

    int GetValue() {
        return m_Mask;
    };
    static String* LayerToName(int layer){
        static const EngineStatic<String*(int)> layerToName("LayerMask", "LayerToName");
        return layerToName(layer);
    };
    static int NameToLayer(BNM::Structures::Mono::String * name) {
        static const EngineStatic<int(String*)> nameToLayer("LayerMask", "NameToLayer");
        return nameToLayer(name);
    }
};

struct Skybox : Behaviour {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Skybox").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Skybox");
        return mclass;
    }

    Material* GetMaterial() {
        static Method<Material*> get_material = GetClass().GetMethod("get_material");
        return get_material[this]();
    }

    void SetMaterial(Material* material) {
        static Method<void> set_material = GetClass().GetMethod("set_material");
        set_material[this](material);
    }
};

struct Sprite : NamedObject {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Sprite").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Sprite");
        return mclass;
    }

    static Sprite* Create(Texture2D* texture) {
        static Method<Sprite*> Create = GetClass().GetMethod("Create", 1);
        return Create(texture);
    }

    static Sprite* Create(Texture2D* texture, Rect rect, Vector2 pivot) {
        static Method<Sprite*> Create = GetClass().GetMethod("Create", 3);
        return Create(texture, rect, pivot);
    }

    static Sprite* Create(Texture2D* texture, Rect rect, Vector2 pivot, float pixelsPerUnit) {
        static Method<Sprite*> Create = GetClass().GetMethod("Create", 4);
        return Create(texture, rect, pivot, pixelsPerUnit);
    }

    static Sprite* Create(Texture2D* texture, Rect rect, Vector2 pivot, float pixelsPerUnit, uint extrude) {
        static Method<Sprite*> Create = GetClass().GetMethod("Create", 5);
        return Create(texture, rect, pivot, pixelsPerUnit, extrude);
    }

    static Sprite* Create(Texture2D* texture, Rect rect, Vector2 pivot, float pixelsPerUnit, uint extrude, SpriteMeshType meshType) {
        static Method<Sprite*> Create = GetClass().GetMethod("Create", 6);
        return Create(texture, rect, pivot, pixelsPerUnit, extrude, meshType);
    }

    static Sprite* Create(Texture2D* texture, Rect rect, Vector2 pivot, float pixelsPerUnit, uint extrude, SpriteMeshType meshType, Vector4 border) {
        static Method<Sprite*> Create = GetClass().GetMethod("Create", 7);
        return Create(texture, rect, pivot, pixelsPerUnit, extrude, meshType, border);
    }

    Texture2D* GetTexture() {
        static Method<Texture2D*> get_texture = GetClass().GetMethod("get_texture");
        return get_texture[this]();
    }

    Rect GetRect() {
        static Method<Rect> get_rect = GetClass().GetMethod("get_rect");
        return get_rect[this]();
    }

    Vector2 GetPivot() {
        static Method<Vector2> get_pivot = GetClass().GetMethod("get_pivot");
        return get_pivot[this]();
    }

    float GetPixelsPerUnit() {
        static Method<float> get_pixelsPerUnit = GetClass().GetMethod("get_pixelsPerUnit");
        return get_pixelsPerUnit[this]();
    }

    Vector4 GetBorder() {
        static Method<Vector4> get_border = GetClass().GetMethod("get_border");
        return get_border[this]();
    }

    Vector2 GetBounds() {
        static Method<Vector2> get_bounds = GetClass().GetMethod("get_bounds");
        return get_bounds[this]();
    }

    std::string GetName() {
        static Method<String*> get_name = GetClass().GetMethod("get_name");
        auto name = get_name[this]();
        return name->str();
    }

    void SetName(std::string name) {
        static Method<void> set_name = GetClass().GetMethod("set_name");
        set_name[this](CreateMonoString(name));
    }
};

struct Animator : Behaviour {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Animator").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Animator");
        return mclass;
    }

    void SetEnabled(bool enabled){
        static const EngineCall<void(bool)> set_enabled("Behaviour", "set_enabled");
        set_enabled(this, enabled);
    }
    bool GetEnabled(){
        static const EngineCall<bool()> get_enabled("Behaviour", "get_enabled");
        return get_enabled(this);
    }
    void Play(std::string stateName) {
        static Method<void> Play = GetClass().GetMethod("Play", 1);
        Play[this](CreateMonoString(stateName));
    }

    void Stop() {
        static Method<void> Stop = GetClass().GetMethod("Stop");
        Stop[this]();
    }
};

struct Matrix4x4 {
    float m00, m01, m02, m03;
    float m10, m11, m12, m13;
    float m20, m21, m22, m23;
    float m30, m31, m32, m33;

    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Matrix4x4").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Matrix4x4");
        return mclass;
    }

    static Matrix4x4 identity() {
        static const EngineStatic<Matrix4x4()> identity("Matrix4x4", "get_identity");
        return identity();
    }

    static Matrix4x4 zero() {
        static const EngineStatic<Matrix4x4()> zero("Matrix4x4", "get_zero");
        return zero();
    }
};

struct LODGroup : Component {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "LODGroup").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "LODGroup");
        return mclass;
    }
};

struct MonoBehaviour : Behaviour {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "MonoBehaviour").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "MonoBehaviour");
        return mclass;
    }

    void* StartCoroutine(String* methodName) {
        static Method<void*> StartCoroutine = GetClass().GetMethod("StartCoroutine", 1);
        return StartCoroutine[this](methodName);
    }

    void* StartCoroutine(String* methodName, Object* value) {
        static Method<void*> StartCoroutine = GetClass().GetMethod("StartCoroutine", 2);
        return StartCoroutine[this](methodName, value);
    }

    void StopCoroutine(String* methodName) {
        static Method<void> StopCoroutine = GetClass().GetMethod("StopCoroutine", 1);
        StopCoroutine[this](methodName);
    }

    void StopCoroutine(void* routine) {
        static Method<void> StopCoroutine = GetClass().GetMethod("StopCoroutine", 1);
        StopCoroutine[this](routine);
    }

    void StopCoroutine(MonoType* routineType) {
        static Method<void> StopCoroutine = GetClass().GetMethod("StopCoroutine", 1);
        StopCoroutine[this](routineType);
    }

    void StopAllCoroutines() {
        static Method<void> StopAllCoroutines = GetClass().GetMethod("StopAllCoroutines");
        StopAllCoroutines[this]();
    }

    void Invoke(String* methodName, float time) {
        static Method<void> Invoke = GetClass().GetMethod("Invoke", 2);
        Invoke[this](methodName, time);
    }

    void CancelInvoke() {
        static Method<void> CancelInvoke = GetClass().GetMethod("CancelInvoke");
        CancelInvoke[this]();
    }

    void CancelInvoke(String* methodName) {
        static Method<void> CancelInvoke = GetClass().GetMethod("CancelInvoke", 1);
        CancelInvoke[this](methodName);
    }

    bool IsInvoking(String* methodName) {
        static Method<bool> IsInvoking = GetClass().GetMethod("IsInvoking", 1);
        return IsInvoking[this](methodName);
    }

    bool IsInvoking() {
        static Method<bool> IsInvoking = GetClass().GetMethod("IsInvoking");
        return IsInvoking[this]();
    }
};

struct QualitySettings {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "QualitySettings").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "QualitySettings");
        return mclass;
    }

    static bool GetRealtimeReflectionProbes() {
        static Method<bool> get_realtimeReflectionProbes = GetClass().GetMethod("get_realtimeReflectionProbes");
        return get_realtimeReflectionProbes();
    }

    static void SetRealtimeReflectionProbes(bool value) {
        static Method<void> set_realtimeReflectionProbes = GetClass().GetMethod("set_realtimeReflectionProbes");
        set_realtimeReflectionProbes(value);
    }

    static int GetAnisotropicFiltering() {
        static Method<int> get_anisotropicFiltering = GetClass().GetMethod("get_anisotropicFiltering");
        return get_anisotropicFiltering();
    }

    static void SetAnisotropicFiltering(int value) {
        static Method<void> set_anisotropicFiltering = GetClass().GetMethod("set_anisotropicFiltering");
        set_anisotropicFiltering(value);
    }

    static int GetVSyncCount() {
        static Method<int> get_vSyncCount = GetClass().GetMethod("get_vSyncCount");
        return get_vSyncCount();
    }

    static void SetVSyncCount(int value) {
        static Method<void> set_vSyncCount = GetClass().GetMethod("set_vSyncCount");
        set_vSyncCount(value);
    }

    static int GetMasterTextureLimit() {
        static Method<int> get_masterTextureLimit = GetClass().GetMethod("get_masterTextureLimit");
        return get_masterTextureLimit();
    }

    static void SetMasterTextureLimit(int value) {
        static Method<void> set_masterTextureLimit = GetClass().GetMethod("set_masterTextureLimit");
        set_masterTextureLimit(value);
    }

    static float GetShadowDistance() {
        static Method<float> get_shadowDistance = GetClass().GetMethod("get_shadowDistance");
        return get_shadowDistance();
    }

    static void SetShadowDistance(float value) {
        static Method<void> set_shadowDistance = GetClass().GetMethod("set_shadowDistance");
        set_shadowDistance(value);
    }

    static float GetLodBias() {
        static Method<float> get_lodBias = GetClass().GetMethod("get_lodBias");
        return get_lodBias();
    }

    static void SetLodBias(float value) {
        static Method<void> set_lodBias = GetClass().GetMethod("set_lodBias");
        set_lodBias(value);
    }

    static int GetAntiAliasing() {
        static Method<int> get_antiAliasing = GetClass().GetMethod("get_antiAliasing");
        return get_antiAliasing();
    }

    static void SetAntiAliasing(int value) {
        static Method<void> set_antiAliasing = GetClass().GetMethod("set_antiAliasing");
        set_antiAliasing(value);
    }
};

struct AudioSource : Behaviour {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "AudioSource").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "AudioSource");
        return mclass;
    }

    void Play() {
        static Method<void> Play = GetClass().GetMethod("Play");
        Play[this]();
    }

    void Play(float delay) {
        static Method<void> Play = GetClass().GetMethod("Play", 1);
        Play[this](delay);
    }

    void Stop() {
        static Method<void> Stop = GetClass().GetMethod("Stop");
        Stop[this]();
    }

    void Pause() {
        static Method<void> Pause = GetClass().GetMethod("Pause");
        Pause[this]();
    }

    void UnPause() {
        static Method<void> UnPause = GetClass().GetMethod("UnPause");
        UnPause[this]();
    }

    float GetVolume() {
        static Method<float> get_volume = GetClass().GetMethod("get_volume");
        return get_volume[this]();
    }

    void SetVolume(float volume) {
        static Method<void> set_volume = GetClass().GetMethod("set_volume");
        set_volume[this](volume);
    }

    AudioClip* GetClip() {
        static Method<AudioClip*> get_clip = GetClass().GetMethod("get_clip");
        return get_clip[this]();
    }

    void SetClip(AudioClip* clip) {
        static Method<void> set_clip = GetClass().GetMethod("set_clip");
        set_clip[this](clip);
    }

    bool GetIsPlaying() {
        static Method<bool> get_isPlaying = GetClass().GetMethod("get_isPlaying");
        return get_isPlaying[this]();
    }

    bool GetLoop() {
        static Method<bool> get_loop = GetClass().GetMethod("get_loop");
        return get_loop[this]();
    }

    void SetLoop(bool loop) {
        static Method<void> set_loop = GetClass().GetMethod("set_loop");
        set_loop[this](loop);
    }
};

struct AudioClip : NamedObject {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "AudioClip").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "AudioClip");
        return mclass;
    }

    std::string GetName() {
        static Method<String*> get_name = GetClass().GetMethod("get_name");
        auto name = get_name[this]();
        return name->str();
    }

    void SetName(std::string name) {
        static Method<void> set_name = GetClass().GetMethod("set_name");
        set_name[this](CreateMonoString(name));
    }

    void SetData(Array<float>* data, int offsetSamples) {
        static Method<void> SetData = GetClass().GetMethod("SetData", 2);
        SetData[this](data, offsetSamples);
    }

    void SetData(Array<float>* data, int offsetSamples, int channel) {
        static Method<void> SetData = GetClass().GetMethod("SetData", 3);
        SetData[this](data, offsetSamples, channel);
    }

    bool GetData(Array<float>* data, int offsetSamples) {
        static Method<bool> GetData = GetClass().GetMethod("GetData", 2);
        return GetData[this](data, offsetSamples);
    }

    bool GetData(Array<float>* data, int offsetSamples, int channel) {
        static Method<bool> GetData = GetClass().GetMethod("GetData", 3);
        return GetData[this](data, offsetSamples, channel);
    }

    int GetSamples() {
        static Method<int> get_samples = GetClass().GetMethod("get_samples");
        return get_samples[this]();
    }

    int GetChannels() {
        static Method<int> get_channels = GetClass().GetMethod("get_channels");
        return get_channels[this]();
    }

    int GetFrequency() {
        static Method<int> get_frequency = GetClass().GetMethod("get_frequency");
        return get_frequency[this]();
    }

    float GetLength() {
        static Method<float> get_length = GetClass().GetMethod("get_length");
        return get_length[this]();
    }
};

struct PlayerPrefs {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "PlayerPrefs").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "PlayerPrefs");
        return mclass;
    }

    static void SetInt(std::string key, int value) {
        static Method<void> SetInt = GetClass().GetMethod("SetInt", 2);
        SetInt(CreateMonoString(key), value);
    }

    static int GetInt(std::string key, int defaultValue = 0) {
        static Method<int> GetInt = GetClass().GetMethod("GetInt", 2);
        return GetInt(CreateMonoString(key), defaultValue);
    }

    static int GetInt(std::string key) {
        static Method<int> GetInt = GetClass().GetMethod("GetInt", 1);
        return GetInt(CreateMonoString(key));
    }

    static void SetString(std::string key, std::string value) {
        static Method<void> SetString = GetClass().GetMethod("SetString", 2);
        SetString(CreateMonoString(key), CreateMonoString(value));
    }

    static std::string GetString(std::string key, std::string defaultValue = "") {
        static Method<String*> GetString = GetClass().GetMethod("GetString", 2);
        String* result = GetString(CreateMonoString(key), CreateMonoString(defaultValue));
        return result->str();
    }

    static std::string GetString(std::string key) {
        static Method<String*> GetString = GetClass().GetMethod("GetString", 1);
        String* result = GetString(CreateMonoString(key));
        return result->str();
    }

    static void SetFloat(std::string key, float value) {
        static Method<void> SetFloat = GetClass().GetMethod("SetFloat", 2);
        SetFloat(CreateMonoString(key), value);
    }

    static float GetFloat(std::string key, float defaultValue = 0.0f) {
        static Method<float> GetFloat = GetClass().GetMethod("GetFloat", 2);
        return GetFloat(CreateMonoString(key), defaultValue);
    }

    static float GetFloat(std::string key) {
        static Method<float> GetFloat = GetClass().GetMethod("GetFloat", 1);
        return GetFloat(CreateMonoString(key));
    }

    static bool HasKey(std::string key) {
        static Method<bool> HasKey = GetClass().GetMethod("HasKey", 1);
        return HasKey(CreateMonoString(key));
    }

    static void DeleteKey(std::string key) {
        static Method<void> DeleteKey = GetClass().GetMethod("DeleteKey", 1);
        DeleteKey(CreateMonoString(key));
    }

    static void DeleteAll() {
        static Method<void> DeleteAll = GetClass().GetMethod("DeleteAll");
        DeleteAll();
    }

    static void Save() {
        static Method<void> Save = GetClass().GetMethod("Save");
        Save();
    }
};

struct Light : Behaviour {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Light").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Light");
        return mclass;
    }

    int GetShadows() {
        static Method<int> get_shadows = GetClass().GetMethod("get_shadows");
        return get_shadows[this]();
    }

    void SetShadows(int value) {
        static Method<void> set_shadows = GetClass().GetMethod("set_shadows");
        set_shadows[this](value);
    }
};

struct ParticleSystem : Component {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "ParticleSystem").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "ParticleSystem");
        return mclass;
    }

    struct EmissionModule {
        static Class GetClass() {
            static Class mclass = Class("UnityEngine", "ParticleSystem+EmissionModule");
            return mclass;
        }

        float GetRateOverTimeMultiplier() {
            static Method<float> get_rateOverTimeMultiplier = GetClass().GetMethod("get_rateOverTimeMultiplier");
            return get_rateOverTimeMultiplier[this]();
        }

        void SetRateOverTimeMultiplier(float value) {
            static Method<void> set_rateOverTimeMultiplier = GetClass().GetMethod("set_rateOverTimeMultiplier");
            set_rateOverTimeMultiplier[this](value);
        }
    };

    EmissionModule GetEmission() {
        static Method<EmissionModule> get_emission = GetClass().GetMethod("get_emission");
        return get_emission[this]();
    }
};

struct Application {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine", "Application").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine", "Application");
        return mclass;
    }


    static std::string GetIdentifier() {
        static const EngineStatic<String*()> get_idientifier("Application", "get_identifier");
        String* id = get_idientifier();
        return id->str();
    }
    static int GetTargetFrameRate() {
        static Method<int> get_targetFrameRate = GetClass().GetMethod("get_targetFrameRate");
        return get_targetFrameRate();
    }
    static void SetTargetFrameRate(int targetFrameRate) {
        static Method<void> set_targetFrameRate = GetClass().GetMethod("set_targetFrameRate");
        set_targetFrameRate(targetFrameRate);
    }
    static void OpenUrl(std::string url) {
        static const EngineStatic<void(String*)> openurl("Application", "OpenURL");
        openurl(CreateMonoString(url));
    }
    static void Quit() {
        static Method<void> quit = GetClass().GetMethod("Quit");
        quit();
    }
};

struct DownloadHandler : Object {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine.Networking", "DownloadHandler").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine.Networking", "DownloadHandler");
        return mclass;
    }

    bool GetIsDone() {
        static Method<bool> get_isDone = GetClass().GetMethod("get_isDone");
        return get_isDone[this]();
    }

    Array<uint8_t>* GetData() {
        static Method<Array<uint8_t>*> get_data = GetClass().GetMethod("get_data");
        return get_data[this]();
    }

    std::string GetText() {
        static Method<String*> get_text = GetClass().GetMethod("get_text");
        String* text = get_text[this]();
        return text->str();
    }

    bool GetHasError() {
        static Method<bool> get_hasError = GetClass().GetMethod("get_hasError");
        return get_hasError[this]();
    }

    std::string GetError() {
        static Method<String*> get_error = GetClass().GetMethod("get_error");
        String* error = get_error[this]();
        return error->str();
    }

    void Dispose() {
        static Method<void> Dispose = GetClass().GetMethod("Dispose");
        Dispose[this]();
    }
};

struct DownloadHandlerTexture : DownloadHandler {
    static Class GetClass() {
        static Class mclass = Class("UnityEngine.Networking", "DownloadHandlerTexture");
        return mclass;
    }

    Texture2D* GetTexture() {
        static Method<Texture2D*> getTexture = GetClass().GetMethod("get_texture", 0);
        return getTexture(this);
    }

    static Texture2D* GetContent(UnityWebRequest* www) {
        static Method<Texture2D*> getContent = GetClass().GetMethod("GetContent", 1);
        return getContent(www);
    }
};

struct UnityWebRequest : Object {
    static MonoType* GetType(){
        static MonoType* type = Class("UnityEngine.Networking", "UnityWebRequest").GetMonoType();
        return type;
    }
    static Class GetClass(){
        static Class mclass = Class("UnityEngine.Networking", "UnityWebRequest");
        return mclass;
    }

    static UnityWebRequest* Get(std::string uri) {
        static Method<UnityWebRequest*> Get = GetClass().GetMethod("Get", 1);
        return Get(CreateMonoString(uri));
    }

    static UnityWebRequest* Post(std::string uri, std::string postData) {
        static Method<UnityWebRequest*> Post = GetClass().GetMethod("Post", 2);
        return Post(CreateMonoString(uri), CreateMonoString(postData));
    }

    static UnityWebRequest* Put(std::string uri, Array<uint8_t>* bodyData) {
        static Method<UnityWebRequest*> Put = GetClass().GetMethod("Put", 2);
        return Put(CreateMonoString(uri), bodyData);
    }

    static UnityWebRequest* Delete(std::string uri) {
        static Method<UnityWebRequest*> Delete = GetClass().GetMethod("Delete", 1);
        return Delete(CreateMonoString(uri));
    }

    void SetDownloadHandler(DownloadHandler* downloadHandler) {
        static Method<void> set_downloadHandler = GetClass().GetMethod("set_downloadHandler");
        set_downloadHandler[this](downloadHandler);
    }

    DownloadHandler* GetDownloadHandler() {
        static Method<DownloadHandler*> get_downloadHandler = GetClass().GetMethod("get_downloadHandler");
        return get_downloadHandler[this]();
    }

    void SetUrl(std::string url) {
        static Method<void> set_url = GetClass().GetMethod("set_url");
        set_url[this](CreateMonoString(url));
    }

    std::string GetUrl() {
        static Method<String*> get_url = GetClass().GetMethod("get_url");
        String* url = get_url[this]();
        return url->str();
    }

    void SetMethod(std::string method) {
        static Method<void> set_method = GetClass().GetMethod("set_method");
        set_method[this](CreateMonoString(method));
    }

    static UnityWebRequest* GetTexture(std::string url, bool nonReadable = false) {
        static Class uwrt = Class("UnityEngine.Networking", "UnityWebRequestTexture");
        static Method<UnityWebRequest*> getTex = uwrt.GetMethod("GetTexture", 2);
        return getTex(CreateMonoString(url), nonReadable);
    }

    static UnityWebRequest* GetTexture(std::string url) {
        return GetTexture(url, false);
    }

    std::string GetMethod() {
        static Method<String*> get_method = GetClass().GetMethod("get_method");
        String* method = get_method[this]();
        return method->str();
    }

    bool GetIsDone() {
        static Method<bool> get_isDone = GetClass().GetMethod("get_isDone");
        return get_isDone[this]();
    }

    bool GetHasError() {
        static Method<bool> get_hasError = GetClass().GetMethod("get_hasError");
        return get_hasError[this]();
    }

    std::string GetError() {
        static Method<String*> get_error = GetClass().GetMethod("get_error");
        String* error = get_error[this]();
        return error->str();
    }

    long GetResponseCode() {
        static Method<long> get_responseCode = GetClass().GetMethod("get_responseCode");
        return get_responseCode[this]();
    }

    void SetRequestHeader(std::string name, std::string value) {
        static Method<void> SetRequestHeader = GetClass().GetMethod("SetRequestHeader", 2);
        SetRequestHeader[this](CreateMonoString(name), CreateMonoString(value));
    }

    void SendWebRequest() {
        static Method<void> SendWebRequest = GetClass().GetMethod("SendWebRequest");
        SendWebRequest[this]();
    }

    void Abort() {
        static Method<void> Abort = GetClass().GetMethod("Abort");
        Abort[this]();
    }

    void Dispose() {
        static Method<void> Dispose = GetClass().GetMethod("Dispose");
        Dispose[this]();
    }
};

struct GL{
    static MonoType* GetType(){
        return Class("UnityEngine", "GL").GetMonoType();
    }
    static Class GetClass() {
        return Class("UnityEngine", "GL");
    }

    static void Begin(int mode){
        static Method<void> Begin = GetClass().GetMethod("Begin");
        Begin(mode);
    }
    static void End(){
        static Method<void> End = GetClass().GetMethod("End");
        End();
    }
    static void Color(Color color){
        static Method<void> Color = GetClass().GetMethod("Color");
        Color(color);
    }
    static void Vertex3(float x, float y, float z){
        static Method<void> Vertex3 = GetClass().GetMethod("Vertex3");
        Vertex3(x,y,z);
    }
    static void Vertex(Vector3 vector3){
        Vertex3(vector3.x, vector3.y, vector3.z);
    }
    static void PushMatrix(){
        static Method<void> PushMatrix = GetClass().GetMethod("PushMatrix");
        PushMatrix();
    }
    static void PopMatrix(){
        static Method<void> PopMatrix = GetClass().GetMethod("PopMatrix");
        PopMatrix();
    }

};
struct TMP_Text : MaskableGraphic{
    static MonoType* GetType(){
        return Class("TMPro", "TMP_Text").GetMonoType();
    }
    static Class GetClass(){
        return Class("TMPro", "TMP_Text");
    }
    std::string GetText(){
        static Method<String*> get_text = GetClass().GetMethod("get_text");
        auto str = get_text[this]();
        return str->str();
    }
    void SetText(std::string text){
        static Method<void> set_text = GetClass().GetMethod("set_text");
        set_text[this](CreateMonoString(text));
    }
    float GetFontSize(){
        static Method<float> get_fontSize = GetClass().GetMethod("get_fontSize");
        return get_fontSize[this]();
    }
    void SetFontSize(float size){
        static Method<void> set_fontSize = GetClass().GetMethod("set_fontSize");
        set_fontSize[this](size);
    }
    TextAlignmentOptions GetAlignment(){
        static Method<TextAlignmentOptions> get_alignment = GetClass().GetMethod("get_alignment");
        return get_alignment[this]();
    }
    void SetAlignment(TextAlignmentOptions alignment){
        static Method<void> set_alignment = GetClass().GetMethod("set_alignment");
        set_alignment[this](alignment);
    }
    void SetEnableAutoSizing(bool value){
        static Method<void> set_enableAutoSizing = GetClass().GetMethod("set_enableAutoSizing");
        return set_enableAutoSizing[this](value);
    }
};
struct TextMeshPro : TMP_Text{
    static MonoType* GetType(){
        return Class("TMPro", "TextMeshPro").GetMonoType();
    }
    static Class GetClass(){
        return Class("TMPro", "TextMeshPro");
    }
};
