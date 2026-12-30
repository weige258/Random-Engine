#pragma once

#include <cmath>
#include "../BaseCamera/BaseCamera3D.hpp"

namespace RandomEngine::Render::Camera
{
    class FreeFlyCamera : public BaseCamera3D
    {
    protected:
        float yaw_radians = 0.f;
        float pitch_radians = 0.f;
        float roll_radians = 0.f;

        float move_speed = 6.f;
        float boost_multiplier = 3.f;
        bool boosting = false;
        float mouse_sensitivity = 0.002f;

        float min_pitch = -1.5533430f;
        float max_pitch = 1.5533430f;

    public:
        FreeFlyCamera() = default;

        FreeFlyCamera(const Core::Math::Vec3f &start_position, float yaw, float pitch)
            : yaw_radians(yaw), pitch_radians(pitch)
        {
            position = start_position;
            RefreshFromState();
        }

        virtual ~FreeFlyCamera() = default;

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

        void SetRoll(float radians)
        {
            roll_radians = radians;
            RefreshFromState();
        }

        float GetRoll() const { return roll_radians; }

        void SetYawPitchRoll(float yaw, float pitch, float roll)
        {
            yaw_radians = yaw;
            pitch_radians = Core::Math::Clamp(pitch, min_pitch, max_pitch);
            roll_radians = roll;
            RefreshFromState();
        }

        void SetMouseSensitivity(float value) { mouse_sensitivity = value; }
        float GetMouseSensitivity() const { return mouse_sensitivity; }

        void SetMoveSpeed(float value) { move_speed = value; }
        float GetMoveSpeed() const { return move_speed; }

        void SetBoostMultiplier(float value) { boost_multiplier = value; }
        void SetBoosting(bool value) { boosting = value; }
        bool IsBoosting() const { return boosting; }

        void Look(const Core::Math::Vec2f &mouse_delta)
        {
            yaw_radians -= mouse_delta.X() * mouse_sensitivity;
            SetPitch(pitch_radians - mouse_delta.Y() * mouse_sensitivity);
        }

        void AddRotation(const Core::Math::Vec3f &delta_radians)
        {
            yaw_radians += delta_radians.X();
            pitch_radians = Core::Math::Clamp(pitch_radians + delta_radians.Y(), min_pitch, max_pitch);
            roll_radians += delta_radians.Z();
            RefreshFromState();
        }

        void Move(const Core::Math::Vec3f &local_input, float delta_seconds)
        {
            if (Core::Math::LengthSquared(local_input) <= 0.f)
            {
                return;
            }

            const Core::Math::Vec3f axis_right = orientation_matrix * Core::Math::Vec3f{1.f, 0.f, 0.f};
            const Core::Math::Vec3f axis_up = orientation_matrix * Core::Math::Vec3f{0.f, 1.f, 0.f};
            const Core::Math::Vec3f axis_forward = orientation_matrix * Core::Math::Vec3f{0.f, 0.f, -1.f};

            const float scale = move_speed * delta_seconds * (boosting ? boost_multiplier : 1.f);
            position = position + axis_right * (local_input.X() * scale) +
                       axis_up * (local_input.Y() * scale) +
                       axis_forward * (local_input.Z() * scale);
            RefreshFromState();
        }

        void MoveForward(float amount, float delta_seconds)
        {
            Move(Core::Math::Vec3f{0.f, 0.f, amount}, delta_seconds);
        }

        void MoveRight(float amount, float delta_seconds)
        {
            Move(Core::Math::Vec3f{amount, 0.f, 0.f}, delta_seconds);
        }

        void MoveUp(float amount, float delta_seconds)
        {
            Move(Core::Math::Vec3f{0.f, amount, 0.f}, delta_seconds);
        }

    protected:
        Core::Math::Mat3f orientation_matrix = Core::Math::Mat3f::MakeIdentity();

        void RefreshFromState()
        {
            orientation_matrix = Core::Math::Mat3f::MakeRotationY(yaw_radians) *
                                 Core::Math::Mat3f::MakeRotationX(pitch_radians) *
                                 Core::Math::Mat3f::MakeRotationZ(roll_radians);

            front = orientation_matrix * Core::Math::Vec3f{0.f, 0.f, -1.f};
            up = orientation_matrix * Core::Math::Vec3f{0.f, 1.f, 0.f};
        }

        void UpdateViewMatrix() override
        {
            RefreshFromState();
            BaseCamera3D::UpdateViewMatrix();
        }
    };
}