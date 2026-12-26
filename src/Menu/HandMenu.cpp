#include "HandMenu.hpp"
#include "Core.hpp"
#include "Online.hpp"
#include "Pages.hpp"
#include "Scene.hpp"
#include "Sound.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <stdexcept>

namespace Hamburbur::HandMenu {
    namespace {
        using Pages::Row;
        using Scene::Holder;
        using Scene::Model;
        using Scene::Pose;
        using Scene::Quaternion;
        using Scene::Vector3;

        const std::string kSearch = "Search";
        const std::string kHome = "Movement";
        constexpr const char* kVersion = "v2.0.0";
        constexpr const char* kNothingTyped = "You haven't typed any text";
        constexpr float kSlide = 0.08f;

        enum class Phase { Closed, Opening, Open, Closing };
        enum class Typing { None, Search, Name };

        struct Touch {
            Model* model = nullptr;
            int node = -1;
            std::function<void()> press;
            std::function<void()> hold;
            Mod* favourite = nullptr;
            bool inside[2] = {false, false};
            int holder = -1;
            double pressed = -10.0;
            double contact = -10.0;
            double nextHold = 0.0;
            double animated = -10.0;
            bool quick = false;
        };

        struct Slot {
            int normal = -1;
            int normalText = -1;
            int background = -1;
            int steps = -1;
            int stepsText = -1;
            Touch* button = nullptr;
            Touch* plus = nullptr;
            Touch* minus = nullptr;
        };

        struct CategorySlot {
            int node = -1;
            int text = -1;
            Touch* button = nullptr;
        };

        using Touches = std::vector<std::unique_ptr<Touch>>;

        std::unique_ptr<Holder> anchor;
        std::unique_ptr<Holder> pointers[2];
        std::unique_ptr<Model> menu;
        std::unique_ptr<Model> keyboard;
        int menuTheme = -1;
        bool attachedLeft = true;
        bool detached = false;
        bool gliding = false;

        Touches menuTouches;
        Touches keyTouches;
        std::vector<Slot> slots;
        std::vector<CategorySlot> categorySlots;
        std::vector<std::pair<int, std::string>> letterKeys;
        int titleNode = -1;
        int versionNode = -1;
        int categoryLast = -1;
        int categoryNext = -1;
        bool ownSearch = false;

        Phase phase = Phase::Closed;
        bool wanted = false;
        bool buttonBefore = false;
        bool gripHeld = false;
        double phaseStart = 0.0;
        double titleStart = 0.0;
        double transitionStart = -10.0;
        double nextRefresh = 0.0;
        double lastPress = -10.0;
        double lastTick = 0.0;
        double now = 0.0;
        Vector3 trail[2];
        bool trailReady = false;

        std::string category;
        int page = 0;
        int categoryPage = 0;
        std::vector<std::string> history;
        std::map<std::string, int> pageMemory;
        std::string query;

        Typing typing = Typing::None;
        std::string typed;
        Pages::Ask asking;
        bool capsLock = false;
        bool shift = false;

