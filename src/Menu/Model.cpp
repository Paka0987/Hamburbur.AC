#include "Scene.hpp"

#include <algorithm>
#include <cmath>

namespace Hamburbur::Scene {
    namespace {
        Vector3 Vec(const std::array<float, 3>& v) { return {v[0], v[1], v[2]}; }
    }

    Quaternion Euler(float x, float y, float z) {
        constexpr float kHalf = 3.14159265f / 360.0f;
        const Quaternion pitch(std::sin(x * kHalf), 0.0f, 0.0f, std::cos(x * kHalf));
        const Quaternion yaw(0.0f, std::sin(y * kHalf), 0.0f, std::cos(y * kHalf));
        const Quaternion roll(0.0f, 0.0f, std::sin(z * kHalf), std::cos(z * kHalf));
        return yaw * pitch * roll;
    }

    Vector3 Turn(Quaternion q, Vector3 v) {
        const Vector3 axis(q.x, q.y, q.z);
        const Vector3 twist = Vector3::Cross(axis, v) * 2.0f;
        return v + twist * q.w + Vector3::Cross(axis, twist);
    }

    Grip Grip::Between(const Pose& seen, const Pose& tracked) {
        constexpr float kSame = 0.999999f;
        Grip grip;
        const Quaternion turn = Quaternion(-seen.rotation.x, -seen.rotation.y, -seen.rotation.z, seen.rotation.w) * tracked.rotation;
        if (std::fabs(turn.w) < kSame) grip.turn = turn;
        const float size = seen.scale > 0.0001f ? tracked.scale / seen.scale : 1.0f;
        if (std::fabs(size - 1.0f) > 0.01f) grip.size = size;
        return grip;
    }

    Quaternion Look(Vector3 forward) {
        constexpr float kDegrees = 180.0f / 3.14159265f;
        const float flat = std::sqrt(forward.x * forward.x + forward.z * forward.z);
        return Euler(-std::atan2(forward.y, flat) * kDegrees, std::atan2(forward.x, forward.z) * kDegrees, 0.0f);
    }

    Quaternion Blend(Quaternion a, Quaternion b, float t) {
        const float side = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f ? -1.0f : 1.0f;
        const Quaternion q(a.x + (b.x * side - a.x) * t, a.y + (b.y * side - a.y) * t, a.z + (b.z * side - a.z) * t, a.w + (b.w * side - a.w) * t);
        const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        return {q.x / length, q.y / length, q.z / length, q.w / length};
    }

    Matrix Matrix::From(Vector3 position, Quaternion rotation, Vector3 scale) {
        Matrix matrix;
        matrix.x = Turn(rotation, {scale.x, 0, 0});
        matrix.y = Turn(rotation, {0, scale.y, 0});
        matrix.z = Turn(rotation, {0, 0, scale.z});
        matrix.origin = position;
        return matrix;
    }

    Matrix Matrix::operator*(const Matrix& child) const {
        const auto direction = [this](Vector3 v) { return x * v.x + y * v.y + z * v.z; };
        Matrix matrix;
        matrix.x = direction(child.x);
        matrix.y = direction(child.y);
        matrix.z = direction(child.z);
        matrix.origin = Point(child.origin);
        return matrix;
    }

    bool Matrix::Inside(Vector3 world, Vector3& local) const {
        const auto dot = [](Vector3 a, Vector3 b) {
            return static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y + static_cast<double>(a.z) * b.z;
        };
        const double volume = dot(x, Vector3::Cross(y, z));
        if (std::fabs(volume) < 1e-24) return false;
        const Vector3 offset = world - origin;
        local.x = static_cast<float>(dot(offset, Vector3::Cross(y, z)) / volume);
        local.y = static_cast<float>(dot(offset, Vector3::Cross(z, x)) / volume);
        local.z = static_cast<float>(dot(offset, Vector3::Cross(x, y)) / volume);
        return true;
    }

    Model::Model(std::unique_ptr<Pack::Theme> source, Holder& parent, Vector3 position, Quaternion rotation, float scale)
            : theme(std::move(source)) {
        Pack::Node& root = theme->nodes[0];
        root.position = {position.x, position.y, position.z};
        root.rotation = {rotation.x, rotation.y, rotation.z, rotation.w};
        for (float& value : root.scale) value *= scale;
        locals.resize(theme->nodes.size());
        for (std::size_t i = 0; i < locals.size(); ++i) {
            const Pack::Node& node = theme->nodes[i];
            locals[i].position = Vec(node.position);
            locals[i].scale = Vec(node.scale);
            locals[i].active = node.active;
            if (node.text >= 0) locals[i].text = theme->texts[node.text].text;
        }
        Build(parent);
    }

