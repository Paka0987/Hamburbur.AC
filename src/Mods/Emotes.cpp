#include "Emotes.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "EmoteWheel.hpp"
#include "Game.hpp"
#include "Pack.hpp"
#include "Scene.hpp"
#include "Sound.hpp"

#include "XrHands.hpp"
#include "XrHook.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <atomic>
#include <exception>
#include <map>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>

namespace Hamburbur::Emotes {
    using namespace Game;

    namespace {
        constexpr float kDegrees = 180.0f / 3.14159265f;
        constexpr float kBodyScale = 0.93f;
        constexpr float kFadeSpeed = 5.0f;
        constexpr float kLargestTurn = 60.0f;
        constexpr float kWheelTurn = 35.0f;
        constexpr float kWheelDistance = 0.6f;
        constexpr float kStickReach = 0.45f;
        constexpr float kHandReach = 0.06f;
        constexpr double kPageDelay = 0.25;
        constexpr double kReleaseGrace = 0.2;
        constexpr int kValues = Pack::Motion::kValues;

        struct Frame {
            Vector3 head;
            Quaternion headRotation;
            Vector3 hands[2];
            Quaternion handRotations[2];
            Quaternion body;
        };

        struct Offsets {
            int bodyPosition = -1;
            int bodyRotation = -1;
            int headPosition = -1;
            int headRotation = -1;
            int handPositions[2] = {-1, -1};
            int handRotations[2] = {-1, -1};
            int controllerPositions[2] = {-1, -1};
            int controllerRotations[2] = {-1, -1};

            bool Ready() const {
                return headPosition >= 0 && headRotation >= 0 && handPositions[0] >= 0 && handPositions[1] >= 0 &&
                       handRotations[0] >= 0 && handRotations[1] >= 0;
            }
        };

        Mod* wheelMod = nullptr;
        void (*oldInput)(NetPlayer*, std::uint8_t*, void*) = nullptr;
        void (*oldStream)(NetPlayer*, std::uint8_t*, void*) = nullptr;

        struct Dance {
            const Pack::Motion* motion = nullptr;
            double started = 0.0;
            double updated = 0.0;
            float weight = 0.0f;
            float tilt = 0.0f;
            bool holdFacing = true;
            bool anchored = false;
            float facing = 0.0f;
        };

        std::mutex danceLock;
        Dance dance;
        Vector3 sentHead;
        int inputHits = 0;
        int streamHits = 0;
        float realBody[7] = {};
        float sentBody[7] = {};

        struct Root {
            Ref<::Transform> transform;
            Vector3 position;
            Quaternion rotation;
            Vector3 usedPosition;
            Quaternion usedRotation;
            bool moved = false;
        };

        std::map<void*, Root> roots;
        bool ignoring = false;
        Offsets offsets;

        int motion = -1;
        std::string sound;
        bool waiting = false;
        double soundDelay = 0.0;
        int restarts = 0;
        bool hovering = false;
        Vector3 hoverStart;
        double started = 0.0;
        float weight = 0.0f;
        bool stopping = false;
        bool facingSet = false;
        bool gripsSet = false;
        float facing = 0.0f;
        Quaternion grips[2];
        void* localCamera = nullptr;
        int viewDepth = 0;
        int viewCalls[3] = {0, 0, 0};

        std::unique_ptr<EmoteWheel> wheel;
        int wheelTheme = -1;
        bool open = false;
        int page = 0;
        int selected = -1;
        int recent = -1;
        double recentTime = 0.0;
        double nextPage = 0.0;
        float wheelFacing = 0.0f;
        Vector3 handStart;

        const Pack::EmoteBook& Book() {
            static const Pack::EmoteBook book = Pack::LoadEmotes();
            return book;
        }

        Quaternion Inverse(const Quaternion& q) { return {-q.x, -q.y, -q.z, q.w}; }

        float Heading(const Quaternion& rotation) {
            const Vector3 forward = Scene::Turn(rotation, {0.0f, 0.0f, 1.0f});
            return std::atan2(forward.x, forward.z) * kDegrees;
        }

