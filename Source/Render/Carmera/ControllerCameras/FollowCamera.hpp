#pragma once

#include <cmath>
#include <functional>
#include <utility>
#include "../BaseCamera/BaseCamera3D.hpp"

namespace RandomEngine::Render::Camera
{
    class FollowCamera : public BaseCamera3D
    {
    public:
        using ArmProbe = std::function<float(const Core::Math::Vec3f &socket, const Core::Math::Vec3f &direction, float max_length)>;

    protected:
        Core::Math::Vec3f target{0.f, 0.f, 0.f};
        Core::Math::Vec3f socket_offset{0.f, 1.6f, 0.f};
        Core::Math::Vec3f world_up{0.f, 1.f, 0.f};

        float arm_length = 6.f;
        float min_arm_length = 0.5f;
        float lag_speed = 8.f;

        float yaw_radians = 0.f;
        float pitch_radians = -0.35f;

        bool use_arm_rotation = true;

        Core::Math::Vec3f current_socket{0.f, 0.f, 0.f};
        ArmProbe probe;

    public:
        FollowCamera() = default;

        FollowCamera(const Core::Math::Vec3f &follow_target)
            : target(follow_target)
        {
            SnapToTarget();
        }

        virtual ~FollowCamera() = default;

        void SetTarget(const Core::Math::Vec3f &value) { target = value; }
        const Core::Math::Vec3f &GetTarget() const { return target; }

        void SetSocketOffset(const Core::Math::Vec3f &value) { socket_offset = value; }
        const Core::Math::Vec3f &GetSocketOffset() const { return socket_offset; }

        void SetWorldUp(const Core::Math::Vec3f &value) { world_up = Core::Math::Normalize(value); }

        void SetArmLength(float value)
        {
            arm_length = value > min_arm_length ? value : min_arm_length;
        }

        float GetArmLength() const { return arm_length; }

        void SetMinArmLength(float value)
        {
            min_arm_length = value > 0.01f ? value : 0.01f;
            SetArmLength(arm_length);
        }

        float GetMinArmLength() const { return min_arm_length; }

        void SetLagSpeed(float value) { lag_speed = value; }
        float GetLagSpeed() const { return lag_speed; }

        void SetArmRotation(const Core::Math::Vec2f &yaw_pitch)
        {
            yaw_radians = yaw_pitch.X();
            pitch_radians = yaw_pitch.Y();
            use_arm_rotation = true;
        }

        Core::Math::Vec2f GetArmRotation() const { return Core::Math::Vec2f{yaw_radians, pitch_radians}; }

        void AddArmRotation(const Core::Math::Vec2f &delta)
        {
            yaw_radians += delta.X();
            pitch_radians += delta.Y();
            use_arm_rotation = true;
        }

        void SetFollowTargetRotation(bool value) { use_arm_rotation = value; }
        bool IsFollowingTargetRotation() const { return use_arm_rotation; }

        void SetProbe(ArmProbe value) { probe = std::move(value); }
        void ClearProbe() { probe = nullptr; }

        Core::Math::Vec3f GetSocket() const
        {
            return target + socket_offset;
        }

        void SnapToTarget()
        {
            current_socket = GetSocket();
            ApplyIdeal(current_socket);
        }

        void Tick(float delta_seconds)
        {
            const Core::Math::Vec3f socket = GetSocket();
            const Core::Math::Vec3f desired = ComputeIdealPosition(socket);

            if (lag_speed <= 0.f || delta_seconds <= 0.f)
            {
                ApplyIdeal(socket);
                return;
            }

            const float blend = 1.f - std::exp(-lag_speed * delta_seconds);
            position = Core::Math::Lerp(position, desired, blend);
            current_socket = Core::Math::Lerp(current_socket, socket, blend);

            front = Core::Math::Normalize(current_socket - position);
            up = world_up;
        }

    protected:
        Core::Math::Vec3f ArmDirection() const
        {
            if (!use_arm_rotation)
            {
                const Core::Math::Vec3f current = Core::Math::Normalize(GetSocket() - position);
                if (Core::Math::LengthSquared(current) > 0.f)
                {
                    return current;
                }
            }

            const Core::Math::Mat3f orientation = Core::Math::Mat3f::MakeRotationY(yaw_radians) *
                                                  Core::Math::Mat3f::MakeRotationX(pitch_radians);
            return Core::Math::Normalize(orientation * Core::Math::Vec3f{0.f, 0.f, -1.f});
        }

        float ResolveArmLength(const Core::Math::Vec3f &socket, const Core::Math::Vec3f &direction) const
        {
            if (!probe)
            {
                return arm_length;
            }

            const float allowed = probe(socket, direction, arm_length);
            if (!(allowed > 0.f))
            {
                return min_arm_length;
            }
            return Core::Math::Clamp(allowed, min_arm_length, arm_length);
        }

        Core::Math::Vec3f ComputeIdealPosition(const Core::Math::Vec3f &socket)
        {
            const Core::Math::Vec3f direction = ArmDirection();
            const float length = ResolveArmLength(socket, -direction);
            return socket - direction * length;
        }

        void ApplyIdeal(const Core::Math::Vec3f &socket)
        {
            current_socket = socket;
            position = ComputeIdealPosition(socket);

            const Core::Math::Vec3f to_socket = Core::Math::Normalize(socket - position);
            if (Core::Math::LengthSquared(to_socket) > 0.f)
            {
                front = to_socket;
            }
            else
            {
                front = ArmDirection();
            }
            up = world_up;
        }

        void UpdateViewMatrix() override
        {
            if (Core::Math::LengthSquared(front) <= 0.f)
            {
                ApplyIdeal(GetSocket());
            }
            BaseCamera3D::UpdateViewMatrix();
        }
    };
}