        float Smooth(float t) {
            t = std::clamp(t, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        float Mix(float a, float b, float t) { return a + (b - a) * t; }

        std::string Lower(std::string text) {
            for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return text;
        }

        std::string Upper(std::string text) {
            for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return text;
        }

        std::array<float, 3> MainColour() {
            if (Options::customColours.On()) return {Options::mainRed.Float(), Options::mainGreen.Float(), Options::mainBlue.Float()};
            return menu->Theme().main;
        }

        std::array<float, 3> SecondColour() {
            if (Options::customColours.On()) return {Options::secondRed.Float(), Options::secondGreen.Float(), Options::secondBlue.Float()};
            return menu->Theme().second;
        }

        std::string Version() {
            if (Online::Outdated()) return "Update!";
            const int online = Online::Count();
            return online > 0 ? std::to_string(online) + " online" : kVersion;
        }

        std::string Title() { return Options::themeNameTitle.On() ? Options::theme.Text() : Config::MenuName(); }

        std::vector<Row> MainRows() {
            std::vector<Row> rows = Pages::Rows(Pages::kMain);
            if (!ownSearch) {
                Row row;
                row.label = kSearch;
                row.target = kSearch;
                rows.insert(rows.begin(), std::move(row));
            }
            return rows;
        }

        std::vector<Row> CurrentRows() {
            if (category == kSearch) return Pages::Search(query);
            return category == Pages::kMain ? MainRows() : Pages::Rows(category);
        }

        int PageCount(std::size_t rows, std::size_t perPage) {
            return perPage == 0 ? 1 : std::max(1, static_cast<int>((rows + perPage - 1) / perPage));
        }

        void Refresh();
        void OpenKeyboard(Typing purpose);

        void StartTransition() { transitionStart = now; }

        void SetCategory(std::string next, bool remember = true) {
            const bool home = next == Pages::kMain;
            if (home && !categorySlots.empty()) next = kHome;
            pageMemory[category] = page;
            if (remember) history.push_back(next);
            category = next;
            const auto saved = pageMemory.find(next);
            page = Options::rememberCategory.On() && saved != pageMemory.end() ? saved->second : 0;
            if (home) history.clear();
            if (next != kSearch) query.clear();
            Pages::Remember(next);
            Refresh();
            StartTransition();
        }

        void Return() {
            if (history.size() >= 2) {
                history.pop_back();
                SetCategory(history.back(), false);
                return;
            }
            const std::string parent = Pages::Parent(category);
            SetCategory(parent, false);
            if (parent != Pages::kMain) history = {parent};
        }

        void TurnPage(int step) {
            const int count = PageCount(CurrentRows().size(), slots.size());
            page = (page + step + count) % count;
            Refresh();
            StartTransition();
        }

        void TurnCategories(int step) {
            const int count = PageCount(MainRows().size(), categorySlots.size());
            categoryPage = (categoryPage + step + count) % count;
            Refresh();
        }

        void Choose(const Row& row) {
            if (row.target == kSearch) OpenKeyboard(Typing::Search);
            else if (!row.target.empty()) SetCategory(row.target);
            else if (row.ask) {
                asking = *row.ask;
                OpenKeyboard(Typing::Name);
            }
            else if (row.click) row.click();
        }

        std::string Label(const Row& row) {
            std::string label = row.mod && row.mod->favourite.load() ? "* " + row.label : row.label;
            if (row.Steps()) label += ": " + row.setting->Text();
            return label;
        }

        void ClearTouch(Touch& touch) {
            touch.press = {};
            touch.hold = {};
            touch.favourite = nullptr;
        }

        void FillSlot(Slot& slot, const Row* row) {
            const bool steps = row && row->Steps();
            menu->SetActive(slot.normal, row && !steps);
            menu->SetActive(slot.steps, steps);
            ClearTouch(*slot.button);
            ClearTouch(*slot.plus);
            ClearTouch(*slot.minus);
            if (!row) return;
            if (steps) {
                Setting* setting = row->setting;
                menu->SetText(slot.stepsText, Label(*row));
                slot.plus->press = slot.plus->hold = [setting] { setting->Step(1); };
                slot.minus->press = slot.minus->hold = [setting] { setting->Step(-1); };
                return;
            }
            const bool shown = row->fixed || !row->active;
            menu->SetText(slot.normalText, Label(*row));
            if (slot.background >= 0) menu->SetActive(slot.background, shown);
            else menu->SetShown(slot.normal, shown);
            slot.button->press = [choice = *row] { Choose(choice); };
            slot.button->favourite = row->mod;
        }

        void FillCategories() {
            if (categorySlots.empty()) return;
            const std::vector<Row> rows = MainRows();
            const int count = PageCount(rows.size(), categorySlots.size());
            categoryPage = std::clamp(categoryPage, 0, count - 1);
            for (std::size_t i = 0; i < categorySlots.size(); ++i) {
                CategorySlot& slot = categorySlots[i];
                const std::size_t index = categoryPage * categorySlots.size() + i;
                const bool used = index < rows.size();
                menu->SetActive(slot.node, used);
                ClearTouch(*slot.button);
                if (!used) continue;
                menu->SetText(slot.text, rows[index].label);
                slot.button->press = [choice = rows[index]] { Choose(choice); };
            }
            menu->SetActive(categoryLast, count > 1);
            menu->SetActive(categoryNext, count > 1);
        }

        void Refresh() {
            nextRefresh = now + 0.2;
            std::vector<Row> rows = CurrentRows();
            if (category == Pages::kFavourites && rows.empty()) {
                category = categorySlots.empty() ? Pages::kMain : kHome;
                page = 0;
                history.clear();
                rows = CurrentRows();
            }
            page = std::clamp(page, 0, PageCount(rows.size(), slots.size()) - 1);
            for (std::size_t i = 0; i < slots.size(); ++i) {
                const std::size_t index = page * slots.size() + i;
                FillSlot(slots[i], index < rows.size() ? &rows[index] : nullptr);
            }
            FillCategories();
        }

        Touch* AddTouch(Touches& list, Model& model, int node, std::function<void()> press = {}) {
            if (node < 0) throw std::runtime_error("the theme is missing a button");
            auto touch = std::make_unique<Touch>();
            touch->model = &model;
            touch->node = node;
            touch->press = std::move(press);
            list.push_back(std::move(touch));
            return list.back().get();
        }

        void LoadButtons(const Pack::Theme& theme) {
            const int misc = theme.Find("MiscButtons");
            AddTouch(menuTouches, *menu, theme.Find(misc, "LastPage"), [] { TurnPage(-1); });
            AddTouch(menuTouches, *menu, theme.Find(misc, "NextPage"), [] { TurnPage(1); });
            AddTouch(menuTouches, *menu, theme.Find(misc, "Return"), Return);
            const int disconnect = theme.Find(misc, "Disconnect");
            if (disconnect >= 0) AddTouch(menuTouches, *menu, disconnect, Scene::Disconnect);
            const int search = theme.Find(misc, "Search");
            ownSearch = search >= 0;
            if (ownSearch) AddTouch(menuTouches, *menu, search, [] { OpenKeyboard(Typing::Search); });

            const int buttons = theme.Find("ModButtons");
            for (int i = 1;; ++i) {
                const int node = theme.Find(buttons, "Button" + std::to_string(i));
                if (node < 0) break;
                Slot slot;
                slot.normal = theme.Find(node, "NormalButton");
                slot.normalText = theme.Find(slot.normal, "TMP");
                slot.background = theme.canvas ? theme.Find(slot.normal, "Background") : -1;
                slot.steps = theme.Find(node, "IncrementalButton");
                slot.stepsText = theme.Find(slot.steps, "TMP");
                slot.button = AddTouch(menuTouches, *menu, slot.normal);
                slot.plus = AddTouch(menuTouches, *menu, theme.Find(slot.steps, "PlusButton"));
                slot.minus = AddTouch(menuTouches, *menu, theme.Find(slot.steps, "MinusButton"));
                slots.push_back(slot);
            }
            if (slots.empty()) throw std::runtime_error("the theme has no buttons");

            const int categories = theme.Find("CategoryButtons");
            for (int i = 1; categories >= 0; ++i) {
                CategorySlot slot;
                slot.node = theme.Find(categories, "Button" + std::to_string(i));
                if (slot.node < 0) break;
                slot.text = theme.Find(slot.node, "TMP");
                slot.button = AddTouch(menuTouches, *menu, slot.node);
                categorySlots.push_back(slot);
            }
            categoryLast = theme.Find(categories, "LastPage");
            categoryNext = theme.Find(categories, "NextPage");
            if (categoryLast >= 0) AddTouch(menuTouches, *menu, categoryLast, [] { TurnCategories(-1); });
            if (categoryNext >= 0) AddTouch(menuTouches, *menu, categoryNext, [] { TurnCategories(1); });
        }

        void LoadMenu() {
            menuTouches.clear();
            slots.clear();
            categorySlots.clear();
            menu.reset();
            menuTheme = Options::theme.Int();
            auto source = Pack::LoadTheme(Pack::NameFor(Options::theme.Text()));
            const Vector3 position(source->position[0], source->position[1], source->position[2]);
            const Quaternion rotation(source->rotation[0], source->rotation[1], source->rotation[2], source->rotation[3]);
            menu = std::make_unique<Model>(std::move(source), *anchor, position, rotation, 1.0f);
            const Pack::Theme& theme = menu->Theme();
            titleNode = theme.Find("Title");
            menu->SetText(titleNode, Title());
            versionNode = theme.Find("Version");
            LoadButtons(theme);

            if (category.empty()) category = Pages::Remembered();
            if (category == Pages::kMain && !categorySlots.empty()) {
                category = kHome;
                history.clear();
            }
            pageMemory.clear();
            if (category == Pages::kThemes) page = menuTheme / static_cast<int>(slots.size());
            Refresh();
        }

        void ShowTyped() {
            keyboard->SetText(keyboard->Theme().Find("KeyboardBase/TypedText"), typed.empty() ? kNothingTyped : typed);
            for (const auto& [node, letter] : letterKeys) keyboard->SetText(node, capsLock != shift ? Upper(letter) : letter);
        }

        void Begin(Phase next) {
            phase = next;
            phaseStart = now;
        }

        void PressKey(const std::string& key) {
            const bool shifted = shift;
            if (key == "esc" || key == "enter") {
                if (key == "enter" && typing == Typing::Name && !typed.empty()) asking.done(typed);
                typing = Typing::None;
                wanted = false;
                return;
            }
            if (key == "backspace") {
                if (!typed.empty()) typed.pop_back();
            } else if (key == "caps lock") {
                capsLock = !capsLock;
            } else if (key == "shift") {
                shift = !shift;
            } else if (typed.size() < 30) {
                typed += key == "space" ? " " : key == "tab" ? "   " : capsLock != shift ? Upper(key) : key;
            }
            if (shifted) shift = false;
            ShowTyped();
            if (typing != Typing::Search) return;
            query = typed;
            page = 0;
            Refresh();
        }

        void BuildKeyboard() {
            auto source = Pack::LoadTheme("keyboard");
            Pack::Recolour(*source, "KeyboardMainMaterial", MainColour());
            Pack::Recolour(*source, "KeyboardSecondaryMaterial", SecondColour());
            keyTouches.clear();
            letterKeys.clear();
            keyboard = std::make_unique<Model>(std::move(source), *anchor, Vector3(-0.12f, 0.0f, menu->Theme().keyboardHeight), Scene::Euler(0, 250, 270), 0.3f);
            const Pack::Theme& theme = keyboard->Theme();
            for (int node = 0; node < static_cast<int>(theme.nodes.size()); ++node) {
                const int text = theme.Find(node, "TMP");
                if (!theme.nodes[node].touchable || text < 0) continue;
                std::string key = Lower(theme.texts[theme.nodes[text].text].text);
                key.erase(0, key.find_first_not_of(" \n"));
                key.erase(key.find_last_not_of(" \n") + 1);
                if (key.size() == 1 && std::isalpha(static_cast<unsigned char>(key[0]))) letterKeys.emplace_back(text, key);
                AddTouch(keyTouches, *keyboard, node, [key] { PressKey(key); });
            }
        }

        void PlaceInFront(float distance, Vector3& position, Quaternion& rotation) {
            const Pose body = Scene::BodyPose();
            const Vector3 forward = Scene::Turn(body.rotation, {0, 0, 1});
            position = body.position + forward * distance + Vector3(0, 0.2f, 0);
            rotation = Scene::Look(forward) * Scene::Euler(270, 180, 90);
        }

        void OpenKeyboard(Typing purpose) {
            typing = purpose;
            typed.clear();
            capsLock = false;
            shift = false;
            if (purpose == Typing::Search) SetCategory(kSearch);
            Vector3 position;
            Quaternion rotation;
            PlaceInFront(0.5f, position, rotation);
            anchor->Detach();
            anchor->SetWorld(position, rotation);
            detached = true;
            gliding = false;
            trailReady = false;
            if (!keyboard) BuildKeyboard();
            ShowTyped();
        }

        void FollowBody(float delta) {
            Vector3 target;
            Quaternion facing;
            PlaceInFront(0.7f, target, facing);
            const Pose place = anchor->World();
            Vector3 position = place.position;
            Quaternion rotation = place.rotation;
            if (Vector3::Distance(position, target) > 2.0f) gliding = true;
            position.y = Mix(position.y, target.y, std::min(delta * 1.5f, 1.0f));
            if (gliding) {
                const float t = std::min(delta * 6.0f, 1.0f);
                position = Vector3::Lerp(position, target, t);
                rotation = Scene::Blend(rotation, facing, t);
                gliding = Vector3::Distance(position, target) >= 0.05f;
            }
            anchor->SetWorld(position, rotation);
        }

        void PlaceOnHand() {
            const float side = attachedLeft ? 1.0f : -1.0f;
            const Quaternion base = attachedLeft ? Scene::Euler(315, 345, 180) : Scene::Euler(315, 15, 0);
            const Quaternion tilt = Scene::Euler(Options::handTilt.Float(), Options::handTurn.Float(), Options::handRoll.Float());
            const Vector3 moved(Options::handX.Float() * side, Options::handY.Float(), Options::handZ.Float());
            anchor->SetLocal(Vector3(0.06f * side, 0.05f, 0.06f) + moved, base * tilt);
        }

        Vector3 PointerOffset(bool left) {
            constexpr float places[][3] = {{0.0f, -0.01f, 0.13f}, {-0.01f, -0.09f, 0.02f}, {0.0f, 0.015f, 0.125f}};
            const float* place = places[Options::pointerPosition.Int()];
            return {left ? -place[0] : place[0], place[1], place[2]};
        }

        bool PointerIsLeft(int pointer) { return pointer == 0 ? !attachedLeft : attachedLeft; }

        void Attach() {
            attachedLeft = !Options::rightHanded.On();
            anchor->Attach(attachedLeft);
            for (int i = 0; i < 2; ++i) pointers[i]->Attach(PointerIsLeft(i));
            detached = false;
            trailReady = false;
        }

        void Discard() {
            keyTouches.clear();
            letterKeys.clear();
            menuTouches.clear();
            slots.clear();
            categorySlots.clear();
            keyboard.reset();
            menu.reset();
            for (auto& pointer : pointers) pointer.reset();
            anchor.reset();
            menuTheme = -1;
            phase = Phase::Closed;
            typing = Typing::None;
            wanted = false;
            detached = false;
        }

        bool Alive() {
            const auto alive = [](const auto& object) { return object && object->Alive(); };
            return alive(anchor) && alive(menu) && alive(pointers[0]) && alive(pointers[1]) && (!keyboard || keyboard->Alive());
        }

        void Prepare() {
            if (anchor && !Alive()) {
                const bool reopen = wanted;
                Discard();
                wanted = reopen;
            }
            if (!anchor) {
                anchor = std::make_unique<Holder>(false);
                for (auto& pointer : pointers) pointer = std::make_unique<Holder>(true);
                Attach();
                anchor->SetActive(false);
                for (auto& pointer : pointers) pointer->SetActive(false);
            }
            if (menuTheme != Options::theme.Int()) LoadMenu();
        }

        int AnimationKind() {
            constexpr int kinds[] = {5, 0, 1, 6, 7, 8, 9};
            return kinds[Options::openAnimation.Int()];
        }

        float Duration(int kind) { return kind == 5 ? 0.0f : kind == 1 ? 0.16f : kind >= 6 ? 0.18f : 0.1f; }

        float Pop(float t, bool opening) {
            if (opening) return t < 0.7f ? Mix(0.0f, 1.12f, Smooth(t / 0.7f)) : Mix(1.12f, 1.0f, Smooth((t - 0.7f) / 0.3f));
            return t < 0.25f ? Mix(1.0f, 1.08f, Smooth(t / 0.25f)) : Mix(1.08f, 0.0f, Smooth((t - 0.25f) / 0.75f));
        }

        void ApplySize(float t, bool opening) {
            constexpr float kTiny = 0.0001f;
            const float seen = opening ? Smooth(t) : 1.0f - Smooth(t);
            float size = 1.0f;
            Vector3 shape(1, 1, 1);
            switch (AnimationKind()) {
                case 0: size = seen; break;
                case 1: size = Pop(t, opening); break;
                case 6: shape.x = Mix(0.025f, 1.0f, seen); break;
                case 7: shape.y = Mix(0.025f, 1.0f, seen); break;
                case 8: shape = {Mix(1.3f, 1.0f, seen), Mix(0.04f, 1.0f, seen), 1.0f}; break;
                case 9: shape = {Mix(0.04f, 1.0f, seen), Mix(1.3f, 1.0f, seen), 1.0f}; break;
                default: size = opening ? 1.0f : 0.0f; break;
            }
            anchor->SetScale(Options::menuSize.Float() * std::max(size, kTiny));
            menu->SetRootScale(shape);
            pointers[0]->SetScale(Options::pointerSize.Float() * 0.002f * std::max(seen, kTiny));
        }

        void StepPhase() {
            if (phase == Phase::Closed && wanted) {
                if (attachedLeft == Options::rightHanded.On()) {
                    Attach();
                    PlaceOnHand();
                }
                for (auto& pointer : pointers) pointer->SetColour(MainColour());
                anchor->SetActive(true);
                pointers[0]->SetActive(true);
                Refresh();
                StartTransition();
                trailReady = false;
                titleStart = now + Duration(AnimationKind());
                Sound::MenuOpened();
                Begin(Phase::Opening);
            } else if (phase == Phase::Open && !wanted) {
                Sound::MenuClosed();
                Begin(Phase::Closing);
            }
            if (phase == Phase::Closed) return;
            if (phase == Phase::Open) {
                ApplySize(1.0f, true);
                return;
            }
            const float duration = Duration(AnimationKind());
            const float t = duration <= 0.0f ? 1.0f : std::min(static_cast<float>(now - phaseStart) / duration, 1.0f);
            const bool opening = phase == Phase::Opening;
            ApplySize(t, opening);
            if (t < 1.0f) return;
            Begin(opening ? Phase::Open : Phase::Closed);
            if (opening) return;
            anchor->SetActive(false);
            for (auto& pointer : pointers) pointer->SetActive(false);
            keyTouches.clear();
            letterKeys.clear();
            keyboard.reset();
            typing = Typing::None;
            Attach();
        }

        void AnimateTitle() {
            const std::string title = Title();
            const auto letters = static_cast<float>(title.size());
            const float start = std::max(static_cast<float>(now - titleStart), 0.0f);
            const int kind = Options::titleAnimation.Int();
            float alpha = 1.0f;
            float count = letters;
            if (kind == 1 || kind == 3) {
                const float in = kind == 1 ? 0.2f : 0.075f;
                const float out = kind == 1 ? 0.1f : 0.05f;
                const float typing = (letters + 1.0f) * in;
                const float t = std::fmod(start, typing + 2.0f + (letters + 1.0f) * out + (kind == 1 ? 0.5f : 0.4f));
                if (t < typing) count = std::floor(t / in);
                else if (t > typing + 2.0f) count = letters - std::floor((t - typing - 2.0f) / out);
            } else if (kind == 2) {
                const float t = std::fmod(start, 3.15f);
                alpha = t < 0.45f ? Smooth(t / 0.45f) : t < 2.45f ? 1.0f : 1.0f - Smooth((t - 2.45f) / 0.35f);
            } else if (kind == 4) {
                alpha = Mix(0.45f, 1.0f, (std::sin(start * 3.0f) + 1.0f) * 0.5f);
            }
            auto cut = static_cast<std::size_t>(std::clamp(count, 0.0f, letters));
            while (cut < title.size() && (static_cast<unsigned char>(title[cut]) & 0xC0) == 0x80) ++cut;
            menu->SetAlpha(titleNode, alpha);
            if (kind == 1) menu->SetText(titleNode, title.substr(0, cut));
            else menu->SetText(titleNode, title, kind == 3 ? static_cast<int>(cut) : -1);
        }

        float PressScale(const Touch& touch) {
            if (!Options::animateButtons.On()) return 1.0f;
            struct Step {
                float scale;
                float duration;
            };
            const float grow = touch.quick ? 0.015f : 0.055f;
            const float shrink = touch.quick ? 0.025f : 0.08f;
            std::vector<Step> steps;
            switch (Options::pressAnimation.Int()) {
                case 1: steps = {{0.92f, grow}, {1.0f, shrink}}; break;
                case 2: steps = {{1.1f, grow}, {0.96f, shrink * 0.55f}, {1.0f, shrink * 0.45f}}; break;
                case 3: steps = {{1.06f, grow * 0.65f}, {0.96f, grow * 0.65f}, {1.025f, shrink * 0.45f}, {1.0f, shrink * 0.55f}}; break;
                default: steps = {{1.08f, grow}, {1.0f, shrink}}; break;
            }
            float t = static_cast<float>(now - touch.animated);
            float scale = 1.0f;
            for (const Step& step : steps) {
                if (t < step.duration) return Mix(scale, step.scale, Smooth(t / step.duration));
                t -= step.duration;
                scale = step.scale;
            }
            return 1.0f;
        }

        void AnimateButtons() {
            constexpr float durations[] = {0.18f, 0.12f, 0.075f};
            constexpr float delays[] = {0.075f, 0.045f, 0.025f};
            const int speed = Options::transitionSpeed.Int();
            const int kind = Options::animateButtons.On() ? Options::transition.Int() : 4;
            std::map<int, float> shrunk;
            int order = 0;
            for (const Slot& slot : slots) {
                const bool steps = static_cast<bool>(slot.plus->press);
                if (!steps && !slot.button->press) continue;
                const int node = steps ? slot.steps : slot.normal;
                const float elapsed = static_cast<float>(now - transitionStart) - delays[speed] * static_cast<float>(order++);
                const float t = kind == 4 || kind == 0 ? 1.0f : Smooth(elapsed / durations[speed]);
                menu->SetActive(node, kind == 4 || elapsed >= 0.0f);
                menu->SetOffset(node, {0, kind == 1 || kind == 3 ? kSlide * (1.0f - t) : 0.0f, 0});
                const float scale = kind == 2 || kind == 3 ? t : 1.0f;
                if (steps) menu->SetScale(node, scale);
                else shrunk[node] = scale;
            }
            for (const Touches* list : {&menuTouches, &keyTouches}) {
                for (const auto& touch : *list) {
                    const auto found = list == &menuTouches ? shrunk.find(touch->node) : shrunk.end();
                    touch->model->SetScale(touch->node, PressScale(*touch) * (found == shrunk.end() ? 1.0f : found->second));
                }
            }
        }

        bool TryPress(Touch& touch, int pointer) {
            if (!touch.press || now - lastPress < 0.1 || now - touch.pressed < 0.3) return false;
            lastPress = now;
            touch.pressed = now;
            touch.animated = now;
            touch.quick = false;
            if (pointer == 0 && gripHeld && touch.favourite) {
                touch.favourite->favourite = !touch.favourite->favourite.load();
                Config::MarkDirty();
                nextRefresh = now + 0.16;
                return true;
            }
            const std::function<void()> press = touch.press;
            press();
            Scene::Vibrate(PointerIsLeft(pointer), Options::haptics.Float(), 0.1f);
            Sound::Pressed();
            nextRefresh = std::min(nextRefresh, now + 0.02);
            return true;
        }

        void Hold(Touch& touch, int pointer) {
            touch.contact = now;
            if (touch.holder != pointer || !touch.hold || !Options::holdRepeat.On() || now < touch.nextHold) return;
            touch.nextHold = std::max(touch.nextHold + 0.1, now);
            touch.animated = now;
            touch.quick = true;
            const std::function<void()> hold = touch.hold;
            hold();
            nextRefresh = now;
        }

        void Feel(int pointer) {
            const bool left = PointerIsLeft(pointer);
            const Pose hand = Scene::HandPose(left);
            const Scene::Matrix world = anchor->World().World();
            const Vector3 point = hand.position + Scene::Turn(hand.rotation, PointerOffset(left) * hand.scale);
            const float radius = (pointer == 0 ? Options::pointerSize.Float() * 0.002f : 0.01f) * 0.5f * hand.scale;
            Vector3 local;
            if (!world.Inside(point, local)) return;
            constexpr float kJump = 0.25f;
            const bool jumped = !trailReady || Vector3::Distance(world.Point(trail[pointer]), point) > kJump;
            const Vector3 from = jumped ? local : trail[pointer];
            trail[pointer] = local;
            const float travelled = Vector3::Distance(world.Point(from), point);
            const int samples = std::clamp(static_cast<int>(std::ceil(travelled / std::max(radius, 0.001f))), 1, 10);

            Touch* entered = nullptr;
            for (const Touches* list : {&menuTouches, &keyTouches}) {
                for (const auto& touch : *list) {
                    bool inside = false;
                    for (int i = 1; i <= samples && !inside; ++i) {
                        const Vector3 at = world.Point(Vector3::Lerp(from, local, static_cast<float>(i) / static_cast<float>(samples)));
                        inside = touch->model->Touches(touch->node, world, at, radius);
                    }
                    const bool before = touch->inside[pointer];
                    touch->inside[pointer] = inside;
                    if (!touch->model->Visible(touch->node)) {
                        touch->holder = -1;
                    } else if (!inside) {
                        if (touch->holder == pointer && now - touch->contact > 0.1) touch->holder = -1;
                    } else {
                        if (!before && trailReady && !entered && touch->holder != pointer && touch->press) entered = touch.get();
                        Hold(*touch, pointer);
                    }
                }
            }
            if (!entered || !TryPress(*entered, pointer)) return;
            entered->holder = pointer;
            entered->nextHold = now + 0.7;
        }

        void ReadMenuButton(bool down) {
            const bool pressed = down && !buttonBefore;
            buttonBefore = down;
            if (typing != Typing::None) return;
            if (!Options::toggleMenu.On()) wanted = down;
            else if (pressed) wanted = !wanted;
        }
    }

    bool IsOpen() { return wanted || phase != Phase::Closed; }

    void Close() {
        if (anchor) Discard();
        wanted = false;
        buttonBefore = false;
    }

    void Tick(const Buttons& buttons) {
        now = Runtime::Now();
        const float delta = static_cast<float>(std::clamp(now - lastTick, 0.0, 0.1));
        lastTick = now;
        gripHeld = buttons.menuGrip;
        ReadMenuButton(buttons.menu);
        if (phase == Phase::Closed && !wanted) {
            if (anchor && !Alive()) Discard();
            return;
        }
        Prepare();
        if (detached) FollowBody(delta);
        else PlaceOnHand();
        for (int i = 0; i < 2; ++i) pointers[i]->SetLocal(PointerOffset(PointerIsLeft(i)), {0, 0, 0, 1});
        pointers[1]->SetScale(0.01f);
        StepPhase();
        if (phase == Phase::Closed) return;
        pointers[1]->SetActive(typing != Typing::None);
        if (phase == Phase::Open) {
            Feel(0);
            if (typing != Typing::None) Feel(1);
            trailReady = true;
        }
        if (now >= nextRefresh) Refresh();
        AnimateButtons();
        AnimateTitle();
        menu->SetText(versionNode, Version());
        menu->Animate(now);
    }
}
