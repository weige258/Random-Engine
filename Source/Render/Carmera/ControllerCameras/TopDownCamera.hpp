#pragma once

#include <cmath>
#include "../BaseCamera/BaseCamera3D.hpp"

namespace RandomEngine::Render::Camera
{
    class TopDownCamera : public BaseCamera3D
    {
    protected:
        Core::Math::Vec3f target{0.f, 0.f, 0.f};

        float height = 20.f;
        float yaw_radians = 0.f;

        float ortho_size = 10.f;
        float min_ortho_size = 0.1f;
        float max_ortho_size = 10000.f;

        float near_clip = 0.1f;
        float far_clip = 500.f;

        bool orthographic = true;

    public:
        TopDownCamera() = default;

        TopDownCamera(const Core::Math::Vec3f &center, float camera_height)
            : target(center), height(camera_height)
        {
            RefreshFromState();
        }

        virtual ~TopDownCamera() = default;

        void SetTarget(const Core::Math::Vec3f &value)
        {
            target = value;
            RefreshFromState();
        }

        const Core::Math::Vec3f &GetTarget() const { return target; }

        void SetHeight(float value)
        {
            height = value > 0.1f ? value : 0.1f;
            RefreshFromState();
        }

        float GetHeight() const { return height; }

        void SetYaw(float radians)
        {
            yaw_radians = radians;
            RefreshFromState();
        }

        float GetYaw() const { return yaw_radians; }

        void Rotate(float delta_radians)
        {
            yaw_radians += delta_radians;
            RefreshFromState();
        }

        void SetOrthographic(bool value) { orthographic = value; }
        bool IsOrthographic() const { return orthographic; }

        void SetOrthoSize(float half_extent)
        {
            ortho_size = Core::Math::Clamp(half_extent, min_ortho_size, max_ortho_size);
        }

        float GetOrthoSize() const { return ortho_size; }

        void SetZoom(float amount)
        {
            if (orthographic)
            {
                SetOrthoSize(ortho_size * std::exp(-amount));
            }
            else
            {
                SetHeight(height * std::exp(-amount));
            }
        }

        void SetClipPlanes(float near_value, float far_value)
        {
            near_clip = near_value;
            far_clip = far_value;
        }

        void Move(const Core::Math::Vec2f &planar_delta)
        {
            const Core::Math::Mat3f yaw_rotation = Core::Math::Mat3f::MakeRotationY(yaw_radians);
            const Core::Math::Vec3f axis_forward = yaw_rotation * Core::Math::Vec3f{0.f, 0.f, 1.f};
            const Core::Math::Vec3f axis_right = yaw_rotation * Core::Math::Vec3f{1.f, 0.f, 0.f};

            target = target + axis_right * planar_delta.X() + axis_forward * planar_delta.Y();
            RefreshFromState();
        }

    protected:
        void RefreshFromState()
        {
            const Core::Math::Mat3f yaw_rotation = Core::Math::Mat3f::MakeRotationY(yaw_radians);

            position = target + yaw_rotation * Core::Math::Vec3f{0.f, height, 0.f};
            front = yaw_rotation * Core::Math::Vec3f{0.f, -1.f, 0.f};
            up = yaw_rotation * Core::Math::Vec3f{0.f, 0.f, 1.f};
        }

        void UpdateViewMatrix() override
        {
            RefreshFromState();
            BaseCamera3D::UpdateViewMatrix();
        }

        void UpdateProjectionMatrix(float aspect) override
        {
            const float safe_aspect = aspect > 1e-5f ? aspect : 1e-5f;

            if (orthographic)
            {
                const float half_width = ortho_size * safe_aspect;
                projection_matrix = Core::Math::Mat4f::MakeProjection(
                    -half_width, half_width, -ortho_size, ortho_size, near_clip, far_clip);
            }
            else
            {
                projection_matrix = Core::Math::Mat4f::MakeProjection(
                    fov_radians, safe_aspect, near_plane, far_plane);
            }
        }
    };
}