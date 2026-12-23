#include "Labels.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Scene.hpp"

#include <algorithm>
#include <exception>
#include <memory>
#include <vector>

namespace Hamburbur::Labels {
    using Scene::Quaternion;
    using Scene::Vector3;

    namespace {
        constexpr int kMost = 48;
        constexpr float kWidth = 14.0f;
        constexpr int kCentre = 2;
        constexpr int kMiddle = 512;
        constexpr double kIdle = 15.0;

        struct Wanted {
            std::uintptr_t key = 0;
            std::string text;
            Vector3 position;
            float size = 0.0f;
            std::array<float, 3> colour{};
            bool placed = false;
        };

        struct Slot {
            int node = 0;
            std::uintptr_t key = 0;
            bool used = false;
            std::array<float, 3> colour{1.0f, 1.0f, 1.0f};
        };

        struct Board {
            Scene::Holder holder{false};
            std::unique_ptr<Scene::Model> model;
            std::vector<Slot> slots;

            Board() {
                auto theme = Pack::LoadTheme(Pack::NameFor(Options::theme.Text()));
                theme->ramps.clear();
                theme->extras.clear();
                theme->meshes.clear();
                theme->texts.clear();
                theme->nodes.clear();
                const Pack::Font& font = theme->fonts[0];
                Pack::Text text;
                text.autoSize = true;
                text.horizontal = kCentre;
                text.vertical = kMiddle;
                text.unit = 1.0f / (font.ascent - font.descent);
                text.largest = 1.0f;
                text.rect = {-kWidth * 0.5f, -0.5f, kWidth * 0.5f, 0.5f};
                for (auto& corner : text.corners) corner = {1.0f, 1.0f, 1.0f, 1.0f};
                for (int i = 0; i <= kMost; ++i) {
                    Pack::Node node;
                    node.name = i == 0 ? "Labels" : "Label";
                    node.parent = i == 0 ? -1 : 0;
                    node.rotation = {0.0f, 0.0f, 0.0f, 1.0f};
                    node.scale = {1.0f, 1.0f, 1.0f};
                    if (i > 0) {
                        node.active = false;
                        node.text = i - 1;
                        theme->texts.push_back(text);
                        slots.push_back({i});
                    }
                    theme->nodes.push_back(node);
                }
                model = std::make_unique<Scene::Model>(std::move(theme), holder, Vector3(0.0f, 0.0f, 0.0f), Quaternion(0.0f, 0.0f, 0.0f, 1.0f), 1.0f);
                model->ShowThroughWalls();
            }

            bool Alive() const { return holder.Alive() && model->Alive(); }
        };

        std::vector<Wanted> wanted;
        std::unique_ptr<Board> board;
        double lastUse = 0.0;
        bool broken = false;

        void Place(Slot& slot, Wanted& label, Vector3 eyes, const Quaternion& back) {
            Scene::Model& model = *board->model;
            slot.key = label.key;
            slot.used = true;
            label.placed = true;
            model.SetText(slot.node, label.text);
            if (slot.colour != label.colour) model.SetTint(slot.node, label.colour);
            slot.colour = label.colour;
            model.SetScale(slot.node, label.size);
            model.SetOffset(slot.node, Scene::Turn(back, label.position - eyes));
            model.SetActive(slot.node, true);
        }

        void Show() {
            if (board && !board->Alive()) board.reset();
            if (!board) board = std::make_unique<Board>();
            ::Transform* head = Game::player->Head();
            const Vector3 eyes = head->GetPosition();
            const Quaternion facing = Scene::Look(head->GetForward());
            const Quaternion back(-facing.x, -facing.y, -facing.z, facing.w);
            board->holder.SetWorld(eyes, facing);
            for (Slot& slot : board->slots) {
                slot.used = false;
                const auto match = std::find_if(wanted.begin(), wanted.end(), [&](const Wanted& label) { return !label.placed && label.key == slot.key; });
                if (match != wanted.end()) Place(slot, *match, eyes, back);
            }
            auto next = wanted.begin();
            for (Slot& slot : board->slots) {
                if (slot.used) continue;
                next = std::find_if(next, wanted.end(), [](const Wanted& label) { return !label.placed; });
                if (next != wanted.end()) {
                    Place(slot, *next, eyes, back);
                } else {
                    slot.key = 0;
                    board->model->SetActive(slot.node, false);
                }
            }
        }
    }

    void Draw(std::uintptr_t key, const std::string& text, Vector3 position, float size, const std::array<float, 3>& colour) {
        if (!broken && !text.empty()) wanted.push_back({key, text, position, size, colour});
    }

    void Tick() {
        const double now = Runtime::Now();
        if (!wanted.empty()) lastUse = now;
        if (wanted.empty() && !board) return;
        try {
            if (now - lastUse > kIdle) board.reset();
            else Show();
        } catch (const std::exception& error) {
            board.reset();
            broken = true;
            Runtime::Notify("Names can't be shown", error.what());
        }
        wanted.clear();
    }
}