        float Difference(float from, float to) { return std::remainder(to - from, 360.0f); }

        Frame Sample(const Pack::Motion& source, double seconds) {
            const double last = source.frames - 1;
            double at = seconds * source.rate;
            at = source.loop ? std::fmod(at, last) : std::min(at, last);
            const int first = std::min(static_cast<int>(at), source.frames - 2);
            const auto blend = static_cast<float>(at - first);
            const std::int16_t* a = &source.samples[static_cast<std::size_t>(first) * kValues];
            const std::int16_t* b = a + kValues;
            const auto position = [&](int i) {
                const auto value = [&](int k) { return (static_cast<float>(a[k]) + static_cast<float>(b[k] - a[k]) * blend) / Pack::Motion::kPositionScale; };
                return Vector3(value(i), value(i + 1), value(i + 2));
            };
            const auto rotation = [&](int i) {
                const auto read = [i](const std::int16_t* v) {
                    return Quaternion(static_cast<float>(v[i]), static_cast<float>(v[i + 1]), static_cast<float>(v[i + 2]), static_cast<float>(v[i + 3]));
                };
                return Scene::Blend(read(a), read(b), blend);
            };
            return {position(0), rotation(3), {position(7), position(14)}, {rotation(10), rotation(17)}, rotation(21)};
        }

