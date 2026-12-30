#pragma once

#include <cmath>
#include "../BaseCamera/BaseCamera3D.hpp"

namespace RandomEngine::Render::Camera
{
    class FirstPersonCamera : public BaseCamera3D
    {
    protected:
        float yaw_radians = 0.f;
        float pitch_radians = 0.f;

        float move_speed = 4.f;
        float mouse_sensitivity = 0.002f;

        float min_pitch = -1.5533430f;
        float max_pitch = 1.5533430f;

        float ground_height = 0.f;
        float eye_height = 1.7f;

    public:
        FirstPersonCamera() = default;

        FirstPersonCamera(const Core::Math::Vec3f &eye_position, float yaw, float pitch)
            : yaw_radians(yaw), pitch_radians(pitch)
        {
            position = eye_position;
            ground_height = eye_position.Y() - eye_height;
            RefreshFromState();
        }

        virtual ~FirstPersonCamera() = default;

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

        void SetYawPitch(float yaw, float pitch)
        {
            yaw_radians = yaw;
            pitch_radians = Core::Math::Clamp(pitch, min_pitch, max_pitch);
            RefreshFromState();
        }

        void SetPitchLimits(float min_value, float max_value)
        {
            min_pitch = min_value;
            max_pitch = max_value;
            SetPitch(pitch_radians);
        }

        void SetMouseSensitivity(float value) { mouse_sensitivity = value; }
        float GetMouseSensitivity() const { return mouse_sensitivity; }

        void SetMoveSpeed(float value) { move_speed = value; }
        float GetMoveSpeed() const { return move_speed; }

        void SetEyeHeight(float value)
        {
            eye_height = value;
            SetGroundHeight(ground_height);
        }

        float GetEyeHeight() const { return eye_height; }

        void SetGroundHeight(float value)
        {
            ground_height = value;
            position.Y() = ground_height + eye_height;
            RefreshFromState();
        }

        float GetGroundHeight() const { return ground_height; }

        void Look(const Core::Math::Vec2f &mouse_delta)
        {
            yaw_radians -= mouse_delta.X() * mouse_sensitivity;
            SetPitch(pitch_radians - mouse_delta.Y() * mouse_sensitivity);
        }

        void Move(const Core::Math::Vec2f &planar_input, float delta_seconds)
        {
            if (Core::Math::LengthSquared(planar_input) <= 0.f)
            {
                return;
            }

            const Core::Math::Vec3f axis_forward{
                -std::sin(yaw_radians), 0.f, -std::cos(yaw_radians)};
            const Core::Math::Vec3f axis_right{
                std::cos(yaw_radians), 0.f, -std::sin(yaw_radians)};

            const float scale = move_speed * delta_seconds;
            position = position + axis_right * (planar_input.X() * scale) +
                       axis_forward * (planar_input.Y() * scale);
            position.Y() = ground_height + eye_height;
            RefreshFromState();
        }

    protected:
        void RefreshFromState()
        {
            const Core::Math::Mat3f orientation = Core::Math::Mat3f::MakeRotationY(yaw_radians) *
                                                  Core::Math::Mat3f::MakeRotationX(pitch_radians);
            front = orientation * Core::Math::Vec3f{0.f, 0.f, -1.f};
            up = Core::Math::Vec3f{0.f, 1.f, 0.f};
        }

        void UpdateViewMatrix() override
        {
            RefreshFromState();
            BaseCamera3D::UpdateViewMatrix();
        }
    };
}