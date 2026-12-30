#pragma once

#include <cmath>
#include "../BaseCamera/BaseCamera3D.hpp"

namespace RandomEngine::Render::Camera
{
    class TrackballCamera : public BaseCamera3D
    {
    protected:
        Core::Math::Vec3f pivot{0.f, 0.f, 0.f};
        float distance = 10.f;
        float min_distance = 0.1f;
        float max_distance = 10000.f;
        float roll_radians = 0.f;
        Core::Math::Mat3f orientation = Core::Math::Mat3f::MakeIdentity();

    public:
        TrackballCamera() = default;

        TrackballCamera(const Core::Math::Vec3f &focus, float radius)
            : pivot(focus), distance(radius)
        {
            RefreshFromState();
        }

        virtual ~TrackballCamera() = default;

        void SetPivot(const Core::Math::Vec3f &value)
        {
            pivot = value;
            RefreshFromState();
        }

        const Core::Math::Vec3f &GetPivot() const { return pivot; }

        void SetDistance(float value)
        {
            distance = Core::Math::Clamp(value, min_distance, max_distance);
            RefreshFromState();
        }

        float GetDistance() const { return distance; }

        void SetDistanceLimits(float min_value, float max_value)
        {
            min_distance = min_value;
            max_distance = max_value;
            SetDistance(distance);
        }

        void SetRoll(float radians)
        {
            roll_radians = radians;
            RefreshFromState();
        }

        float GetRoll() const { return roll_radians; }

        void SetOrientation(const Core::Math::Mat3f &value)
        {
            orientation = value;
            RefreshFromState();
        }

        const Core::Math::Mat3f &GetOrientation() const { return orientation; }

        void Rotate(const Core::Math::Vec2f &delta_radians)
        {
            orientation = orientation * Core::Math::Mat3f::MakeRotationY(-delta_radians.X());
            orientation = orientation * Core::Math::Mat3f::MakeRotationX(-delta_radians.Y());
            RefreshFromState();
        }

        void Roll(float delta_radians)
        {
            roll_radians += delta_radians;
            RefreshFromState();
        }

        void Pan(const Core::Math::Vec2f &delta)
        {
            const Core::Math::Vec3f axis_right = orientation * Core::Math::Vec3f{1.f, 0.f, 0.f};
            const Core::Math::Vec3f axis_up = orientation * Core::Math::Vec3f{0.f, 1.f, 0.f};
            pivot = pivot - axis_right * (delta.X() * distance) + axis_up * (delta.Y() * distance);
            RefreshFromState();
        }

        void Dolly(float amount)
        {
            SetDistance(distance * std::exp(-amount));
        }

        void Reset()
        {
            orientation = Core::Math::Mat3f::MakeIdentity();
            roll_radians = 0.f;
            RefreshFromState();
        }

    protected:
        void RefreshFromState()
        {
            const Core::Math::Vec3f axis_back = orientation * Core::Math::Vec3f{0.f, 0.f, 1.f};
            position = pivot + axis_back * distance;
            front = Core::Math::Normalize(pivot - position);

            Core::Math::Vec3f axis_up = orientation * Core::Math::Vec3f{0.f, 1.f, 0.f};
            if (roll_radians != 0.f)
            {
                const Core::Math::Vec3f axis_front = front;
                axis_up = axis_up * std::cos(roll_radians) + (axis_front ^ axis_up) * std::sin(roll_radians);
            }
            up = axis_up;
        }

        void UpdateViewMatrix() override
        {
            RefreshFromState();
            BaseCamera3D::UpdateViewMatrix();
        }
    };
}