        std::string Plain(const std::string& text) {
            std::string plain;
            for (const char c : text) {
                if (c == '&') plain += "and";
                else if (std::isalnum(static_cast<unsigned char>(c))) plain += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            constexpr std::pair<const char*, const char*> kSame[] = {{"getgriddy", "griddy"}, {"therobot", "robot"}, {"therenegade", "renegade"},
                                                                    {"jabbaswitchwaylong", "jabbaswitchway"}};
            for (const auto& [longer, shorter] : kSame) if (plain == longer) return shorter;
            return plain;
        }

        std::string FindSound(const std::string& emote) {
            for (const std::string& file : SoundBoard::Names()) if (Plain(file.substr(0, file.rfind('.'))) == Plain(emote)) return file;
            return {};
        }

        void Follow(float& from, float live, bool hold) {
            const float away = Difference(from, live);
            if (!hold) from = live;
            else if (std::fabs(away) > kLargestTurn) from += away - std::copysign(kLargestTurn, away);
        }

        Vector3 FromXr(const XrVector3f& v) { return {v.x, v.y, -v.z}; }
        Quaternion FromXr(const XrQuaternionf& q) { return {-q.x, -q.y, q.z, q.w}; }

        bool SolveHand(int side, const XrPosef& head, XrPosef& target, float& weightOut) {
            std::scoped_lock guard(danceLock);
            const double now = Runtime::Now();
            if (!dance.motion || dance.weight <= 0.0f || now - dance.updated > 0.5) return false;
            const float live = Heading(FromXr(head.orientation));
            if (!dance.anchored) dance.facing = live;
            dance.anchored = true;
            Follow(dance.facing, live, dance.holdFacing);
            const Frame frame = Sample(*dance.motion, now - dance.started);
            const Quaternion turn = Scene::Euler(0.0f, dance.facing, 0.0f);
            const Vector3 reach = dance.holdFacing ? frame.head + frame.hands[side] : frame.hands[side];
            const Vector3 position = FromXr(head.position) + Scene::Turn(turn, reach) * kBodyScale;
            const Quaternion rotation = turn * frame.handRotations[side] * Scene::Euler(dance.tilt, 0.0f, 0.0f);
            target.position = {position.x, position.y, -position.z};
            target.orientation = {-rotation.x, -rotation.y, rotation.z, rotation.w};
            weightOut = dance.weight;
            return true;
        }

        void IgnoreHands(bool ignore) {
            if (!ignore && !ignoring) return;
            static const BNM::Class type = Find("GorillaLocomotion");
            static BNM::Method<void> left = type.GetMethod("set_ignoreLeftHandMovement", 1);
            static BNM::Method<void> right = type.GetMethod("set_ignoreRightHandMovement", 1);
            if (left.IsValid()) left[player](ignore);
            if (right.IsValid()) right[player](ignore);
            ignoring = ignore;
        }

        void Hover() {
            if (motion < 0 || stopping || !Options::emoteHover.On()) {
                hovering = false;
                return;
            }
            ::Rigidbody* body = player->Rigid();
            if (!body || !body->Alive()) return;
            const Vector3 position = body->GetTransform()->GetPosition();
            const float height = Options::emoteHeight.Float();
            if (!hovering || Vector3::Distance(position, hoverStart) > height + 3.0f) hoverStart = position;
            hovering = true;
            Vector3 velocity = (hoverStart + Vector3(0.0f, height, 0.0f) - position) * 4.0f;
            const float speed = velocity.magnitude();
            if (speed > 3.0f) velocity = velocity * (3.0f / speed);
            body->SetVelocity(velocity - player->Gravity() * DeltaTime());
        }

        void Publish() {
            const bool active = motion >= 0 && weight > 0.0f;
            {
                std::scoped_lock guard(danceLock);
                if (!active) dance.anchored = false;
                dance.motion = active ? &Book().motions[motion] : nullptr;
                dance.started = started;
                dance.updated = Runtime::Now();
                dance.weight = weight * weight * (3.0f - 2.0f * weight);
                dance.tilt = Options::emoteTilt.Float();
                dance.holdFacing = Options::emoteHead.On();
            }
            IgnoreHands(active);
        }

        void SaveReport() {
            std::ofstream file(Config::Folder() / "emotes.txt");
            file << "hand spaces " << XrHands::spaces.load() << "\nhands moved " << XrHands::moved.load()
                 << "\ninput calls " << inputHits << "\nstream calls " << streamHits
                 << "\nview calls " << viewCalls[0] << " " << viewCalls[1] << " " << viewCalls[2]
                 << "\nbody offsets " << offsets.bodyPosition << " " << offsets.bodyRotation << "\nbody was";
            for (const float value : realBody) file << " " << value;
            file << "\nbody sent";
            for (const float value : sentBody) file << " " << value;
            file << "\nsound delay " << soundDelay << "\nignore hands " << HasMethod("GorillaLocomotion", "set_ignoreLeftHandMovement", 1) << "\n";
        }

        void StopSound() {
            waiting = false;
            if (!sound.empty() && SoundBoard::Playing(sound)) SoundBoard::Stop();
            sound.clear();
        }

        void Stop() {
            stopping = true;
            StopSound();
        }

        void Play(const Pack::EmoteEntry& emote) {
            StopSound();
            motion = emote.motion;
            started = Runtime::Now();
            stopping = false;
            if (weight <= 0.0f) {
                facingSet = false;
                gripsSet = false;
            }
            if (Options::emoteSounds.On()) sound = FindSound(emote.name);
            if (sound.empty()) return;
            waiting = true;
            restarts = 0;
            const Pack::Motion& source = Book().motions[motion];
            SoundBoard::Play(sound, source.loop ? (source.frames - 1) / static_cast<double>(source.rate) : 0.0);
        }

        void MatchSound() {
            if (!waiting) {
                if (!sound.empty() && !stopping && SoundBoard::Started(sound)) {
                    started += (1.0 - SoundBoard::DanceSpeed()) * DeltaTime();
                    const int count = SoundBoard::DanceRestarts();
                    if (count != restarts) started = Runtime::Now() - SoundBoard::Lead();
                    restarts = count;
                }
                return;
            }
            const bool ready = SoundBoard::Started(sound);
            if (ready) {
                soundDelay = Runtime::Now() - started;
                started = Runtime::Now() - SoundBoard::Lead();
            }
            if (ready || Runtime::Now() - started > 1.0) waiting = false;
        }

        void RestoreRoots();

        void Advance() {
            if (motion < 0) return;
            MatchSound();
            const Pack::Motion& source = Book().motions[motion];
            const double length = (source.frames - 1) / static_cast<double>(source.rate);
            if (!source.loop && Runtime::Now() - started > length - 1.0 / kFadeSpeed) stopping = true;
            weight = std::clamp(weight + (stopping || open ? -kFadeSpeed : kFadeSpeed) * DeltaTime(), 0.0f, 1.0f);
            if (!stopping || weight > 0.0f) return;
            motion = -1;
            RestoreRoots();
            StopSound();
            SaveReport();
        }

        template <typename T>
        T& At(std::uint8_t* data, int offset) { return *reinterpret_cast<T*>(data + offset); }

        void Anchor(std::uint8_t* data) {
            gripsSet = true;
            for (int side = 0; side < 2; ++side) {
                grips[side] = offsets.controllerRotations[side] < 0 ? Quaternion(0.0f, 0.0f, 0.0f, 1.0f)
                              : Inverse(At<Quaternion>(data, offsets.controllerRotations[side])) * At<Quaternion>(data, offsets.handRotations[side]);
            }
        }

        void Face(const Quaternion& head) {
            const float live = Heading(head);
            if (!facingSet) facing = live;
            facingSet = true;
            Follow(facing, live, Options::emoteHead.On());
        }

        void MoveBody(const Frame& frame, const Quaternion& turn, float scale, Vector3 head, Vector3& position, Quaternion& rotation) {
            const Quaternion upright = Inverse(Scene::Euler(0.0f, Heading(rotation), 0.0f));
            const Quaternion body = turn * frame.body;
            const Vector3 hang = Scene::Turn(upright, position - head);
            const Vector3 target = head + Scene::Turn(turn, frame.head) * scale + Scene::Turn(body, hang);
            position = Vector3::Lerp(position, target, weight);
            rotation = Scene::Blend(rotation, body * upright * rotation, weight);
        }

        void Keep(float (&values)[7], const Vector3& position, const Quaternion& rotation) {
            const float all[] = {position.x, position.y, position.z, rotation.x, rotation.y, rotation.z, rotation.w};
            std::copy(std::begin(all), std::end(all), values);
        }

        bool Rewrite(NetPlayer* self, std::uint8_t* data) {
            if (motion < 0 || weight <= 0.0f || !data || !player || !player->Alive() || !self->IsMine()) return false;
            if (gripsSet && Options::emoteHead.On() && At<Vector3>(data, offsets.headPosition) == sentHead) return true;
            if (!gripsSet) Anchor(data);
            Face(At<Quaternion>(data, offsets.headRotation));
            const bool moveHead = Options::emoteHead.On();

            const Frame frame = Sample(Book().motions[motion], Runtime::Now() - started);
            const Quaternion turn = Scene::Euler(0.0f, facing, 0.0f);
            const Quaternion tilt = Scene::Euler(Options::emoteTilt.Float(), 0.0f, 0.0f);
            const float scale = player->Scale() * kBodyScale;
            Vector3 reach[2];
            Quaternion rotations[2];
            Vector3& head = At<Vector3>(data, offsets.headPosition);
            const Vector3 centre = moveHead ? head + Scene::Turn(turn, frame.head) * scale : head;
            for (int side = 0; side < 2; ++side) {
                reach[side] = Scene::Turn(turn, frame.hands[side]) * scale;
                const Quaternion controller = turn * frame.handRotations[side] * tilt;
                rotations[side] = controller * grips[side];
                const auto apply = [&](int position, int rotation, const Quaternion& target) {
                    if (position >= 0) At<Vector3>(data, position) = Vector3::Lerp(At<Vector3>(data, position), centre + reach[side], weight);
                    if (rotation >= 0) At<Quaternion>(data, rotation) = Scene::Blend(At<Quaternion>(data, rotation), target, weight);
                };
                apply(offsets.handPositions[side], offsets.handRotations[side], rotations[side]);
                apply(offsets.controllerPositions[side], offsets.controllerRotations[side], controller);
            }
            if (moveHead && offsets.bodyPosition >= 0 && offsets.bodyRotation >= 0) {
                Vector3& position = At<Vector3>(data, offsets.bodyPosition);
                Quaternion& rotation = At<Quaternion>(data, offsets.bodyRotation);
                Keep(realBody, position, rotation);
                MoveBody(frame, turn, scale, head, position, rotation);
                Keep(sentBody, position, rotation);
            }
            if (moveHead) {
                head = Vector3::Lerp(head, centre, weight);
                Quaternion& rotation = At<Quaternion>(data, offsets.headRotation);
                rotation = Scene::Blend(rotation, turn * frame.headRotation, weight);
            }
            sentHead = head;
            return true;
        }

        void NewInput(NetPlayer* self, std::uint8_t* data, void* method) {
            if (Rewrite(self, data)) ++inputHits;
            oldInput(self, data, method);
        }

        void NewStream(NetPlayer* self, std::uint8_t* data, void* method) {
            if (Rewrite(self, data)) ++streamHits;
            oldStream(self, data, method);
        }

        bool Same(const Vector3& a, const Vector3& b) { return Vector3::Distance(a, b) < 0.0005f; }

        bool Same(const Quaternion& a, const Quaternion& b) { return std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w) > 0.99999f; }