    void Model::SetRootScale(Vector3 factor) {
        const Vector3 next = Vec(theme->nodes[0].scale) * factor;
        if (next == locals[0].scale) return;
        locals[0].scale = next;
        PushLocal(0);
    }

    void Model::SetScale(int node, float factor) {
        const Vector3 next = Vec(theme->nodes[node].scale) * factor;
        if (next == locals[node].scale) return;
        locals[node].scale = next;
        PushLocal(node);
    }

    void Model::SetOffset(int node, Vector3 offset) {
        const Vector3 next = Vec(theme->nodes[node].position) + offset;
        if (next == locals[node].position) return;
        locals[node].position = next;
        PushLocal(node);
    }

    void Model::SetActive(int node, bool active) {
        if (node < 0 || locals[node].active == active) return;
        locals[node].active = active;
        PushActive(node);
    }

    void Model::SetShown(int node, bool shown) {
        if (node < 0 || locals[node].shown == shown) return;
        locals[node].shown = shown;
        PushShown(node);
    }

    void Model::SetText(int node, const std::string& text, int visible) {
        if (node < 0 || theme->nodes[node].text < 0) return;
        if (locals[node].text == text && locals[node].visible == visible) return;
        locals[node].text = text;
        locals[node].visible = visible;
        PushText(node);
    }

    void Model::SetAlpha(int node, float alpha) {
        if (node < 0 || locals[node].alpha == alpha) return;
        locals[node].alpha = alpha;
        PushAlpha(node);
    }

    bool Model::Visible(int node) const {
        for (; node >= 0; node = theme->nodes[node].parent) if (!locals[node].active) return false;
        return true;
    }

    Matrix Model::Place(int node) const {
        const Pack::Node& source = theme->nodes[node];
        const Quaternion rotation(source.rotation[0], source.rotation[1], source.rotation[2], source.rotation[3]);
        const Matrix own = Matrix::From(locals[node].position, rotation, locals[node].scale);
        return source.parent < 0 ? own : Place(source.parent) * own;
    }

    bool Model::Touches(int node, const Matrix& world, Vector3 point, float radius) const {
        const Pack::Node& source = theme->nodes[node];
        if (!source.touchable) return false;
        const Matrix place = world * Place(node);
        Vector3 local;
        if (!place.Inside(point, local)) return false;
        for (int axis = 0; axis < 3; ++axis) {
            const float half = std::fabs(source.extents[axis]) * 0.5f;
            local[axis] = std::clamp(local[axis], source.centre[axis] - half, source.centre[axis] + half);
        }
        return Vector3::Distance(place.Point(local), point) <= radius;
    }

    Model::TextMesh Model::BuildText(int node) const {
        const Local& local = locals[node];
        const Pack::Text& text = theme->texts[theme->nodes[node].text];
        const bool tinted = !text.tints.empty() && local.text == text.text;
        TextMesh mesh;
        for (const Pack::Quad& quad : Pack::Layout(text, theme->fonts[text.font], local.text)) {
            if (local.visible >= 0 && quad.letter >= local.visible) continue;
            const int first = static_cast<int>(mesh.positions.size());
            const auto [left, bottom, right, top] = quad.box;
            const auto [u0, v0, u1, v1] = quad.uv;
            for (const Vector3& corner : {Vector3(left, bottom, 0), Vector3(left, top, 0), Vector3(right, top, 0), Vector3(right, bottom, 0)}) {
                mesh.positions.push_back(corner);
            }
            mesh.uvs.push_back({u0, v0});
            mesh.uvs.push_back({u0, v1});
            mesh.uvs.push_back({u1, v1});
            mesh.uvs.push_back({u1, v0});
            for (const int corner : {2, 0, 1, 3}) {
                std::array<float, 4> colour = text.corners[corner];
                if (tinted) {
                    const auto& tint = text.tints[std::min(static_cast<std::size_t>(quad.letter), text.tints.size() - 1)];
                    for (int c = 0; c < 3; ++c) colour[c] *= tint[c];
                }
                mesh.colours.push_back(colour);
            }
            for (const int index : {0, 1, 2, 2, 3, 0}) mesh.triangles.push_back(first + index);
        }
        return mesh;
    }
}
