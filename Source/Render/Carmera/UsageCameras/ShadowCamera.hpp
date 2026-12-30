#pragma once

#include "UsageCamera.hpp"

namespace RandomEngine::Render::Camera
{
    class ShadowCamera : public UsageCamera
    {
    protected:
        Core::Math::Vec3f light_direction{0.f, -1.f, -1.f};
        Core::Math::Vec3f world_up{0.f, 1.f, 0.f};
        Core::Math::Vec3f center{0.f, 0.f, 0.f};

        float ortho_extent = 20.f;
        float near_clip = 0.1f;
        float far_clip = 200.f;
        float depth_bias = 0.f;

    public:
        ShadowCamera()
        {
            inherit_projection = false;
        }

        virtual ~ShadowCamera() = default;

        void SetLightDirection(const Core::Math::Vec3f &value)
        {
            light_direction = Core::Math::Normalize(value);
        }

        const Core::Math::Vec3f &GetLightDirection() const { return light_direction; }

        void SetWorldUp(const Core::Math::Vec3f &value) { world_up = Core::Math::Normalize(value); }

        void SetCenter(const Core::Math::Vec3f &value)
        {
            center = value;
        }

        const Core::Math::Vec3f &GetCenter() const { return center; }

        void SetOrthoExtent(float half_extent)
        {
            ortho_extent = half_extent > 0.01f ? half_extent : 0.01f;
        }

        float GetOrthoExtent() const { return ortho_extent; }

        void SetClipPlanes(float near_value, float far_value)
        {
            near_clip = near_value;
            far_clip = far_value > near_value ? far_value : near_value + 1.f;
        }

        float GetNearPlane() const { return near_clip; }
        float GetFarPlane() const { return far_clip; }

        void SetDepthBias(float value) { depth_bias = value; }
        float GetDepthBias() const { return depth_bias; }

        Core::Math::Vec3f GetLightEye() const
        {
            return center - light_direction * (far_clip * 0.5f);
        }

        void Update(float aspect) override
        {
            view_matrix = ComputeView();
            projection_matrix = ComputeProjection(aspect);
            OnUpdated(aspect);
        }

    protected:
        Core::Math::Mat4f ComputeView() override
        {
            const Core::Math::Vec3f direction = Core::Math::Normalize(light_direction);

            Core::Math::Vec3f stable_up = world_up;
            if (Core::Math::LengthSquared(direction ^ stable_up) < 1e-6f)
            {
                stable_up = Core::Math::Vec3f{0.f, 0.f, 1.f};
                if (Core::Math::LengthSquared(direction ^ stable_up) < 1e-6f)
                {
                    stable_up = Core::Math::Vec3f{1.f, 0.f, 0.f};
                }
            }

            return Core::Math::Mat4f::MakeLookAt(GetLightEye(), center, stable_up);
        }

        Core::Math::Mat4f ComputeProjection(float) override
        {
            return Core::Math::Mat4f::MakeProjection(
                -ortho_extent, ortho_extent, -ortho_extent, ortho_extent, near_clip, far_clip);
        }
    };
}