        void RestoreRoot(Root& root) {
            ::Transform* transform = root.transform.Get();
            if (transform && root.moved && Same(transform->GetLocalPosition(), root.usedPosition) && Same(transform->GetLocalRotation(), root.usedRotation)) {
                transform->SetLocalPosition(root.position);
                transform->SetLocalRotation(root.rotation);
            }
            root.moved = false;
        }

        void RestoreRoots() {
            for (auto& [view, root] : roots) {
                RestoreRoot(root);
                root.transform.Set(nullptr);
            }
            roots.clear();
        }

        ::Transform* ViewCamera(::Component* view) {
            static const BNM::Class type = Find("PlayerView");
            static BNM::Field<::Transform*> cameras = type.GetField("_cameraTransform");
            static BNM::Field<bool> locals = type.GetField("_isLocalPlayer");
            if (!cameras.IsValid() || !locals.IsValid()) return nullptr;
            ::Transform* camera = cameras[static_cast<void*>(view)].Get();
            if (!camera || !camera->Alive()) return nullptr;
            if (locals[static_cast<void*>(view)].Get()) localCamera = camera;
            return camera == localCamera ? camera : nullptr;
        }

        bool Holds(::Transform* root, ::Transform* child) {
            for (int i = 0; child && child->Alive() && i < 32; ++i, child = static_cast<::Transform*>(child->GetParent())) if (child == root) return true;
            return false;
        }

