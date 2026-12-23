#pragma once

#include "Pack.hpp"

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Quaternion.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <memory>
#include <string>
#include <vector>

namespace Hamburbur::Scene {
    using BNM::Structures::Unity::Quaternion;
    using BNM::Structures::Unity::Vector3;

    Quaternion Euler(float x, float y, float z);
    Quaternion Look(Vector3 forward);
    Quaternion Blend(Quaternion from, Quaternion to, float t);
    Vector3 Turn(Quaternion rotation, Vector3 vector);

    struct Matrix {
        Vector3 x{1, 0, 0};
        Vector3 y{0, 1, 0};
        Vector3 z{0, 0, 1};
        Vector3 origin{0, 0, 0};

        static Matrix From(Vector3 position, Quaternion rotation, Vector3 scale);
        Vector3 Point(Vector3 local) const { return x * local.x + y * local.y + z * local.z + origin; }
        Matrix operator*(const Matrix& child) const;
        bool Inside(Vector3 world, Vector3& local) const;
    };

    struct Pose {
        Vector3 position{0, 0, 0};
        Quaternion rotation{0, 0, 0, 1};
        float scale = 1.0f;

        Matrix World() const { return Matrix::From(position, rotation, {scale, scale, scale}); }
    };

    struct Grip {
        Quaternion turn{0, 0, 0, 1};
        float size = 1.0f;

        static Grip Between(const Pose& seen, const Pose& tracked);
        Vector3 Place(Vector3 position) const { return Turn(turn, position) * size; }
    };

    Pose HandPose(bool left);
    Pose BodyPose();
    void Vibrate(bool left, float strength, float seconds);
    void Disconnect();

    class Holder {
    public:
        explicit Holder(bool sphere);
        ~Holder();
        Holder(const Holder&) = delete;
        Holder& operator=(const Holder&) = delete;

        bool Alive() const;
        void Attach(bool left);
        void Detach();
        void SetLocal(Vector3 position, Quaternion rotation);
        void SetScale(float scale);
        void SetWorld(Vector3 position, Quaternion rotation);
        void SetActive(bool active);
        void SetColour(const std::array<float, 3>& colour);
        Pose World() const;

        struct Body;
        std::unique_ptr<Body> body;
    };

    class Model {
    public:
        struct Local {
            Vector3 position;
            Vector3 scale;
            bool active = true;
            bool shown = true;
            std::string text;
            float alpha = 1.0f;
            int visible = -1;
        };

        struct TextMesh {
            std::vector<Vector3> positions;
            std::vector<std::array<float, 2>> uvs;
            std::vector<std::array<float, 4>> colours;
            std::vector<int> triangles;
        };

        Model(std::unique_ptr<Pack::Theme> source, Holder& parent, Vector3 position, Quaternion rotation, float scale);
        ~Model();
        Model(const Model&) = delete;
        Model& operator=(const Model&) = delete;

        bool Alive() const;
        void SetRootScale(Vector3 factor);
        void SetScale(int node, float factor);
        void SetOffset(int node, Vector3 offset);
        void SetActive(int node, bool active);
        void SetShown(int node, bool shown);
        void SetText(int node, const std::string& text, int visible = -1);
        void SetAlpha(int node, float alpha);
        void SetTint(int node, const std::array<float, 3>& colour);
        void ShowThroughWalls();
        void Animate(double time);

        bool Visible(int node) const;
        bool Touches(int node, const Matrix& world, Vector3 point, float radius) const;
        Matrix Place(int node) const;
        TextMesh BuildText(int node) const;
        const Pack::Theme& Theme() const { return *theme; }
        const Local& State(int node) const { return locals[node]; }

    private:
        void Build(Holder& parent);
        void PushLocal(int node);
        void PushActive(int node);
        void PushShown(int node);
        void PushText(int node);
        void PushAlpha(int node);

        std::unique_ptr<Pack::Theme> theme;
        std::vector<Local> locals;
        struct Body;
        std::shared_ptr<Body> body;
    };
}
