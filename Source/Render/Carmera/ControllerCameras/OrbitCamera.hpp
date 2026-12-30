#pragma once

#include <cmath>
#include "../BaseCamera/BaseCamera3D.hpp"

namespace RandomEngine::Render::Camera
{
    class OrbitCamera : public BaseCamera3D
    {
    protected:
        Core::Math::Vec3f target{0.f, 0.f, 0.f};
        Core::Math::Vec3f world_up{0.f, 1.f, 0.f};

        float yaw_radians = 0.f;
        float pitch_radians = 0.5235988f;
        float distance = 10.f;

        float min_distance = 0.1f;
        float max_distance = 10000.f;
        float min_pitch = -1.5533430f;
        float max_pitch = 1.5533430f;

        float auto_rotate_speed = 0.f;

    public:
        OrbitCamera() = default;

        OrbitCamera(const Core::Math::Vec3f &focus, float radius)
            : target(focus), distance(radius)
        {
            RefreshFromState();
        }

        virtual ~OrbitCamera() = default;

        void SetTarget(const Core::Math::Vec3f &value)
        {
            target = value;
            RefreshFromState();
        }

        const Core::Math::Vec3f &GetTarget() const { return target; }

        void SetWorldUp(const Core::Math::Vec3f &value)
        {
            world_up = Core::Math::Normalize(value);
            RefreshFromState();
        }

        void SetYaw(float radians)
        {
            yaw_radians = radians;
            RefreshFromState();
        }

        float GetYaw() const { return yaw_radians; }

        void SetPitch(float radians)
        {
            pitch_radians = Core::Math::Clamp(radians, min_pitch, max_pitch);
            RefreshFromState();
        }

        float GetPitch() const { return pitch_radians; }

        void SetPitchLimits(float min_value, float max_value)
        {
            min_pitch = min_value;
            max_pitch = max_value;
            SetPitch(pitch_radians);
        }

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

        void SetAutoRotateSpeed(float radians_per_second) { auto_rotate_speed = radians_per_second; }
        float GetAutoRotateSpeed() const { return auto_rotate_speed; }

        void Orbit(const Core::Math::Vec2f &delta_radians)
        {
            yaw_radians -= delta_radians.X();
            SetPitch(pitch_radians - delta_radians.Y());
        }

        void Zoom(float amount)
        {
            SetDistance(distance * std::exp(-amount));
        }

        void Pan(const Core::Math::Vec2f &delta)
        {
            const Core::Math::Vec3f axis_right = Core::Math::Normalize(front ^ world_up);
            const Core::Math::Vec3f axis_up = Core::Math::Normalize(axis_right ^ front);
            target = target - axis_right * (delta.X() * distance) + axis_up * (delta.Y() * distance);
            RefreshFromState();
        }

        void Tick(float delta_seconds)
        {
            if (auto_rotate_speed != 0.f)
            {
                yaw_radians += auto_rotate_speed * delta_seconds;
                RefreshFromState();
            }
        }

    protected:
        void RefreshFromState()
        {
            const float cp = std::cos(pitch_radians);
            const Core::Math::Vec3f offset{
                cp * std::sin(yaw_radians),
                std::sin(pitch_radians),
                cp * std::cos(yaw_radians)};

            position = target + offset * distance;
            front = Core::Math::Normalize(target - position);
            up = world_up;
        }

        void UpdateViewMatrix() override
        {
            RefreshFromState();
            BaseCamera3D::UpdateViewMatrix();
        }
    };
}