        template <int Index>
        struct ViewHook {
            static inline void (*original)(::Component*, void*) = nullptr;

            static void Run(::Component* view, void* method) {
                const bool active = motion >= 0 && weight > 0.0f && Options::emoteHead.On() && player && player->Alive();
                ::Transform* camera = active && viewDepth == 0 ? ViewCamera(view) : nullptr;
                if (!camera) {
                    original(view, method);
                    return;
                }
                ++viewCalls[Index];
                const Vector3 localPosition = camera->GetLocalPosition();
                const Quaternion localRotation = camera->GetLocalRotation();
                const Vector3 eyes = camera->GetPosition();
                const Quaternion look = camera->GetRotation();
                Face(look);
                const Frame frame = Sample(Book().motions[motion], Runtime::Now() - started);
                const Quaternion turn = Scene::Euler(0.0f, facing, 0.0f);
                const float scale = player->Scale() * kBodyScale;
                ::Transform* transform = view->GetTransform();
                if (!Holds(transform, camera)) {
                    Root& root = roots[view];
                    RestoreRoot(root);
                    root.transform.Set(transform);
                    root.position = transform->GetLocalPosition();
                    root.rotation = transform->GetLocalRotation();
                    Vector3 position = transform->GetPosition();
                    Quaternion rotation = transform->GetRotation();
                    MoveBody(frame, turn, scale, eyes, position, rotation);
                    transform->SetPosition(position);
                    transform->SetRotation(rotation);
                    root.usedPosition = transform->GetLocalPosition();
                    root.usedRotation = transform->GetLocalRotation();
                    root.moved = true;
                }
                camera->SetPosition(eyes + Scene::Turn(turn, frame.head) * (scale * weight));
                camera->SetRotation(Scene::Blend(look, turn * frame.headRotation, weight));
                ++viewDepth;
                original(view, method);
                --viewDepth;
                camera->SetLocalPosition(localPosition);
                camera->SetLocalRotation(localRotation);
            }

