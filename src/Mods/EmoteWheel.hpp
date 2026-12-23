#pragma once

#include "Scene.hpp"

#include <array>
#include <memory>
#include <string>

namespace Hamburbur {
    class EmoteWheel {
    public:
        static constexpr int kSlots = 8;

        explicit EmoteWheel(const std::array<float, 3>& colour, std::string nothing = "Stop");

        bool Alive() const { return holder.Alive() && model->Alive(); }
        void SetActive(bool active) { holder.SetActive(active); }
        void SetPlace(Scene::Vector3 position, Scene::Quaternion rotation, float scale);
        void SetPage(const std::string& title, const std::array<std::string, kSlots>& names);
        void Select(int slot);

    private:
        Scene::Holder holder;
        std::unique_ptr<Scene::Model> model;
        std::array<int, kSlots> marks{};
        std::array<int, kSlots> labels{};
        std::array<std::string, kSlots> names;
        std::string nothing;
        int title = -1;
        int middle = -1;
    };
}
