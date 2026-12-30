#pragma once

#include <cmath>
#include "../BaseCamera/BaseCamera3D.hpp"

namespace RandomEngine::Render::Camera
{
    class IsometricCamera : public BaseCamera3D
    {
    protected:
        Core::Math::Vec3f focus{0.f, 0.f, 0.f};

        float yaw_radians = 0.7853982f;
        float elevation_radians = 0.6154797f;
        float distance = 20.f;

        float ortho_size = 8.f;
        float min_ortho_size = 0.1f;
        float max_ortho_size = 10000.f;

        float near_clip = 0.1f;
        float far_clip = 200.f;

        bool snap_rotation = true;
        float rotation_step = 1.5707963f;

    public:
        IsometricCamera() = default;

        IsometricCamera(const Core::Math::Vec3f &center, float half_height)
            : focus(center), ortho_size(half_height)
        {
            RefreshFromState();
        }

        virtual ~IsometricCamera() = default;

        void SetFocus(const Core::Math::Vec3f &value)
        {
            focus = value;
            RefreshFromState();
        }

        const Core::Math::Vec3f &GetFocus() const { return focus; }

        void SetYaw(float radians)
        {
            yaw_radians = radians;
            RefreshFromState();
        }

        float GetYaw() const { return yaw_radians; }

        void SetElevation(float radians)
        {
            elevation_radians = Core::Math::Clamp(radians, -1.5533430f, 1.5533430f);
            RefreshFromState();
        }

        float GetElevation() const { return elevation_radians; }

        void SetDistance(float value)
        {
            distance = value > 0.1f ? value : 0.1f;
            RefreshFromState();
        }

        float GetDistance() const { return distance; }

        void SetOrthoSize(float half_height)
        {
            ortho_size = Core::Math::Clamp(half_height, min_ortho_size, max_ortho_size);
        }

        float GetOrthoSize() const { return ortho_size; }

        void SetZoom(float amount)
        {
            SetOrthoSize(ortho_size * std::exp(-amount));
        }

        void SetClipPlanes(float near_value, float far_value)
        {
            near_clip = near_value;
            far_clip = far_value;
        }

        void SetSnapRotation(bool value) { snap_rotation = value; }
        void SetRotationStep(float radians) { rotation_step = radians > 1e-4f ? radians : 1e-4f; }

        void Rotate(float delta_radians)
        {
            yaw_radians += delta_radians;
            if (snap_rotation)
            {
                yaw_radians = std::round(yaw_radians / rotation_step) * rotation_step;
            }
            RefreshFromState();
        }

        void RotateLeft() { Rotate(rotation_step); }
        void RotateRight() { Rotate(-rotation_step); }

    protected:
        void RefreshFromState()
        {
            const float ce = std::cos(elevation_radians);
            const Core::Math::Vec3f offset{
                ce * std::sin(yaw_radians),
                std::sin(elevation_radians),
                ce * std::cos(yaw_radians)};

            position = focus + offset * distance;
            front = Core::Math::Normalize(focus - position);
            up = Core::Math::Vec3f{0.f, 1.f, 0.f};
        }

        void UpdateViewMatrix() override
        {
            RefreshFromState();
            BaseCamera3D::UpdateViewMatrix();
        }

        void UpdateProjectionMatrix(float aspect) override
        {
            const float safe_aspect = aspect > 1e-5f ? aspect : 1e-5f;
            const float half_width = ortho_size * safe_aspect;
            projection_matrix = Core::Math::Mat4f::MakeProjection(
                -half_width, half_width, -ortho_size, ortho_size, near_clip, far_clip);
        }
    };
}