            static void Install(const char* name) {
                const auto method = Find("PlayerView").GetMethod(name, 0);
                if (method.IsValid()) BNM::BasicHook(method, Run, original);
            }
        };

        const Pack::EmoteEntry* Entry(int slot) {
            const auto& emotes = Book().pages[page].emotes;
            return slot >= 0 && slot < static_cast<int>(emotes.size()) ? &emotes[slot] : nullptr;
        }

        void ShowPage() {
            std::array<std::string, EmoteWheel::kSlots> names;
            for (int i = 0; i < EmoteWheel::kSlots; ++i) if (const auto* emote = Entry(i)) names[i] = emote->name;
            wheel->SetPage(Book().pages[page].title, names);
            selected = -1;
            recent = -1;
        }

        Vector3 HandOffset() {
            const Vector3 offset = player->RightHand()->GetPosition() - player->Head()->GetPosition();
            return Scene::Turn(Scene::Euler(0.0f, -wheelFacing, 0.0f), offset);
        }

        void OpenWheel() {
            if (wheel && (!wheel->Alive() || wheelTheme != Options::theme.Int())) wheel.reset();
            if (!wheel) {
                const Color colour = ThemeColour();
                wheel = std::make_unique<EmoteWheel>(std::array<float, 3>{colour.r, colour.g, colour.b});
                wheelTheme = Options::theme.Int();
            }
            open = true;
            nextPage = 0.0;
            wheelFacing = Heading(player->Head()->GetRotation());
            handStart = HandOffset();
            wheel->SetActive(true);
            if (Options::emoteSounds.On()) SoundBoard::Wake();
            ShowPage();
        }

        void CloseWheel() {
            open = false;
            SoundBoard::Prepare({});
            if (wheel && wheel->Alive()) wheel->SetActive(false);
            else wheel.reset();
        }

        int PointedSlot(float scale) {
            float x = input.rightX;
            float y = input.rightY;
            if (std::hypot(x, y) < kStickReach) {
                const Vector3 moved = HandOffset() - handStart;
                x = moved.x;
                y = moved.y;
                if (std::hypot(x, y) < kHandReach * scale) return -1;
            }
            const float turn = std::atan2(x, y) * kDegrees / 45.0f;
            const int slot = (static_cast<int>(std::lround(turn)) + EmoteWheel::kSlots) % EmoteWheel::kSlots;
            return Entry(slot) ? slot : -1;
        }

        void MoveWheel() {
            const double now = Runtime::Now();
            if (weight > 0.0f) handStart = HandOffset();
            const float scale = player->Scale();
            const float heading = Heading(player->Head()->GetRotation());
            if (std::fabs(Difference(wheelFacing, heading)) > kWheelTurn) wheelFacing = heading;
            const Quaternion turn = Scene::Euler(0.0f, wheelFacing, 0.0f);
            const Vector3 position = player->Head()->GetPosition() + Scene::Turn(turn, {0.0f, -0.05f, kWheelDistance}) * scale;
            wheel->SetPlace(position, turn, scale);
            if (std::fabs(input.leftX) > 0.5f && now >= nextPage) {
                const int count = static_cast<int>(Book().pages.size());
                page = (page + (input.leftX > 0.0f ? 1 : count - 1)) % count;
                nextPage = now + kPageDelay;
                ShowPage();
                Scene::Vibrate(false, 0.2f, 0.03f);
            }
            const int slot = PointedSlot(scale);
            if (slot != selected) {
                selected = slot;
                wheel->Select(slot);
                Scene::Vibrate(false, 0.15f, 0.02f);
                const auto* emote = Entry(slot);
                if (emote && Options::emoteSounds.On()) SoundBoard::Prepare(FindSound(emote->name));
            }
            if (slot >= 0) {
                recent = slot;
                recentTime = now;
            }
        }

        void RunWheel() {
            bool Buttons::*buttons[] = {&Buttons::b, &Buttons::a, &Buttons::x};
            bool& button = input.now.*buttons[Options::emoteButton.Int()];
            const bool held = button && wheelMod->enabled.load();
            if (held && !open) OpenWheel();
            if (!open) return;
            if (!wheel || !wheel->Alive()) {
                CloseWheel();
                return;
            }
            if (held) {
                MoveWheel();
            } else {
                if (selected < 0 && Runtime::Now() - recentTime < kReleaseGrace) selected = recent;
                if (const auto* emote = Entry(selected)) Play(*emote);
                else Stop();
                Sound::Pressed();
                CloseWheel();
            }
            button = false;
            input.leftX = 0.0f;
            input.rightX = 0.0f;
            input.rightY = 0.0f;
        }

        void WarnAboutButton() {
            constexpr int kMenuButtons[] = {2, 3, 1};
            if (Options::menuButton.Int() == kMenuButtons[Options::emoteButton.Int()]) {
                Runtime::Notify("Emote Wheel", "That button opens the menu, pick another in Settings > Emotes");
            }
        }

        void ReadOffsets() {
            const BNM::Class type = Find("NetPlayerInput");
            if (!type.IsValid()) return;
            const auto find = [&](const char* name) {
                const BNM::FieldBase field = type.GetField(name);
                return field.IsValid() ? static_cast<int>(field.GetOffset()) : -1;
            };
            offsets.bodyPosition = find("bodyPosition");
            offsets.bodyRotation = find("bodyRotation");
            offsets.headPosition = find("headPosition");
            offsets.headRotation = find("headRotation");
            const char* handPositions[] = {"leftHandPosition", "rightHandPosition"};
            const char* handRotations[] = {"leftHandRotation", "rightHandRotation"};
            const char* controllerPositions[] = {"leftControllerPosition", "rightControllerPosition"};
            const char* controllerRotations[] = {"leftControllerRotation", "rightControllerRotation"};
            for (int side = 0; side < 2; ++side) {
                offsets.handPositions[side] = find(handPositions[side]);
                offsets.handRotations[side] = find(handRotations[side]);
                offsets.controllerPositions[side] = find(controllerPositions[side]);
                offsets.controllerRotations[side] = find(controllerRotations[side]);
            }
        }
    }

    void Tick(bool menuPressed, bool newFrame) {
        try {
            if (menuPressed && motion >= 0 && !stopping) Stop();
            Advance();
            Hover();
            Publish();
            if (newFrame) RunWheel();
        } catch (const std::exception& error) {
            Stop();
            CloseWheel();
            wheelMod->enabled = false;
            Runtime::Notify("Emote Wheel stopped", error.what());
        }
    }

    void InstallHooks() {
        ReadOffsets();
        XrHands::solver = SolveHand;
        if (Find("PlayerView").IsValid()) {
            ViewHook<0>::Install("Update");
            ViewHook<1>::Install("LateUpdate");
            ViewHook<2>::Install("UpdateTransforms");
        }
        if (!offsets.Ready()) return;
        const auto direct = NetPlayer::Type().GetMethod("UpdateFromInput", 1);
        const auto stream = NetPlayer::Type().GetMethod("SendPoseStream", 1);
        if (direct.IsValid()) BNM::BasicHook(direct, NewInput, oldInput);
        if (stream.IsValid()) BNM::BasicHook(stream, NewStream, oldStream);
    }

    void Register() {
        const auto supported = [] { return XrHook::IsInstalled(); };
        wheelMod = &Registry::AddToggle(Category::kEmotes, "Emote Wheel", "Hold right B, point at an emote and let go", [] {}, WarnAboutButton, Stop);
        wheelMod->supported = supported;
        Registry::AddButton(Category::kEmotes, "Stop Emote", "Ends the emote you are doing", Stop).supported = supported;
    }
}
